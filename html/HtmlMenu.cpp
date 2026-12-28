/*
HtmlMenu.cpp - start page of the menu drawn from HTML by a program of its own
Copyright (C) 2026 PrimeXT contributors
SPDX-License-Identifier: GPL-3.0-or-later

cefmenu/cefmenu next to the engine draws <gamedir>/ui/html/menu.html into shared
memory, see protocol.h. Switched on with ui_html 1. Without the program, the
page or a picture from it the usual menu stays. Linux only so far.
*/
#include "BaseMenu.h"
#include "HtmlMenu.h"

#if defined( __linux__ ) && !defined( __ANDROID__ )

#include "protocol.h"
#include "keydefs.h"
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

using namespace htmlmenu;

namespace
{
	const char *const PROGRAM = "cefmenu/cefmenu";	// no cvar: servers can set those

	struct HtmlMenu
	{
		cvar_t *enabled = nullptr;
		pid_t pid = -1;
		int socket = -1;
		picture_t *picture = nullptr;
		HIMAGE image = 0;
		uint32_t sequence = 0;
		int width = 0, height = 0;	// of the page
		bool failed = false;		// until ui_html is switched off
		bool shown = false;		// the page was on the screen in the last frame
		bool visible = true;		// what the program knows
		int ingame = -1;
		int mouseX = 0, mouseY = 0;
	} html;

	void Send( uint32_t type, int a = 0, int b = 0, int c = 0, const char *text = nullptr )
	{
		if( html.socket < 0 )
			return;
		message_t message = {};
		message.type = type;
		message.a = a;
		message.b = b;
		message.c = c;
		if( text )
			Q_strncpy( message.text, text, sizeof( message.text ));
		send( html.socket, &message, sizeof( message ), MSG_NOSIGNAL | MSG_DONTWAIT );
	}

	void Stop( void )
	{
		if( html.socket >= 0 )
			close( html.socket );	// the program ends with it
		html.socket = -1;

		if( html.pid > 0 )
		{
			int status, tries = 100;
			while( waitpid( html.pid, &status, WNOHANG ) == 0 && --tries )
				usleep( 20000 );
			if( !tries )
			{
				kill( html.pid, SIGKILL );
				waitpid( html.pid, &status, 0 );
			}
		}
		html.pid = -1;

		if( html.picture )
			munmap( html.picture, PICTURE_BYTES );
		html.picture = nullptr;
		html.sequence = 0;
		html.width = html.height = 0;
		html.ingame = -1;
		html.visible = true;
		html.shown = false;
	}

	bool Fail( const char *why )
	{
		Con_Printf( "html menu: %s\n", why );
		Stop();
		html.failed = true;
		return false;
	}

	// the page fits into the biggest picture
	void PageSize( int &width, int &height )
	{
		width = ScreenWidth;
		height = ScreenHeight;
		if( width > MAX_WIDTH )
		{
			height = height * MAX_WIDTH / width;
			width = MAX_WIDTH;
		}
		if( height > MAX_HEIGHT )
		{
			width = width * MAX_HEIGHT / height;
			height = MAX_HEIGHT;
		}
	}

	bool Start( void )
	{
		char gamedir[256], relative[512];
		EngFuncs::GetGameDir( gamedir );
		snprintf( relative, sizeof( relative ), "%s/ui/html/menu.html", gamedir );
		char *page = realpath( relative, nullptr );
		if( !page )
			return Fail( "no page ui/html/menu.html" );
		if( access( PROGRAM, X_OK ))
		{
			free( page );
			return Fail( "no program cefmenu/cefmenu" );
		}

		int sockets[2] = { -1, -1 };
		const int memory = memfd_create( "html-menu", MFD_CLOEXEC );
		void *mapped = MAP_FAILED;
		if( memory >= 0 && !ftruncate( memory, PICTURE_BYTES ))
			mapped = mmap( nullptr, PICTURE_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, memory, 0 );
		if( mapped == MAP_FAILED || socketpair( AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sockets ))
		{
			if( memory >= 0 )
				close( memory );
			if( mapped != MAP_FAILED )
				munmap( mapped, PICTURE_BYTES );
			free( page );
			return Fail( "no shared memory or socket" );
		}
		html.picture = static_cast<picture_t *>( mapped );

		// move both above the numbers they get in the program
		const int socketCopy = fcntl( sockets[1], F_DUPFD_CLOEXEC, 10 );
		const int memoryCopy = fcntl( memory, F_DUPFD_CLOEXEC, 10 );
		posix_spawn_file_actions_t actions;
		posix_spawn_file_actions_init( &actions );
		posix_spawn_file_actions_adddup2( &actions, socketCopy, SOCKET_FD );
		posix_spawn_file_actions_adddup2( &actions, memoryCopy, PICTURE_FD );
		// nothing else of the game, like its sockets
		posix_spawn_file_actions_addclosefrom_np( &actions, PICTURE_FD + 1 );
		char *argv[] = { const_cast<char *>( PROGRAM ), page, nullptr };
		const int error = posix_spawn( &html.pid, PROGRAM, &actions, nullptr, argv, environ );
		posix_spawn_file_actions_destroy( &actions );
		close( socketCopy );
		close( memoryCopy );
		close( memory );
		close( sockets[1] );
		free( page );
		html.socket = sockets[0];
		if( error )
		{
			html.pid = -1;
			return Fail( "can't start cefmenu/cefmenu" );
		}

		PageSize( html.width, html.height );
		Send( MSG_RESIZE, html.width, html.height );
		return true;
	}

	// the map behind the menu is not a game
	bool InGame( void )
	{
		return CL_IsActive() && !EngFuncs::GetCvarFloat( "cl_background" );
	}

	bool IsMapName( const char *name )
	{
		if( !*name )
			return false;
		for( ; *name; name++ )
		{
			if( !isalnum( (unsigned char)*name ) && *name != '_' && *name != '-' )
				return false;
		}
		return true;
	}

	// which of the maps the page asks about are there
	void TellMaps( const char *names )
	{
		char answer[sizeof( message_t::text )] = "{\"have\":[";
		while( *names )
		{
			char name[64], path[96];
			const size_t length = strcspn( names, " " );
			Q_strncpy( name, names, Q_min( length + 1, sizeof( name )));
			names += length + strspn( names + length, " " );
			if( !IsMapName( name ))
				continue;

			snprintf( path, sizeof( path ), "maps/%s.bsp", name );
			bool found = EngFuncs::FileExists( path );
			snprintf( path, sizeof( path ), "maps/%s.pxwm", name );
			found = found || EngFuncs::FileExists( path );

			const size_t used = strlen( answer );
			if( found && used + strlen( name ) + 6 < sizeof( answer ))
				snprintf( answer + used, sizeof( answer ) - used, "%s\"%s\"", answer[used - 1] == '[' ? "" : ",", name );
		}
		const size_t end = strlen( answer );
		snprintf( answer + end, sizeof( answer ) - end, "]}" );
		Send( MSG_STATE, 0, 0, 0, answer );
	}

	// the page may only do what is listed here
	void Command( const char *text )
	{
		static const char *const menus[] = { "menu_newgame", "menu_loadgame", "menu_multiplayer", "menu_options", "menu_quit" };

		if( !strncmp( text, "play ", 5 ) && IsMapName( text + 5 ))
		{
			char command[128];
			snprintf( command, sizeof( command ), "map %.64s\n", text + 5 );
			EngFuncs::ClientCmd( false, command );
			return;
		}
		if( !strncmp( text, "have ", 5 ))
		{
			TellMaps( text + 5 );
			return;
		}
		if( !strcmp( text, "resume" ) && InGame( ))
		{
			UI_CloseMenu();
			return;
		}
		for( const char *menu : menus )
		{
			if( !strcmp( text, menu ))
			{
				char command[64];
				snprintf( command, sizeof( command ), "%s\n", menu );
				EngFuncs::ClientCmd( false, command );
				return;
			}
		}
		Con_Printf( "html menu: unknown command \"%s\"\n", text );
	}

	void Receive( void )
	{
		message_t message;
		for( ;; )
		{
			const ssize_t size = recv( html.socket, &message, sizeof( message ), MSG_DONTWAIT );
			if( size == 0 || ( size < 0 && errno != EAGAIN && errno != EINTR ))
			{
				Fail( "the program has ended" );
				return;
			}
			if( size != (ssize_t)sizeof( message ))
				return;
			if( message.type == MSG_COMMAND )
			{
				message.text[sizeof( message.text ) - 1] = 0;
				Command( message.text );
			}
		}
	}

	void Upload( void )
	{
		const uint32_t sequence = html.picture->sequence.load();
		if(( sequence & 1 ) || sequence == html.sequence )
			return;
		const int width = html.picture->width, height = html.picture->height;
		if( width <= 0 || width > MAX_WIDTH || height <= 0 || height > MAX_HEIGHT )
			return;
		if( !html.image )
			html.image = EngFuncs::textfuncs.pfnPIC_Create( "*htmlmenu", width, height );
		EngFuncs::textfuncs.pfnPIC_Update( html.image, width, height, reinterpret_cast<const byte *>( html.picture + 1 ));
		// written while it was read: again in the next frame
		html.sequence = html.picture->sequence.load() == sequence ? sequence : 0;
	}

	void SetVisible( bool visible )
	{
		if( html.visible != visible )
			Send( MSG_VISIBLE, visible );
		html.visible = visible;
	}

	void SendMouse( uint32_t type, int c )
	{
		if( ScreenWidth > 0 && ScreenHeight > 0 )
			Send( type, html.mouseX * html.width / ScreenWidth, html.mouseY * html.height / ScreenHeight, c );
	}
}

void UI_HtmlInit( void )
{
	html.enabled = EngFuncs::CvarRegister( "ui_html", "0", FCVAR_ARCHIVE );
}

void UI_HtmlShutdown( void )
{
	Stop();
	html.image = 0;
}

bool UI_HtmlDraw( bool startPage )
{
	html.shown = false;
	if( !html.enabled || !html.enabled->value || !EngFuncs::textfuncs.pfnPIC_Create )
	{
		if( html.pid > 0 )
			Stop();
		html.failed = false;
		return false;
	}
	if( html.failed )
		return false;
	if( html.pid <= 0 && ( !startPage || !Start( )))
		return false;

	Receive();
	if( html.socket < 0 )
		return false;

	SetVisible( startPage );
	if( !startPage )
		return false;

	int width, height;
	PageSize( width, height );
	if( width != html.width || height != html.height )
	{
		html.width = width;
		html.height = height;
		Send( MSG_RESIZE, width, height );
	}

	const int ingame = InGame() ? 1 : 0;
	if( ingame != html.ingame )
	{
		html.ingame = ingame;
		Send( MSG_STATE, 0, 0, 0, ingame ? "{\"ingame\":true}" : "{\"ingame\":false}" );
	}

	Upload();
	if( !html.sequence && !html.image )
		return false;	// nothing drawn yet

	EngFuncs::PIC_Set( html.image, 255, 255, 255, 255 );
	EngFuncs::PIC_DrawTrans( 0, 0, ScreenWidth, ScreenHeight );
	html.shown = true;
	return true;
}

bool UI_HtmlKey( int key, bool down )
{
	if( !html.shown )
		return false;

	switch( key )
	{
	case K_MOUSE1:
		SendMouse( MSG_MOUSE_BUTTON, 0 | ( down << 8 ));
		break;
	case K_MOUSE2:
		SendMouse( MSG_MOUSE_BUTTON, 2 | ( down << 8 ));
		break;
	case K_MWHEELUP:
	case K_MWHEELDOWN:
		if( down )
			SendMouse( MSG_WHEEL, key == K_MWHEELUP ? 120 : -120 );
		break;
	// windows key codes
	case K_TAB: Send( MSG_KEY, 9, down ); break;
	case K_ENTER: case K_KP_ENTER: case K_A_BUTTON: Send( MSG_KEY, 13, down ); break;
	case K_ESCAPE: case K_B_BUTTON: case K_START_BUTTON: Send( MSG_KEY, 27, down ); break;
	case K_BACKSPACE: Send( MSG_KEY, 8, down ); break;
	case K_LEFTARROW: case K_DPAD_LEFT: Send( MSG_KEY, 37, down ); break;
	case K_UPARROW: case K_DPAD_UP: Send( MSG_KEY, 38, down ); break;
	case K_RIGHTARROW: case K_DPAD_RIGHT: Send( MSG_KEY, 39, down ); break;
	case K_DOWNARROW: case K_DPAD_DOWN: Send( MSG_KEY, 40, down ); break;
	default:
		break;
	}
	return true;
}

bool UI_HtmlChar( int ch )
{
	if( !html.shown )
		return false;
	if( ch >= 32 && ch < 127 )
		Send( MSG_CHAR, ch );
	return true;
}

bool UI_HtmlMouse( int x, int y )
{
	html.mouseX = x;
	html.mouseY = y;
	if( !html.shown )
		return false;
	SendMouse( MSG_MOUSE_MOVE, 0 );
	return true;
}

#else	// not yet on other systems

void UI_HtmlInit( void ) {}
void UI_HtmlShutdown( void ) {}
bool UI_HtmlDraw( bool ) { return false; }
bool UI_HtmlKey( int, bool ) { return false; }
bool UI_HtmlChar( int ) { return false; }
bool UI_HtmlMouse( int, int ) { return false; }

#endif

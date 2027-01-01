/*
HtmlPages.cpp - what the pages of the HTML menu ask the game for
Copyright (C) 2026 PrimeXT contributors
SPDX-License-Identifier: GPL-3.0-or-later

The page is a file of the game folder, but it shows names which servers and saved
games give. So it only gets what is listed here: no console commands of its own,
and only the settings of g_settings.
*/
#include "BaseMenu.h"
#include "HtmlMenu.h"

#if defined( __linux__ ) && !defined( __ANDROID__ )

#include "HtmlPages.h"
#include "protocol.h"
#include "keydefs.h"
#include "Utils.h"
#include "PlayerModelView.h"	// types of the 3D view
#include "BMPUtils.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

void UI_ConnectionProgress_Connect( const char *server );

namespace
{
	// ---------------------------------------------------------------- JSON

	// appends a quoted string, false if it does not fit
	bool Quote( char *out, size_t size, const char *text )
	{
		size_t n = strlen( out );
		if( n + 3 >= size )
			return false;
		out[n++] = '"';
		for( ; *text; text++ )
		{
			const unsigned char c = *text;
			if( n + 8 >= size )
				return false;
			if( c == '"' || c == '\\' )
			{
				out[n++] = '\\';
				out[n++] = c;
			}
			else if( c < 32 )
				n += snprintf( out + n, 7, "\\u%04x", c );
			else out[n++] = c;
		}
		out[n++] = '"';
		out[n] = 0;
		return true;
	}

	void Append( char *out, size_t size, const char *text )
	{
		const size_t n = strlen( out );
		snprintf( out + n, size - n, "%s", text );
	}

	// a list for the page, sent in as many messages as it needs:
	// {"<name>":[...],"first":true}, then "first":false
	class List
	{
	public:
		explicit List( const char *name ) : name( name ) { Begin(); }
		~List() { Send(); }

		void Add( const char *item )
		{
			if( strlen( text ) + strlen( item ) + 24 >= sizeof( text ))
			{
				Send();
				Begin();
			}
			if( count++ )
				Append( text, sizeof( text ), "," );
			Append( text, sizeof( text ), item );
		}

	private:
		void Begin()
		{
			snprintf( text, sizeof( text ), "{\"%s\":[", name );
			count = 0;
		}

		void Send()
		{
			Append( text, sizeof( text ), first ? "],\"first\":true}" : "],\"first\":false}" );
			HtmlSendState( text );
			first = false;
		}

		const char *name;
		char text[sizeof( htmlmenu::message_t::text )];
		int count = 0;
		bool first = true;
	};

	// one object of a list
	class Object
	{
	public:
		Object() { Q_strncpy( text, "{", sizeof( text )); }

		Object &Text( const char *key, const char *value )
		{
			Key( key );
			if( !Quote( text, sizeof( text ) - 2, value ))
				Append( text, sizeof( text ) - 1, "\"\"" );
			return *this;
		}

		Object &Number( const char *key, double value )
		{
			char number[32];
			snprintf( number, sizeof( number ), "%g", value );
			Key( key );
			Append( text, sizeof( text ) - 1, number );
			return *this;
		}

		const char *Get()
		{
			Append( text, sizeof( text ), "}" );
			return text;
		}

	private:
		void Key( const char *key )
		{
			if( text[1] )
				Append( text, sizeof( text ) - 1, "," );
			Quote( text, sizeof( text ) - 2, key );
			Append( text, sizeof( text ) - 1, ":" );
		}

		char text[1024] = {};
	};

	// ---------------------------------------------------------------- checks

	bool Only( const char *text, const char *also )
	{
		if( !*text )
			return false;
		for( ; *text; text++ )
		{
			if( !isalnum( (unsigned char)*text ) && !strchr( also, *text ))
				return false;
		}
		return true;
	}

	bool IsName( const char *name ) { return Only( name, "_-" ) && strlen( name ) < 64; }

	// takes the next word off the line
	bool Word( const char *&line, char *word, size_t size )
	{
		const size_t length = strcspn( line, " " );
		if( !length || length >= size )
			return false;
		memcpy( word, line, length );
		word[length] = 0;
		line += length + strspn( line + length, " " );
		return true;
	}

	void Run( const char *command )
	{
		EngFuncs::ClientCmd( false, command );
	}

	// ---------------------------------------------------------------- settings

	const char *const g_settings[] =
	{
		// sound
		"volume", "MP3Volume", "suitvolume", "r_blast_ringing", "cl_subtitles", "room_off", "dsp_coeff_table",
		"snd_mute_losefocus", "vibration_enable", "vibration_length",
		// picture
		"gamma", "brightness", "gl_vsync", "fps_max", "hud_scale", "viewsize", "r_detailtextures", "fullscreen", "vid_mode",
		// graphics quality, as menus/RenderQuality.cpp
		"r_quality_level", "r_render_scale", "r_shadows", "gl_shadowmap_size", "r_light_budget", "r_grass_fade_dist",
		"r_grass_fade_start", "r_lighting_brdf", "gl_parallax", "r_bloom", "r_dof", "gl_sunshafts", "gl_realtime_puddles", "r_ssao",
		"r_grass", "r_grass_shadows", "r_blast_effects", "r_blast_scale", "r_blast_feel", "r_blast_variant", "r_blast_flash",
		"r_blast_wave", "r_blast_fire", "r_blast_sparks", "r_blast_dust", "r_blast_ring", "r_blast_chunks", "r_blast_water",
		"sv_blast_debris",
		// mouse, gamepad, game
		"sensitivity", "m_pitch", "crosshair", "lookspring", "lookstrafe", "look_filter", "sv_aim", "m_rawinput",
		"joy_enable", "joy_side", "joy_forward", "joy_pitch", "joy_yaw", "osk_enable",
		"cl_allowdownload", "cl_cmdrate", "cl_updaterate", "rate", "cl_keypad_hint", "cl_html_text", "skill",
		"cl_viewfeel", "cl_view_breath", "cl_view_sway", "cl_view_jump", "cl_view_crouch",
		"joy_gyro_enable", "joy_gyro_pitch", "joy_gyro_yaw", "joy_gyro_roll",
		"joy_gyro_pitch_deadzone", "joy_gyro_yaw_deadzone", "joy_gyro_roll_deadzone",
		// player and server
		"name", "model", "topcolor", "bottomcolor", "cl_himodels", "voice_modenable", "voice_transmit_scale", "voice_scale",
		"hostname", "sv_password", "password", "maxplayers", "ui_html", "ui_html_language", "ui_language", "ui_voice_language",
		"cl_logofile", "cl_logocolor",
	};

	bool IsSetting( const char *name )
	{
		for( const char *setting : g_settings )
		{
			if( !strcmp( setting, name ))
				return true;
		}
		return false;
	}

	void TellSettings( const char *names )
	{
		List list( "cvars" );
		char name[64];
		while( Word( names, name, sizeof( name )))
		{
			if( IsSetting( name ))
				list.Add( Object().Text( "name", name ).Text( "value", EngFuncs::GetCvarString( name )).Get( ));
		}
	}

	void Set( const char *line )
	{
		char name[64], value[128];
		if( !Word( line, name, sizeof( name )) || !IsSetting( name ) || !strcmp( name, "r_quality_level" )
			|| !strncmp( name, "cl_logo", 7 ))
			return;

		// the rest of the line, without what a config file would take apart
		size_t n = 0;
		for( ; *line && n + 1 < sizeof( value ); line++ )
		{
			if( *line != '"' && *line != ';' && *line != '\\' && (unsigned char)*line >= 32 )
				value[n++] = *line;
		}
		value[n] = 0;
		EngFuncs::CvarSetString( name, value );
	}

	// ---------------------------------------------------------------- language

	// "auto": German if the game or the system is German
	const char *Language( void )
	{
		const char *chosen = EngFuncs::GetCvarString( "ui_html_language" );
		if( !strcmp( chosen, "german" ) || !strcmp( chosen, "english" ))
			return chosen;
		if( !strcmp( EngFuncs::GetCvarString( "ui_language" ), "german" ))
			return "german";

		const char *locale = getenv( "LC_ALL" );
		if( !locale || !*locale )
			locale = getenv( "LC_MESSAGES" );
		if( !locale || !*locale )
			locale = getenv( "LANG" );
		return locale && !strncmp( locale, "de", 2 ) ? "german" : "english";
	}

	void TellLanguage( void )
	{
		char text[64];
		snprintf( text, sizeof( text ), "{\"language\":\"%s\"}", Language( ));
		HtmlSendState( text );
	}

	// ---------------------------------------------------------------- saved games

	void TellSaves( void )
	{
		int count = 0;
		char **files = EngFuncs::GetFilesList( "save/*.sav", &count, true );
		// the list of the engine is only good until the next call
		static char names[256][64];
		int used = 0;
		for( int i = 0; i < count && used < 256; i++ )
		{
			char name[64];
			COM_FileBase( files[i], name, sizeof( name ));
			if( IsName( name ))
				Q_strncpy( names[used++], name, sizeof( names[0] ));
		}

		qsort( names, used, sizeof( names[0] ), []( const void *a, const void *b )
		{
			char first[96], second[96];
			int newer = 0;
			snprintf( first, sizeof( first ), "save/%s.sav", (const char *)a );
			snprintf( second, sizeof( second ), "save/%s.sav", (const char *)b );
			EngFuncs::CompareFileTime( first, second, &newer );
			return -newer;
		} );

		List list( "saves" );
		for( int i = 0; i < used; i++ )
		{
			char path[96], comment[256] = {};
			snprintf( path, sizeof( path ), "save/%s.sav", names[i] );
			const bool good = EngFuncs::GetSaveComment( path, comment );

			Object save;
			save.Text( "name", names[i] );
			if( good )
			{
				// "[type]#title ..." in the first field, then time, date and the time played
				char time[CS_TIME], date[CS_TIME], played[CS_TIME], title[CS_SIZE], when[2 * CS_TIME + 2];
				Q_strncpy( time, comment + CS_SIZE, sizeof( time ));
				Q_strncpy( date, comment + CS_SIZE + CS_TIME, sizeof( date ));
				Q_strncpy( played, comment + CS_SIZE + 2 * CS_TIME, sizeof( played ));
				Q_strncpy( title, comment, sizeof( title ));

				const char *type = "";
				char *text = title;
				char *end = title[0] == '[' ? strchr( title, ']' ) : nullptr;
				if( end )
				{
					*end = 0;
					type = title + 1;
					text = end + 1;
				}
				if( *text == '#' )
					text[strcspn( text, " " )] = 0;
				for( size_t n = strlen( text ); n > 0 && isspace( (unsigned char)text[n - 1] ); n-- )
					text[n - 1] = 0;

				snprintf( when, sizeof( when ), "%s %s", date, time );
				save.Text( "title", *text == '#' ? L( text ) : text ).Text( "type", type ).Text( "date", when ).Text( "played", played );
			}
			else save.Text( "title", comment ).Text( "type", "" ).Text( "date", "" ).Text( "played", "" );

			snprintf( path, sizeof( path ), "save/%s.bmp", names[i] );
			save.Number( "picture", EngFuncs::FileExists( path, true ) ? 1 : 0 );
			list.Add( save.Get( ));
		}
	}

	// ---------------------------------------------------------------- keys

	char g_grabbed[64];	// the action which waits for a key

	// calls back for every line of gfx/shell/kb_act.lst
	template<typename Callback>
	void EachAction( Callback callback )
	{
		char *file = (char *)EngFuncs::COM_LoadFile( "gfx/shell/kb_act.lst" );
		if( !file )
			return;

		char *data = file;
		char action[256], label[256];
		while(( data = EngFuncs::COM_ParseFile( data, action, sizeof( action ))) != nullptr
			&& ( data = EngFuncs::COM_ParseFile( data, label, sizeof( label ))) != nullptr )
		{
			callback( action, label );
		}
		EngFuncs::COM_FreeFile( file );
	}

	// only what the list of actions holds can be bound
	bool IsAction( const char *name )
	{
		bool found = false;
		EachAction( [&]( const char *action, const char * )
		{
			found = found || ( strcmp( action, "blank" ) && !strcmp( action, name ));
		} );
		return found;
	}

	// keys bound to the action, -1: none
	void BoundKeys( const char *action, int keys[2] )
	{
		keys[0] = keys[1] = -1;
		int found = 0;
		for( int i = 0; found < 2; i++ )
		{
			const char *name = EngFuncs::KeynumToString( i );
			if( !strcmp( name, "<OUT OF RANGE>" ))
				break;
			const char *binding = EngFuncs::KEY_GetBinding( i );
			if( binding && !stricmp( binding, action ))
				keys[found++] = i;
		}
	}

	void Unbind( const char *action )
	{
		int keys[2];
		for( BoundKeys( action, keys ); keys[0] >= 0; BoundKeys( action, keys ))
			EngFuncs::KEY_SetBinding( keys[0], "" );
	}

	void TellKeys( void )
	{
		List list( "keys" );
		EachAction( [&]( const char *action, const char *label )
		{
			const char *text = label[0] == '#' ? L( label ) : label;
			if( !strcmp( action, "blank" ))
			{
				if( *text != '=' )
					list.Add( Object().Text( "head", text ).Get( ));
				return;
			}

			int keys[2];
			BoundKeys( action, keys );
			Object key;
			key.Text( "action", action ).Text( "label", text );
			key.Text( "key", keys[0] >= 0 ? EngFuncs::KeynumToString( keys[0] ) : "" );
			key.Text( "other", keys[1] >= 0 ? EngFuncs::KeynumToString( keys[1] ) : "" );
			list.Add( key.Get( ));
		} );
	}

	void DefaultKeys( void )
	{
		char *file = (char *)EngFuncs::COM_LoadFile( "gfx/shell/kb_def.lst" );
		if( !file )
			return;

		EngFuncs::ClientCmd( true, "unbindall" );
		char *data = file;
		char key[32], command[256];
		while(( data = EngFuncs::COM_ParseFile( data, key, sizeof( key ))) != nullptr
			&& ( data = EngFuncs::COM_ParseFile( data, command, sizeof( command ))) != nullptr )
		{
			const char *name = !strcmp( key, "\\\\" ) ? "\\" : key;
			EngFuncs::ClientCmdF( true, "bind \"%s\" \"%s\"\n", name, command );
		}
		EngFuncs::COM_FreeFile( file );
	}

	// ---------------------------------------------------------------- lists of files

	void TellModes( void )
	{
		List list( "modes" );
		for( int i = 0; ; i++ )
		{
			const char *mode = EngFuncs::GetModeString( i );
			if( !mode )
				break;
			list.Add( Object().Number( "id", i ).Text( "title", mode ).Get( ));
		}
	}

	void TellModels( void )
	{
		int count = 0;
		char **files = EngFuncs::GetFilesList( "models/player/*", &count, false );
		static char names[256][64];
		int used = 0;
		for( int i = 0; i < count && used < 256; i++ )
		{
			char name[64];
			COM_FileBase( files[i], name, sizeof( name ));
			if( IsName( name ))
				Q_strncpy( names[used++], name, sizeof( names[0] ));
		}

		List list( "models" );
		for( int i = 0; i < used; i++ )
		{
			char path[192];
			snprintf( path, sizeof( path ), "models/player/%s/%s.mdl", names[i], names[i] );
			if( EngFuncs::FileExists( path ))
				list.Add( Object().Text( "name", names[i] ).Get( ));
		}
	}

	// maps a server can run
	void TellMapList( void )
	{
		if( !EngFuncs::CreateMapsList( true ))
			return;
		char *file = (char *)EngFuncs::COM_LoadFile( "maps.lst" );
		if( !file )
			return;

		List list( "maps" );
		char *data = file;
		char name[64], title[128];
		while(( data = EngFuncs::COM_ParseFile( data, name, sizeof( name ))) != nullptr
			&& ( data = EngFuncs::COM_ParseFile( data, title, sizeof( title ))) != nullptr )
		{
			list.Add( Object().Text( "name", name ).Text( "title", title ).Get( ));
		}
		EngFuncs::COM_FreeFile( file );
	}

	// which of the maps the page asks about are there
	void TellHave( const char *names )
	{
		List list( "have" );
		char name[64];
		while( Word( names, name, sizeof( name )))
		{
			if( !IsName( name ))
				continue;
			char path[96];
			snprintf( path, sizeof( path ), "maps/%s.bsp", name );
			bool found = EngFuncs::FileExists( path );
			snprintf( path, sizeof( path ), "maps/%s.pxwm", name );
			found = found || EngFuncs::FileExists( path );
			if( found )
				list.Add( Object().Text( "name", name ).Get( ));
		}
	}

	// ---------------------------------------------------------------- player model

	// The page leaves a box free and tells where it is, the engine draws the model into it.
	struct Preview
	{
		int x, y, width, height;	// in pixels of the page, width 0: no preview
		float yaw;
		char model[64];			// which one the entity has
		cl_entity_t *entity;
	} g_preview;

	// "x y width height yaw" or "off"
	void SetPreview( const char *line )
	{
		int values[5] = {};
		char word[16];
		for( int &value : values )
		{
			if( !Word( line, word, sizeof( word )))
			{
				g_preview.width = 0;
				g_preview.model[0] = 0;
				return;
			}
			value = atoi( word );
		}
		g_preview.x = values[0];
		g_preview.y = values[1];
		g_preview.width = values[2];
		g_preview.height = values[3];
		g_preview.yaw = values[4];
	}

	bool PreparePreview( void )
	{
		const char *model = EngFuncs::GetCvarString( "model" );
		if( !IsName( model ))
			return false;
		if( !strcmp( model, g_preview.model ))
			return g_preview.entity != nullptr;

		Q_strncpy( g_preview.model, model, sizeof( g_preview.model ));
		g_preview.entity = nullptr;

		char path[192];
		snprintf( path, sizeof( path ), "models/player/%s/%s.mdl", model, model );
		cl_entity_t *entity = EngFuncs::GetPlayerModel();
		if( !entity || !EngFuncs::FileExists( path ))
			return false;

		// as controls/PlayerModelView.cpp
		memset( entity, 0, sizeof( cl_entity_t ));
		entity->curstate.number = 1;	// draw with the colors of the player
		// animtime stays 0: the menu has its own clock, a running game has another one
		entity->curstate.sequence = 1;
		entity->curstate.scale = 1.0f;
		entity->curstate.framerate = 1.0f;
		entity->curstate.effects = EF_FULLBRIGHT;
		entity->curstate.rendermode = kRenderNormal;
		entity->curstate.renderamt = 255;
		for( int i = 0; i < 4; i++ )
			entity->curstate.controller[i] = entity->latched.prevcontroller[i] = 127;
		entity->player = true;
		EngFuncs::SetModel( entity, path );
		g_preview.entity = entity;
		return true;
	}

	// ---------------------------------------------------------------- spray logo

	// "logos/<name>.<ext>" of an image which is there
	bool LogoPath( const char *name, char *path, size_t size, bool &png )
	{
		if( !IsName( name ) || !stricmp( name, "remapped" ))
			return false;
		for( int i = 0; i < 2; i++ )
		{
			png = i != 0;
			snprintf( path, size, "logos/%s.%s", name, png ? "png" : "bmp" );
			if( EngFuncs::FileExists( path ))
				return true;
		}
		return false;
	}

	// only logos with a palette take a color
	bool Colorable( const char *path )
	{
		CBMP *bmp = CBMP::LoadFile( path );
		if( !bmp )
			return false;
		const bool palette = bmp->GetBitmapHdr()->bitsPerPixel == 8;
		delete bmp;
		return palette;
	}

	void LogoColor( byte rgb[3] )
	{
		int r = 255, g = 255, b = 255;
		if( sscanf( EngFuncs::GetCvarString( "cl_logocolor" ), "%d %d %d", &r, &g, &b ) != 3 )
			r = g = b = 255;
		rgb[0] = bound( 0, r, 255 );
		rgb[1] = bound( 0, g, 255 );
		rgb[2] = bound( 0, b, 255 );
	}

	void TellLogos( void )
	{
		int count = 0;
		char **files = EngFuncs::GetFilesList( "logos/*.*", &count, false );
		static char names[256][64];
		int used = 0;
		for( int i = 0; i < count && used < 256; i++ )
		{
			const char *ext = strrchr( files[i], '.' );
			if( !ext || ( stricmp( ext, ".bmp" ) && stricmp( ext, ".png" )))
				continue;
			char name[64];
			COM_FileBase( files[i], name, sizeof( name ));
			if( IsName( name ) && stricmp( name, "remapped" ))
				Q_strncpy( names[used++], name, sizeof( names[0] ));
		}

		List list( "logos" );
		for( int i = 0; i < used; i++ )
		{
			char path[96];
			bool png;
			if( LogoPath( names[i], path, sizeof( path ), png ))
				list.Add( Object().Text( "name", names[i] ).Number( "colorable", !png && Colorable( path )).Get( ));
		}
	}

	// "name" or "name r g b", writes what gets sprayed, as menus/PlayerSetup.cpp
	void SetLogo( const char *line )
	{
		char name[64], path[96];
		bool png;
		if( !Word( line, name, sizeof( name )) || !LogoPath( name, path, sizeof( path ), png ))
			return;

		byte rgb[3];
		LogoColor( rgb );
		char word[3][8];
		if( Word( line, word[0], sizeof( word[0] )) && Word( line, word[1], sizeof( word[1] )) && Word( line, word[2], sizeof( word[2] )))
		{
			for( int i = 0; i < 3; i++ )
				rgb[i] = bound( 0, atoi( word[i] ), 255 );
		}

		EngFuncs::DeleteFile( "logos/remapped.png" );
		EngFuncs::DeleteFile( "logos/remapped.bmp" );

		if( png )
		{
			int length = 0;
			void *file = EngFuncs::COM_LoadFile( path, &length );
			if( !file )
				return;
			EngFuncs::COM_SaveFile( "logos/remapped.png", file, length );
			EngFuncs::COM_FreeFile( file );
		}
		else
		{
			CBMP *bmp = CBMP::LoadFile( path );
			if( !bmp )
				return;
			if( bmp->GetBitmapHdr()->bitsPerPixel == 8 )
			{
				bmp->RemapLogo( 1, rgb );
				char color[16];
				snprintf( color, sizeof( color ), "%i %i %i", rgb[0], rgb[1], rgb[2] );
				EngFuncs::CvarSetString( "cl_logocolor", color );
			}
			bmp->Save( "logos/remapped.bmp" );
			delete bmp;
		}

		EngFuncs::CvarSetString( "cl_logoext", png ? "png" : "bmp" );
		EngFuncs::CvarSetString( "cl_logofile", name );
		EngFuncs::CvarSetValue( "@cl_logoupdate", !EngFuncs::GetCvarFloat( "@cl_logoupdate" ));
	}

	struct LogoPreview
	{
		int x, y, width, height;	// in pixels of the page, width 0: no preview
		char name[64];			// which one the picture is
		HIMAGE picture;
		bool colorable;
	} g_logo;

	// "x y width height" or "off"
	void SetLogoPreview( const char *line )
	{
		int values[4] = {};
		char word[16];
		for( int &value : values )
		{
			if( !Word( line, word, sizeof( word )))
			{
				g_logo.width = 0;
				return;
			}
			value = atoi( word );
		}
		g_logo.x = values[0];
		g_logo.y = values[1];
		g_logo.width = values[2];
		g_logo.height = values[3];
	}

	void DrawLogo( int pageWidth, int pageHeight )
	{
		if( g_logo.width < 16 || g_logo.height < 16 )
			return;

		const char *name = EngFuncs::GetCvarString( "cl_logofile" );
		if( strcmp( name, g_logo.name ))
		{
			Q_strncpy( g_logo.name, name, sizeof( g_logo.name ));
			char path[96];
			bool png;
			g_logo.picture = 0;
			if( LogoPath( name, path, sizeof( path ), png ))
			{
				g_logo.picture = EngFuncs::PIC_Load( path, 0 );
				g_logo.colorable = !png && Colorable( path );
			}
		}
		if( !g_logo.picture )
			return;

		byte rgb[3] = { 255, 255, 255 };
		if( g_logo.colorable )
			LogoColor( rgb );
		EngFuncs::PIC_Set( g_logo.picture, rgb[0], rgb[1], rgb[2] );
		EngFuncs::PIC_DrawTrans( g_logo.x * ScreenWidth / pageWidth, g_logo.y * ScreenHeight / pageHeight,
			g_logo.width * ScreenWidth / pageWidth, g_logo.height * ScreenHeight / pageHeight );
	}

	// ---------------------------------------------------------------- mods

	void TellMods( void )
	{
		List list( "mods" );
		// not every launcher can restart the engine with another game
		for( int i = 0; EngFuncs::GetCvarFloat( "host_allow_changegame" ) != 0.0f; i++ )
		{
			const gameinfo2_t *mod = EngFuncs::GetModInfo( i );
			if( !mod )
				break;
			list.Add( Object().Text( "dir", mod->gamefolder ).Text( "title", mod->title ).Text( "version", mod->version )
				.Number( "active", !stricmp( mod->gamefolder, gMenu.m_gameinfo.gamefolder ))
				.Number( "missing", ( mod->flags & GFL_NO_LIBRARIES ) != 0 ).Get( ));
		}
	}

	// only one of the mods the engine lists
	void SwitchGame( const char *dir )
	{
		for( int i = 0; ; i++ )
		{
			const gameinfo2_t *mod = EngFuncs::GetModInfo( i );
			if( !mod )
				break;
			if( !strcmp( mod->gamefolder, dir ) && IsName( dir ))
			{
				EngFuncs::ClientCmdF( false, "game \"%s\"\n", dir );
				return;
			}
		}
	}

	// ---------------------------------------------------------------- servers

	double g_asked;	// when the page has asked for servers, 0: not at all

	void Servers( const char *where )
	{
		g_asked = EngFuncs::DoubleTime();
		if( !strcmp( where, "lan" ))
			Run( "localservers\n" );
		else Run( "internetservers\n" );
	}

	void Connect( const char *line )
	{
		char address[128], protocol[8];
		if( !Word( line, address, sizeof( address )) || !Word( line, protocol, sizeof( protocol )))
			return;
		if( !Only( address, ".:[]-_" ) || ( strcmp( protocol, "49" ) && strcmp( protocol, "gs" )))
			return;
		EngFuncs::ClientCmdF( false, "connect \"%s\" \"%s\"\n", address, protocol );
		UI_ConnectionProgress_Connect( "" );
	}

	// "map players mode", mode 0 deathmatch, 1 team play, 2 cooperative
	void Host( const char *line )
	{
		char map[64], players[8], mode[8];
		if( !Word( line, map, sizeof( map )) || !Word( line, players, sizeof( players )) || !Word( line, mode, sizeof( mode )))
			return;
		const int count = atoi( players ), kind = atoi( mode );
		if( !IsName( map ) || !EngFuncs::IsMapValid( map ) || count < 2 || count > 32 )
			return;

		if( EngFuncs::GetCvarFloat( "host_serverstate" ))
			EngFuncs::HostEndGame( EngFuncs::GetCvarFloat( "maxplayers" ) == 1.0f ? "end of the game" : "starting new server" );
		EngFuncs::PlayBackgroundTrack( nullptr, nullptr );
		EngFuncs::ClientCmdF( true, "exec %s\n", EngFuncs::GetCvarString( "lservercfgfile" ));

		char command[256];
		snprintf( command, sizeof( command ),
			"disconnect;menu_connectionprogress localserver;wait;wait;wait;maxplayers %i;deathmatch %i;teamplay %i;coop %i;latch;map %s\n",
			count, kind != 2, kind == 1, kind == 2, map );
		Run( command );
	}

	// ---------------------------------------------------------------- games

	void Start( int skill, const char *map )
	{
		UI_PrepareSingleplayerGame( bound( 1, skill, 3 ));
		if( map )
		{
			char command[128];
			snprintf( command, sizeof( command ), "map %.64s\n", map );
			Run( command );
		}
		else Run( "newgame\n" );
	}
}

void HtmlPages_Reset( void )
{
	g_grabbed[0] = 0;
	g_asked = 0.0;
	g_preview = {};
	g_logo = {};
}

void HtmlPages_Draw( int pageWidth, int pageHeight )
{
	if( pageWidth <= 0 || pageHeight <= 0 )
		return;
	DrawLogo( pageWidth, pageHeight );
	if( g_preview.width < 16 || g_preview.height < 16 || !PreparePreview( ))
		return;

	ref_viewpass_t view = {};
	view.viewport[0] = g_preview.x * ScreenWidth / pageWidth;
	view.viewport[1] = g_preview.y * ScreenHeight / pageHeight;
	view.viewport[2] = g_preview.width * ScreenWidth / pageWidth;
	view.viewport[3] = g_preview.height * ScreenHeight / pageHeight;
	view.fov_x = 40.0f;
	const float distance = view.viewport[2] / tan( DEG2RAD( view.fov_x ) * 0.5f );
	view.fov_y = RAD2DEG( atan( view.viewport[3] / distance )) * 2;

	cl_entity_t *entity = g_preview.entity;
	entity->origin[0] = entity->curstate.origin[0] = 45.0f / tan( DEG2RAD( view.fov_y / 2.0f ));
	entity->origin[2] = entity->curstate.origin[2] = 2.0f;
	entity->angles[1] = entity->curstate.angles[1] = g_preview.yaw;
	entity->curstate.body = 0;	// set anew by cl_himodels

	EngFuncs::ClearScene();
	EngFuncs::CL_CreateVisibleEntity( ET_NORMAL, entity );
	EngFuncs::RenderScene( &view );
}

bool HtmlPages_Key( int key, bool down )
{
	if( !g_grabbed[0] || !down )
		return false;

	if( key != K_ESCAPE && !UI::Key::IsConsole( key ))
	{
		int keys[2];
		BoundKeys( g_grabbed, keys );
		if( keys[1] >= 0 )
			Unbind( g_grabbed );
		EngFuncs::ClientCmdF( true, "bind \"%s\" \"%s\"\n", EngFuncs::KeynumToString( key ), g_grabbed );
	}
	g_grabbed[0] = 0;
	TellKeys();
	HtmlSendState( "{\"grabbed\":true}" );
	return true;
}

void UI_AddServerToHtml( netadr_t adr, const char *info )
{
	if( !g_asked )
		return;

	char name[128], map[64];
	Q_strncpy( name, Info_ValueForKey( info, "host" ), sizeof( name ));
	Q_strncpy( map, Info_ValueForKey( info, "map" ), sizeof( map ));

	Object server;
	server.Text( "address", EngFuncs::NET_AdrToString( adr )).Text( "name", name ).Text( "map", map );
	server.Number( "players", atoi( Info_ValueForKey( info, "numcl" )));
	server.Number( "max", atoi( Info_ValueForKey( info, "maxcl" )));
	server.Number( "password", !strcmp( Info_ValueForKey( info, "password" ), "1" ));
	server.Text( "protocol", !strcmp( Info_ValueForKey( info, "gs" ), "1" ) ? "gs" : "49" );
	server.Number( "ping", (int)(( EngFuncs::DoubleTime() - g_asked ) * 1000.0 ));

	char text[1100];
	snprintf( text, sizeof( text ), "{\"server\":%s}", server.Get( ));
	HtmlSendState( text );
}

// the page may only do what is listed here
void HtmlPages_Command( const char *text )
{
	char verb[32];
	const char *rest = text;
	if( !Word( rest, verb, sizeof( verb )))
		return;

	auto is = [&]( const char *name ) { return !strcmp( verb, name ); };

	if( is( "have" ))
	{
		TellLanguage();	// the first thing a page asks
		TellHave( rest );
	}
	else if( is( "cvars" ))
		TellSettings( rest );
	else if( is( "set" ))
	{
		Set( rest );
		if( !strncmp( rest, "ui_language ", 12 ) || !strncmp( rest, "ui_voice_language ", 18 ))
			Run( "fs_rescan\n" );
		if( !strncmp( rest, "ui_html_language ", 17 ) || !strncmp( rest, "ui_language ", 12 ))
			TellLanguage();
	}
	else if( is( "logos" ))
		TellLogos();
	else if( is( "logo" ))
		SetLogo( rest );
	else if( is( "logopreview" ))
		SetLogoPreview( rest );
	else if( is( "mods" ))
		TellMods();
	else if( is( "game" ))
		SwitchGame( rest );
	else if( is( "apply" ))
		Run( "host_writeconfig\n" );
	else if( is( "resume" ) && HtmlInGame( ))
		UI_CloseMenu();
	else if( is( "play" ) || is( "newgame" ) || is( "hazard" ))
	{
		char skill[8], map[64] = {};
		if( !Word( rest, skill, sizeof( skill )))
			return;
		if( is( "play" ) && ( !Word( rest, map, sizeof( map )) || !IsName( map )))
			return;
		if( is( "hazard" ))
			Run( "hazardcourse\n" );
		else Start( atoi( skill ), is( "play" ) ? map : nullptr );
	}
	else if( is( "quit" ))
		Run( "quit\n" );
	else if( is( "saves" ))
		TellSaves();
	else if( is( "load" ) && IsName( rest ))
		EngFuncs::ClientCmdF( false, "load \"%s\"\n", rest );
	else if( is( "save" ) && HtmlInGame( ) && IsName( rest ))
	{
		char path[96];
		snprintf( path, sizeof( path ), "save/%s.bmp", rest );
		EngFuncs::PIC_Free( path );	// the picture is written anew
		EngFuncs::ClientCmdF( false, "save \"%s\"\n", rest );
		UI_CloseMenu();
	}
	else if( is( "delete" ) && IsName( rest ))
	{
		EngFuncs::ClientCmdF( true, "killsave \"%s\"\n", rest );
		TellSaves();
	}
	else if( is( "keys" ))
		TellKeys();
	else if( is( "grab" ) && IsAction( rest ))
		Q_strncpy( g_grabbed, rest, sizeof( g_grabbed ));
	else if( is( "unbind" ) && IsAction( rest ))
	{
		Unbind( rest );
		TellKeys();
	}
	else if( is( "keydefaults" ))
	{
		DefaultKeys();
		TellKeys();
	}
	else if( is( "modes" ))
		TellModes();
	else if( is( "vidmode" ) && Only( rest, "" ))
		EngFuncs::ClientCmdF( true, "vid_setmode %i\n", atoi( rest ));
	else if( is( "vidsize" ))
	{
		char width[8], height[8];
		if( Word( rest, width, sizeof( width )) && Word( rest, height, sizeof( height )) && atoi( width ) >= 320 && atoi( height ) >= 200 )
			EngFuncs::ClientCmdF( true, "vid_setmode %i %i\n", atoi( width ), atoi( height ));
	}
	else if( is( "quality" ) && ( !strcmp( rest, "low" ) || !strcmp( rest, "medium" ) || !strcmp( rest, "high" ) || !strcmp( rest, "ultra" ) || !strcmp( rest, "check" )))
		EngFuncs::ClientCmdF( true, "r_quality %s\n", rest );
	else if( is( "text" ))
		EngFuncs::EnableTextInput( atoi( rest ) != 0 );
	else if( is( "models" ))
		TellModels();
	else if( is( "preview" ))
		SetPreview( rest );
	else if( is( "maps" ))
		TellMapList();
	else if( is( "servers" ))
		Servers( rest );
	else if( is( "connect" ))
		Connect( rest );
	else if( is( "host" ))
		Host( rest );
	else Con_Printf( "html menu: unknown command \"%s\"\n", text );
}

#else

void UI_AddServerToHtml( netadr_t, const char * ) {}

#endif

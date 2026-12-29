/*
Copyright (C) 1997-2001 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/

#include "Framework.h"
#include "Bitmap.h"
#include "PicButton.h"
#include "Action.h"
#include "Table.h"
#include "YesNoMessageBox.h"
#include "keydefs.h"

#define ART_BANNER		"gfx/shell/head_custom"

enum
{
	COLUMN_ICON = 0,
	COLUMN_TYPE,
	COLUMN_NAME,
	COLUMN_VER,
	COLUMN_SIZE,
};

struct mod_t
{
	char dir[64];
	char webSite[256];
	char type[32];
	char name[32];
	char ver[32];
	char size[32];
	char icon[96];		// name of the loaded picture, empty: the game brings none
	uint64_t bytes;
	bool missing;		// no libraries for this engine

	int TypeCmp( const mod_t &other ) const
	{
		return stricmp( type, other.type );
	}

	int NameCmp( const mod_t &other ) const
	{
		return stricmp( name, other.name );
	}

	int SizeCmp( const mod_t &other ) const
	{
		if( bytes > other.bytes ) return 1;
		else if( bytes < other.bytes ) return -1;
		return 0;
	}

#define GENERATE_COMPAR_FN( method ) \
	static int method ## Ascend( const mod_t *a, const mod_t *b ) \
	{\
		return a->method( *b );\
	}\
	static int method ## Descend( const mod_t *a, const mod_t *b ) \
	{\
		return b->method( *a );\
	}\

	GENERATE_COMPAR_FN( TypeCmp )
	GENERATE_COMPAR_FN( NameCmp )
	GENERATE_COMPAR_FN( SizeCmp )
#undef GENERATE_COMPAR_FN
};

// game.tga of another game is outside of the file system of this one
static void LoadGameIcon( mod_t &mod )
{
	char path[160];
	static byte data[512 * 1024];

	mod.icon[0] = 0;
	snprintf( path, sizeof( path ), "%s/game.tga", mod.dir );

	// the engine runs in its root directory
	FILE *file = fopen( path, "rb" );
	if( !file )
		return;
	const int length = (int)fread( data, 1, sizeof( data ), file );
	fclose( file );
	if( length <= 18 || length >= (int)sizeof( data ))
		return;

	snprintf( mod.icon, sizeof( mod.icon ), "#gameicon_%s.tga", mod.dir );
	if( !EngFuncs::PIC_Load( mod.icon, data, length ))
		mod.icon[0] = 0;
}

class CMenuModListModel : public CMenuBaseModel
{
public:
	CMenuModListModel() :  m_iSortingColumn(COLUMN_NAME) {}

	void Update() override;
	int GetColumns() const override { return 5; }
	ECellType GetCellType( int line, int column ) override
	{
		return column == COLUMN_ICON && mods[line].icon[0] ? CELL_IMAGE_TRANS : CELL_TEXT;
	}
	int GetRows() const override { return mods.Count(); }
	const char *GetCellText( int line, int column ) override
	{
		switch (column)
		{
		case COLUMN_ICON: return mods[line].icon;
		case COLUMN_TYPE: return mods[line].type;
		case COLUMN_NAME: return mods[line].name;
		case COLUMN_VER: return mods[line].ver;
		case COLUMN_SIZE: return mods[line].size;
		default: return NULL;
		}
	}
	bool Sort( int column, bool ascend ) override;

	CUtlVector<mod_t> mods;
private:
	int m_iSortingColumn;
	bool m_bAscend;
};

class CMenuCustomGame: public CMenuFramework
{
public:
	CMenuCustomGame() : CMenuFramework("CMenuCustomGame") { }

private:
	void ShowDialog( void )
	{
		msgBox.ToggleVisibility();
	}
	void ChangeGame( void *pExtra );
	void Go2Site( void *pExtra );
	void UpdateExtras( );
	virtual void _Init( ) override;

	CMenuPicButton	*load;
	CMenuPicButton	*go2url;

	// prompt dialog
	CMenuYesNoMessageBox msgBox;

	CMenuTable	modList;
	CMenuModListModel modListModel;
};

void CMenuCustomGame::ChangeGame( void *pExtra )
{
	char cmd[128];
	snprintf( cmd, sizeof( cmd ), "game %s\n", (const char*)pExtra );
	EngFuncs::ClientCmd( false, cmd );
}

void CMenuCustomGame::Go2Site( void *pExtra )
{
	const char *url = (const char *)pExtra;
	if( url[0] )
		EngFuncs::ShellExecute( url, NULL, false );
}

void CMenuCustomGame::UpdateExtras( )
{
	int i = modList.GetCurrentIndex();

	if( !modListModel.mods.IsValidIndex( i ))
		return;

	load->onReleased.pExtra = modListModel.mods[i].dir;
	load->SetGrayed( modListModel.mods[i].missing || !stricmp( modListModel.mods[i].dir, gMenu.m_gameinfo.gamefolder ) );

	go2url->onReleased.pExtra = modListModel.mods[i].webSite;
	go2url->SetGrayed( modListModel.mods[i].webSite[0] == 0 );

	msgBox.onPositive.pExtra = modListModel.mods[i].dir;
}

/*
=================
CMenuModListModel::Update
=================
*/
void CMenuModListModel::Update( void )
{
	int i;

	mods.RemoveAll();

	for( i = 0; ; i++ )
	{
		gameinfo2_t *gi = EngFuncs::GetModInfo( i );
		mod_t mod;

		if( !gi )
			break;

		Q_strncpy( mod.dir, gi->gamefolder, sizeof( mod.dir ));
		Q_strncpy( mod.webSite, gi->game_url, sizeof( mod.webSite ));
		Q_strncpy( mod.type, gi->type, sizeof( mod.type ));
		Q_strncpy( mod.ver, gi->version, sizeof( mod.ver ));

		if( ColorStrlen( gi->title ) > sizeof( mod.name ) - 1 ) // NAME_LENGTH
		{
			size_t s = sizeof( mod.name ) - 4;

			Q_strncpy( mod.name, gi->title, s );

			mod.name[s] = mod.name[s+1] = mod.name[s+2] = '.';
			mod.name[s+3] = 0;
		}
		else Q_strncpy( mod.name, gi->title, sizeof( mod.name ));

		mod.missing = FBitSet( gi->flags, GFL_NO_LIBRARIES );
		LoadGameIcon( mod );

		mod.bytes = gi->size;
		if( gi->size > 0 )
			Q_strncpy( mod.size, Q_memprint( gi->size ), sizeof( mod.size ));
		else Q_strncpy( mod.size, "0.0 Mb", sizeof( mod.size ));
		if( mod.missing )
			Q_strncpy( mod.size, "32 bit", sizeof( mod.size ));

		mods.AddToTail( mod );
	}

	if( i != 0 )
	{
		if( m_iSortingColumn != -1 )
			Sort( m_iSortingColumn, m_bAscend );
	}
}

bool CMenuModListModel::Sort(int column, bool ascend)
{
	m_iSortingColumn = column;
	if( column == -1 )
		return false; // disabled

	m_bAscend = ascend;

	switch( column )
	{
		case COLUMN_TYPE:
			mods.Sort( ascend ? mod_t::TypeCmpAscend : mod_t::TypeCmpDescend );
			return true;
		case COLUMN_NAME:
			mods.Sort( ascend ? mod_t::NameCmpAscend : mod_t::NameCmpDescend );
			return true;
		case COLUMN_SIZE:
			mods.Sort( ascend ? mod_t::SizeCmpAscend : mod_t::SizeCmpDescend );
			return true;
	}

	return false;
}

/*
=================
UI_CustomGame_Init
=================
*/
void CMenuCustomGame::_Init( void )
{
	banner.SetPicture( ART_BANNER );

	msgBox.SetMessage( L( "GameUI_ForceGameRestart" ) );
	msgBox.onPositive = MenuCb( &CMenuCustomGame::ChangeGame );
	msgBox.Link( this );

	AddItem( banner );
	load = AddButton( L( "Activate" ), nullptr, PC_ACTIVATE, VoidCb( &CMenuCustomGame::ShowDialog ) );
	go2url = AddButton( L( "Visit web site" ), nullptr, PC_VISIT_WEB_SITE, MenuCb( &CMenuCustomGame::Go2Site ) );
	AddButton( L( "Done" ), nullptr, PC_DONE, VoidCb( &CMenuCustomGame::Hide ) );

	modList.onChanged = VoidCb( &CMenuCustomGame::UpdateExtras );
	modList.SetupColumn( COLUMN_ICON, "", 0.08f );
	modList.SetupColumn( COLUMN_TYPE, L( "GameUI_Type" ), 0.17f );
	modList.SetupColumn( COLUMN_NAME, L( "Name" ), 0.47f );
	modList.SetupColumn( COLUMN_VER, L( "Ver" ),  0.14f );
	modList.SetupColumn( COLUMN_SIZE, L( "Size" ), 0.14f );
	modList.SetModel( &modListModel );
	modList.bAllowSorting = true;
	modList.SetRect( 360, 230, -20, 465 );

	AddItem( modList );

	for( int i = 0; i < modListModel.GetRows(); i++ )
	{
		if( !stricmp( modListModel.mods[i].dir, gMenu.m_gameinfo.gamefolder ) )
		{
			modList.SetCurrentIndex( i );
			if( modList.onChanged )
				modList.onChanged( &modList );
			break;
		}
	}
}

ADD_MENU( menu_customgame, CMenuCustomGame, UI_CustomGame_Menu )

/*
RenderQuality.cpp - quality settings of the PrimeXT renderer
Copyright (C) 2026 PrimeXT contributors

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "Framework.h"
#include "Bitmap.h"
#include "PicButton.h"
#include "Slider.h"
#include "CheckBox.h"
#include "SpinControl.h"
#include "StringArrayModel.h"

#define ART_BANNER	"gfx/shell/head_vidoptions"

// The levels belong to the client library: "r_quality <level>" sets the cvars of a level,
// "r_quality check" stores the level that fits to the cvars in r_quality_level, 0 if none does.
static const char *const g_levelCommands[] = { "low", "medium", "high", "ultra" };
static const char *const g_levelNames[] = { "Low", "Medium", "High", "Ultra" };
#define NUM_LEVELS	4

struct choice_t
{
	const char	*cvar;
	const char	*name;
	int		count;
	float		values[4];
	const char	*labels[4];
};

static const choice_t g_choices[] =
{
	{ "r_shadows", "Shadows", 3, { 0, 1, 4 }, { "Off", "Hard", "Soft" } },
	{ "gl_shadowmap_size", "Shadow resolution", 3, { 512, 1024, 2048 }, { "Low", "Medium", "High" } },
	{ "r_light_budget", "Dynamic lights", 4, { 4, 8, 16, 0 }, { "4", "8", "16", "Unlimited" } },
	{ "r_grass_fade_dist", "Grass distance", 3, { 1024, 2048, 4096 }, { "Near", "Medium", "Far" } },
};
#define NUM_CHOICES	4

struct toggle_t
{
	const char	*cvar;
	const char	*name;
	float		on;
};

static const toggle_t g_toggles[] =
{
	{ "r_lighting_brdf", "Physically based materials", 1 },
	{ "gl_parallax", "Relief mapping", 2 },
	{ "r_ssao", "Ambient occlusion", 1 },
	{ "r_bloom", "Bloom", 1 },
	{ "r_dof", "Depth of field", 1 },
	{ "gl_sunshafts", "Sun shafts", 1 },
	{ "gl_realtime_puddles", "Realtime puddle reflections", 1 },
	{ "r_grass", "Grass", 1 },
	{ "r_grass_shadows", "Grass shadows", 1 },
	{ "r_blast_effects", "Explosion effects", 1 },
};
#define NUM_TOGGLES	10

void UI_Explosions_Menu( void );
void UI_RenderDetails_Menu( void );

class CMenuRenderQuality : public CMenuFramework
{
public:
	CMenuRenderQuality() : CMenuFramework( "CMenuRenderQuality" ), currentLevel( 0 ), currentScale( 100 ) { }

private:
	void _Init() override;
	void Reload() override;

	void ReadLevel();
	void ReadSettings();
	void SetLevel();
	void SetScale();
	void SetChoice( int index );
	void SetToggle( int index );
	void UpdateScaleName();

	CMenuSlider	level;
	CMenuSlider	scale;
	CMenuSpinControl	choices[NUM_CHOICES];
	CMenuCheckBox	toggles[NUM_TOGGLES];

	const char	*choiceLabels[NUM_CHOICES][4];
	char		levelName[128];
	char		scaleName[128];
	int		currentLevel;	// 1 - low, 0 - own settings
	int		currentScale;	// percent
};

void CMenuRenderQuality::UpdateScaleName()
{
	snprintf( scaleName, sizeof( scaleName ), "%s: %i %%", L( "Render resolution" ), currentScale );
}

void CMenuRenderQuality::ReadLevel()
{
	EngFuncs::ClientCmd( true, "r_quality check\n" );
	currentLevel = bound( 0, (int)EngFuncs::GetCvarFloat( "r_quality_level" ), NUM_LEVELS );

	if( currentLevel > 0 )
		level.SetCurrentValue( currentLevel );
	snprintf( levelName, sizeof( levelName ), "%s: %s", L( "Quality" ), currentLevel > 0 ? L( g_levelNames[currentLevel - 1] ) : L( "Custom" ));
}

void CMenuRenderQuality::ReadSettings()
{
	currentScale = (int)( EngFuncs::GetCvarFloat( "r_render_scale" ) * 100.0f + 0.5f );
	if( currentScale <= 0 )
		currentScale = 100;
	scale.SetCurrentValue( currentScale );
	UpdateScaleName();

	for( int i = 0; i < NUM_CHOICES; i++ )
	{
		const choice_t &choice = g_choices[i];
		const float value = EngFuncs::GetCvarFloat( choice.cvar );
		int best = 0;

		// values from the console may lie between the choices
		for( int j = 1; j < choice.count; j++ )
		{
			if( fabs( choice.values[j] - value ) < fabs( choice.values[best] - value ))
				best = j;
		}
		choices[i].SetCurrentValue( (float)best );
	}

	for( int i = 0; i < NUM_TOGGLES; i++ )
		toggles[i].bChecked = EngFuncs::GetCvarFloat( g_toggles[i].cvar ) != 0.0f;
}

void CMenuRenderQuality::SetLevel()
{
	const int wanted = bound( 1, (int)( level.GetCurrentValue() + 0.5f ), NUM_LEVELS );

	// the slider reports each frame while the mouse button is held
	if( wanted == currentLevel )
		return;

	EngFuncs::ClientCmdF( true, "r_quality %s\n", g_levelCommands[wanted - 1] );
	ReadSettings();
	ReadLevel();
}

void CMenuRenderQuality::SetScale()
{
	const int wanted = (int)( scale.GetCurrentValue() + 0.5f );

	if( wanted == currentScale )
		return;

	currentScale = wanted;
	EngFuncs::CvarSetValue( "r_render_scale", wanted / 100.0f );
	UpdateScaleName();
	ReadLevel();
}

void CMenuRenderQuality::SetChoice( int index )
{
	const choice_t &choice = g_choices[index];
	const int selected = bound( 0, (int)choices[index].GetCurrentValue(), choice.count - 1 );

	EngFuncs::CvarSetValue( choice.cvar, choice.values[selected] );
	if( !strcmp( choice.cvar, "r_grass_fade_dist" ))
		EngFuncs::CvarSetValue( "r_grass_fade_start", choice.values[selected] * 0.5f );
	ReadLevel();
}

void CMenuRenderQuality::SetToggle( int index )
{
	EngFuncs::CvarSetValue( g_toggles[index].cvar, toggles[index].bChecked ? g_toggles[index].on : 0.0f );
	ReadLevel();
}

void CMenuRenderQuality::_Init()
{
	const int left = 72, right = 460;

	banner.SetPicture( ART_BANNER );
	AddItem( banner );

	level.szName = levelName;
	level.SetCoord( left, 260 );
	level.size.w = 300;
	level.Setup( 1, NUM_LEVELS, 1 );
	level.SetCurrentValue( 3 ); // shown until a level fits
	level.onChanged = VoidCb( &CMenuRenderQuality::SetLevel );
	AddItem( level );

	scale.szName = scaleName;
	scale.SetCoord( left, 330 );
	scale.size.w = 300;
	scale.Setup( 50, 100, 5 );
	scale.onChanged = VoidCb( &CMenuRenderQuality::SetScale );
	AddItem( scale );

	for( int i = 0; i < NUM_CHOICES; i++ )
	{
		for( int j = 0; j < g_choices[i].count; j++ )
			choiceLabels[i][j] = L( g_choices[i].labels[j] );

		choices[i].szName = L( g_choices[i].name );
		choices[i].Setup( new CStringArrayModel( choiceLabels[i], g_choices[i].count ));
		choices[i].SetRect( left, 402 + i * 78, 300, 32 );
		choices[i].onChanged.pExtra = (void *)&g_choices[i];
		SET_EVENT_MULTI( choices[i].onChanged,
		{
			((CMenuRenderQuality *)pSelf->Parent())->SetChoice( (const choice_t *)pExtra - g_choices );
		});
		AddItem( choices[i] );
	}

	for( int i = 0; i < NUM_TOGGLES; i++ )
	{
		toggles[i].szName = L( g_toggles[i].name );
		toggles[i].SetCoord( right, 250 + i * 45 );
		toggles[i].onChanged.pExtra = (void *)&g_toggles[i];
		SET_EVENT_MULTI( toggles[i].onChanged,
		{
			((CMenuRenderQuality *)pSelf->Parent())->SetToggle( (const toggle_t *)pExtra - g_toggles );
		});
		AddItem( toggles[i] );
	}

	CMenuPicButton *done = AddButton( L( "Done" ), nullptr, PC_DONE, VoidCb( &CMenuRenderQuality::Hide ));
	done->SetCoord( right, 710 );

	CMenuPicButton *explosions = AddButton( L( "Explosions" ), nullptr, PC_ADV_CONTROLS, UI_Explosions_Menu );
	explosions->SetCoord( left, 690 );

	CMenuPicButton *details = AddButton( L( "Graphics details" ), nullptr, PC_ADV_CONTROLS, UI_RenderDetails_Menu );
	details->SetCoord( left, 732 );
}

void CMenuRenderQuality::Reload()
{
	CMenuFramework::Reload();
	ReadSettings();
	ReadLevel();
}

// ---- the parts of the explosion effect

static const toggle_t g_blastToggles[] =
{
	{ "r_blast_effects", "Explosion effects", 1 },
	{ "r_blast_flash", "Flash", 1 },
	{ "r_blast_wave", "Shock wave", 1 },
	{ "r_blast_fire", "Fireball", 1 },
	{ "r_blast_sparks", "Glowing splinters", 1 },
	{ "r_blast_dust", "Smoke and earth", 1 },
	{ "r_blast_ring", "Dust wave on the ground", 1 },
	{ "r_blast_chunks", "Flying chunks", 1 },
	{ "r_blast_water", "Under water", 1 },
	{ "sv_blast_debris", "Pieces which stay", 1 },
};
#define NUM_BLAST_TOGGLES	10

static const char *g_blastVariants[] = { "Random", "Fiery", "Earthy", "Column", "Always the same" };
#define NUM_BLAST_VARIANTS	5

class CMenuExplosions : public CMenuFramework
{
public:
	CMenuExplosions() : CMenuFramework( "CMenuExplosions" ) { }

private:
	void _Init() override;
	void Reload() override;
	void SetScale();
	void SetShake();
	void SetVariant();
	void SetToggle( int index );
	void UpdateNames();

	CMenuSlider	scale;
	CMenuSlider	shake;
	CMenuSpinControl	variant;
	CMenuCheckBox	toggles[NUM_BLAST_TOGGLES];
	const char	*variantLabels[NUM_BLAST_VARIANTS];
	char		scaleName[128];
	char		shakeName[128];
};

void CMenuExplosions::UpdateNames()
{
	snprintf( scaleName, sizeof( scaleName ), "%s: %i %%", L( "Explosion size" ), (int)( scale.GetCurrentValue() + 0.5f ));
	snprintf( shakeName, sizeof( shakeName ), "%s: %i %%", L( "Explosion shake" ), (int)( shake.GetCurrentValue() + 0.5f ));
}

void CMenuExplosions::SetScale()
{
	EngFuncs::CvarSetValue( "r_blast_scale", scale.GetCurrentValue() / 100.0f );
	UpdateNames();
}

void CMenuExplosions::SetShake()
{
	EngFuncs::CvarSetValue( "r_blast_feel", shake.GetCurrentValue() / 100.0f );
	UpdateNames();
}

void CMenuExplosions::SetVariant()
{
	EngFuncs::CvarSetValue( "r_blast_variant", (float)(int)variant.GetCurrentValue( ));
}

void CMenuExplosions::SetToggle( int index )
{
	EngFuncs::CvarSetValue( g_blastToggles[index].cvar, toggles[index].bChecked ? 1.0f : 0.0f );
}

void CMenuExplosions::_Init()
{
	const int left = 72, right = 460;

	banner.SetPicture( ART_BANNER );
	AddItem( banner );

	scale.szName = scaleName;
	scale.SetCoord( left, 260 );
	scale.size.w = 300;
	scale.Setup( 30, 200, 10 );
	scale.onChanged = VoidCb( &CMenuExplosions::SetScale );
	AddItem( scale );

	shake.szName = shakeName;
	shake.SetCoord( left, 330 );
	shake.size.w = 300;
	shake.Setup( 0, 100, 10 );
	shake.onChanged = VoidCb( &CMenuExplosions::SetShake );
	AddItem( shake );

	for( int i = 0; i < NUM_BLAST_VARIANTS; i++ )
		variantLabels[i] = L( g_blastVariants[i] );
	variant.szName = L( "Variation" );
	variant.Setup( new CStringArrayModel( variantLabels, NUM_BLAST_VARIANTS ));
	variant.SetRect( left, 402, 300, 32 );
	variant.onChanged = VoidCb( &CMenuExplosions::SetVariant );
	AddItem( variant );

	for( int i = 0; i < NUM_BLAST_TOGGLES; i++ )
	{
		toggles[i].szName = L( g_blastToggles[i].name );
		toggles[i].SetCoord( right, 250 + i * 42 );
		toggles[i].onChanged.pExtra = (void *)&g_blastToggles[i];
		SET_EVENT_MULTI( toggles[i].onChanged,
		{
			((CMenuExplosions *)pSelf->Parent())->SetToggle( (const toggle_t *)pExtra - g_blastToggles );
		});
		AddItem( toggles[i] );
	}

	CMenuPicButton *done = AddButton( L( "Done" ), nullptr, PC_DONE, VoidCb( &CMenuExplosions::Hide ));
	done->SetCoord( right, 672 );
}

void CMenuExplosions::Reload()
{
	CMenuFramework::Reload();

	const float size = EngFuncs::GetCvarFloat( "r_blast_scale" );
	scale.SetCurrentValue( bound( 0.3f, size > 0.0f ? size : 1.0f, 2.0f ) * 100.0f );
	shake.SetCurrentValue( bound( 0.0f, EngFuncs::GetCvarFloat( "r_blast_feel" ), 1.0f ) * 100.0f );
	variant.SetCurrentValue( (float)bound( 0, (int)EngFuncs::GetCvarFloat( "r_blast_variant" ), NUM_BLAST_VARIANTS - 1 ));
	UpdateNames();

	for( int i = 0; i < NUM_BLAST_TOGGLES; i++ )
		toggles[i].bChecked = EngFuncs::GetCvarFloat( g_blastToggles[i].cvar ) != 0.0f;
}

ADD_MENU( menu_explosions, CMenuExplosions, UI_Explosions_Menu );

// ---- textures, materials and effects which the levels leave alone or only set roughly

static const choice_t g_detailChoices[] =
{
	{ "gl_anisotropy", "Anisotropic filtering", 4, { 1, 4, 8, 16 }, { "Off", "4x", "8x", "16x" } },
	{ "r_model_shadows", "Shadows of figures", 4, { 0, 6, 12, 16 }, { "Off", "Few", "Medium", "Many" } },
	{ "r_npc_flashlights", "Lamps of soldiers", 4, { 0, 2, 4, 8 }, { "Off", "2", "4", "8" } },
	{ "r_weather_particles", "Rain and snow", 3, { 0.35f, 0.7f, 1.0f }, { "Low", "Medium", "High" } },
};
#define NUM_DETAIL_CHOICES	4

static const toggle_t g_detailToggles[] =
{
	{ "fs_mount_hd", "HD content (after restart)", 1 },
	{ "r_texture_lazy", "Load HD textures when seen", 1 },
	{ "r_shader_precache", "Prepare shaders at start", 1 },
	{ "gl_bump", "Normal maps", 1 },
	{ "gl_specular", "Highlights", 1 },
	{ "r_baked_relief", "Relief in the map light", 1 },
	{ "r_cubemap_reflection", "Reflections", 1 },
	{ "gl_hdr", "HDR", 1 },
	{ "gl_msaa", "Anti-aliasing", 1 },
	{ "r_weather_surfaces", "Wet and snowy surfaces", 1 },
	{ "r_weather_lens", "Drops on the view", 1 },
};
#define NUM_DETAIL_TOGGLES	11

// r_relief_default which the slider calls 100 percent
#define RELIEF_NORMAL	0.06f

class CMenuRenderDetails : public CMenuFramework
{
public:
	CMenuRenderDetails() : CMenuFramework( "CMenuRenderDetails" ), currentRelief( 100 ) { }

private:
	void _Init() override;
	void Reload() override;
	void SetRelief();
	void SetChoice( int index );
	void SetToggle( int index );
	void UpdateName();

	CMenuSlider	relief;
	CMenuSpinControl	choices[NUM_DETAIL_CHOICES];
	CMenuCheckBox	toggles[NUM_DETAIL_TOGGLES];
	const char	*choiceLabels[NUM_DETAIL_CHOICES][4];
	char		reliefName[128];
	int		currentRelief;	// percent
};

void CMenuRenderDetails::UpdateName()
{
	snprintf( reliefName, sizeof( reliefName ), "%s: %i %%", L( "Relief depth" ), currentRelief );
}

void CMenuRenderDetails::SetRelief()
{
	const int wanted = (int)( relief.GetCurrentValue() + 0.5f );

	// a value from the console stays until the slider is moved
	if( wanted == currentRelief )
		return;

	currentRelief = wanted;
	EngFuncs::CvarSetValue( "r_relief_default", RELIEF_NORMAL * wanted / 100.0f );
	UpdateName();
}

void CMenuRenderDetails::SetChoice( int index )
{
	const choice_t &choice = g_detailChoices[index];
	const int selected = bound( 0, (int)choices[index].GetCurrentValue(), choice.count - 1 );

	EngFuncs::CvarSetValue( choice.cvar, choice.values[selected] );
}

void CMenuRenderDetails::SetToggle( int index )
{
	EngFuncs::CvarSetValue( g_detailToggles[index].cvar, toggles[index].bChecked ? g_detailToggles[index].on : 0.0f );
}

void CMenuRenderDetails::_Init()
{
	const int left = 72, right = 460;

	banner.SetPicture( ART_BANNER );
	AddItem( banner );

	relief.szName = reliefName;
	relief.SetCoord( left, 260 );
	relief.size.w = 300;
	relief.Setup( 0, 200, 10 );
	relief.onChanged = VoidCb( &CMenuRenderDetails::SetRelief );
	AddItem( relief );

	for( int i = 0; i < NUM_DETAIL_CHOICES; i++ )
	{
		for( int j = 0; j < g_detailChoices[i].count; j++ )
			choiceLabels[i][j] = L( g_detailChoices[i].labels[j] );

		choices[i].szName = L( g_detailChoices[i].name );
		choices[i].Setup( new CStringArrayModel( choiceLabels[i], g_detailChoices[i].count ));
		choices[i].SetRect( left, 332 + i * 78, 300, 32 );
		choices[i].onChanged.pExtra = (void *)&g_detailChoices[i];
		SET_EVENT_MULTI( choices[i].onChanged,
		{
			((CMenuRenderDetails *)pSelf->Parent())->SetChoice( (const choice_t *)pExtra - g_detailChoices );
		});
		AddItem( choices[i] );
	}

	for( int i = 0; i < NUM_DETAIL_TOGGLES; i++ )
	{
		toggles[i].szName = L( g_detailToggles[i].name );
		toggles[i].SetCoord( right, 220 + i * 44 );
		toggles[i].onChanged.pExtra = (void *)&g_detailToggles[i];
		SET_EVENT_MULTI( toggles[i].onChanged,
		{
			((CMenuRenderDetails *)pSelf->Parent())->SetToggle( (const toggle_t *)pExtra - g_detailToggles );
		});
		AddItem( toggles[i] );
	}

	CMenuPicButton *done = AddButton( L( "Done" ), nullptr, PC_DONE, VoidCb( &CMenuRenderDetails::Hide ));
	done->SetCoord( right, 720 );
}

void CMenuRenderDetails::Reload()
{
	CMenuFramework::Reload();

	currentRelief = (int)( EngFuncs::GetCvarFloat( "r_relief_default" ) / RELIEF_NORMAL * 100.0f + 0.5f );
	relief.SetCurrentValue( bound( 0, currentRelief, 200 ));
	currentRelief = (int)( relief.GetCurrentValue() + 0.5f );
	UpdateName();

	for( int i = 0; i < NUM_DETAIL_CHOICES; i++ )
	{
		const choice_t &choice = g_detailChoices[i];
		const float value = EngFuncs::GetCvarFloat( choice.cvar );
		int best = 0;

		for( int j = 1; j < choice.count; j++ )
		{
			if( fabs( choice.values[j] - value ) < fabs( choice.values[best] - value ))
				best = j;
		}
		choices[i].SetCurrentValue( (float)best );
	}

	for( int i = 0; i < NUM_DETAIL_TOGGLES; i++ )
		toggles[i].bChecked = EngFuncs::GetCvarFloat( g_detailToggles[i].cvar ) != 0.0f;
}

ADD_MENU( menu_renderdetails, CMenuRenderDetails, UI_RenderDetails_Menu );

// false for other games and renderers, they don't know these settings
bool UI_RenderQuality_Available( void )
{
	const char *scale = EngFuncs::GetCvarString( "r_render_scale" );
	return scale && scale[0];
}

ADD_MENU( menu_renderquality, CMenuRenderQuality, UI_RenderQuality_Menu );

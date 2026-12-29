// In the game: the world above; below the game's own two bars at the edges, the weapon in hand, quick slots and the
// other screens.
#include "mod_names.h"
#include "client.h"
#include "cbase.h"
#include "cdll_int.h"
#include "c_baseplayer.h"
#include "c_basecombatweapon.h"
#include "c_world.h"
#include "hud.h"
#include "hud_sprite.h"
#include "hudmanager.h"
#include "checksum_crc.h"
#include "vweaponinfo.h"
#include "vstatinfo.h"
#include "v_discipline.h"
#include "v_disciplinetarget.h"
#include "chartemplate.h"
#include "iinput.h"
#include <vgui/ISurface.h>
#include "vgui_controls/Controls.h"
#include "healthankh.h"
#include "hud_element_helper.h"
#include "hud_weaponselection.h"
#include "huddialog.h"
#include "hudinfobar.h"
#include "signui.h"
#include "ui.h"

extern IVEngineClient *engine;
extern CVStatInfoList_t g_cvActiveDisciplineInfoList;
float RampAlpha( float, float, float, float );
bool __cdecl Oe_DialogueIsOpen();			// huddialog.cpp: a dialogue is open
int SignUI_Open();						// reading.cpp
bool World_Draw( C_BasePlayer *player, C_BaseCombatWeapon *weapon, int health, int blood );	// world.cpp: the upper screen
bool XInput_BackHeld();				// in_joystick.cpp
bool GamepadFeedback_Player( int *health, int *blood );		// gamepad_feedback.cpp
bool GamepadWheel_Shown();				// gamepad_wheel.cpp
bool GamepadWheel_Entry( int i, int *stat, bool *enabled, bool *selected );
bool GamepadWheel_Close( char *command, int size );
extern CUtlVector< CHandle< C_BaseCombatWeapon > > Oe_PlayersItems;	// what the player has
extern const char *Oe_AreaIcons[3];		// hudareaicon.cpp: an area's sign
bool CheckForEquipRestriction( C_BaseVCombatCharacter *character, C_BaseCombatWeapon *weapon );	// hud_weaponselection.cpp: it may be used

#define RUST UI_RGB( 214, 120, 90 )						// words that do something
#define FAINT UI_RGB( 120, 108, 92 )

static bool Hud_Open()
{
	return engine->IsInGame() && C_BasePlayer::GetLocalPlayer() && !vgui::surface()->IsCursorVisible() && !Oe_DialogueIsOpen() && !SignUI_Open();
}

static CHealthAnkh *s_pAnkh;	// it goes on holding the aggravated damage

// The old elements hold the data and are not painted, under an old screen neither, but for the two that are one
static void HideOld()
{
	CHudManager *manager = GetCHudMgr();
	for ( CHudManagerNode *node = manager ? manager->m_pFirst : NULL; node; node = node->m_pNext )
	{
		CManagedHudElement *element = dynamic_cast<CManagedHudElement *>( node->m_pElement );
		CHealthAnkh *ankh = dynamic_cast<CHealthAnkh *>( element );
		if ( ankh )
			s_pAnkh = ankh;
		if ( !dynamic_cast<CHudDialog *>( element ) && !dynamic_cast<CSignUI *>( element ) )
			element->SetPaintEnabled( false );
	}
}

// The bars are laid out for a screen of 1024x768 (healthankh.cpp, bloodbar.cpp); here they have 0.385 of that size.
static int Units( int units ) { return ( units * 385 + 500 ) / 1000; }

// Of a texture of wide x tall the part at u,v, in their units and from the bar's corner on
static void Lay( const char *name, int wide, int tall, int u, int v, int atX, int atY, int x, int y, int w, int h, UiColor color = UI_RGB( 255, 255, 255 ) )
{
	int left = atX + Units( x ), top = atY + Units( y );
	Ui_Picture( name, left, top, atX + Units( x + w ) - left, atY + Units( y + h ) - top, color, (float)u / wide, (float)v / tall,
		(float)( u + w ) / wide, (float)( v + h ) / tall );
}

enum { LONG = 421 };	// both tubes

// The tube from low to high percent. The game's grain moves; this one stands still, and is darker, so a plain ground lights it.
static void HealthFill( int low, int high, int r, int g, int b )
{
	enum { TUBE = 107 };
	int down = LONG * ( 100 - high ) / 100, tall = LONG * ( 100 - low ) / 100 - down, top = Units( TUBE + down );
	Ui_Fill( Units( 18 ), top, Units( 40 ) - Units( 18 ), Units( TUBE + down + tall ) - top, UI_RGB( r * 4 / 5, g * 4 / 5, b * 4 / 5 ) );
	Lay( "hud/new_ui/healthbargrayscale", 64, 512, 21, 46 + down, 0, 0, 18, TUBE + down, 22, tall, UI_RGBA( r, g, b, 128 ) );
}

void Ui_HealthBar( int health )
{
	int percent = clamp( health, 0, 100 ), hurt = clamp( s_pAnkh ? s_pAnkh->Aggravated() : 0, 0, 100 - percent );
	static const int s_Colors[3][3] = { { 255, 41, 22 }, { 111, 151, 156 }, { 124, 238, 255 } };	// at 0, 50 and 100
	const int *from = s_Colors[percent > 50], *to = from + 3;
	int part = percent > 50 ? percent * 2 - 100 : percent * 2;
	HealthFill( 0, 100, 0, 0, 0 );
	HealthFill( 0, percent, from[0] + ( to[0] - from[0] ) * part / 100, from[1] + ( to[1] - from[1] ) * part / 100, from[2] + ( to[2] - from[2] ) * part / 100 );
	HealthFill( percent, percent + hurt, 255, 181, 28 );
	Lay( "hud/new_ui/healthbariconbg", 128, 128, 0, 0, 0, 0, 0, 486, 128, 128 );
	Lay( "hud/new_ui/healthbarframe", 128, 1024, 0, 216, 0, 0, 0, 0, 128, 609 );
	C_World *world = GetClientWorldEntity();
	if ( world )
		Ui_Picture( Oe_AreaIcons[clamp( world->m_nAreaType, 0, 2 )], 0, Units( 486 ), Units( 128 ), Units( 128 ) );
}

CHUDSprite *DisciplineIcon( int discipline )
{
	char name[32];
	sprintf( name, "discipline_%d", discipline );
	CHudTexture *icon = gHUD.GetIcon( name );
	return icon ? icon->m_pObject : NULL;
}

void Ui_Medallion( int discipline, int mode, int x, int y, int w, int h, UiColor color )
{
	CHUDSprite *icon = DisciplineIcon( discipline );
	if ( !icon )
		return;
	int level = mode < 0 || g_cvDisciplineInfoList.GetInfo( discipline ).IsSelfTargeting() ?
		C_BasePlayer::GetLocalPlayer()->m_StatLists.GetStatList( 2 )->GetValue( discipline ) : mode + 1;
	enum { LEFT = 11, TOP = 12, WIDE = 106, TALL = 115 };	// what is painted of its 128 pixels
	static const unsigned char s_Beads[5][2] = { { 29, 105 }, { 46, 113 }, { 64, 117 }, { 82, 113 }, { 99, 105 } };
	Ui_Picture( icon->materialName(), x, y, w, h, color, LEFT / 128.0f, TOP / 128.0f, ( LEFT + WIDE ) / 128.0f, ( TOP + TALL ) / 128.0f );
	int wide = w * 10 / WIDE, tall = h * 13 / TALL;
	for ( int i = 0; i < min( level, 5 ); ++i )
		Ui_Fill( x + ( s_Beads[i][0] - LEFT ) * w / WIDE - wide / 2, y + ( s_Beads[i][1] - TOP ) * h / TALL - tall / 2, wide, tall,
			UI_RGBA( color >> 16 & 255, ( color >> 8 & 255 ) * 4 / 5, ( color & 255 ) / 4, color >> 24 ) );
}

static bool AtWork( C_BasePlayer *player, int discipline )
{
	return discipline >= 0 && discipline < ARRAYSIZE( player->m_flClientVActiveDisciplineDurations ) && player->m_flClientVActiveDisciplineDurations[discipline] > 0;
}

static const char *DisciplineName( int discipline, int mode )
{
	if ( discipline < 0 || discipline == 31 )
		return "";
	if ( g_cvDisciplineInfoList.GetInfo( discipline ).IsSelfTargeting() )
		return STRING( g_cvDisciplineInfoList.GetInfo( discipline ).m_name );
	int index = Oe_DisciplineTargets.Oe_TargetIndex( discipline, mode );
	return index == -1 ? "" : STRING( Oe_DisciplineTargets.Oe_TargetAt( index )->m_name );
}

// Not at work already, its recovery time over and enough blood for it
static bool Discipline_Ready( C_BasePlayer *player, int discipline, int mode, int blood )
{
	CVStatInfo_t &info = g_cvDisciplineInfoList.GetInfo( discipline );
	if ( !player->Oe_KnowsDiscipline( discipline, mode ) || ( info.IsRenewable() && player->m_StatLists.GetStatList( 3 )->GetValue( discipline ) ) )
		return false;
	if ( info.IsSelfTargeting() )
		return g_cvActiveDisciplineInfoList.GetInfo( discipline ).m_IncPredependency.Test( player );
	int index = Oe_DisciplineTargets.Oe_TargetIndex( discipline, mode );
	return index == -1 || blood >= Oe_DisciplineTargets.Oe_TargetAt( index )->m_nBloodCost;
}

// A touch on the one in hand begins it or, when it is at work, ends all that are. Another within a second does nothing:
// it would throw the blood away, or pay again.
static void UsePower( C_BasePlayer *player )
{
	static float s_flTouched;
	int discipline = player->m_iLastDiscipline;
	bool active = AtWork( player, discipline );
	float now = engine->GetTime( 0 );
	if ( fabs( now - s_flTouched ) < 1 || ( active && fabs( now - player->m_flClientBeginVActiveDisciplineTimers[discipline] ) < 1 ) )
		return;
	s_flTouched = now;
	Ui_Command( active ? "vdiscipline_endall" : "vdiscipline_last" );
}

static void TimeLeft( C_BasePlayer *player, int discipline, char *text )
{
	int left = max( (int)( player->m_flClientVActiveDisciplineDurations[discipline] - engine->GetTime( 0 ) + player->m_flClientBeginVActiveDisciplineTimers[discipline] + 0.99f ), 0 );
	sprintf( text, "%d:%02d", left / 60, left % 60 );
}

// The blood, and in its ring the Discipline L uses
bool Ui_BloodBar( int x, int blood, bool lit )
{
	enum { Y = 12, TUBE = 57 };
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	int discipline = player->m_iLastDiscipline, mode = player->m_iLastDiscTgtMode;
	bool active = AtWork( player, discipline );
	int wet = LONG * clamp( blood, 0, 15 ) / 15;
	Ui_Fill( x + Units( 89 ), Y + Units( TUBE ), Units( 111 ) - Units( 89 ), Units( TUBE + LONG ) - Units( TUBE ), UI_RGB( 6, 3, 3 ) );
	Lay( "hud/new_ui/bloodbarfill", 64, 512, 21, 43, x, Y, 89, TUBE + LONG - wet, 22, wet );
	Lay( "hud/new_ui/bloodbariconbg", 128, 128, 0, 0, x, Y, 0, 462, 128, 128 );
	if ( active || lit )
		Lay( "hud/new_ui/blooduseiconglow", 128, 128, 0, 0, x, Y, 0, 462, 128, 128 );
	if ( discipline >= 0 && discipline != 31 )
		Ui_Medallion( discipline, mode, x + 8, 197, 34, 34, active ? UI_RGB( 150, 130, 130 ) :
			Discipline_Ready( player, discipline, mode, blood ) ? UI_RGB( 255, 255, 255 ) : UI_RGB( 64, 58, 58 ) );
	if ( active )
		Lay( "hud/new_ui/blooduseglow", 64, 512, 0, 0, x, Y, 68, 5, 64, 60 );
	Lay( "hud/new_ui/bloodbarframe", 128, 1024, 0, 220, x, Y, 0, 0, 128, 576 );
	for ( int i = 1; i < 15; ++i )	// a mark for each point, a long one for five
	{
		int wide = i % 5 ? 4 : 8;
		Ui_Fill( x + Units( 111 ) - wide, Y + Units( TUBE + LONG - LONG * i / 15 ), wide, 1, i < blood ? UI_RGB( 36, 4, 4 ) : UI_RGB( 96, 68, 48 ) );
	}
	return active;
}

// The Disciplines in a ring between the bars, to choose one: while L is held (in_joystick.cpp), or after a long touch on
// the one in hand until the next touch
static bool s_bWheel;

static bool Wheel( C_BasePlayer *player )
{
	s_bWheel &= !Ui_Opened();
	if ( !s_bWheel && !GamepadWheel_Shown() )
		return false;
	enum { MIDDLE = UI_LOWER_WIDE / 2, W = 44, H = 48, WORDS = 90 };
	int count = 0, stat, touched = -1, shown = -1;
	bool ready, pointed, can = true;
	while ( GamepadWheel_Entry( count, &stat, &ready, &pointed ) )
		++count;
	for ( int i = 0; GamepadWheel_Entry( i, &stat, &ready, &pointed ); ++i )
	{
		float turn = i * 2 * M_PI / count;
		int radius = count > 8 ? 87 : 74, x = MIDDLE + (int)( sin( turn ) * radius ) - W / 2, y = UI_TALL / 2 - (int)( cos( turn ) * radius ) - H / 2;
		int state = Ui_Spot( 60 + i, x, y, W, H );
		if ( pointed || ( state & UI_DOWN ) )
		{
			Ui_Picture( "hud/new_ui/blooduseiconglow", x - 9, y - 7, 62, 62 );
			shown = stat;
			can = ready;
		}
		Ui_Medallion( stat, -1, x, y, W, H, ready ? UI_RGB( 255, 255, 255 ) : UI_RGB( 90, 80, 80 ) );
		if ( state & UI_CHOSEN )
			touched = i;
	}
	char text[80] = "Choose a Discipline";
	if ( shown >= 0 )
		Q_snprintf( text, sizeof( text ), "%s %d", STRING( g_cvDisciplineInfoList.GetInfo( shown ).m_name ), player->m_StatLists.GetStatList( 2 )->GetValue( shown ) );
	int tall = Ui_Lines( UI_BOLD, 0, 0, WORDS, 0, text );
	Ui_Lines( UI_BOLD, MIDDLE - WORDS / 2, ( UI_TALL - tall ) / 2, WORDS, shown >= 0 && can ? UI_INK : UI_DIM, text, UI_CENTER );
	if ( touched >= 0 )
	{
		Ui_Command( "vdiscipline #%d", touched + 1 );
		GamepadWheel_Close( NULL, 0 );	// L let go uses no other
	}
	if ( touched >= 0 || ( Ui_Spot( 59, 51, 0, 218, UI_TALL ) & UI_CHOSEN ) )
		s_bWheel = false;
	return true;
}

static const char *s_pHint;	// at the foot: what the part under the finger does

static void Blood( C_BasePlayer *player, int blood )
{
	enum { X = 274 };
	int discipline = player->m_iLastDiscipline, mode = player->m_iLastDiscTgtMode, state = Ui_Spot( 2, X, 188, 46, 52 );
	bool one = discipline >= 0 && discipline != 31;
	static int s_nChosen;
	static float s_flChosen;
	if ( s_nChosen != ( discipline << 8 | mode ) )	// another one: its ring lights up
	{
		s_nChosen = discipline << 8 | mode;
		s_flChosen = Ui_Opened() ? 0 : engine->GetTime( 1 );
	}
	bool active = Ui_BloodBar( X, blood, ( state & UI_DOWN ) || engine->GetTime( 1 ) - s_flChosen < 0.6f );
	char text[32];
	if ( active )
	{
		TimeLeft( player, discipline, text );
		Ui_Shaded( UI_BOLD, X + 2, 205, 46, UI_RGB( 255, 236, 190 ), text, UI_CENTER );
	}
	if ( state & UI_DOWN )
		s_pHint = active ? "Ends every Discipline" : "Hold: choose another";
	if ( ( state & UI_HELD ) || ( ( state & UI_CHOSEN ) && !one ) )
		s_bWheel = true;
	else if ( ( state & UI_CHOSEN ) && !s_bWheel )
		UsePower( player );
}

// The Disciplines at work but for the one in the ring are on the upper screen while they last, under the info bar's line.
static void Others( C_BasePlayer *player )
{
	for ( int i = 0, y = 40; i < ARRAYSIZE( player->m_flClientVActiveDisciplineDurations ); ++i )
	{
		if ( !AtWork( player, i ) || i == player->m_iLastDiscipline )
			continue;
		char text[32];
		Ui_Medallion( i, -1, UI_UPPER_WIDE - 36, y, 30, 32 );
		TimeLeft( player, i, text );
		Ui_Shaded( UI_BOLD, UI_UPPER_WIDE - 80, y + 9, 40, UI_INK, text, UI_RIGHT );
		y += 36;
	}
}

// An item's picture is in the left 100 of 128 pixels
static void WeaponPicture( C_BaseCombatWeapon *weapon, int x, int y, int w, int h, UiColor color, float cut = 0 )
{
	FileWeaponInfo_t *data = weapon ? weapon->GetWpnData() : NULL;
	Ui_Picture( data && data->m_i5ebc8 ? data->m_i5ebc8->szShortName : "hud/inventory_images/weapons_melee/fists", x, y, w, h, color, 0, cut, 100 / 128.0f, 1 - cut );
}

static bool Ammunition( C_BasePlayer *player, C_BaseCombatWeapon *weapon, char *text )
{
	if ( weapon->m_iAmmoTypes[0] <= 0 || !weapon->ItemHasViewModel() )
		return false;
	sprintf( text, "%d / %d", max( weapon->m_iMagazineCurAmts[0], 0 ), player->GetAmmoCount( weapon->m_iAmmoTypes[0] ) );
	return true;
}

// The weapon in hand, or dimmed the one put away. A touch on it opens the list of them; the words change from one to the other.
static void Weapon( C_BasePlayer *player, C_BaseCombatWeapon *weapon )
{
	enum { X = 27, Y = 2, W = 266, H = 90, WORDS = 180, UNDER = 56 };
	int words = Ui_Spot( 3, WORDS, UNDER, X + W - WORDS, Y + H - UNDER ), state = words ? 0 : Ui_Spot( 1, X, Y, W, H );
	Ui_Frame( g_UiWindow, X, Y, W, H );
	if ( state & UI_DOWN )
		Ui_Fill( X + 2, Y + 2, W - 4, H - 4, UI_RGBA( 126, 24, 12, 150 ) );
	bool drawn = weapon && Q_stricmp( weapon->GetWpnData()->m_szClassName, "item_w_unarmed" );
	C_BaseCombatWeapon *shown = drawn ? weapon : player->HolsteredWeapon();
	const char *name = shown ? shown->GetWpnData()->m_szPrintName : "Unarmed";
	if ( !Q_strncmp( name, "!!!", 3 ) )	// claws and the like: the game has neither a name nor a picture for them
	{
		name = "Claws";
		shown = NULL;
	}
	WeaponPicture( shown, 39, 9, 120, 77, drawn ? UI_RGB( 255, 255, 255 ) : UI_RGB( 84, 76, 76 ) );
	char text[32];
	if ( drawn && Ammunition( player, weapon, text ) )
	{
		char *rest = strchr( text, ' ' );	// smaller, and the title's letters have a poor slash
		int wide = Ui_Text( UI_NUMBER, 163, 41, 118, UI_GOLD, rest, UI_RIGHT );
		*rest = 0;
		Ui_Text( UI_TITLE, 163, 28, 118 - wide, UI_GOLD, text, UI_RIGHT );
	}
	Ui_Shaded( UI_TEXT, 141, 14, 140, drawn ? UI_INK : UI_DIM, name, UI_RIGHT );
	int wide = Ui_Shaded( UI_BOLD, 163, 66, 118, words & UI_DOWN ? UI_INK : RUST, drawn ? "Put away" : "Draw", UI_RIGHT );
	if ( XInput_BackHeld() )
		Ui_Key( GAMEPAD_A, 281 - wide - 22, 64 );
	if ( words & UI_CHOSEN )
		Ui_Command( "holster" );
	if ( state & UI_CHOSEN )
		Ui_Command( shown && shown->GetSlot() == 1 ? "slot3" : "slot2" );
}

// The game's own choice of a weapon while it is open, 0: of the melee ones, 1: the ranged ones, else -1
static int OpenList( C_BasePlayer *player )
{
	int section = player->CurrentSelection()->m_field_0x00 - 1;
	return section <= 1 && GET_HUDELEMENT( CHudWeaponSelection )->ShouldDraw() ? section : -1;
}

// in_joystick.cpp: up and down go through the open list, left and right change it, B closes it, as it does the wheel a
// touch opened. Whether it took the button.
bool Hud_ListButton( unsigned int button )
{
	if ( s_bWheel && button == GAMEPAD_B )
	{
		s_bWheel = false;
		return true;
	}
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	int section = player ? OpenList( player ) : -1;
	const char *command = button == GAMEPAD_DPAD_UP ? "invprev" : button == GAMEPAD_DPAD_DOWN ? "invnext" : button == GAMEPAD_DPAD_LEFT ? "slot2" :
		button == GAMEPAD_DPAD_RIGHT ? "slot3" : button == GAMEPAD_B ? "cancelselect" : NULL;
	if ( section < 0 || !command )
		return false;
	if ( button != ( section ? GAMEPAD_DPAD_RIGHT : GAMEPAD_DPAD_LEFT ) )	// there already: it would go on to the next one
		Ui_Command( command );
	return true;
}

// It opens by the D-pad's left and right or a touch on the panel, and stands between the bars
static bool Weapons( C_BasePlayer *player, C_BaseCombatWeapon *inHand )
{
	enum { X = 51, W = 218, PLACES = 7, TOP = 38, TAB = 80 };
	int section = OpenList( player );
	if ( section < 0 )
		return false;
	for ( int i = 0; i < 2; ++i )
	{
		int x = X + i * TAB, state = Ui_Spot( 30 + i, x, 0, TAB, TOP );
		CHudTexture *icon = gHUD.GetIcon( i ? "Category_2" : "Category_1" );
		if ( icon && icon->m_pObject )	// a painting, without its frame's upper and lower ends
			Ui_Picture( icon->m_pObject->materialName(), x + 8, 0, 64, 36, i == section ? UI_RGB( 255, 255, 255 ) : UI_RGB( 100, 100, 100 ), 0, 28 / 128.0f, 1, 100 / 128.0f );
		Ui_Shaded( UI_SMALL, x, 23, TAB, i == section ? UI_GOLD : UI_INK, i ? "Ranged" : "Melee", UI_CENTER );
		if ( ( state & UI_CHOSEN ) && i != section )
			Ui_Command( i ? "slot3" : "slot2" );
	}
	int back = Ui_Spot( 32, X + 2 * TAB, 0, W - 2 * TAB, TOP );
	Ui_Shaded( UI_BOLD, X + 2 * TAB + 6 + Ui_Key( GAMEPAD_B, X + 2 * TAB + 2, 10 ), 12, 0, back & UI_DOWN ? UI_INK : RUST, UI_RETURN );

	C_BaseCombatWeapon *weapons[PLACES];
	int count = 0;
	for ( int i = 0; i < PLACES; ++i )
		if ( ( weapons[count] = player->GetWeaponInSlot( section, i, true ) ) != NULL )
			++count;
	int tall = ( UI_TALL - TOP - 2 ) / clamp( count, 5, (int)PLACES ), cut = max( 34 - tall, 0 );
	for ( int i = 0, y = TOP + 1; i < count; ++i, y += tall )
	{
		C_BaseCombatWeapon *weapon = weapons[i];
		bool chosen = weapon == player->GetLastWeapon(), can = CheckForEquipRestriction( player, weapon );
		int state = Ui_Spot( 40 + i, X, y, W, tall );
		int over = max( 32 - tall, 0 ) / 2;	// seven leave no room for two lines within the frame
		UiColor ink = Ui_Plate( chosen ? state | UI_FOCUS : state, X, y - over, W, tall + 2 * over );
		WeaponPicture( weapon, X + 5, y + ( tall - 32 + cut ) / 2, 50, 32 - cut, can ? UI_RGB( 255, 255, 255 ) : UI_RGB( 100, 100, 100 ), cut / 64.0f );
		if ( weapon == inHand )
			Ui_Picture( "interface/charactermaintenance/cm_bubble_filled", X + 4, y + 3, 16, 16 );
		char text[32];
		bool shoots = Ammunition( player, weapon, text );
		Ui_Text( UI_TEXT, X + 58, y + ( tall - ( shoots ? 29 : 14 ) ) / 2, W - 62, can ? ink : FAINT, weapon->GetWpnData()->m_szPrintName );
		if ( shoots )
			Ui_Text( UI_SMALL, X + 58, y + ( tall - 29 ) / 2 + 12, 0, can ? UI_GOLD : FAINT, text );
		if ( chosen )
			Ui_Key( GAMEPAD_RIGHT_TRIGGER, X + W - 29, y + ( tall - 18 ) / 2, can );
		if ( !( state & UI_CHOSEN ) )
			continue;
		if ( can )
		{
			player->Weapon_SetLast( weapon );
			player->SelectWeapon( true );
		}
		else
			CHudInfoBar::GetHandle()->Oe_ShowInfo( 22, 0 );
	}
	if ( back & UI_CHOSEN )
		player->CloseWeaponSelection( false );
	return true;
}

// Whether togglecamera (CInput::CAM_ToggleThirdPerson) changes the view with this in hand
static bool TurnsCamera( C_BaseCombatWeapon *weapon )
{
	int camera = weapon ? weapon->GetWpnData()->m_iCameraClass : 8;	// 8: always first person, 16, a blade: third, and it would be put away
	return camera != 8 && camera != 16;
}

static int Cell( int id, int x, int y, int w, int h, bool inUse = false )
{
	int state = Ui_Spot( id, x, y, w, h );
	// brown, not olive, in the five or six bits the screen has of each colour
	Ui_Fill( x + 1, y + 1, w - 2, h - 2, state & UI_DOWN ? UI_RGB( 126, 24, 12 ) : UI_RGB( 18, 9, 10 ) );
	Ui_Frame( inUse ? g_UiCellOn : g_UiCell, x, y, w, h, UI_RGB( 255, 208, 240 ) );
	return state;
}

// What a quick slot stands for, if the player has it: a weapon by its class's checksum, a blood pack by the slot's type
static C_BaseCombatWeapon *Item( int type, unsigned int crc )
{
	static const char *const s_Packs[3] = { "item_g_bloodpack", "item_g_bluebloodpack", "item_g_eldervitaepack" };
	for ( int i = 0; type > 1 && i < Oe_PlayersItems.Count(); ++i )
	{
		C_BaseCombatWeapon *item = Oe_PlayersItems[i];
		const char *name = item ? item->GetWpnData()->m_szClassName : "";
		CRC32_t sum;
		CRC32_Init( &sum );
		CRC32_ProcessBuffer( &sum, name, strlen( name ) );
		CRC32_Final( &sum );
		if ( type > 3 ? !Q_stricmp( name, s_Packs[min( type - 4, 2 )] ) : sum == crc )
			return item;
	}
	return NULL;
}

static void QuickSlots( C_BasePlayer *player, C_BaseCombatWeapon *inHand )
{
	enum { X = 27, Y = 97, WIDE = 50, TALL = 42, STEP = 54 };
	static const char *const s_Names[2][4] = { { "1", "2", "3", "4" }, { "Up", "Right", "Down", "Left" } };
	bool select = XInput_BackHeld();
	for ( int i = 0; i < 4; ++i )
	{
		int x = X + i * STEP, type = player->m_Local.m_iHotkeyTypes[i], data = player->m_Local.m_iHotkeyData[i], discipline = data & 0xffff;
		int mode = ( data >> 16 & 0xffff ) - 1;
		C_BaseCombatWeapon *item = Item( type, data );
		bool pack = type > 3, inUse = type == 1 ? discipline == player->m_iLastDiscipline &&
			( g_cvDisciplineInfoList.GetInfo( discipline ).IsSelfTargeting() || mode == player->m_iLastDiscTgtMode ) : item && item == inHand;
		int state = Cell( 10 + i, x, Y, WIDE, TALL, inUse );
		if ( type == 1 )
			Ui_Medallion( discipline, mode, x + 8, Y + 3, 34, 36 );
		else if ( item )
			WeaponPicture( item, x + 2, Y + 6, 46, 30, UI_RGB( 255, 255, 255 ) );
		else if ( pack )
			Ui_Picture( "hud/inventory_images/general_items/bloodpack", x + 2, Y + 6, 46, 30, UI_RGB( 84, 76, 76 ), 0, 0, 100 / 128.0f, 1 );
		else
			Ui_Text( UI_SMALL, x, Y + 16, WIDE, FAINT, type ? "None" : "Empty", UI_CENTER );
		if ( pack || ( item && item->IsStackable() ) )
		{
			char count[16];
			sprintf( count, "%d", item ? item->m_iItemCount : 0 );
			Ui_Shaded( UI_SMALL, x + 4, Y + 27, WIDE - 8, item ? UI_INK : UI_DIM, count, UI_RIGHT );
		}
		Ui_Shaded( UI_SMALL, x + 4, Y + 1, 0, UI_GOLD, s_Names[select][i] );
		if ( ( state & UI_DOWN ) && type )
			s_pHint = "Hold: fill this slot";
		if ( ( state & UI_HELD ) || ( ( state & UI_CHOSEN ) && !type ) )
			Ui_Command( "showhotkeys" );
		else if ( ( state & UI_CHOSEN ) && type == 1 && inUse )
			UsePower( player );
		else if ( state & UI_CHOSEN )
			Ui_Command( "vhotkey #%d", i + 1 );
	}
	bool turns = TurnsCamera( inHand );
	int state = Cell( 14, X + 4 * STEP, Y, WIDE, TALL );
	Ui_Shaded( UI_BOLD, X + 4 * STEP, Y + ( select ? 22 : 13 ), WIDE, turns ? UI_INK : FAINT, "View", UI_CENTER );
	if ( select )
	{
		s_pHint = "Fill the slots";
		Ui_Key( GAMEPAD_X, X + 4 * STEP + ( WIDE - 18 ) / 2, Y + 3, turns );
		Ui_Key( GAMEPAD_Y, 271 - Ui_Wide( UI_SMALL, s_pHint ) - 22, 221 );
	}
	if ( turns && ( state & UI_CHOSEN ) )
		Ui_Command( "togglecamera" );
}

static void Screens( C_BasePlayer *player )
{
	static const struct { const char *text, *icon, *command; } s_Buttons[] = {
		{ "Inventory", "Category_5", "slot6" }, { "Character", NULL, "chareditor" }, { "Quest Log", "", "questlog" }, { "Menu", "Category_7", "togglemainmenu" } };
	char clan[64];
	Q_snprintf( clan, sizeof( clan ), "Category_0_%s", g_cvCharTemplateList.ClanName( player->GetCharTemplate() ) );
	for ( int i = 0; i < ARRAYSIZE( s_Buttons ); ++i )
	{
		int x = 51 + ( i & 1 ) * 110, y = 147 + ( i >> 1 ) * 39, state = Cell( 20 + i, x, y, 107, 36 );
		const char *name = s_Buttons[i].icon ? s_Buttons[i].icon : clan;
		CHudTexture *icon = *name ? gHUD.GetIcon( name ) : NULL;
		if ( icon )
			Ui_Sprite( icon->m_pObject, x + 3, y + 3, 31, 31 );
		else if ( !*name )
			Ui_Picture( "hud/questlogicon", x + 3, y + 6, 30, 24, UI_RGB( 255, 255, 255 ), 17 / 128.0f, 6 / 64.0f, 85 / 128.0f, 60 / 64.0f );
		Ui_Shaded( UI_BOLD, x + 36, y + 11, 68, UI_INK, s_Buttons[i].text );
		if ( state & UI_CHOSEN )
			Ui_Command( s_Buttons[i].command );
	}
}

static void Parts( C_BasePlayer *player, C_BaseCombatWeapon *weapon, int health, int blood )
{
	s_pHint = NULL;
	Ui_HealthBar( health );
	Blood( player, blood );
	if ( Wheel( player ) || Weapons( player, weapon ) )
		return;
	Weapon( player, weapon );
	QuickSlots( player, weapon );
	Screens( player );
	Ui_Shaded( UI_SMALL, 51, 224, 220, s_pHint ? RUST : UI_INK, s_pHint ? s_pHint : DisciplineName( player->m_iLastDiscipline, player->m_iLastDiscTgtMode ), UI_RIGHT );
}

static void GroundOver( float full )
{
	Ui_Picture( "interface/charactermaintenance/background", 0, 0, UI_LOWER_WIDE, UI_TALL, UI_RGBA( 30, 26, 26, (int)( full * 255 ) ) );
}

static void Hud_Run()
{
	if ( Ui_Opened() )
		HideOld();
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	C_BaseCombatWeapon *weapon = GetActiveWeapon();
	int health = 0, blood = 0;
	GamepadFeedback_Player( &health, &blood );
	static float s_flDark;	// 1: nothing but the ground, while the player can only watch
	float dark = World_Draw( player, weapon, health, blood );
	bool moves = s_flDark != dark || s_bWheel || GamepadWheel_Shown() || OpenList( player ) >= 0;
	s_flDark = Ui_Opened() ? dark : RampAlpha( s_flDark, dark, engine->GetFrameTime( 1 ), 2.5f );
	if ( s_flDark < 1 )
		Others( player );
	if ( !Ui_LowerDue( moves ) )
		return;
	Ui_Lower();
	GroundOver( 1 );
	if ( s_flDark < 1 )
		Parts( player, weapon, health, blood );
	if ( s_flDark > 0 )
		GroundOver( s_flDark );
}

extern const UiScreen g_UiHud = { "hud", Hud_Open, Hud_Run, UI_PLAYS | UI_WORLD };

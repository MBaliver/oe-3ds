// What stands over the world on the upper screen while the player plays: the crosshair, what X would do with the thing
// aimed at, and what is there only in its own time: bars, the stealth gauge, a timer. The old elements hold the data.
#include "mod_names.h"
#include "client.h"
#include "cbase.h"
#include "cdll_int.h"
#include "convar.h"
#include "c_baseplayer.h"
#include "c_basecombatweapon.h"
#include "hud_sprite.h"
#include "hudmanager.h"
#include "ihudmanagerpanel.h"
#include "iviewrender.h"
#include "view_shared.h"
#include "vstatinfo.h"
#include "vweaponinfo.h"
#include "bosshealthbar.h"
#include "credits.h"
#include "feedbar.h"
#include "frenzybar.h"
#include "hudareaicon.h"
#include "hudtimerui.h"
#include "huduseicon.h"
#include "perframestep.h"
#include "progbar.h"
#include "stealth.h"
#include "targeted.h"
#include "ui.h"

extern IVEngineClient *engine;
extern ConVar draw_hud;
float RampAlpha( float, float, float, float );

// targeted.cpp: the sight, its second picture, the one without a target, the one on something to act on, and its four arms
extern CHUDSprite *Oe_SightNow, *Oe_SightCentre, *Oe_SightNoTarget, *Oe_SightAccuracy, *Oe_SightEdges[4];
extern CBaseHandle Oe_SightTarget;			// the target
extern int Oe_RangedAccuracy;
extern unsigned char Oe_SightRed, Oe_SightGreen, Oe_SightBlue;	// its colour, 127: full
extern char Oe_SightShows, Oe_IsAiming;		// it shows; a Discipline is being aimed
extern float Oe_AimStart, Oe_AimLength;	// since when, for how long
extern char Oe_UseSightLit;					// huduseicon.cpp: the sight is lit
extern CHudUseIcon *Oe_UseIcon;
extern unsigned char Oe_HandShows, isHolding;	// physicshand.cpp: the hand shows
extern int Oe_FrenzyPercent;					// frenzybar.cpp: its percent
bool GamepadWheel_Shown();					// gamepad_wheel.cpp
bool GamepadWheel_Entry( int i, int *stat, bool *enabled, bool *selected );

static const UiColor PLAIN = UI_RGB( 255, 255, 255 );
enum { MIDDLE = UI_UPPER_WIDE / 2, LOW = 132, CAPTIONS = LOW + 55 };	// what is being done, from LOW on, and under it what is said

// An element of the old HUD: the client makes them all when it starts (hud_managerpanel.cpp, Slot0), whatever the level
template <class T> static T *Old()
{
	static T *s_pElement;
	for ( CHudManagerNode *node = GetCHudMgr()->m_pFirst; !s_pElement; node = node->m_pNext )
		s_pElement = dynamic_cast<T *>( node->m_pElement );
	return s_pElement;
}

// A sight's picture from the middle on: a small one as it is, a larger one at half its size
static void Sight( CHUDSprite *sprite, UiColor color )
{
	if ( !sprite )
		return;
	int half = sprite->m_width > 16 ? 2 : 1, w = sprite->m_width / half, h = sprite->m_height / half;
	Ui_Sprite( sprite, MIDDLE - w / 2, UI_TALL / 2 - h / 2, w, h, color );
}

static void Crosshair( C_BasePlayer *player, C_BaseCombatWeapon *weapon )
{
	if ( !Oe_SightShows || player->GetCameraEnt() || player->IsPlayerDead() )
		return;
	UiColor color = UI_RGB( min( Oe_SightRed * 2 + 1, 255 ), min( Oe_SightGreen * 2 + 1, 255 ), min( Oe_SightBlue * 2 + 1, 255 ) );
	if ( Oe_SightNow && !Oe_SightTarget.Get() && Oe_SightNoTarget )
		Sight( Oe_SightNoTarget, UI_RGBA( 255, 255, 255, 90 ) );
	else if ( Oe_SightNow )
	{
		Sight( Oe_RangedAccuracy > -1 && weapon && weapon->Oe_IsRanged() ? Oe_SightAccuracy : Oe_SightNow, color );
		Sight( Oe_SightCentre, color );
	}
	// upwards, to the right, downwards, to the left: as far as the shot may miss
	static const struct { const char *material; signed char x, y; } s_Arms[4] = {
		{ "hud/crosshairs/crosshair_dn", 0, -1 }, { "hud/crosshairs/crosshair_rt", 1, 0 }, { "hud/crosshairs/crosshair_dn", 0, 1 }, { "hud/crosshairs/crosshair_lf", -1, 0 } };
	int away = 78 * player->m_iCurrentRangedAccuracy / 99;
	for ( int i = 0; i < 4; ++i )
		if ( Oe_SightEdges[i] )
			Ui_Picture( s_Arms[i].material, MIDDLE - 4 + s_Arms[i].x * away, UI_TALL / 2 - 4 + s_Arms[i].y * away, 8, 8, color, 0, i ? 0 : 1, 1, i ? 1 : 0 );
}

// By s_ContextIconMaterials' index (shareddefs.h). With a dash: there is nothing to do.
static const char *const s_Uses[] = { "", "Carry the body", "Use the computer", "Pick the lock", "Unlock", "Use the card", "Search", "Watch",
	"Phone", "Move", "Open", "Stake", "Switch", "Enter the sewer", "Talk", "Talk", "-Stay unseen", "Plant the bomb", "Read", "Stealth kill",
	"Try a stealth kill", "Floor 1", "Floor 2", "Floor 3", "Floor 4", "Floor 5", "Floor 6", "Floor 7", "Floor 8", "Ground floor", "-Locked",
	"Up", "Down", "Stop", "Drop", "Right", "Left", "Pull", "Play the tape", "Key", "Read", "Read", "Turn the light", "Phonograph", "Phonograph",
	"Cash register", "Read the book", "Phone", "Webcam", "Penthouse", "Travel", "Travel", "Body", "Keypad", "-Locked", "Break", "Look at the map",
	"Look at the map", "-You are wanted", "Go in", "Go in", "Pedestal", "Dance", "Dance", "Switch", "Turn the valve", "Look closer", "Look closer",
	"Look closer", "Look closer", "Look closer", "Look closer", "Push" };
enum { ICON_ITEM = 0x49 };	// a thing to take, by its own picture and name

// What X does with the thing aimed at, for a moment longer than it is aimed at. Returns whether it is there.
static bool Use( C_BasePlayer *player, bool busy )
{
	static int s_nIcon;
	static CHandle<C_BaseEntity> s_hEntity;
	static float s_flAlpha;
	int index = player->m_Local.m_targetEntityIndex;
	Oe_UseSightLit = 0;
	if ( index > 0 )
	{
		s_nIcon = player->m_Local.m_targetEntityIcon;
		C_BaseEntity *entity = ClientEntityList().GetBaseEntity( index );
		s_hEntity = entity;
		Oe_UseSightLit = s_nIcon == 14 || s_nIcon == 15 || s_nIcon == 17 || s_nIcon == 62 || s_nIcon == 63 || Oe_UseIcon->Oe_CanUse( entity );
	}
	s_flAlpha = RampAlpha( s_flAlpha, index > 0 ? 255 : 0, engine->GetFrameTime( 0 ), 1000 );
	const char *picture = NULL, *words = NULL;
	if ( s_nIcon == ICON_ITEM )
	{
		C_BaseEntity *entity = s_hEntity.Get();
		FileWeaponInfo_t *data = entity && entity->m_pWeapon ? entity->m_pWeapon->GetWpnData() : NULL;
		if ( data && data->m_i5ebc8 )
		{
			picture = data->m_i5ebc8->szShortName;
			words = data->m_szPrintName;
		}
	}
	else if ( s_nIcon > 0 && s_nIcon < ARRAYSIZE( s_Uses ) )
	{
		picture = s_ContextIconMaterials[s_nIcon];
		words = s_Uses[s_nIcon];
	}
	if ( busy || !picture || s_flAlpha <= 0 )
		return false;
	enum { RING = 55, ICON = 43 };	// the icon's 128 shrink to a copy of 64, below 43 to one of 32
	const UiColor faded = UI_RGBA( 255, 255, 255, (int)s_flAlpha );
	bool can = *words != '-';
	int x = ( UI_UPPER_WIDE - RING - ( can ? 27 : 4 ) - Ui_Wide( UI_BOLD, words + !can ) ) / 2, y = LOW + ( RING - Ui_Tall( UI_BOLD ) ) / 2;
	Ui_Picture( "hud/new_ui/useicon", x, LOW, RING, RING, faded );
	if ( s_nIcon == ICON_ITEM )
		Ui_Picture( picture, x + 3, LOW + 12, 49, 31, faded, 0, 0, 100 / 128.0f, 1 );
	else
		Ui_Picture( picture, x + ( RING - ICON ) / 2, LOW + ( RING - ICON ) / 2, ICON, ICON, faded );
	x += RING + 4;
	if ( can )
		x += Ui_Key( GAMEPAD_X, x, LOW + ( RING - 18 ) / 2 ) + 5;
	Ui_Text( UI_BOLD, x + 1, y + 1, 0, UI_RGB( 0, 0, 0 ) & faded, words + !can );
	Ui_Text( UI_BOLD, x, y, 0, UI_INK & faded, words + !can );
	return true;
}

// The Discipline the C-stick points at, among those on the lower screen (hud_screen.cpp)
static bool Pointed()
{
	int stat;
	bool ready, pointed = false;
	for ( int i = 0; !pointed; ++i )
		if ( !GamepadWheel_Shown() || !GamepadWheel_Entry( i, &stat, &ready, &pointed ) )
			return false;
	enum { W = 44, H = 48 };
	const char *name = STRING( g_cvDisciplineInfoList.GetInfo( stat ).m_name );
	int x = ( UI_UPPER_WIDE - W - 6 - Ui_Wide( UI_BOLD, name ) ) / 2;
	Ui_Medallion( stat, -1, x, LOW, W, H, ready ? PLAIN : UI_RGB( 90, 80, 80 ) );
	Ui_Shaded( UI_BOLD, x + W + 6, LOW + ( H - Ui_Tall( UI_BOLD ) ) / 2, 0, ready ? UI_INK : UI_DIM, name );
	return true;
}

// A lock being picked, a bomb being armed, and for a moment how it ended
static bool Progress()
{
	CProgBar *bar = Old<CProgBar>();
	bar->m_flProgress = RampAlpha( bar->m_flProgress, bar->m_bState ? 255 : 0, engine->GetFrameTime( 1 ), bar->m_bState ? 500 : 100 );
	if ( bar->m_flProgress <= 0 )
		return false;
	int kind = bar->m_state1b4, text = 4;	// UI_Progress_Bar's: not tried
	if ( kind & 4 )
		text = bar->m_bState ? 9 : kind & 8 ? 2 : bar->m_state1b0 > 0 ? 3 : 4;
	else if ( kind & 0x20 )
		text = bar->m_bState ? 5 : kind & 0x40 ? 6 : 4;
	else if ( kind & 0x80 )
		text = bar->m_bState ? 7 : 8;
	char words[64];
	Q_snprintf( words, sizeof( words ), bar->GetString( text ), bar->m_state1ac );
	const UiColor faded = UI_RGBA( 255, 255, 255, (int)bar->m_flProgress );
	// 256x32: the tube's liquid is from 44 to 213
	enum { X = MIDDLE - 128, Y = LOW + 16, IN = 44, LONG = 169 };
	int wet = LONG * clamp( bar->m_state1a8, 0, 100 ) / 100;
	Ui_Picture( "hud/lockpick_progressliquid", X + IN, Y, wet, 32, faded, ( IN + LONG - wet ) / 256.0f, 0, ( IN + LONG ) / 256.0f, 1 );
	Ui_Picture( "hud/lockpick_progressbar", X, Y, 256, 32, faded );
	Ui_Shaded( UI_BOLD, 0, LOW + 2, UI_UPPER_WIDE, UI_INK & faded, words, UI_CENTER );
	return true;
}

// A Discipline that has to be aimed for a while: from the middle to both sides
static bool Aim()
{
	if ( !Oe_IsAiming )
		return false;
	enum { W = 128, H = 32, Y = LOW + 8 };
	const char *frame = "hud/targetedattack_progressbar", *liquid = "hud/targetedattack_progressliquid";
	float full = clamp( ( engine->GetTime( 0 ) - Oe_AimStart ) / Oe_AimLength, 0.0f, 1.0f );
	int wet = (int)( W * full );
	Ui_Picture( frame, MIDDLE - W, Y, W, H );
	Ui_Picture( frame, MIDDLE, Y, W, H, PLAIN, 1, 0, 0, 1 );
	Ui_Picture( liquid, MIDDLE - wet, Y, wet, H, PLAIN, 1 - full, 0, 1, 1 );
	Ui_Picture( liquid, MIDDLE, Y, wet, H, PLAIN, 1, 0, 1 - full, 1 );
	CTargeted::UpdateProgBar();		// its sound grows with it
	return true;
}

// One of the game's long bars, texel for pixel: 224x22, its liquid from 21 to 201. Returns the first free line under it.
static int Bar( const char *name, int y, int percent, const char *text = NULL )
{
	enum { W = 224, H = 22, IN = 21, LONG = 180, X = MIDDLE - W / 2 };
	const float u = 17 / 256.0f, v = 4 / 32.0f;
	char material[32];
	int wet = LONG * clamp( percent, 0, 100 ) / 100;
	Q_snprintf( material, sizeof( material ), "hud/%sbar_empty", name );
	Ui_Picture( material, X, y, W, H, PLAIN, u, v, u + W / 256.0f, v + H / 32.0f );
	Q_snprintf( material, sizeof( material ), "hud/%sbar_full", name );
	Ui_Picture( material, X + IN, y, wet, H, PLAIN, u + IN / 256.0f, v, u + ( IN + wet ) / 256.0f, v + H / 32.0f );
	if ( !text )
		return y + H + 2;
	Ui_Shaded( UI_BOLD, X, y + H - 1, W, UI_INK, text, UI_CENTER );
	return y + H + 15;
}

// The victim's blood
static int Feeding( C_BasePlayer *player, int y )
{
	CFeedBar *bar = Old<CFeedBar>();
	float now = engine->GetTime( 0 );
	if ( player->IsPlayerDead() || ( !player->m_bIsDrinkingBlood && bar->m_1b4 <= now ) )
		bar->setHudElementEnabled( false );
	if ( !bar->m_1a4 || player->CheckStateBit( 0x100, false ) )
		return y;
	float drunk = 0;	// of the point that is being drunk
	if ( !player->m_bIsDrinkingBlood )
		bar->m_1b0 = now;
	else if ( player->m_flNextFeedDuration > 0 )
		drunk = clamp( ( now - bar->m_1b0 ) / player->m_flNextFeedDuration, 0.0f, 1.0f );
	return Bar( "blood", y, bar->m_1a8 - (int)( drunk * 100 / bar->m_1ac ) );
}

static int Bosses( int y )
{
	CBossHealthBar *bar = Old<CBossHealthBar>();
	for ( int i = 0; bar->Oe_m_ppBosses && i < bar->Oe_m_nBosses; ++i )
		y = Bar( "blood", y, bar->m_health[i], bar->m_names[i] ? bar->m_names[i] : "" );
	return y;
}

static int Frenzy( C_BasePlayer *player, int y )
{
	CFrenzyBar *bar = Old<CFrenzyBar>();
	if ( player->IsPlayerDead() || bar->m_endTime <= engine->GetTime( 0 ) )
		bar->setHudElementEnabled( false );
	return bar->Oe_m_bFrenzy ? Bar( "frenzy", y, Oe_FrenzyPercent ) : y;
}

// While crouching, at the upper left: how much light is on the player, and in the ring how well they are hidden from the
// one who would see them first. Returns whether it is there.
static bool Stealth( C_BasePlayer *player )
{
	static float s_flLight;
	static const char *const s_Lamps[4] = { "hud/new_ui/stealth_green", "hud/new_ui/stealth_orange", "hud/new_ui/stealth_red", "hud/new_ui/stealth_seen" };
	bool seen = player->CheckStateBit( 64, false ), sneaks = player->CheckStateBit( 1, false ) && !seen;
	CStealth *stealth = Old<CStealth>();
	stealth->setEnabledObf( sneaks );		// their sounds
	stealth->setEnabledSpotted( seen );
	bool obfuscated = sneaks && player->m_StatLists.GetStatList( 3 )->GetValue( 8 ) > 0;
	s_flLight = RampAlpha( s_flLight, 100 - clamp( player->m_iDebugStealthLight * 10, 0, 100 ), engine->GetFrameTime( 1 ), 180 );
	if ( !( player->GetFlags() & FL_DUCKING ) )
		return false;
	// 32x256: the ring from 42 on, then the tube, which is cut; the liquid is from 53 to 202 of its own pictures
	enum { Y = 40, RING = 42, TUBE = 22, LONG = 76, FROM = 53, FULL = 149 };
	int wet = (int)( LONG * s_flLight / 100 ), info = player->m_Local.m_tgtStealthInfo, lamp = seen ? 3 : info >> 8 & 3;
	Ui_Picture( "hud/new_ui/stealthfillbg", 0, Y + TUBE - 1, 32, LONG + 2, PLAIN, 0, FROM / 256.0f, 1, ( FROM + FULL ) / 256.0f );
	Ui_Picture( "hud/new_ui/stealthfillfull", 0, Y + TUBE + LONG - wet, 32, wet, PLAIN, 0, ( FROM + FULL * ( LONG - wet ) / LONG ) / 256.0f, 1, ( FROM + FULL ) / 256.0f );
	Ui_Picture( "hud/new_ui/stealthframe", 0, Y, 32, TUBE + LONG, PLAIN, 0, RING / 256.0f, 1, ( RING + TUBE + LONG ) / 256.0f );
	Ui_Picture( obfuscated ? "hud/sneak_icon_obfuscated" : s_Lamps[lamp], 0, Y - 4, 32, 32 );
	if ( !obfuscated && lamp != 3 )
	{
		char number[8];
		sprintf( number, "%d", info & 127 );
		Ui_Text( UI_BOLD, 0, Y + 4, 33, UI_RGB( 0, 0, 0 ), number, UI_CENTER );
	}
	return true;
}

// A Nosferatu's warning of somebody near, at the right: a drop of blood on the ring shows where
static void Radar()
{
	CHudAreaIcon *radar = Old<CHudAreaIcon>();
	radar->UpdateIcons();
	if ( radar->m_alpha1a8 <= 0 )
		return;
	enum { X = UI_UPPER_WIDE - 72, Y = 108, ROUND = 32 };	// the ring is 34 wide in the middle of 64; over it are the Disciplines at work
	const UiColor faded = UI_RGBA( 255, 255, 255, (int)radar->m_alpha1a8 );
	float angle = DEG2RAD( 180 - radar->m_angle );
	Ui_Picture( "hud/nos_indicator/nosindicator_frame", X, Y, 2 * ROUND, 2 * ROUND, faded );
	Ui_Picture( "hud/nos_indicator/nosindicator_mask", X, Y, 2 * ROUND, 2 * ROUND, faded );
	Ui_Picture( "interface/charactermaintenance/cm_bubble_filled", X + ROUND - 8 + (int)( sin( angle ) * 24 ), Y + ROUND - 8 - (int)( cos( angle ) * 24 ), 16, 16,
		UI_RGBA( 255, 255, 255, (int)radar->m_alpha1ac ) );
}

// Health or blood is nearly gone: at the edge over its bar on the lower screen the bar's ring with the game's sign for
// it, slowly swelling and fading
static void Low( float &shown, bool low, int x, const char *ring, const char *sign, int size, UiColor color )
{
	enum { RING = 49, Y = 184 };
	shown = RampAlpha( shown, low, engine->GetFrameTime( 1 ), 2 );
	if ( shown <= 0 )
		return;
	const UiColor faded = UI_RGBA( 255, 255, 255, (int)( shown * ( 185 + 70 * sin( engine->GetTime( 1 ) * 4 ) ) ) );
	Ui_Picture( ring, x, Y, RING, RING, faded );
	Ui_Picture( sign, x + ( RING - size ) / 2, Y + ( RING - size ) / 2, size, size, color & faded );
}

// The game's timer keeps the time and its fading, and gives its text here
extern void (*g_pfnHudTimerDraw)( const char *text, int y, int alpha );
static void DrawTimer( const char *text, int y, int alpha )
{
	Ui_Shaded( UI_LCD, ( UI_UPPER_WIDE - Ui_Wide( UI_LCD, "00:00:00" ) ) / 2, y, 0, UI_RGBA( 255, 60, 50, alpha ), text );
}
static struct TimerSet_t { TimerSet_t() { g_pfnHudTimerDraw = DrawTimer; } } s_TimerSet;

// Returns whether the game hides its HUD: a cutscene, or its credits run
bool World_Draw( C_BasePlayer *player, C_BaseCombatWeapon *weapon, int health, int blood )
{
	Ui_Upper();
	if ( Old<CCredits>()->isHudElementEnabled() )	// credits_screen.cpp draws them
		return true;
	bool hidden = hudManager->IsHidden( 0 );
	if ( hidden || !draw_hud.GetBool() )
		return hidden;
	bool gauge = Stealth( player );
	Radar();
	Crosshair( player, weapon );
	if ( Oe_HandShows )
		Ui_Picture( isHolding ? "hud/physicshand_closed" : "hud/physicshand_open", MIDDLE - 22, 90, 64, 64, UI_RGBA( 255, 255, 255, 190 ) );
	static float s_flHealth, s_flBlood;
	Low( s_flHealth, health <= 25 && !player->IsPlayerDead(), -4, "hud/new_ui/healthbariconbg", "hud/health_icon_kindred", 40, UI_RGB( 255, 48, 32 ) );
	Low( s_flBlood, blood <= 2 && !player->IsPlayerDead(), UI_UPPER_WIDE - 45, "hud/new_ui/bloodbariconbg", "hud/blooddrop", 24, PLAIN );
	bool busy = Pointed() || Progress() || Aim();
	if ( Use( player, busy ) || busy )
		Captions_Under( CAPTIONS );
	enum { TOP = 40 };	// under the info bar's line
	int y = TOP;
	CHudTimerUI *timer = Old<CHudTimerUI>();
	timer->m_y = y;
	timer->Paint();
	if ( timer->ShouldDraw() )
		y += Ui_Tall( UI_LCD ) + 2;
	y = Frenzy( player, Bosses( Feeding( player, y ) ) );
	Notices_Under( gauge ? 36 : 8, y );
	return false;
}

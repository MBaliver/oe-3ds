// A level loads: the game's painting and its tip above, how far it is below. It also covers what is between the title and
// the level, which has no picture.
#include "mod_names.h"
#include "client.h"
#include "cbase.h"
#include "cdll_int.h"
#include "CVLoadTipsInfoMgr.h"
#include "gamepad_navigation.h"
#include "ui.h"

extern IVEngineClient *engine;
extern CVLoadTipsInfoMgr Oe_LoadTips;
extern const UiScreen g_UiMenu;

static const UiColor WHITE = UI_RGB( 255, 255, 255 );

static const int ENGINE = 92;	// how much of the bar is the engine's; the level's first second is the rest
static float s_flRun;	// how long the level has run under it: a second, as on the PC, or the HUD shows before what a level begins with

static bool Loading_Open()
{
	if ( engine->IsDrawingLoadingImage() )
		return true;
	if ( !g_UiMenu.open() )
		return !engine->IsInGame() || s_flRun < 1;
	s_flRun = 1;	// the level behind it runs
	return false;
}

// A part of a texture of 256 pixels, at its size
static void Part( const char *material, int x, int y, int u, int v, int w, int h )
{
	Ui_Picture( material, x, y, w, h, WHITE, u / 256.0f, v / 256.0f, ( u + w ) / 256.0f, ( v + h ) / 256.0f );
}

static void Loading_Run()
{
	static int s_nFar;		// 0 until the engine counts
	int far = engine->IsDrawingLoadingImage();
	bool loaded = !far && engine->IsInGame();
	s_flRun = !loaded ? 0 : engine->Oe_IsPaused() ? 1 : s_flRun + engine->GetFrameTime( false );
	s_nFar = far ? min( far, 100 ) * ENGINE / 100 : s_nFar && !Ui_Opened() ? ENGINE + (int)( ( 100 - ENGINE ) * min( s_flRun, 1.0f ) ) : 0;

	const char *ground = "interface/tipinfoscreen/background_default";
	Ui_Picture( ground, 0, 0, UI_UPPER_WIDE, UI_TALL );
	Oe_LoadTip *tip = Oe_LoadTips.Oe_TipNow();
	if ( !tip )		// none was asked for: a new game's
	{
		Oe_LoadTips.Oe_ChooseTip( 0, 0, -6, -1, NULL );
		tip = Oe_LoadTips.Oe_TipNow();
	}
	if ( tip )
	{
		// the art's frame is 166 wide, the letters need more: the blood, the sign and the crest as they are, round one of
		// ours, in the middle as the art's is
		const char *art = tip->Oe_TipPicture(), *text = GamepadGlyphs_Text( tip->Oe_TipText() );
		const int w = 350, x = ( UI_UPPER_WIDE - w ) / 2, in = 14, crest = 16;
		UiFont font = tip->GetType() == 2 && Ui_Lines( UI_HEAD, 0, 0, w - 2 * in, 0, text ) <= 168 ? UI_HEAD : UI_SPEECH;
		int tall = Ui_Lines( font, 0, 0, w - 2 * in, 0, text ), y = ( UI_TALL - tall - 2 * 11 + crest ) / 2;	// the longest tip has 180
		Part( art, 0, 0, 0, 8, 44, UI_TALL );
		Part( art, 44, 0, 44, 8, 40, 45 );
		Ui_Picture( art, 44, 45, 20, 28, WHITE, 44 / 256.0f, 37 / 256.0f, 64 / 256.0f, 9 / 256.0f );	// its frame hides this quarter of the sign: the one above it
		Ui_Picture( art, x + w, 0, x, UI_TALL, WHITE, x / 256.0f, 84 / 256.0f, 0, 1 );	// the blood under the sign, for the right side
		Ui_Frame( g_UiWindow, x, y, w, tall + 2 * 11 );
		Part( art, x + ( w - 90 ) / 2, y - crest, 83, 38, 90, crest );
		Ui_Lines( font, x + in, y + 11, w - 2 * in, UI_INK, text );
	}

	Ui_Lower();
	Ui_Picture( ground, 0, 0, UI_LOWER_WIDE, UI_TALL, UI_RGB( 90, 90, 90 ) );
	Ui_Shaded( UI_HEAD, 0, 84, UI_LOWER_WIDE, UI_GOLD, Ui_Local( "#GameUI_Loading" ), UI_CENTER );
	Ui_Picture( "interface/tipinfoscreen/loadingbar_empty", 32, 112, 256, 16 );
	Ui_Picture( "interface/tipinfoscreen/loadingbar_full", 80, 112, 160 * s_nFar / 100, 16, WHITE, 48 / 256.0f, 0, ( 48 + 1.6f * s_nFar ) / 256, 1 );
}

extern const UiScreen g_UiLoading = { "loading", Loading_Open, Loading_Run, 0 };

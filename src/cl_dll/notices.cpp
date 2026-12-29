// What the game tells the player, over the world on the upper screen: the info bar's line at the top (hudinfobar.cpp),
// one at a time between its two pictures, and at the left the small messages the old HUD had as chat lines (hud_chat.cpp).
#include "mod_names.h"
#include "client.h"
#include "cbase.h"
#include "cdll_int.h"
#include "convar.h"
#include "credits.h"
#include "hud_sprite.h"
#include "hudinfobar.h"
#include "ihudmanagerpanel.h"
#include "ui.h"

extern IVEngineClient *engine;
extern ConVar draw_hud;
float RampAlpha( float, float, float, float );

enum { NOTICES = 4, LEFT = 8, TOP = 40 };
static struct Notice { char text[256]; UiColor color; float until; } s_Notices[NOTICES];	// the oldest first
static int s_nNotices;
static int s_nLeft = LEFT, s_nTop = TOP;	// in this frame

void Notices_Under( int x, int y )
{
	s_nLeft = x;
	s_nTop = y;
}

// A kind of line of the info bar, as hudinfobar.cpp keeps it from vdata/system/InfoBarTypes.txt
struct CHudInfoBarEntry
{
	string_t m_pText;
	bool needsGender, textMessage, filterMultiple, resetTimer, disabled;
	int printType;
	int red, green, blue;
};
extern CHudInfoBarEntry Oe_InfoBarKinds[83];

// A Discipline begins or ends: the lower screen shows it, so the bar has no line for it
void Notices_Kinds() { Oe_InfoBarKinds[0x39].disabled = Oe_InfoBarKinds[0x3a].disabled = true; }

void Notices_Drop( const char *text )
{
	int kept = 0;
	for ( int i = 0; i < s_nNotices; ++i )
		if ( text && Q_stricmp( s_Notices[i].text, text ) )
			s_Notices[kept++] = s_Notices[i];
	s_nNotices = kept;
}

void Notices_Add( int r, int g, int b, const char *text )
{
	Notices_Drop( text );	// said again it only stays longer
	if ( s_nNotices == NOTICES )
		memmove( s_Notices, s_Notices + 1, --s_nNotices * sizeof( s_Notices[0] ) );
	Notice &notice = s_Notices[s_nNotices++];
	Q_strncpy( notice.text, text, sizeof( notice.text ) );
	// the game's colours are for large letters on black: a pure blue cannot be read over the world
	notice.color = min( min( r, g ), b ) > 200 ? UI_INK : UI_RGB( 140 + r * 115 / 255, 140 + g * 115 / 255, 140 + b * 115 / 255 );
	notice.until = engine->GetTime( 0 ) + 4 + strlen( notice.text ) / 14.0f;
}

static void News( CHudInfoBar *bar )
{
	if ( !bar || !bar->m_items.Count() )
		return;
	bar->Oe_m_flShown = RampAlpha( bar->Oe_m_flShown, bar->Oe_m_flShownWanted, engine->GetFrameTime( 1 ), 420 );
	bar->UpdateList();		// takes the next one when this one's time is over
	if ( !bar->m_items.Count() )
		return;
	enum { ICON = 32, GAP = 8, Y = 5, MOST = UI_UPPER_WIDE - 2 * ( ICON + 2 * GAP ) };
	const char *text = bar->m_items[0].text;
	int alpha = clamp( (int)bar->Oe_m_flShown * 255 / 210, 0, 255 );
	UiFont font = Ui_Wide( UI_HEAD, text ) <= MOST ? UI_HEAD : UI_BOLD;
	int wide = min( Ui_Wide( font, text ), (int)MOST ), x = ( UI_UPPER_WIDE - wide ) / 2, y = Y + ( ICON - Ui_Tall( font ) ) / 2;
	const UiColor faded = UI_RGBA( 255, 255, 255, alpha );
	Ui_Sprite( bar->m_sprite, x - GAP - ICON, Y, ICON, ICON, faded );
	Ui_Sprite( bar->m_sprite, x + wide + GAP, Y, ICON, ICON, faded );
	Ui_Text( font, x + 1, y + 1, wide, UI_RGBA( 0, 0, 0, alpha ), text );
	Ui_Text( font, x, y, wide, UI_GOLD & faded, text );
}

void Notices_Draw()
{
	int x = s_nLeft, y = s_nTop;
	Notices_Under( LEFT, TOP );
	if ( !draw_hud.GetBool() || hudManager->IsHidden( 0 ) || ( Oe_Credits() && Oe_Credits()->isHudElementEnabled() ) )
		return;
	News( CHudInfoBar::GetHandle() );
	float now = engine->GetTime( 0 );
	int kept = 0;
	for ( int i = 0; i < s_nNotices; ++i )
	{
		if ( s_Notices[i].until <= now )
			continue;
		const Notice &notice = s_Notices[kept++] = s_Notices[i];
		UiColor faded = UI_RGBA( 255, 255, 255, min( (int)( ( notice.until - now ) * 512 ), 255 ) );
		Ui_Lines( UI_TEXT, x + 1, y + 1, 316 - x, UI_RGB( 0, 0, 0 ) & faded, notice.text );
		y += Ui_Lines( UI_TEXT, x, y, 316 - x, notice.color & faded, notice.text ) + 1;
	}
	s_nNotices = kept;
}

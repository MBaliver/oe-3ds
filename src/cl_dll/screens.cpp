// What Open Elysium's client asks of the screens (its cl_dll/iclientscreens.h): this mod's are in ui.cpp's table.
#include <string.h>
#include "iclientscreens.h"
#include "ui.h"

bool Hud_ListButton( unsigned int button );	// hud_screen.cpp: the D-pad and B in the open list of weapons

static class CScreens : public IClientScreens
{
public:
	void Update() { Ui_Update(); }
	bool CoversWorld() { return Ui_CoversWorld(); }
	bool TakesPad() { return Ui_TakesPad(); }
	void Pad( unsigned int buttons, float leftX, float leftY, float rightX, float rightY ) { Ui_Pad( buttons, leftX, leftY, rightX, rightY ); }
	bool TakesButton( unsigned int button ) { return Hud_ListButton( button ); }
	void Notice( int r, int g, int b, const char *text ) { Notices_Add( r, g, b, text ); }
	void DropNotice( const char *text ) { Notices_Drop( text ); }
	void Caption( const char *text ) { Captions_Add( text ); }
	bool Replaces( const char *element, KeyValues *data )
	{
		// the screens that show them: reading, dialogue, hud_screen, inventory (the item's picture, the quick slots), hud_screen, loading
		static const char *const mine[] = { "CSignUI", "CHudDialog", "CHudWeaponSelection", "VItemInfoUI", "VHotkeysUI", "CGamepadWheelPanel", "CLoadingDisc" };
		for ( int i = 0; i < sizeof( mine ) / sizeof( mine[0] ); i++ )
		{
			if ( strcmp( element, mine[i] ) )
				continue;
			if ( data )
				Reading_Sign( data );
			return true;
		}
		return false;
	}
} s_Screens;

// The client's pointer is NULL before any of its constructors run: this one may be any of them.
static struct CScreensSet { CScreensSet() { g_pClientScreens = &s_Screens; } } s_ScreensSet;

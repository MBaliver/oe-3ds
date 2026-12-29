// The credits at the game's end (credits.cpp has them), over its last picture, in letters for this screen.
#include "mod_names.h"
#include "client.h"
#include "cbase.h"
#include "cdll_int.h"
#include "convar.h"
#include "credits.h"
#include "ui.h"

extern IVEngineClient *engine;
extern ConVar credits_scrollrate;
void Oe_ReadColor( char *text, int *red, int *green, int *blue, int *alpha );

static bool Credits_Open() { return Oe_Credits() && Oe_Credits()->isHudElementEnabled(); }

static UiFont Letters( const char *name )	// the names there
{
	return !Q_stricmp( name, "MainMenu" ) ? UI_TITLE : !Q_stricmp( name, "PercolatorMedium" ) ? UI_HEAD :
		!Q_stricmp( name, "BenguiatBig" ) ? UI_NUMBER : !Q_stricmp( name, "ParagraphText" ) ? UI_TEXT : UI_SPEECH;
}

static void Credits_Run()
{
	enum { WIDE = 380, X = ( UI_UPPER_WIDE - WIDE ) / 2 };
	CCredits *credits = Oe_Credits();
	float pace = credits_scrollrate.GetFloat() * 2 / 3;	// 20 pixels a second: eight and a half minutes, the PC has nine
	int y = UI_TALL - (int)( ( engine->GetTime( false ) - credits->m_flStartTime ) * pace );
	UiFont font = UI_SPEECH;
	UiColor color = UI_INK;
	for ( int i = 0; i < credits->m_Lines.Count() && y < UI_TALL; ++i )
	{
		char *line = (char *)credits->m_Lines[i];
		if ( *line == '@' )
			font = Letters( line + 1 );
		else if ( *line == '$' )
		{
			int r, g, b, a;
			Oe_ReadColor( line + 1, &r, &g, &b, &a );
			color = UI_RGBA( r, g, b, a );
		}
		else if ( *line != '%' )	// its shadow's color
		{
			int tall = Ui_Lines( font, 0, 0, WIDE, 0, line );
			if ( y + tall > 0 )
			{
				Ui_Lines( font, X + 1, y + 1, WIDE, UI_RGB( 0, 0, 0 ), line, UI_CENTER );
				Ui_Lines( font, X, y, WIDE, color, line, UI_CENTER );
			}
			y += tall;
		}
	}
	if ( y <= 0 && credits->m_Lines.Count() )	// the last one has left
	{
		credits->m_flStartTime -= 10000;
		credits->Paint();						// ends them there: the picture goes black, the lines go
		credits->setHudElementEnabled( true );	// this screen stays until the level ends
	}

	Ui_Lower();
	Ui_Fill( 0, 0, UI_LOWER_WIDE, UI_TALL, UI_RGB( 0, 0, 0 ) );
	if ( Ui_Action( GAMEPAD_START, "Menu" ) )
		Ui_Command( "togglemainmenu" );
}

extern const UiScreen g_UiCredits = { "credits", Credits_Open, Credits_Run, UI_WORLD };

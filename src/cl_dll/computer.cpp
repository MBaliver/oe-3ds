// A computer or a keypad in use (c_baseterminal.cpp): its text above, and nothing else; below the options it offers
// (CBaseTerminal::m_szPadMenu), or the keyboard while it asks for text. An option is sent as the line a player would
// type for it. The lower screen is part of the machine: a display in the computer's own colours in its case, and keys.
#include "mod_names.h"
#include "client.h"
#include "cbase.h"
#include "cdll_int.h"
#include "c_baseplayer.h"
#include "c_baseterminal.h"
#include "gamepad_keyboard_panel.h"
#include "hudinfo.h"
#include "hudmanager.h"
#include "keydefs.h"
#include "vstringtable.h"
#include "VGuiMatSurface/IMatSystemSurface.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imesh.h"
#include "ui.h"

extern IVEngineClient *engine;
extern IMatSystemSurface *g_pMatSystemSurface;
char *__cdecl va( const char *, ... );

enum { YES = 50, NO, KEYS = 100, CONTINUE = 200 };	// ids; an option's is its number
enum { ERASE = 5 };				// the option that deletes the e-mail being read

static char s_szMenu[512];		// the last menu offered: it stays where it is while the computer prints or waits
static struct { char word[64], command[40]; } s_Options[32];
static int s_nOptions, s_nColumns;
static int s_nChosen;			// the option taken last
static int s_nUp;				// the option that goes one level up: the list from an e-mail, the first menu from a directory. -1: Escape does
static UiScroll s_Scroll;
static char s_szTitle[80];		// the machine's name, or the page's
static bool s_bTyping;			// the player called the keyboard, for a command that is no option
static bool s_bErasing;			// asking whether the e-mail is to go

static bool Computer_Open() { return UsedTerminal() != NULL; }

// The HUD's line about a hacking attempt. Its "Press CTRL-C" is left out: the keyboard has a button for it.
static const char *HackLine()
{
	CHudManager *manager = GetCHudMgr();
	CVStringTable_t *strings = g_cvStringTableList.GetTableByName( "Hacking_Strings" );
	for ( CHudManagerNode *node = manager ? manager->m_pFirst : NULL; node; node = node->m_pNext )
	{
		CHudInfo *info = dynamic_cast<CHudInfo *>( node->m_pElement );
		if ( info && info->Oe_m_nEmailState == 1 && info->Oe_m_nTerminalKind != 2 && strcmp( info->Oe_m_szTextName, strings->NameOfIndex( 0 ) ) )
			return info->Oe_m_szTextName;
	}
	return "";
}

// ---- the machine ----

static UiColor s_Letters, s_Ground;		// its display's
static const UiColor SHADE = UI_RGB( 8, 9, 10 ), CASE = UI_RGB( 32, 36, 38 ), LIGHT = UI_RGB( 78, 85, 88 ), PLATE = UI_RGB( 122, 110, 94 );

static UiColor Mix( UiColor a, UiColor b, int percent )	// that much of b
{
	UiColor mixed = 0;
	for ( int i = 0; i < 32; i += 8 )
		mixed |= ( ( a >> i & 255 ) * ( 100 - percent ) + ( b >> i & 255 ) * percent ) / 100 << i;
	return mixed;
}

// A line on the display: the chosen one is inverted, as the computer does it
static UiColor Line( int state, int x, int y, int w, int h, bool enabled )
{
	bool lit = enabled && ( state & ( UI_FOCUS | UI_DOWN ) );
	if ( lit )
		Ui_Fill( x, y, w, h, s_Letters );
	Ui_Border( x, y, w, h, Mix( s_Ground, s_Letters, enabled ? 45 : 12 ) );
	return lit ? s_Ground : Mix( s_Ground, s_Letters, enabled ? 100 : 30 );
}

// A key: a cap with its sides; the chosen one is lit from inside, a touched one goes down
static UiColor Cap( int state, int x, int y, int w, int h, UiColor cap, UiColor print )
{
	bool lit = ( state & ( UI_FOCUS | UI_DOWN ) ) != 0;
	int down = state & UI_DOWN ? 2 : 0;
	cap = lit ? s_Letters : cap;
	Ui_Fill( x, y, w, h, SHADE );
	Ui_Fill( x + 1, y + 1 + down, w - 2, h - 2 - down, Mix( SHADE, cap, 55 ) );
	Ui_Fill( x + 3, y + 1 + down, w - 6, h - 5, cap );
	Ui_Fill( x + 3, y + 1 + down, w - 6, 1, Mix( cap, UI_RGB( 255, 255, 255 ), 25 ) );
	return lit ? s_Ground : print;
}

static UiColor Key( int state, int x, int y, int w, int h, bool ) { return Cap( state, x, y, w, h, UI_RGB( 46, 51, 54 ), s_Letters ); }
static UiColor Digit( int state, int x, int y, int w, int h, bool ) { return Cap( state, x + 9, y + 3, w - 18, h - 6, UI_RGB( 216, 208, 190 ), UI_RGB( 24, 20, 16 ) ); }

static void Display( int x, int y, int w, int h )
{
	Ui_Fill( x, y, w, h, SHADE );
	Ui_Fill( x, y + h, w, 1, LIGHT );
	Ui_Fill( x + 2, y + 2, w - 4, h - 4, s_Ground );
	for ( int line = y + 3; line < y + h - 2; line += 3 )
		Ui_Fill( x + 2, line, w - 4, 1, Mix( s_Ground, s_Letters, 7 ) );
}

static void Disc( int x, int y, UiColor color )	// ten across: a lamp, a screw's head
{
	Ui_Fill( x + 3, y, 4, 10, color );
	Ui_Fill( x + 1, y + 1, 8, 8, color );
	Ui_Fill( x, y + 3, 10, 4, color );
}

static void Case( bool keypad )
{
	Ui_Fill( 0, 0, UI_LOWER_WIDE, UI_TALL, keypad ? PLATE : CASE );
	Ui_Fill( 0, 0, UI_LOWER_WIDE, 1, Mix( keypad ? PLATE : CASE, UI_RGB( 255, 255, 255 ), 30 ) );
	if ( !keypad )
	{
		for ( int i = 0; i < 9; ++i )	// the air for its fan, and its lamp
			Ui_Fill( 232 + i * 7, UI_FOOTER + 8, 3, 13, SHADE );
		Ui_Fill( 302, UI_FOOTER + 12, 8, 4, s_Letters );
		return;
	}
	for ( int y = 2; y < UI_TALL; y += 3 )
		Ui_Fill( 0, y, UI_LOWER_WIDE, 1, Mix( PLATE, SHADE, 8 ) );
	Disc( 8, 8, UI_RGB( 178, 166, 148 ) );
	Disc( 302, 8, UI_RGB( 178, 166, 148 ) );
	Ui_Fill( 10, 12, 6, 2, SHADE );
	Ui_Fill( 306, 10, 2, 6, SHADE );
	Disc( 252, 24, UI_RGB( 176, 44, 30 ) );
	Disc( 268, 24, UI_RGB( 206, 118, 30 ) );
	Disc( 284, 24, UI_RGB( 44, 120, 52 ) );
	Ui_Fill( 4, 56, 312, UI_FOOTER - 56, UI_RGB( 26, 26, 24 ) );
}

// What the computer prints between the two bars of its title. A page without one belongs to the one before.
static void ReadTitle( const C_BaseTerminal *terminal )
{
	char title[sizeof( s_szTitle )] = "";
	for ( int row = 1; row < terminal->m_nScreenRows; ++row )
	{
		char text[ARRAYSIZE( terminal->m_Lines[row].data ) + 1] = "", *end = text;
		for ( int column = 0; column < ARRAYSIZE( terminal->m_Lines[row].data ); ++column )
		{
			int ch = terminal->m_Lines[row].data[column];	// one beyond ASCII is in the upper byte; bit 7: not inverted
			*end++ = !ch || ch == 0xa0a0 ? ' ' : ch > 0xff ? ch >> 8 : ch & 0x7f;
		}
		if ( text[strspn( text, " " )] != '|' )
			break;
		while ( end > text && ( end[-1] == ' ' || end[-1] == '|' ) )
			*--end = 0;
		const char *start = text + strspn( text, "| " );
		if ( *start )
			Q_strncat( title, va( "%s%s", *title ? "\n" : "", start ), sizeof( title ), COPY_ALL_CHARACTERS );
	}
	if ( *title )
		strcpy( s_szTitle, title );
}

// The display's head: the HUD's line about a hacking attempt, else the title; in a frame where there is room for one
static void Head( int y, int tall )
{
	char text[128];
	Q_strncpy( text, *HackLine() ? HackLine() : s_szTitle, sizeof( text ) );
	int lines = Ui_Lines( UI_LCD, 0, 0, 280, 0, text );
	if ( lines + 5 <= tall )
	{
		Ui_Border( 10, y + 1, 300, tall - 5, Mix( s_Ground, s_Letters, 45 ) );
		Ui_Lines( UI_LCD, 20, y + ( tall - 4 - lines ) / 2, 280, s_Letters, text, UI_CENTER );
		return;
	}
	text[strcspn( text, "\n" )] = 0;
	UiFont font = Ui_Wide( UI_LCD, text ) <= 300 ? UI_LCD : Ui_Wide( UI_TEXT, text ) <= 300 ? UI_TEXT : UI_SMALL;
	Ui_Text( font, 10, y + ( tall - 4 - Ui_Tall( font ) ) / 2, 300, Mix( s_Ground, s_Letters, 65 ), text, UI_CENTER );
}

// ---- what the player does ----

// The menu's options: a kind, then a line for each: a label, a tab, the command
static void ReadOptions()
{
	static const char s_Mail[] = { 0, 1, ERASE, 2, 3 };	// next, prev, delete, menu, quit: what is for good goes last, a row away
	const char *home = g_cvStringTableList.GetTableByName( "Hacking_Strings" )->NameOfIndex( 0x11 );
	bool mail = s_szMenu[0] == 'R';
	int most = mail ? ARRAYSIZE( s_Mail ) : ARRAYSIZE( s_Options ), widest = 0;
	memset( s_Options, 0, sizeof( s_Options ) );
	s_nOptions = 0;
	s_nUp = mail ? 2 : -1;
	for ( const char *line = s_szMenu; ( line = strchr( line, '\n' ) ) != NULL && s_nOptions < most; )
	{
		int at = mail ? s_Mail[s_nOptions] : s_nOptions;
		char label[64] = "", *word = s_Options[at].word, *command = s_Options[at].command;
		sscanf( ++line, "%63[^\t]\t%39[^\n]", label, command );
		if ( s_szMenu[0] == 'M' && !strcmp( command, home ) )
			s_nUp = at;
		for ( const char *c = s_szMenu[0] == 'M' ? command : label; *c; ++c )	// "[n]ext", "{safe}": the brackets are for a keyboard
		{
			if ( *c != '[' && *c != ']' )
				*word++ = *c;
		}
		widest = max( widest, Ui_Wide( UI_LCD, s_Options[at].word ) );
		++s_nOptions;
	}
	s_nColumns = s_nOptions > 5 && widest < 140 ? 2 : 1;
	if ( mail )
		s_nOptions = ERASE + 1;
}

static void Options( C_BaseTerminal *terminal, bool waits )
{
	enum { TOP = 8, TALL = UI_FOOTER - 14, HEAD = 23, WIDE = 300 };
	int rows = max( ( s_nOptions + s_nColumns - 1 ) / s_nColumns, 1 ), tall = clamp( ( TALL - 1 - HEAD ) / rows, UI_TOUCH + 1, 48 );
	int head = max( TALL - 1 - rows * tall, HEAD ), wide = ( rows * tall < TALL - head ? WIDE - 1 : Ui_Inside( WIDE ) ) / s_nColumns;
	if ( Ui_Focus() >= KEYS )
		Ui_SetFocus( s_nChosen );	// the keyboard was there
	Case( false );
	Display( 4, TOP - 4, UI_LOWER_WIDE - 8, TALL + 8 );
	Head( TOP, head );
	Ui_Skin( Line, UI_LCD );
	Ui_ScrollBegin( &s_Scroll, 10, TOP + head, WIDE, TALL - head );
	for ( int i = 0; i < s_nOptions; ++i )
	{
		int x = i % s_nColumns * wide, y = i / s_nColumns * tall, w = i == s_nOptions - 1 ? s_nColumns * wide - x : wide;
		int line = y + ( tall + 1 - Ui_Tall( UI_LCD ) ) / 2;
		if ( !*s_Options[i].word )
			continue;
		if ( i == ERASE && s_bErasing )
		{
			Ui_Text( UI_LCD, x + 7, line, 0, s_Letters, va( "%s?", s_Options[i].word ) );
			bool yes = Ui_Button( YES, x + w - 160, y, 81, tall + 1, "yes" );
			if ( yes )
				engine->ServerCmd( va( "hackcmd %s", s_Options[i].command ), true );
			if ( Ui_Button( NO, x + w - 80, y, 81, tall + 1, "no" ) || yes )
				s_bErasing = false;
			continue;
		}
		if ( Ui_Button( i, x, y, w + 1, tall + 1, "", !waits ) )
		{
			s_nChosen = i;
			s_bErasing = i == ERASE && s_szMenu[0] == 'R';
			if ( s_bErasing )
				Ui_SetFocus( NO );
			else
				engine->ServerCmd( va( "hackcmd %s", s_Options[i].command ), true );
		}
		Ui_Text( UI_LCD, x + 7, line, w - 10, Ui_Ink(), s_Options[i].word );
	}
	Ui_ScrollEnd( rows * tall + 1 );
	Ui_Skin( Key, UI_TEXT );
	if ( waits )
	{
		int state = Ui_Spot( CONTINUE, 0, UI_FOOTER, UI_LOWER_WIDE, UI_TOUCH, true );
		UiColor ink = Key( state | UI_FOCUS, 0, UI_FOOTER, UI_LOWER_WIDE, UI_TOUCH, true );
		Ui_Fill( 130, UI_FOOTER + 5, 16, 16, ink );
		Ui_Text( UI_TEXT, 130, UI_FOOTER + 6, 16, s_Letters, "A", UI_CENTER );
		Ui_Text( UI_TEXT, 152, UI_FOOTER + 6, 0, ink, "Enter" );
		if ( ( state & UI_CHOSEN ) || Ui_Pressed( GAMEPAD_A | GAMEPAD_B | GAMEPAD_START ) )
			terminal->ReceiveKeyPress( K_ENTER );
		return;
	}
	if ( !( terminal->m_HackFlags & 4 ) && Ui_Action( GAMEPAD_X, "Keyboard" ) )	// 4: an e-mail, all its keys are options
		s_bTyping = true;
	if ( !Ui_Action( GAMEPAD_B, s_szMenu[0] == 'M' && s_nUp < 0 ? UI_CLOSE : UI_RETURN ) && !Ui_Pressed( GAMEPAD_START ) )
		return;
	if ( !s_bErasing && s_nUp >= 0 )
		engine->ServerCmd( va( "hackcmd %s", s_Options[s_nUp].command ), true );
	else if ( !s_bErasing )
		terminal->ReceiveKeyPress( K_ESCAPE );
	s_bErasing = false;
}

static void Typing( C_BaseTerminal *terminal, bool keypad, bool password )
{
	char text[48];
	Q_snprintf( text, sizeof( text ), "%s_", terminal->m_Input );
	Case( keypad );
	if ( keypad )
	{
		Display( 84, 8, 152, 42 );
		Ui_Text( UI_LCD, 90, 20, 140, s_Letters, text, UI_CENTER );
	}
	else
	{
		Display( 4, 4, UI_LOWER_WIDE - 8, 51 );
		Head( 8, 23 );
		Ui_Text( UI_LCD, 14, 30, UI_LOWER_WIDE - 28, s_Letters, text );
	}
	int key = Ui_Keyboard( KEYS, 60, keypad, keypad ? Digit : Key );
	Ui_Skin( Key, UI_TEXT );
	if ( key == '\b' )
		terminal->ReceiveKeyPress( K_BACKSPACE );
	else if ( key == '\n' )
	{
		terminal->ReceiveKeyPress( K_ENTER );
		s_bTyping = false;
	}
	else if ( key )
		terminal->Oe_TypeKey( key );
	if ( password && Ui_Action( GAMEPAD_RIGHT_TRIGGER, "Hack" ) )
	{
		terminal->ReceiveKeyPress( K_CTRL );	// CTRL-C
		terminal->Oe_TypeKey( 'c' );
	}
	if ( !Ui_Action( GAMEPAD_B, s_bTyping ? "Options" : keypad ? UI_CLOSE : UI_RETURN ) )
		return;
	if ( !s_bTyping )
		terminal->ReceiveKeyPress( K_ESCAPE );
	s_bTyping = false;
}

static unsigned int MixTints( unsigned int a, unsigned int b )
{
	return ( a & b ) + ( ( ( a ^ b ) >> 1 ) & 0x7f7f7f );
}

static void ScreenColors( const C_BaseTerminal *terminal, unsigned int *letters, unsigned int *ground )	// 0xrrggbb
{
	const TerminalPalette &colors = Oe_TerminalColors[clamp( (int)terminal->m_nColorScheme, 0, 3 )];
	*letters = MixTints( colors.a, colors.c ) + MixTints( colors.b, colors.d );
	*ground = colors.glow;
}

// All of the text on a screen of wide by tall pixels, without the texture: a mesh a row, a quad for each run of lit
// dots. A dot is whole pixels, a computer's cell 11 x 10 and a keypad's 20 x 30; the halo a monitor has around the dots
// is in their colour.
static void DrawScreen( const C_BaseTerminal *terminal, int wide, int tall )
{
	unsigned int dots, ground;
	ScreenColors( terminal, &dots, &ground );
	int columns = terminal->m_nScreenColumns, rows = terminal->m_nScreenRows;
	int cellWide = wide / columns, cellTall = min( tall / rows, cellWide * 3 / 2 );
	int left = ( wide - columns * cellWide ) / 2, top = ( tall - rows * cellTall ) / 2;
	IMaterial *pMaterial = materials->FindMaterial( "vgui/white", 0, 0 );
	CMeshBuilder builder;
	auto quad = [&]( int x0, int y0, int x1, int y1, unsigned int color )
	{
		for ( int i = 0; i < 4; i++ )
		{
			builder.Position3f( i == 1 || i == 2 ? x1 : x0, i < 2 ? y0 : y1, 0 );
			builder.Color4ub( color >> 16, color >> 8, color, 255 );
			builder.TexCoord2f( 0, 0, 0 );
			builder.AdvanceVertex();
		}
	};
	for ( int row = 0; row < rows; row++ )
	{
		builder.Begin( materials->GetDynamicMesh( true, NULL, NULL, pMaterial ), MATERIAL_QUADS, 1 + columns * 4 * 10 );
		if ( !row )
			quad( 0, 0, wide, tall, ground );
		for ( int line = 0; line < 10; line++ )
		{
			int y0 = top + row * cellTall + line * cellTall / 10, y1 = top + row * cellTall + ( line + 1 ) * cellTall / 10;
			int start = -1;	// of the run
			for ( int column = 0; column < columns; column++ )
			{
				int bits = terminal->CellDots( column, row, line - 1 );
				for ( int dot = 0; dot < 7; dot++, bits <<= 1 )
				{
					int x = left + column * cellWide + dot * cellWide / 7;
					if ( !( bits & 0x80 ) == ( start < 0 ) )
						continue;
					if ( start >= 0 )
						quad( start, y0, x, y1, dots );
					start = start < 0 ? x : -1;
				}
			}
			if ( start >= 0 )
				quad( start, y0, left + columns * cellWide, y1, dots );
		}
		builder.End( false, true );
	}
}

static void Computer_Run()
{
	C_BaseTerminal *terminal = UsedTerminal();
	g_pMatSystemSurface->StartScreen( false );
	DrawScreen( terminal, UI_UPPER_WIDE, UI_TALL );
	g_pMatSystemSurface->FinishScreen();

	char menu[sizeof( s_szMenu )];
	terminal->PadMenu( menu, sizeof( menu ) );
	bool waits = ( terminal->m_HackFlags & 1 ) != 0, keypad = ( terminal->m_HackFlags & 2 ) != 0, password = !waits && menu[0] == 'P';
	if ( Ui_Opened() )
		s_szTitle[0] = 0;
	if ( Ui_Opened() || waits || password )
		s_bTyping = false;
	if ( Ui_Opened() || ( !waits && !password && strcmp( menu, s_szMenu ) ) )
	{
		strcpy( s_szMenu, menu );
		ReadOptions();
		s_bTyping = s_bErasing = false;
		s_Scroll.at = 0;
		Ui_SetFocus( s_nChosen = 0 );
	}

	ScreenColors( terminal, &s_Letters, &s_Ground );
	s_Letters |= 0xff000000;
	s_Ground |= 0xff000000;
	ReadTitle( terminal );
	Ui_Lower();
	if ( password || keypad || s_bTyping )
		Typing( terminal, keypad, password );
	else
		Options( terminal, waits );
}

extern const UiScreen g_UiComputer = { "computer", Computer_Open, Computer_Run, 0 };

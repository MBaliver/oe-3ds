// The keyboard on the lower screen: letters and signs from y on, 150 pixels high, or a keypad's digits from y down to the
// footer. Ui_Keyboard returns the character typed in this frame ('\b' erases, '\n' is Enter), 0 for none; the text and
// its field are the caller's. With accents, Shift goes on to the accented letters. Its keys take 50 ids from id on; X
// erases, Y is a space, START is Enter. Without a look of the caller's they are an old typewriter's; Ui_Typewriter draws
// the rest of it and the sheet with the text.
#include <string.h>
#include "ui.h"

enum { SHIFT = 1, KEY_TALL = 30 };
static int s_nDown;		// how far the typewriter's key drawn last has gone down

// The game's ball of blood in its ring, drawn out for a long key; the chosen one glows, a touched one goes down
static UiColor Cap( int state, int x, int y, int w, int, bool )
{
	static const UiFrame s_Ball = { "interface/charactermaintenance/cm_slide", 32, 32, 0, 0, 25, 25, 12, 1 };
	bool lit = ( state & ( UI_FOCUS | UI_DOWN ) ) != 0;
	int wide = w > 40 ? w - 6 : 25;
	s_nDown = state & UI_DOWN ? 2 : 0;
	x += ( w - wide ) / 2;
	y += 2 + s_nDown;
	if ( lit )
		Ui_Picture( "hud/new_ui/blooduseiconglow", x - 6, y - 6, wide + 12, 37, UI_RGBA( 255, 120, 90, 200 ), 0.11f, 0.1f, 0.9f, 0.9f );
	Ui_Frame( s_Ball, x, y, wide, 25, lit ? UI_RGB( 255, 214, 160 ) : UI_RGB( 196, 148, 86 ) );
	return lit ? UI_RGB( 255, 236, 200 ) : UI_INK;
}

int Ui_Keyboard( int id, int y, bool digits, UiLook look, bool accents )
{
	static const char *const s_Pages[][5] = {
		{ "1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm,.-", "\1 \b\n" },
		{ "!@#$%^&*()", "QWERTYUIOP", "ASDFGHJKL\"", "ZXCVBNM/?_", "\1 \b\n" },
		{ "\xe1\xe2\xe3\xe0\xe4\xe5\xe6\xe7\xf1\xfd", "\xe9\xea\xe8\xeb\xed\xee\xec\xef\xf0\xfe",
			"\xf3\xf4\xf5\xf2\xf6\xf8\xfa\xfb\xf9\xfc", "\xdf\xff'-.,()&!", "\1 \b\n" },
		{ "\xc1\xc2\xc3\xc0\xc4\xc5\xc6\xc7\xd1\xdd", "\xc9\xca\xc8\xcb\xcd\xce\xcc\xcf\xd0\xde",
			"\xd3\xd4\xd5\xd2\xd6\xd8\xda\xdb\xd9\xdc", "\xdf\xff'-.,()&!", "\1 \b\n" },
		{ "123", "456", "789", "\b0\n", "" } };
	static const char *const s_Next[] = { "Shift", "\xe1\xe9\xe3", "\xc1\xc9\xc3", "abc" };	// what Shift leads to
	static const short s_Long[] = { 0, 54, 154, 226, UI_LOWER_WIDE };	// where the last row's keys begin
	static int s_nShift;	// its page, for the next character
	int typed = Ui_Pressed( GAMEPAD_X ) ? '\b' : Ui_Pressed( GAMEPAD_START ) ? '\n' : Ui_Pressed( GAMEPAD_Y ) && !digits ? ' ' : 0;
	int pages = accents ? 4 : 2, page = digits ? 4 : s_nShift % pages, tall = digits ? ( UI_FOOTER - y ) / 4 : KEY_TALL;
	bool typewriter = !look && !digits;
	for ( int i = 0; typewriter && i < 40; ++i )	// a lever goes up from each key
	{
		int row = 3 - i / 10, x = 15 + 6 * row + 30 * ( i % 10 );
		Ui_Fill( x, y - 2, 1, KEY_TALL * row + 8, UI_RGB( 70, 54, 36 ) );
		Ui_Fill( x + 1, y - 2, 1, KEY_TALL * row + 8, UI_RGB( 34, 26, 18 ) );
	}
	Ui_Skin( look ? look : Cap, UI_BOLD );
	s_nDown = 0;
	for ( int row = 0; row < 5; ++row, y += tall )
	{
		const char *keys = s_Pages[page][row];
		int count = strlen( keys );
		for ( int i = 0; i < count; ++i )
		{
			char key[2] = { keys[i], 0 };
			const char *name = key, *button = "";
			switch ( keys[i] )
			{
			case SHIFT: name = s_Next[accents ? page : 0]; break;
			case ' ': name = "Space"; button = "Y"; break;
			case '\b': name = "Erase"; button = "X"; break;
			case '\n': name = "Enter"; button = "START"; break;
			}
			int x = UI_LOWER_WIDE * i / count, wide = UI_LOWER_WIDE * ( i + 1 ) / count - x;
			if ( row == 4 )
			{
				x = s_Long[i];
				wide = s_Long[i + 1] - x;
			}
			else if ( typewriter )	// its rows lean
			{
				x = 1 + 6 * row + 30 * i;
				wide = 30;
			}
			if ( Ui_Button( id + row * 10 + i, x, y, wide, tall, "" ) )
				typed = keys[i];
			UiFont font = name == key ? ( look && !digits ? UI_SPEECH : UI_NUMBER ) : look ? UI_TEXT : UI_BOLD;	// a PC's are plain
			int hint = *button ? Ui_Wide( UI_SMALL, button ) + 4 : 0, left = x + ( wide - hint - Ui_Wide( font, name ) ) / 2;
			int ( *text )( UiFont, int, int, int, UiColor, const char *, UiAlign ) = look ? Ui_Text : Ui_Shaded;
			text( UI_SMALL, left, y + s_nDown + ( tall - Ui_Tall( UI_SMALL ) ) / 2, 0, ( Ui_Ink() & 0xffffff ) | 0xc0000000, button, UI_LEFT );
			text( font, left + hint, y + s_nDown + ( tall - Ui_Tall( font ) ) / 2, 0, Ui_Ink(), name, UI_LEFT );
		}
	}
	Ui_Skin( NULL, UI_BOLD );
	if ( typed )
		s_nShift = typed == SHIFT ? page + 1 : 0;
	return typed == SHIFT ? 0 : (unsigned char)typed;
}

// Around a keyboard at y 61: the machine, and the paper in its roller with a label and what is typed on its line
void Ui_Typewriter( const char *label, const char *text, bool marked )
{
	const UiColor faded = UI_RGB( 78, 48, 30 );
	while ( Ui_Wide( UI_HEAD, text ) > 196 )	// of a long one the end
		++text;
	Ui_Frame( g_UiPanel, 0, 58, UI_LOWER_WIDE, UI_FOOTER - 58 );
	Ui_Picture( "hud/signs/monogram", 44, 0, 232, 42, UI_RGB( 255, 255, 255 ), 0.03f, 0.58f, 0.96f, 0.76f );
	Ui_Text( UI_SMALL, 54, 6, 0, faded, label );
	Ui_Fill( 54, 37, 212, 1, faded );
	if ( marked )
		Ui_Fill( 55, 19, Ui_Wide( UI_HEAD, text ) + 6, 18, UI_RGB( 126, 24, 12 ) );
	Ui_Fill( 60 + Ui_Text( UI_HEAD, 58, 16, 0, marked ? UI_INK : UI_RGB( 42, 24, 18 ), text ), 34, 9, 2, UI_BLOOD );
	Ui_Fill( 32, 42, 256, 16, UI_RGB( 0, 0, 0 ) );		// the roller's picture is added to what is under it
	for ( int i = 0; i < 16; ++i )
		Ui_Fill( 76, 42 + i, 170, 1, UI_RGB( 64 - 4 * i, 64 - 4 * i, 66 - 4 * i ) );
	Ui_Picture( "hud/lockpick_progressbar", 32, 35, 256, 32 );
}

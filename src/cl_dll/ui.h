// The game's 2D screens as the console shows them, pixel for pixel: the upper screen (400x240) to read, the lower one
// (320x240, touch) to act on. The old panels go on living, unpainted: a screen here reads their data and sends the same
// commands.
//
// A screen is a UiScreen in ui.cpp's table; the first one whose open() is true is shown. Its run() is called every frame
// and says both what is on the two screens and what the player did there: Ui_Button draws a button and is true in the
// frame it is chosen, by touch or with the D-pad and A. Nothing is kept between two frames but what the screen keeps
// itself. The lower screen goes to the GPU only when a call has changed.
//
// Rules: body text is UI_TEXT, nothing is smaller than UI_SMALL, UI_HEAD (the game's capitals) is for headings; what is
// touched is at least UI_TOUCH high; what does not fit scrolls. Every action can be reached by touch alone and by the
// buttons alone: those of a button are Ui_Action's, which shows it in the footer. The parts are the game's own interface
// art, at its size or at half of it. Few of them, few frames, and black between them.
#pragma once
#include "gamepad.h"	// the buttons: GAMEPAD_A...

enum
{
	UI_PLAYS = 1,	// the controller goes on playing the game under it, and a drag on the lower screen turns the view
	UI_WORLD = 2,	// the game's picture is drawn under it on the upper screen, which run() otherwise covers
	UI_PANELS = 4,	// and the old panels over that
};
struct UiScreen
{
	const char *name;
	bool (*open)();		// the game is on this screen now
	void (*run)();
	int flags;
};

enum { UI_UPPER_WIDE = 400, UI_LOWER_WIDE = 320, UI_TALL = 240, UI_TOUCH = 28 };
enum { UI_FOOTER = UI_TALL - UI_TOUCH };	// where Ui_Action's line begins on the lower screen

enum UiFont
{
	UI_SMALL,	// 13 pixels a line
	UI_TEXT,	// 14, the game's paragraphs
	UI_BOLD,	// 14, its labels and numbers
	UI_SPEECH,	// 15, the dialogue's own letters
	UI_NUMBER,	// 18, a number to be seen at a glance
	UI_HEAD,	// 21, the game's capitals
	UI_TITLE,	// 32, the same
	UI_HAND,	// 23, a note's handwriting
	UI_LCD,		// 23, a computer's
	UI_MALKAVIAN,	// 22, a Malkavian's answers; then those with a skill or a Discipline, as the game writes them
	UI_PERSUADE,	// 22
	UI_SEDUCE,	// 28
	UI_INTIMIDATE,	// 14
	UI_DOMINATE,	// 21
	UI_DEMENT,	// 19
	UI_MALKAVIAN_LESS,	// 18, the large ones of these at 80 %
	UI_PERSUADE_LESS,	// 18
	UI_SEDUCE_LESS,		// 23
	UI_DOMINATE_LESS,	// 17
	UI_SUBTITLE,	// 15, UI_SPEECH with a black edge, to be read over the picture
	UI_FONTS
};

typedef unsigned int UiColor;	// alpha, red, green, blue
#define UI_RGBA( r, g, b, a ) ( (UiColor)( ( a ) << 24 | ( r ) << 16 | ( g ) << 8 | ( b ) ) )
#define UI_RGB( r, g, b ) UI_RGBA( r, g, b, 255 )
#define UI_INK UI_RGB( 228, 218, 198 )
#define UI_DIM UI_RGB( 158, 146, 128 )
#define UI_GOLD UI_RGB( 244, 190, 84 )
#define UI_BLOOD UI_RGB( 178, 24, 24 )
#define UI_BACK UI_RGB( 8, 6, 6 )
#define UI_EDGE UI_RGB( 112, 84, 48 )

enum UiAlign { UI_LEFT, UI_CENTER, UI_RIGHT };

// ---- drawing: on the upper screen until Ui_Lower ----

void Ui_Upper();
void Ui_Lower();
void Ui_Fill( int x, int y, int w, int h, UiColor color );
void Ui_Border( int x, int y, int w, int h, UiColor color );	// one pixel thick
int Ui_Tall( UiFont font );		// of a line
int Ui_Wide( UiFont font, const char *text );
// One line in w pixels, its end cut off when it is longer (w 0: as long as it is). Returns how wide it came out.
int Ui_Text( UiFont font, int x, int y, int w, UiColor color, const char *text, UiAlign align = UI_LEFT );
int Ui_Shaded( UiFont font, int x, int y, int w, UiColor color, const char *text, UiAlign align = UI_LEFT );	// for over a picture
// As many lines as it takes at w pixels. Returns how tall they are; with a color of 0 it only measures.
int Ui_Lines( UiFont font, int x, int y, int w, UiColor color, const char *text, UiAlign align = UI_LEFT );
// A material (a name under materials/), or the part of it from u0,v0 to u1,v1
void Ui_Picture( const char *material, int x, int y, int w, int h, UiColor color = UI_RGB( 255, 255, 255 ), float u0 = 0, float v0 = 0,
	float u1 = 1, float v1 = 1 );
class CHUDSprite;
void Ui_Sprite( CHUDSprite *sprite, int x, int y, int w, int h, UiColor color = UI_RGB( 255, 255, 255 ) );
void Ui_Bar( int x, int y, int w, int h, float full, UiColor color );	// a glass tube, best 11 or 22 high; full: 0..1
// The game's own two bars, as high as a screen (hud_screen.cpp): health (percent) at the left edge; blood (of 15) at x, best 46
// before the right edge, with the Discipline L uses in its ring. lit: the ring glows. Returns whether that one is at work
void Ui_HealthBar( int health );
bool Ui_BloodBar( int x, int blood, bool lit = false );
// A Discipline's medallion (106x115, or a part of that size), as many of its five beads lit as the power's level. mode: of
// its powers the one counted from 0, as in the quick slots; -1: the Discipline itself, as strong as it is
void Ui_Medallion( int discipline, int mode, int x, int y, int w, int h, UiColor color = UI_RGB( 255, 255, 255 ) );

// A frame in nine pieces: the corners as they are, the edges stretched along their line, the middle over what is under it
struct UiFrame
{
	const char *material;
	short wide, tall;			// the texture as the console has it: 256 at most, a larger one is halved until it fits
	short x, y, w, h, corner;	// the frame in it, in those pixels, and how much of it a corner takes
	short times;				// drawn over itself: a faint one twice; 0: only its corners, on g_UiPanel's lines
};
extern const UiFrame g_UiPanel, g_UiWindow, g_UiCell, g_UiCellOn;	// a button's, a large one with roses, an item's, the chosen item's
void Ui_Frame( const UiFrame &frame, int x, int y, int w, int h, UiColor color = UI_RGB( 255, 255, 255 ) );
void Ui_Ground();			// under everything, on either screen: the first call after Ui_Upper or Ui_Lower
int Ui_Heading( int x, int y, int w, const char *text );	// UI_HEAD in gold over the game's line; returns how tall it is

// ---- parts to act on, on the lower screen; an id is the part's own among the screen's ----

bool Ui_Button( int id, int x, int y, int w, int h, const char *text, bool enabled = true );
// Tabs along the top, UI_TOUCH + 2 high, each as wide as its name asks, between the signs of L and R, which turn them.
// Returns the one open.
int Ui_Tabs( int id, const char *const *names, int count, int open );
// A button's action, in the footer: true when the button is pressed, or its place there touched. Not enabled it is grey,
// keeps its place and is never true.
bool Ui_Action( unsigned int button, const char *text, bool enabled = true );
#define UI_RETURN "Back"	// B's two words, everywhere the same: a step back within a screen, and out of it
#define UI_CLOSE "Close"
int Ui_Key( unsigned int button, int x, int y, bool enabled = true );	// only the button's sign, 18 high; returns how wide it is
// What the parts are made of: a place the D-pad and the touch screen find
// (UI_MARKED: an open tab's look; UI_HELD: once, when a touch has stayed on it for half a second)
enum { UI_FOCUS = 1, UI_DOWN = 2, UI_CHOSEN = 4, UI_MARKED = 8, UI_HELD = 16 };
int Ui_Spot( int id, int x, int y, int w, int h, bool touchOnly = false );
UiColor Ui_Plate( int state, int x, int y, int w, int h );	// a row's ground for one: only the chosen one has a frame; returns its letters' colour
void Ui_SetFocus( int id );
int Ui_Focus();						// the part the D-pad is on, -1: none

// Between the two, y counts from the top of the content, which moves under the rectangle: by dragging, with the D-pad's
// part, on the upper screen with the C-stick. The content's own width is Ui_Inside.
struct UiScroll
{
	float at;		// how far down; the screen sets it to 0 for a new content
	int view, tall;
};
void Ui_ScrollBegin( UiScroll *scroll, int x, int y, int w, int h );
void Ui_ScrollEnd( int tall );
int Ui_Inside( int w );				// of w pixels, those beside the scroll bar

// What is not the game's but a machine's (a computer): look draws a part's ground in place of the frames and returns the
// colour of its letters, which are of that font. For the rest of this run().
typedef UiColor ( *UiLook )( int state, int x, int y, int w, int h, bool enabled );
void Ui_Skin( UiLook look, UiFont letters );
UiColor Ui_Ink();					// the letters' colour on the part drawn last, for a row's or an empty button's words

// keyboard.cpp: the character typed in this frame, else 0; its keys are a typewriter's, or look's
int Ui_Keyboard( int id, int y, bool digits = false, UiLook look = NULL, bool accents = false );
void Ui_Typewriter( const char *label, const char *text, bool marked );	// before a keyboard at 61: the machine, and the text on its paper

// ---- the controller and what else a screen needs ----

bool Ui_Pressed( unsigned int button );		// in this frame; the D-pad's repeat. START, not asked for, opens the pause menu
void Ui_Stick( float *x, float *y );		// the C-stick, -1..1, right and down
bool Ui_Opened();							// the screen's first frame
bool Ui_ShowWorld();						// each frame, by a screen without UI_WORLD: the next one has the world above. Whether this one has it
bool Ui_LowerDue( bool moves );				// whether to run the lower screen's part: when it moves or is touched, else ten times a second
void Ui_Sound( const char *file );
void Ui_Command( const char *format, ... );	// to the console
const char *Ui_Local( const char *token );	// a text of the game's language files (#Token)
const char *Ui_Narrow( const wchar_t *text );	// a panel's text, one byte a character

// ---- for the client, through screens.cpp: gamepad (in_joystick.cpp) and view (view.cpp) ----

bool Ui_TakesPad();		// picks the screen: whether the controller is its own
void Ui_Pad( unsigned int buttons, float leftX, float leftY, float rightX, float rightY );
bool Ui_CoversWorld();
void Ui_Update();		// a frame
void Captions_Add( const char *text );	// captions.cpp
void Captions_Draw();
// Over the picture, low in the middle: its last line ends at bottom. Returns how tall it is; with a color of 0 it only measures.
int Captions_Text( int bottom, UiColor color, const char *text );
// Where text breaks into pages of three lines, after a sentence if one ends in the page's second half. Returns how many.
int Captions_Pages( const char *text, short *starts, int most );
void Captions_Under( int y );			// in this frame they stay below that
void Notices_Add( int r, int g, int b, const char *text );	// notices.cpp: a small message, in the old HUD's colour
void Notices_Drop( const char *text );	// NULL: all of them
void Notices_Draw();
void Reading_Sign( class KeyValues *data );	// reading.cpp: a sign opens, with its file
void Reading_Frame();
void Notices_Kinds();	// each frame: the file that says which the bar shows is read after the mod starts
void Notices_Under( int x, int y );		// in this frame they begin there
void FPS_Draw();		// fps.cpp

// The console's own 2D screens: which one is shown, how it is drawn and what the player does on it (ui.h).
#include "client.h"
#include "cbase.h"
#include "cdll_int.h"
#include "convar.h"
#include "hud_sprite.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialsystem.h"
#include <stdarg.h>
#include <vgui/ISurface.h>
#include <vgui/ILocalize.h>
#include "vgui_controls/Controls.h"
#include "VGuiMatSurface/IMatSystemSurface.h"
#include "vstdlib/gametext.h"
#include "vstdlib/strtools.h"
#include "tier0/vprof.h"
#include "oe_sys.h"
#include "ui.h"

extern IVEngineClient *engine;
extern IMatSystemSurface *g_pMatSystemSurface;
extern "C" void oe_touch_take( int on );	// n3ds/window.cpp: the touch screen neither points nor turns the view

extern const UiScreen g_UiLoading, g_UiMenu, g_UiCredits, g_UiComputer, g_UiReading, g_UiNewGame, g_UiSheet, g_UiQuestLog, g_UiInventory, g_UiAnswers, g_UiDialogue, g_UiHud;

// A screen not made yet: the old one, seen on the upper screen; the lower one moves its pointer.
static bool Panels_Open() { return true; }
static void Panels_Run()
{
	Ui_Lower();
	Ui_Ground();
	Ui_Text( UI_TEXT, 0, 112, UI_LOWER_WIDE, UI_DIM, "Touch to point, lift to click", UI_CENTER );
}
static const UiScreen s_Panels = { "panels", Panels_Open, Panels_Run, UI_PLAYS | UI_WORLD | UI_PANELS };

// One over another comes first
static const UiScreen *const s_Screens[] = { &g_UiLoading, &g_UiMenu, &g_UiCredits, &g_UiReading, &g_UiComputer, &g_UiNewGame, &g_UiSheet, &g_UiQuestLog, &g_UiInventory, &g_UiAnswers, &g_UiDialogue, &g_UiHud, &s_Panels };

static const UiScreen *s_pScreen;
static bool s_bOpened;		// it is its first frame

// ---- what a frame draws: kept, to be drawn and to be compared with what the lower screen shows ----

enum { DRAW_FILL, DRAW_TEXT, DRAW_PICTURE, DRAW_FRAME, DRAW_CLIP };
struct Draw
{
	unsigned char kind, font;
	unsigned short bytes;	// after this: the text, a DrawPicture or a DrawFrame
	short x, y, w, h;
	UiColor color;
};
struct DrawPicture
{
	int texture, bound;		// the slot of s_Textures and which of its bindings this is
	float u0, v0, u1, v1;
};
struct Rect
{
	int left, top, right, bottom;
};
struct DrawFrame
{
	int texture, bound;
	UiFrame frame;
	Rect clip;				// what of it is seen
};
struct DrawList
{
	int used;
	char data[16 * 1024];
};
static DrawList s_Lists[3];
static DrawList *s_pUpper = &s_Lists[0], *s_pLower = &s_Lists[1], *s_pShown = &s_Lists[2];
static DrawList *s_pList;	// what is being written
static Rect s_Clip;			// what a scroll area leaves in view, on the screen
static int s_nX, s_nY;		// where its content begins

static void Put( int kind, int font, int x, int y, int w, int h, UiColor color, const void *more = NULL, int bytes = 0 )
{
	int size = sizeof( Draw ) + ( ( bytes + 3 ) & ~3 );
	if ( s_pList->used + size > (int)sizeof( s_pList->data ) )
	{
		static bool s_bTold;
		if ( !s_bTold )
			Warning( "ui: %s draws too much\n", s_pScreen->name );
		s_bTold = true;
		return;
	}
	Draw *draw = (Draw *)( s_pList->data + s_pList->used );
	memset( draw, 0, size );
	draw->kind = kind;
	draw->font = font;
	draw->bytes = bytes;
	draw->x = x;
	draw->y = y;
	draw->w = w;
	draw->h = h;
	draw->color = color;
	if ( bytes )
		memcpy( draw + 1, more, bytes );
	s_pList->used += size;
}

static void Side( DrawList *list, int wide )
{
	s_pList = list;
	s_nX = s_nY = 0;
	Rect all = { 0, 0, wide, UI_TALL };
	s_Clip = all;
}

void Ui_Upper() { Side( s_pUpper, UI_UPPER_WIDE ); }
void Ui_Lower() { Side( s_pLower, UI_LOWER_WIDE ); }

void Ui_Fill( int x, int y, int w, int h, UiColor color )
{
	int left = max( x + s_nX, s_Clip.left ), top = max( y + s_nY, s_Clip.top );
	int right = min( x + s_nX + w, s_Clip.right ), bottom = min( y + s_nY + h, s_Clip.bottom );
	if ( left < right && top < bottom )
		Put( DRAW_FILL, 0, left, top, right - left, bottom - top, color );
}

void Ui_Border( int x, int y, int w, int h, UiColor color )
{
	Ui_Fill( x, y, w, 1, color );
	Ui_Fill( x, y + h - 1, w, 1, color );
	Ui_Fill( x, y + 1, 1, h - 2, color );
	Ui_Fill( x + w - 1, y + 1, 1, h - 2, color );
}

// ---- text, in the game's own bitmap fonts (materials/fonts) ----

// above, step: the empty rows over its letters, which are left out, and from a line to the next, where the font's own is too much
static const struct { const char *name; int tall, weight, above, step; float scale; } s_FontFiles[UI_FONTS] = {
	{ "Tahoma", 13, 0 }, { "Vamp_Dialog_Base", 15, 1000 }, { "Vamp_Ammo", 15, 900 }, { "Vamp_Dialog_Base", 16, 900 }, { "Vamp_Ammo", 18, 900 },
	{ "Vamp_MainFont", 21, 1000 }, { "Vamp_MainFont", 32, 1000 }, { "Vamp_Handwriting1", 23, 900 }, { "Vamp_LCD", 23, 900 },
	{ "Vamp_Dialog_Malkavian", 24, 900, 2, 22 }, { "Vamp_Dialog_Persuasion", 25, 900, 4, 22 }, { "Vamp_Dialog_Seduction", 33, 900, 4, 28 },
	{ "Vamp_Dialog_Intimidate", 15, 900, 2, 14 }, { "Vamp_Dialog_Domination", 27, 900, 6, 21 }, { "Vamp_Dialog_Dementation", 22, 900, 4, 19 },
	{ "Vamp_Dialog_Malkavian", 24, 900, 2, 18, 0.8f }, { "Vamp_Dialog_Persuasion", 25, 900, 3, 18, 0.8f }, { "Vamp_Dialog_Seduction", 33, 900, 3, 23, 0.8f },
	{ "Vamp_Dialog_Domination", 27, 900, 5, 17, 0.8f }, { "Vamp_Dialog_Base", 16, 900 } };
static struct Font
{
	vgui::HFont font;
	int tall;
	unsigned char wide[256];
} s_Fonts[UI_FONTS];

static const Font &GetFont( UiFont font )
{
	Font &f = s_Fonts[font];
	if ( !f.font )
	{
		vgui::ISurface *surface = vgui::surface();
		f.font = surface->CreateFont();
		vgui::surface017()->AddScaledGlyphSetToFont( f.font, s_FontFiles[font].name, s_FontFiles[font].tall, s_FontFiles[font].weight, 0, 0, 255, false, s_FontFiles[font].scale );
		f.tall = s_FontFiles[font].step ? s_FontFiles[font].step : surface->GetFontTall( f.font );
		for ( int i = ' ', a, b, c; i < 256; ++i )
		{
			surface->GetCharABCwide( f.font, i, a, b, c );	// GetCharacterWidth has none for 0x7f, the sign before a Discipline's answer
			f.wide[i] = a + b + c;
		}
	}
	return f;
}

int Ui_Tall( UiFont font ) { return GetFont( font ).tall; }

static int Wide( const Font &font, const char *text, int length )
{
	int wide = 0;
	for ( int i = 0; i < length; ++i )
		wide += font.wide[(unsigned char)text[i]];
	return wide;
}

int Ui_Wide( UiFont font, const char *text ) { return Wide( GetFont( font ), text, strlen( text ) ); }

static void PutText( UiFont font, int x, int y, UiColor color, const char *text, int length )
{
	x += s_nX;
	y += s_nY;
	int tall = Ui_Tall( font ) + 1;		// a letter may reach a pixel under its line
	if ( !length || y >= s_Clip.bottom || y + tall <= s_Clip.top || x >= s_Clip.right )
		return;
	bool cut = y < s_Clip.top || y + tall > s_Clip.bottom || x < s_Clip.left || x + Wide( GetFont( font ), text, length ) > s_Clip.right;
	if ( cut )
		Put( DRAW_CLIP, 0, s_Clip.left, s_Clip.top, s_Clip.right, s_Clip.bottom, 0 );
	Put( DRAW_TEXT, font, x, y - s_FontFiles[font].above, 0, 0, color, text, length );
	if ( cut )
		Put( DRAW_CLIP, 0, 0, 0, UI_UPPER_WIDE, UI_TALL, 0 );
}

int Ui_Text( UiFont font, int x, int y, int w, UiColor color, const char *text, UiAlign align )
{
	const Font &f = GetFont( font );
	int length = strlen( text ), wide = Wide( f, text, length );
	if ( w && wide > w )
	{
		char cut[256];
		int dots = 3 * f.wide['.'];
		length = min( length, (int)sizeof( cut ) - 4 );
		while ( length && ( wide = Wide( f, text, length ) ) + dots > w )
			--length;
		memcpy( cut, text, length );
		strcpy( cut + length, "..." );
		PutText( font, x, y, color, cut, length + 3 );
		return wide + dots;
	}
	PutText( font, w ? x + ( w - wide ) * align / 2 : x, y, color, text, length );
	return wide;
}

int Ui_Shaded( UiFont font, int x, int y, int w, UiColor color, const char *text, UiAlign align )
{
	Ui_Text( font, x + 1, y + 1, w, color & UI_RGB( 0, 0, 0 ), text, align );	// as faded as the text
	return Ui_Text( font, x, y, w, color, text, align );
}

// The line that text begins with, at most w pixels wide: its length, and where the next one begins (NULL: nowhere)
static int Line( const Font &font, const char *text, int w, const char **next )
{
	const char *space = NULL, *p = text;
	int wide = 0;
	for ( ; *p && *p != '\n'; ++p )
	{
		if ( *p == ' ' && p[1] != '.' )		// ". . ." stays on its line
			space = p;
		wide += font.wide[(unsigned char)*p];
		if ( wide > w && p > text && *p != ' ' )	// a space may hang over: one at the text's end is no line
		{
			const char *end = space ? space : p;
			*next = space ? space + 1 : p;
			return end - text;
		}
	}
	*next = *p ? p + 1 : NULL;
	return p - text;
}

int Ui_Lines( UiFont font, int x, int y, int w, UiColor color, const char *text, UiAlign align )
{
	const Font &f = GetFont( font );
	int top = y;
	while ( text )
	{
		const char *next;
		int length = Line( f, text, w, &next );
		while ( length && text[length - 1] == '\r' )
			--length;
		if ( color )
			PutText( font, x + ( w - Wide( f, text, length ) ) * align / 2, y, color, text, length );
		y += f.tall;
		text = next;
	}
	return y - top;
}

const char *Ui_Narrow( const wchar_t *text )
{
	static char s_buffers[4][1024];
	static int s_nNext;
	char *out = s_buffers[s_nNext++ & 3], *p = out;
	for ( ; text && *text && p < out + 1023; ++text )
	{
		int byte = *text > 0x7f ? Q_UnicodeCharToText( *text ) : *text;
		*p++ = byte < 0 ? '?' : byte;
	}
	*p = 0;
	return out;
}

const char *Ui_Local( const char *token )
{
	const wchar_t *text = vgui::localize()->Find( token );
	return text ? Ui_Narrow( text ) : token;
}

// ---- pictures ----

enum { TEXTURES = 96 };
static struct
{
	char name[96];
	unsigned int hash;
	int id, bound, used;
} s_Textures[TEXTURES];
static int s_nFrame;

static int Texture( const char *name )
{
	unsigned int hash = 0;
	for ( const char *c = name; *c; ++c )
		hash = hash * 31 + *c;
	int oldest = 0;
	for ( int i = 0; i < TEXTURES; ++i )
	{
		if ( s_Textures[i].hash == hash && !strcmp( s_Textures[i].name, name ) )
		{
			s_Textures[i].used = s_nFrame;
			return i;
		}
		if ( s_Textures[i].used < s_Textures[oldest].used )
			oldest = i;
	}
	if ( !s_Textures[oldest].id )
		s_Textures[oldest].id = vgui::surface()->CreateNewTextureID();
	Q_strncpy( s_Textures[oldest].name, name, sizeof( s_Textures[oldest].name ) );
	s_Textures[oldest].hash = hash;
	vgui::surface()->DrawSetTextureFile( s_Textures[oldest].id, name, false );
	// the game draws some without a colour, and an opaque one where the world's depth lets it
	bool found;
	IMaterial *material = materials->FindMaterial( name, &found );
	material->SetMaterialVarFlag( MATERIAL_VAR_VERTEXCOLOR, true );
	material->SetMaterialVarFlag( MATERIAL_VAR_VERTEXALPHA, true );
	material->SetMaterialVarFlag( MATERIAL_VAR_IGNOREZ, true );
	++s_Textures[oldest].bound;
	s_Textures[oldest].used = s_nFrame;
	return oldest;
}

void Ui_Picture( const char *material, int x, int y, int w, int h, UiColor color, float u0, float v0, float u1, float v1 )
{
	x += s_nX;
	y += s_nY;
	int left = max( x, s_Clip.left ), top = max( y, s_Clip.top );
	int right = min( x + w, s_Clip.right ), bottom = min( y + h, s_Clip.bottom );
	if ( left >= right || top >= bottom )
		return;
	DrawPicture picture;
	picture.texture = Texture( material );
	picture.bound = s_Textures[picture.texture].bound;
	picture.u0 = u0 + ( u1 - u0 ) * ( left - x ) / w;
	picture.v0 = v0 + ( v1 - v0 ) * ( top - y ) / h;
	picture.u1 = u0 + ( u1 - u0 ) * ( right - x ) / w;
	picture.v1 = v0 + ( v1 - v0 ) * ( bottom - y ) / h;
	Put( DRAW_PICTURE, 0, left, top, right - left, bottom - top, color, &picture, sizeof( picture ) );
}

void Ui_Sprite( CHUDSprite *sprite, int x, int y, int w, int h, UiColor color )
{
	if ( !sprite || !sprite->hasValidMaterial() )
		return;
	float u0, u1, v0, v1;
	int wide = sprite->m_width, tall = sprite->m_height;
	sprite->AdjustSubRect( &u0, &u1, &v0, &v1, &wide, &tall, NULL );
	Ui_Picture( sprite->materialName(), x, y, w, h, color, u0, v0, u1, v1 );
}

void Ui_Frame( const UiFrame &frame, int x, int y, int w, int h, UiColor color )
{
	x += s_nX;
	y += s_nY;
	if ( x >= s_Clip.right || x + w <= s_Clip.left || y >= s_Clip.bottom || y + h <= s_Clip.top )
		return;
	if ( !frame.times )
	{
		Ui_Frame( g_UiPanel, x - s_nX, y - s_nY, w, h, color );
		x += 2;
		y += 2;
		w -= 4;
		h -= 4;
	}
	int texture = Texture( frame.material );
	DrawFrame more = { texture, s_Textures[texture].bound, frame, s_Clip };
	Put( DRAW_FRAME, 0, x, y, w, h, color, &more, sizeof( more ) );
}

void Ui_Ground()
{
	int wide = s_pList == s_pUpper ? UI_UPPER_WIDE : UI_LOWER_WIDE;
	const char *scrolls = "interface/pop_ups/pop_up_1";
	const UiColor faint = UI_RGBA( 255, 255, 255, 110 );
	Ui_Picture( "interface/charactermaintenance/background", 0, 0, wide, UI_TALL, UI_RGB( 34, 30, 30 ) );
	Ui_Picture( scrolls, 0, 0, 120, 42, faint, 0, 0, 120 / 256.0f, 42 / 256.0f );
	Ui_Picture( scrolls, wide - 120, UI_TALL - 42, 120, 42, faint, 120 / 256.0f, 42 / 256.0f, 0, 0 );
}

int Ui_Heading( int x, int y, int w, const char *text )
{
	static const UiFrame s_Divider = { "interface/charactermaintenance/cm_divider", 256, 16, 6, 5, 246, 8, 12, 1 };
	int line = min( w, 246 );
	Ui_Shaded( UI_HEAD, x, y, w, UI_GOLD, text, UI_CENTER );
	Ui_Frame( s_Divider, x + ( w - line ) / 2, y + 20, line, 8 );
	return 30;
}

// ---- to the GPU ----

static void ShowFrame( const Draw &draw, const DrawFrame &more )
{
	const UiFrame &frame = more.frame;
	const Rect &clip = more.clip;
	int side = min( (int)frame.corner, draw.w / 2 ), end = min( (int)frame.corner, draw.h / 2 );
	const int x[4] = { draw.x, draw.x + side, draw.x + draw.w - side, draw.x + draw.w }, y[4] = { draw.y, draw.y + end, draw.y + draw.h - end, draw.y + draw.h };
	const int u[4] = { frame.x, frame.x + side, frame.x + frame.w - side, frame.x + frame.w }, v[4] = { frame.y, frame.y + end, frame.y + frame.h - end, frame.y + frame.h };
	float quads[2 * 9][8];
	int count = 0;
	for ( int i = 0; i < 9; ++i )
	{
		int col = i % 3, row = i / 3;
		if ( !frame.times && ( col == 1 || row == 1 ) )
			continue;
		int left = max( x[col], clip.left ), right = min( x[col + 1], clip.right ), top = max( y[row], clip.top ), bottom = min( y[row + 1], clip.bottom );
		if ( left >= right || top >= bottom )
			continue;
		// an edge longer than its place is cut, not squeezed: a smaller copy of the picture has other colours at its rim
		float across = min( (float)( u[col + 1] - u[col] ) / ( x[col + 1] - x[col] ), 1.0f );
		float down = min( (float)( v[row + 1] - v[row] ) / ( y[row + 1] - y[row] ), 1.0f );
		float *q = quads[count++];
		q[0] = left;
		q[1] = top;
		q[2] = right;
		q[3] = bottom;
		q[4] = ( u[col] + ( left - x[col] ) * across ) / frame.wide;
		q[5] = ( v[row] + ( top - y[row] ) * down ) / frame.tall;
		q[6] = ( u[col] + ( right - x[col] ) * across ) / frame.wide;
		q[7] = ( v[row] + ( bottom - y[row] ) * down ) / frame.tall;
	}
	if ( frame.times > 1 )
		memcpy( quads[count], quads[0], count * sizeof( quads[0] ) );
	g_pMatSystemSurface->DrawScreenQuads( quads[0], frame.times > 1 ? 2 * count : count );
}

static void Show( const DrawList &list, bool lower )
{
	vgui::ISurface *surface = vgui::surface();
	g_pMatSystemSurface->StartScreen( lower );
	for ( int at = 0; at < list.used; )
	{
		const Draw &draw = *(const Draw *)( list.data + at );
		at += sizeof( Draw ) + ( ( draw.bytes + 3 ) & ~3 );
		int a = draw.color >> 24, r = draw.color >> 16 & 255, g = draw.color >> 8 & 255, b = draw.color & 255;
		switch ( draw.kind )
		{
		case DRAW_FILL:
			surface->DrawSetColor( r, g, b, a );
			surface->DrawFilledRect( draw.x, draw.y, draw.x + draw.w, draw.y + draw.h );
			break;
		case DRAW_TEXT:
			{
				wchar_t text[256];
				const unsigned char *from = (const unsigned char *)( &draw + 1 );	// the surface takes a byte for its own glyph
				int length = 0;
				for ( int i = 0; i < (int)draw.bytes && length < 256; ++i )
					if ( from[i] >= ' ' )	// it moves on for a tab, which GetFont has no width for
						text[length++] = from[i];
				surface->DrawSetTextFont( s_Fonts[draw.font].font );
				surface->DrawSetTextColor( r, g, b, a );
				surface->DrawSetTextPos( draw.x, draw.y );
				g_pMatSystemSurface->SetTextEdge( draw.font == UI_SUBTITLE );
				surface->DrawPrintText( text, length );
				g_pMatSystemSurface->SetTextEdge( false );
			}
			break;
		case DRAW_PICTURE:
			{
				const DrawPicture &picture = *(const DrawPicture *)( &draw + 1 );
				const float quad[8] = { (float)draw.x, (float)draw.y, (float)( draw.x + draw.w ), (float)( draw.y + draw.h ), picture.u0, picture.v0, picture.u1, picture.v1 };
				surface->DrawSetTexture( s_Textures[picture.texture].id );
				surface->DrawSetColor( r, g, b, a );
				g_pMatSystemSurface->DrawScreenQuads( quad, 1 );
			}
			break;
		case DRAW_FRAME:
			{
				const DrawFrame &more = *(const DrawFrame *)( &draw + 1 );
				surface->DrawSetTexture( s_Textures[more.texture].id );
				surface->DrawSetColor( r, g, more.frame.times ? b : b * 2 / 5, a );	// what a corner has of the purple line becomes copper
				ShowFrame( draw, more );
			}
			break;
		case DRAW_CLIP:
			g_pMatSystemSurface->SetScreenClip( draw.x, draw.y, draw.w, draw.h );
			break;
		}
	}
	g_pMatSystemSurface->FinishScreen();
}

// ---- the touch screen and the controller ----

static struct
{
	bool down, pressed, released;
	bool moved;		// it drags, or began on another screen: it chooses nothing
	bool stays, held;	// for half a second, and it came to that in this frame
	int x, y, startX, startY, lastY;
	double since;
} s_Touch;
enum { DRAG = 7 };	// pixels from where it began

static unsigned int s_nHeld, s_nPressed;	// the buttons: pressed since the last frame
static unsigned int s_nIgnored;				// held since before the screen opened
static unsigned int s_nAsked;				// what this frame's run() asked for
static double s_flRepeat;
static float s_flStickX, s_flStick;			// the C-stick, right and up
static bool s_bPad;							// the buttons were used last: the part they are on is shown
static float s_flSeconds;					// since the last frame

struct Spot
{
	int id;
	Rect at;
	bool touchOnly;
};
enum { SPOTS = 128 };
static Spot s_Spots[SPOTS];
static int s_nSpots;
static int s_nFocus = -1;
static Rect s_Focus;		// where it was
static bool s_bFocusSeen;	// it is still on the screen
static bool s_bFollow;		// it moved: its scroll area shows it
static UiScroll *s_pScroll, *s_pDragged;
static bool s_bUpperScrolls;
static bool s_bLowerStays;	// this frame's run() leaves the lower screen as it is

const unsigned int DPAD = GAMEPAD_DPAD_UP | GAMEPAD_DPAD_DOWN | GAMEPAD_DPAD_LEFT | GAMEPAD_DPAD_RIGHT;

static bool In( const Rect &rect, int x, int y ) { return x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom; }

static void Pick()
{
	const UiScreen *screen = NULL;
	for ( int i = 0; !screen; ++i )
		if ( s_Screens[i]->open() )
			screen = s_Screens[i];
	if ( screen == s_pScreen )
		return;
	s_pScreen = screen;
	s_bOpened = true;
	s_nFocus = -1;
	memset( &s_Focus, 0, sizeof( s_Focus ) );	// it begins at its first part
	s_nSpots = 0;
	s_nHeld = s_nPressed = 0;
	s_nIgnored = ~0u;
	s_Touch.moved = true;
	s_bPad |= Plat_FloatTime() - s_Touch.since > 2;	// the stylus is not in use: the part that A takes is shown
	s_pDragged = NULL;
	g_pMatSystemSurface->HidePanels( !( screen->flags & UI_PANELS ) );
}

bool Ui_TakesPad()
{
	if ( !vgui::surface() || !g_pMatSystemSurface )
		return false;
	Pick();
	return !( s_pScreen->flags & UI_PLAYS );
}

static int s_nWorldAsked;	// the frame of the last Ui_ShowWorld

bool Ui_ShowWorld()
{
	bool shown = s_nWorldAsked == s_nFrame - 1;
	s_nWorldAsked = s_nFrame;
	return shown;
}

bool Ui_CoversWorld() { return !s_pScreen || ( !( s_pScreen->flags & UI_WORLD ) && s_nWorldAsked != s_nFrame ); }

void Ui_Pad( unsigned int buttons, float leftX, float leftY, float rightX, float rightY )
{
	// the circle pad is the D-pad too; a little less holds it than pushes it
	float need = s_nHeld & DPAD ? 0.4f : 0.6f;
	if ( fabs( leftX ) > need && fabs( leftX ) > fabs( leftY ) )
		buttons |= leftX > 0 ? GAMEPAD_DPAD_RIGHT : GAMEPAD_DPAD_LEFT;
	else if ( fabs( leftY ) > need )
		buttons |= leftY > 0 ? GAMEPAD_DPAD_UP : GAMEPAD_DPAD_DOWN;
	s_nIgnored &= buttons;
	buttons &= ~s_nIgnored;
	double now = Plat_FloatTime();
	unsigned int pressed = buttons & ~s_nHeld;
	if ( pressed & DPAD )
		s_flRepeat = now + 0.35;
	else if ( ( buttons & DPAD ) && now >= s_flRepeat )
	{
		pressed |= buttons & DPAD;
		s_flRepeat = now + 0.09;
	}
	s_nHeld = buttons;
	s_nPressed |= pressed;
	s_bPad |= pressed != 0;
	s_flStickX = rightX;
	s_flStick = rightY;
}

static void ReadTouch()
{
	int x, y;
	bool down = oe_touch_read( &x, &y ) != 0;
	s_Touch.pressed = down && !s_Touch.down;
	s_Touch.released = !down && s_Touch.down;
	s_Touch.down = down;
	s_Touch.lastY = s_Touch.y;
	if ( down )
	{
		s_Touch.x = x;
		s_Touch.y = y;
	}
	bool plays = ( s_pScreen->flags & UI_PLAYS ) != 0;
	if ( s_Touch.pressed )
	{
		s_Touch.startX = x;
		s_Touch.startY = s_Touch.lastY = y;
		s_Touch.since = Plat_FloatTime();
		s_Touch.moved = plays;	// turns the view, unless it is on a part
		for ( int i = 0; i < s_nSpots; ++i )
			s_Touch.moved &= !In( s_Spots[i].at, x, y );
		s_pDragged = NULL;
		s_bPad = false;
	}
	else if ( plays && down && !s_Touch.moved )
		s_Touch.moved = abs( x - s_Touch.startX ) > DRAG || abs( y - s_Touch.startY ) > DRAG;
	bool stays = down && Plat_FloatTime() - s_Touch.since > 0.5;
	s_Touch.held = stays && !s_Touch.stays;
	s_Touch.stays = stays;
	oe_touch_take( !plays || ( down && !s_Touch.moved ) );
}

// The D-pad's step: to the nearest part that way
static void Navigate( int dx, int dy )
{
	int best = -1, bestScore = 0;
	for ( int i = 0; i < s_nSpots; ++i )
	{
		const Rect &to = s_Spots[i].at, &from = s_Focus;
		if ( s_Spots[i].touchOnly || s_Spots[i].id == s_nFocus )
			continue;
		int x = to.left + to.right - from.left - from.right, y = to.top + to.bottom - from.top - from.bottom;	// twice the centres'
		if ( dx ? x * dx <= 0 : y * dy <= 0 )
			continue;
		int along = dx > 0 ? to.left - from.right : dx < 0 ? from.left - to.right : dy > 0 ? to.top - from.bottom : from.top - to.bottom;
		int beside = dx ? max( to.top - from.bottom, from.top - to.bottom ) : max( to.left - from.right, from.left - to.right );
		if ( along < ( dx ? from.left - from.right : from.top - from.bottom ) / 2 )	// beside it, a little further on
			continue;
		int score = max( along, 0 ) + 3 * max( beside, 0 ) + abs( dx ? y : x ) / 8;
		if ( ( best < 0 || score < bestScore ) && ( !dx || beside < 0 ) )	// left and right stay in the row
		{
			best = i;
			bestScore = score;
		}
	}
	if ( best >= 0 )
		Ui_SetFocus( s_Spots[best].id );
}

bool Ui_Pressed( unsigned int button )
{
	s_nAsked |= button;
	return ( s_nPressed & button ) != 0;
}

void Ui_Stick( float *x, float *y )
{
	*x = s_flStickX;
	*y = -s_flStick;
}

bool Ui_Opened() { return s_bOpened; }

bool Ui_LowerDue( bool moves )
{
	static double s_flRun;
	double now = Plat_FloatTime();
	s_bLowerStays = !moves && !s_bOpened && !s_Touch.down && !s_Touch.released && now - s_flRun < 0.1;
	if ( !s_bLowerStays )
		s_flRun = now;
	return !s_bLowerStays;
}

int Ui_Focus() { return s_nFocus; }

void Ui_SetFocus( int id )
{
	s_nFocus = id;
	s_bFollow = true;
}

// ---- parts ----

int Ui_Spot( int id, int x, int y, int w, int h, bool touchOnly )
{
	Rect at = { x + s_nX, y + s_nY, x + s_nX + w, y + s_nY + h };
	if ( s_nSpots < SPOTS )
	{
		Spot spot = { id, at, touchOnly };
		s_Spots[s_nSpots++] = spot;
	}
	int state = 0;
	bool plays = ( s_pScreen->flags & UI_PLAYS ) != 0;
	if ( id == s_nFocus && !touchOnly && !plays )
	{
		s_bFocusSeen = true;
		s_Focus = at;
		if ( s_bFollow && s_pScroll )
			s_pScroll->at += at.top < s_Clip.top ? at.top - s_Clip.top : at.bottom > s_Clip.bottom ? at.bottom - s_Clip.bottom : 0;
		if ( s_bPad )
			state |= UI_FOCUS;
		if ( s_nPressed & GAMEPAD_A )
			state |= UI_CHOSEN;
	}
	at.left = max( at.left, s_Clip.left );
	at.top = max( at.top, s_Clip.top );
	at.right = min( at.right, s_Clip.right );
	at.bottom = min( at.bottom, s_Clip.bottom );
	if ( !s_Touch.moved && In( at, s_Touch.startX, s_Touch.startY ) && In( at, s_Touch.x, s_Touch.y ) )
	{
		if ( s_Touch.pressed && !touchOnly )
		{
			s_nFocus = id;
			s_bFocusSeen = true;	// the old one may come only after it
		}
		if ( s_Touch.down )
			state |= UI_DOWN;
		if ( s_Touch.held )
			state |= UI_HELD;
		if ( s_Touch.released )
			state |= UI_CHOSEN;
	}
	return state;
}

const UiFrame g_UiPanel = { "interface/charactermaintenance/buttonmid", 256, 128, 61, 33, 132, 66, 12, 1 };
const UiFrame g_UiWindow = { "hud/hotkeywindow", 256, 256, 2, 2, 250, 251, 16, 0 };	// its lines are purple in the file's smaller copies
const UiFrame g_UiCell = { "hud/itemframe", 128, 64, 1, 1, 97, 61, 20, 2 };
const UiFrame g_UiCellOn = { "hud/itemframe_active", 128, 64, 1, 1, 97, 61, 20, 2 };
static const UiFrame s_FocusFrame = { "hud/selectionframe", 256, 256, 0, 55, 191, 127, 12, 1 };
static const UiFrame s_Ring = { "interface/charactermaintenance/cm_bubble_empty", 16, 16, 2, 2, 13, 12, 6, 1 };

static UiLook s_Look;		// Ui_Skin's; NULL: the game's art
static UiFont s_Letters;
static UiColor s_Ink;

void Ui_Skin( UiLook look, UiFont letters )
{
	s_Look = look;
	s_Letters = letters;
}

UiColor Ui_Ink() { return s_Ink; }

static void Letters( int x, int y, int w, UiColor color, const char *text, UiAlign align = UI_LEFT )
{
	if ( s_Look )
		Ui_Text( s_Letters, x, y, w, color, text, align );
	else
		Ui_Shaded( s_Letters, x, y, w, color, text, align );
}

// What a part stands on. Returns the colour of its letters.
static UiColor Ground( int state, int x, int y, int w, int h, bool enabled, bool framed = true )
{
	if ( !enabled )
		state &= UI_FOCUS;
	if ( s_Look )
		return s_Ink = s_Look( state, x, y, w, h, enabled );
	s_Ink = !enabled ? UI_RGB( 120, 108, 92 ) : state & ( UI_FOCUS | UI_DOWN ) ? UI_RGB( 255, 236, 200 ) : UI_INK;
	if ( state & ( UI_FOCUS | UI_DOWN ) )
	{
		Ui_Fill( x + 1, y + 1, w - 2, h - 2, state & UI_DOWN ? UI_RGB( 126, 24, 12 ) : state & UI_MARKED ? UI_RGB( 92, 16, 10 ) : UI_RGB( 64, 12, 8 ) );
		Ui_Frame( s_FocusFrame, x, y, w, h );
		return s_Ink;
	}
	if ( framed )
		Ui_Frame( g_UiPanel, x, y, w, h );
	if ( state & UI_MARKED )
		Ui_Fill( x + 2, y + 2, w - 4, h - 4, UI_RGBA( 120, 20, 10, 100 ) );
	return s_Ink;
}

UiColor Ui_Plate( int state, int x, int y, int w, int h ) { return Ground( state, x, y, w, h, true, false ); }

bool Ui_Button( int id, int x, int y, int w, int h, const char *text, bool enabled )
{
	int state = Ui_Spot( id, x, y, w, h );
	UiColor color = Ground( state, x, y, w, h, enabled );
	Letters( x + 4, y + ( h - Ui_Tall( s_Letters ) ) / 2, w - 8, color, text, UI_CENTER );
	return enabled && ( state & UI_CHOSEN );
}

// Only the open one has a frame and the heavy letters: the quest log's four areas leave no room for more
static int TabWide( const char *name, bool open ) { return open ? Ui_Wide( UI_BOLD, name ) + 6 : Ui_Wide( UI_SMALL, name ); }

int Ui_Tabs( int id, const char *const *names, int count, int open )
{
	enum { SIGN = 24, H = UI_TOUCH + 2 };	// L's and R's, at the ends
	int step = Ui_Pressed( GAMEPAD_RIGHT_SHOULDER ) - Ui_Pressed( GAMEPAD_LEFT_SHOULDER ), turned = ( open + step + count ) % count;
	Ui_Key( GAMEPAD_LEFT_SHOULDER, 4, 7 );
	Ui_Key( GAMEPAD_RIGHT_SHOULDER, UI_LOWER_WIDE - 22, 7 );
	int left = UI_LOWER_WIDE - 2 * SIGN, words = SIGN;		// what the names leave, shared among the tabs
	for ( int i = 0; i < count; ++i )
		left -= TabWide( names[i], i == open );
	for ( int i = 0, x = SIGN; i < count; ++i )
	{
		UiFont font = i == open ? UI_BOLD : UI_SMALL;
		words += TabWide( names[i], i == open );
		int next = words + left * ( i + 1 ) / count, w = next - x, state = Ui_Spot( id + i, x, 0, w, H, true );
		if ( state & UI_CHOSEN )
			turned = i;
		Ground( i == open ? state | UI_MARKED : state, x, 0, w, H, true, i == open );
		Ui_Shaded( font, x, ( H - Ui_Tall( font ) ) / 2, w, i == open ? UI_GOLD : state & UI_DOWN ? UI_INK : UI_DIM, names[i], UI_CENTER );
		x = next;
	}
	return turned;
}

static const struct { unsigned int button; const char *name; } s_Buttons[] = {
	{ GAMEPAD_A, "A" }, { GAMEPAD_B, "B" }, { GAMEPAD_X, "X" }, { GAMEPAD_Y, "Y" }, { GAMEPAD_LEFT_SHOULDER, "L" },
	{ GAMEPAD_RIGHT_SHOULDER, "R" }, { GAMEPAD_LEFT_TRIGGER, "ZL" }, { GAMEPAD_RIGHT_TRIGGER, "ZR" }, { GAMEPAD_START, "START" },
	{ GAMEPAD_BACK, "SELECT" } };
static int s_nActionX;	// where the next one goes

static const char *KeyName( unsigned int button, int *wide )
{
	const char *name = "";
	for ( int i = 0; i < ARRAYSIZE( s_Buttons ); ++i )
		if ( s_Buttons[i].button == button )
			name = s_Buttons[i].name;
	*wide = max( Ui_Wide( s_Letters, name ) + 8, 18 );
	return name;
}

int Ui_Key( unsigned int button, int x, int y, bool enabled )
{
	int w;
	const char *name = KeyName( button, &w );
	if ( s_Look )
		Ui_Fill( x, y, w, 18, s_Ink );
	else
	{
		Ui_Fill( x + 2, y + 2, w - 4, 14, enabled ? UI_RGB( 70, 12, 8 ) : UI_RGB( 26, 14, 12 ) );
		Ui_Frame( s_Ring, x, y, w, 18, enabled ? UI_RGB( 255, 255, 255 ) : UI_RGB( 90, 80, 80 ) );
	}
	Letters( x, y + ( 18 - Ui_Tall( s_Letters ) ) / 2, w, s_Look ? UI_BACK : enabled ? UI_INK : UI_RGB( 120, 108, 92 ), name, UI_CENTER );
	return w;
}

bool Ui_Action( unsigned int button, const char *text, bool enabled )
{
	int key, x = s_nActionX;
	KeyName( button, &key );
	int w = key + Ui_Wide( s_Letters, text ) + 15;
	s_nActionX += w + 2;
	int state = Ui_Spot( 0x10000 | button, x, UI_FOOTER, w, UI_TOUCH, true );
	UiColor color = Ground( state, x, UI_FOOTER, w, UI_TOUCH, enabled, false );
	Ui_Key( button, x + 5, UI_FOOTER + 5, enabled );
	Letters( x + key + 9, UI_FOOTER + ( UI_TOUCH - Ui_Tall( s_Letters ) ) / 2, 0, color, text );
	bool pressed = Ui_Pressed( button );
	return enabled && ( pressed || ( state & UI_CHOSEN ) );
}

void Ui_Bar( int x, int y, int w, int h, float full, UiColor color )
{
	full = clamp( full, 0.0f, 1.0f );
	if ( s_Look )
	{
		color = s_Look( 0, 0, 0, 0, 0, true );
		Ui_Border( x, y, w, h, color );
		Ui_Fill( x + 2, y + 2, (int)( ( w - 4 ) * full + 0.5f ), h - 4, color );
		return;
	}
	// 256x32, the tube at 17,4 in it: 221x22, its ends 22 wide and the liquid from 21 in, 9 to 18 down
	const char *empty = "hud/bloodbar_empty";
	const UiColor plain = UI_RGB( 255, 255, 255 );
	const float top = 4 / 32.0f, bottom = 26 / 32.0f;
	int in = h * 21 / 22, wet = (int)( ( w - 2 * in ) * full + 0.5f );
	if ( color != UI_BLOOD )
		Ui_Fill( x + in, y + h * 9 / 22, wet, h * 9 / 22, color );
	Ui_Picture( empty, x, y, h, h, plain, 17 / 256.0f, top, 39 / 256.0f, bottom );
	Ui_Picture( empty, x + h, y, w - 2 * h, h, plain, 39 / 256.0f, top, 216 / 256.0f, bottom );
	Ui_Picture( empty, x + w - h, y, h, h, plain, 216 / 256.0f, top, 238 / 256.0f, bottom );
	if ( color == UI_BLOOD )
		Ui_Picture( "hud/bloodbar_full", x + in, y, wet, h, plain, 38 / 256.0f, top, ( 38 + 179 * full ) / 256.0f, bottom );
}

static struct { int x, y, w, h; } s_Area;

int Ui_Inside( int w ) { return w - 7; }

void Ui_ScrollBegin( UiScroll *scroll, int x, int y, int w, int h )
{
	Rect at = { x, y, x + w, y + h };
	bool upper = s_pList == s_pUpper;
	s_pScroll = scroll;
	s_Area.x = x;
	s_Area.y = y;
	s_Area.w = w;
	s_Area.h = scroll->view = h;
	if ( !upper && s_Touch.down && In( at, s_Touch.startX, s_Touch.startY ) )
	{
		if ( !s_Touch.moved && scroll->tall > h && abs( s_Touch.y - s_Touch.startY ) > max( (int)DRAG, abs( s_Touch.x - s_Touch.startX ) ) )
		{
			s_Touch.moved = true;
			s_pDragged = scroll;
		}
		if ( s_pDragged == scroll )
			scroll->at -= s_Touch.y - s_Touch.lastY;
	}
	if ( upper || !s_bUpperScrolls )
		scroll->at -= s_flStick * s_flSeconds * 400;
	s_bUpperScrolls |= upper;
	scroll->at = clamp( scroll->at, 0.0f, (float)max( scroll->tall - h, 0 ) );
	s_Clip = at;
	s_nX = x;
	s_nY = y - (int)scroll->at;
}

void Ui_ScrollEnd( int tall )
{
	UiScroll *scroll = s_pScroll;
	scroll->tall = tall;
	s_pScroll = NULL;
	Side( s_pList, s_pList == s_pUpper ? UI_UPPER_WIDE : UI_LOWER_WIDE );
	if ( tall <= s_Area.h )
		return;
	int bar = max( s_Area.h * s_Area.h / tall, 12 ), x = s_Area.x + s_Area.w - 5;
	int y = s_Area.y + (int)( ( s_Area.h - bar ) * scroll->at / ( tall - s_Area.h ) );
	if ( s_Look )
	{
		UiColor color = s_Look( 0, 0, 0, 0, 0, true );
		Ui_Fill( x + 2, s_Area.y, 1, s_Area.h, color );
		Ui_Fill( x, y, 5, bar, color );
		return;
	}
	// as the game's sliders, a bead on a thread, which is bright where the view is
	Ui_Fill( x, s_Area.y, 1, s_Area.h, UI_EDGE );
	Ui_Fill( x, y, 1, bar, UI_GOLD );
	Ui_Picture( "interface/charactermaintenance/cm_bubble_filled", x - 4, y + bar / 2 - 4, 9, 9, UI_RGB( 255, 255, 255 ), 2 / 16.0f, 2 / 16.0f, 15 / 16.0f, 14 / 16.0f );
}

void Ui_Sound( const char *file ) { vgui::surface()->PlaySound( file ); }

void Ui_Command( const char *format, ... )
{
	char command[256];
	va_list args;
	va_start( args, format );
	Q_vsnprintf( command, sizeof( command ), format, args );
	va_end( args );
	engine->ClientCmd( command );
}

// ---- a frame ----

static struct { int frames, lower; unsigned long long run, drawUpper, drawLower; } s_Cost;	// since the last ui_report

void Ui_Update()
{
	VPROF( "Ui_Update" );
	static double s_flLast, s_flLowerDrawn;
	if ( !vgui::surface() || !g_pMatSystemSurface )
		return;
	Reading_Frame();
	Pick();
	Notices_Kinds();
	double now = Plat_FloatTime();
	bool back = now - s_flLast > 0.5;	// from the HOME menu, the lid or a loading
	s_flSeconds = clamp( (float)( now - s_flLast ), 0.0f, 0.1f );
	s_flLast = now;
	++s_nFrame;

	unsigned long long start = oe_ticks();
	ReadTouch();
	if ( !( s_pScreen->flags & UI_PLAYS ) )
		Navigate( Ui_Pressed( GAMEPAD_DPAD_RIGHT ) - Ui_Pressed( GAMEPAD_DPAD_LEFT ), Ui_Pressed( GAMEPAD_DPAD_DOWN ) - Ui_Pressed( GAMEPAD_DPAD_UP ) );
	s_pUpper->used = s_pLower->used = 0;
	int spots = s_nSpots;
	s_bLowerStays = false;
	s_nSpots = s_nActionX = 0;
	s_nAsked = 0;
	s_bFocusSeen = false;
	bool followed = s_bFollow;
	Ui_Skin( NULL, UI_BOLD );
	Ui_Upper();
	s_pScreen->run();
	if ( s_pScreen->flags & UI_WORLD )
	{
		Ui_Upper();
		Notices_Draw();
		Captions_Draw();
		FPS_Draw();
	}
	if ( s_bLowerStays )
		s_nSpots = spots;
	s_bFollow &= !followed;
	s_bOpened = false;
	if ( ( s_nPressed & ~s_nAsked & GAMEPAD_START ) && engine->IsInGame() )
		Ui_Command( "togglemainmenu" );
	s_nPressed = 0;
	if ( !s_bFocusSeen )	// gone, or none yet: the one nearest to where it was, at first the first
	{
		s_nFocus = -1;
		int nearest = 0;
		for ( int i = 0; i < s_nSpots; ++i )
		{
			const Rect &at = s_Spots[i].at;
			int away = abs( at.left - s_Focus.left ) + abs( at.top - s_Focus.top );
			if ( !s_Spots[i].touchOnly && ( s_nFocus < 0 || away < nearest ) )
			{
				nearest = away;
				Ui_SetFocus( s_Spots[i].id );
			}
		}
	}

	unsigned long long ran = oe_ticks();
	if ( s_pUpper->used )
	Show( *s_pUpper, false );
	unsigned long long drawn = oe_ticks();
	s_Cost.run += ran - start;
	s_Cost.drawUpper += drawn - ran;
	++s_Cost.frames;
	// the lower screen keeps its picture; drawn anyway after a pause, for what may have painted over it (the HOME menu),
	// and every 10 s: its 130 draws once a second were a longer frame once a second
	if ( !s_bLowerStays && ( s_pLower->used != s_pShown->used || memcmp( s_pLower->data, s_pShown->data, s_pLower->used ) || back || now - s_flLowerDrawn > 10.0 ) )
	{
		Show( *s_pLower, true );
		DrawList *shown = s_pShown;
		s_pShown = s_pLower;
		s_pLower = shown;
		s_flLowerDrawn = now;
		++s_Cost.lower;
		s_Cost.drawLower += oe_ticks() - drawn;
	}
}

// ui_report: "UiReport <screen> focus <part> spots <parts> frames <since the last report> run <us a frame> upper <us a
// frame> lower <times drawn> <us each>"
static void Report()
{
	int frames = max( s_Cost.frames, 1 ), lower = max( s_Cost.lower, 1 );
	const float us = 1000000.0f / OE_TICKS_PER_SECOND;
	Msg( "UiReport %s focus %d spots %d frames %d run %.0f upper %.0f lower %d %.0f\n", s_pScreen ? s_pScreen->name : "none", s_nFocus, s_nSpots,
		s_Cost.frames, (float)s_Cost.run * us / frames, (float)s_Cost.drawUpper * us / frames, s_Cost.lower, (float)s_Cost.drawLower * us / lower );
	memset( &s_Cost, 0, sizeof( s_Cost ) );
}
static ConCommand ui_report( "ui_report", Report, "Print the console's screen in use and what it costs" );

// What is only read: notes, letters, newspapers, posted maps and the tutorial's pages (signlabel.cpp). And the town's map to
// travel on (vmapscreenui.cpp).
#include "mod_names.h"
#include "client.h"
#include "cbase.h"
#include "hud.h"
#include "cdll_int.h"
#include "KeyValues.h"
#include "vstdlib/strtools.h"
#include "oe_sys.h"
#include "signui.h"
#include "vmapscreenui.h"
#include "gamepad_navigation.h"
#include "ui.h"

Color StringToColor( const char *pString );		// signlabel.cpp
void Oe_CloseSign();								// closes the sign
extern CSignUI *Oe_Sign;
extern bool Oe_SignIsOpen;							// a sign is open

// ---- the old element (signlabel.cpp): it gives its file away and makes no panels, and is not painted, which is where
// it freed a closed sign and ended one without a player ----

static KeyValues *s_pSignData;		// the open sign's file
static int s_nSigns;				// how many there were

// 0 without a sign, 1 when use closes it (a note), 2 when A does (a page of the tutorial)
int SignUI_Open() { return !Oe_SignIsOpen ? 0 : Oe_Sign->m_bCloseOnLeftClick ? 2 : 1; }

// The open sign's number, another for each (0: none), and its file (NULL: not read)
static int SignUI_Shown( KeyValues **data )
{
	*data = s_pSignData;
	return Oe_SignIsOpen ? s_nSigns : 0;
}

// Its MinShowTime has passed
static bool SignUI_CanClose() { return engine->GetTime( 1 ) >= Oe_Sign->m_flMinShowTime + Oe_Sign->m_flStartTime; }

// A sign opens: the client's Replaces( "CSignUI" ) gives its file, ours from now on
void Reading_Sign( KeyValues *data )
{
	CSignUI *sign = Oe_Sign;
	delete s_pSignData;
	s_pSignData = data;
	++s_nSigns;
	sign->m_bHideHUD = data->GetInt( "HideHUD", 1 ) != 0;
	sign->m_flMinShowTime = 0.0f;	// a file without "Rules" would keep the last one's: here every sign closes by them,
	sign->m_command[0] = 0;			// and after a death loaded away that is "disconnect"
	sign->Oe_ReadSignRules( data->getFirstKeyByName( "Rules" ) );
}

// Each frame. The level ended with a sign open (no player): it would stand in the next level, as the death's did
void Reading_Frame()
{
	CSignUI *sign = Oe_Sign;
	if ( sign && Oe_SignIsOpen && !C_BasePlayer::GetLocalPlayer() )
	{
		sign->m_bPauseCommandSent = false;
		sign->setHudElementEnabled( false );
	}
	if ( sign && !Oe_SignIsOpen )
	{
		sign->FreeSignData();
		delete s_pSignData;
		s_pSignData = NULL;
	}
}

// ---- a sign: a picture with texts and smaller pictures on it, laid out anew when it opens ----

struct Part
{
	const char *text, *picture;		// one of the two
	UiFont font;
	UiColor color;
	UiAlign align;
	int x, y, w, h;
};
enum { PARTS = 48 };
static Part s_Parts[PARTS];
static int s_nParts, s_nBottom;		// where the last one ends
static char s_Text[6144];			// the parts' texts
static int s_nText;
static Part s_Paper;				// the sign's own picture under them; none: a page in the game's frame
static Part s_Look;					// a picture the lower screen shows closely: its size there, and the corner in view
static Part s_Seen;					// the same as the upper one has it
static int s_nSign;					// SignUI_Shown's, of the one laid out
static UiScroll s_Scroll;
static float s_flPush[2];			// how far the D-pad still moves what it moves

enum { LOOK_WIDE = UI_LOWER_WIDE, LOOK_TALL = UI_FOOTER - 2 };
enum { PAGE_X = 14, PAGE_Y = 12, PAGE_WIDE = UI_UPPER_WIDE - 2 * PAGE_X, PAGE_TALL = UI_TALL - 2 * PAGE_Y };

static const UiFrame s_Mark = { "hud/selectionframe", 256, 256, 0, 55, 191, 127, 14, 1 };

static float Glide( int axis, int step )
{
	s_flPush[axis] += step;
	float now = s_flPush[axis] * 0.35f;
	s_flPush[axis] -= now;
	return now;
}

static int Step( unsigned int more, unsigned int less ) { return Ui_Pressed( more ) - Ui_Pressed( less ); }

static Part *Add( const char *text, const char *picture, UiFont font, UiColor color, UiAlign align, int x, int y, int w, int h )
{
	if ( s_nParts == PARTS )
		return NULL;
	Part part = { text, picture, font, color, align, x, y, w, h };
	s_Parts[s_nParts] = part;
	s_nBottom = max( s_nBottom, y + h );
	return &s_Parts[s_nParts++];
}

// A text of the file, a part for each paragraph
static void AddText( const char *text, UiFont font, UiColor color, int x, int y, int w )
{
	bool heading = font == UI_TITLE;
	y = max( y, s_nBottom );
	for ( bool first = true; *text; first = false )
	{
		const char *end = strchr( text, '\n' );
		int length = end ? end - text : strlen( text ), room = sizeof( s_Text ) - s_nText;
		if ( room < 2 )
			return;
		char *line = s_Text + s_nText;
		Q_strncpy( line, text, min( length + 1, room ) );
		text += length + ( end != NULL );
		if ( !Q_strnicmp( line, "left-click to continue", 22 ) )	// the lower screen says it
			continue;
		const char *named = GamepadGlyphs_Text( line );
		if ( named != line )
			Q_strncpy( line, named, room );
		for ( char *p = line; *p; ++p )
			if ( *p == '\t' || *p == '\r' )
				*p = ' ';
		length = strlen( line );
		while ( length && line[length - 1] == ' ' )
			line[--length] = 0;
		while ( ( heading || !s_Paper.picture ) && *line == ' ' )	// centred with spaces, or a page's first line set in
			++line, --length;
		if ( !length )
			continue;
		// handwriting's space is no wider than the gaps between its letters: two of them, and only the second ends a line
		for ( char *p = line; font == UI_HAND && length + 2 <= room && ( p = strchr( p, ' ' ) ) != NULL; p += 2, ++length )
		{
			memmove( p + 1, p, line + length + 1 - p );
			*p = '\xa0';
		}
		s_nText = line + length + 1 - s_Text;
		if ( first && !s_Paper.picture && line[length - 1] == ':' )
		{
			line[length - 1] = 0;
			Add( line, NULL, UI_HEAD, UI_GOLD, UI_CENTER, x, y, w, 30 );
			y = s_nBottom + 4;
			continue;
		}
		Add( line, NULL, font, color, heading ? UI_CENTER : UI_LEFT, x, y, w, Ui_Lines( font, x, y, w, 0, line ) );
		y = s_nBottom + ( font == UI_HAND ? 0 : 6 );	// handwriting stays on the paper's lines
	}
}

// Small pictures are textures of 64, 128 and 256 pixels: here at a half of them
static int Halved( float size ) { return max( ( (int)size + 16 ) / 32 * 32, 32 ); }

// A sign's small pictures, those beside each other in a row. scale: from the file's units (a screen of 1024x768), left
// and top: where that begins; without a scale the rows go in the middle, one under the other.
static void AddPictures( KeyValues *data, float scale, float left, float top )
{
	KeyValues *next;
	for ( KeyValues *label = data->getFirstKeyByName( "Label" ); label; label = next )
	{
		int row = 0, y = label->GetInt( "YPos" ), first = s_nParts, from = s_nBottom;
		for ( next = label; next && next->GetInt( "YPos" ) == y; next = next->getNextSection() )
		{
			const char *picture = next->GetString( "Image" );
			if ( !*picture )
				continue;
			float by = scale ? scale : 0.5f;
			int w = Halved( next->GetInt( "Wide" ) * by ), h = Halved( next->GetInt( "Tall" ) * by );
			Add( NULL, picture, UI_TEXT, 0, UI_LEFT, scale ? (int)( next->GetInt( "XPos" ) * scale + left ) : row, scale ? max( (int)( y * scale + top ), from + 4 ) : from, w, h );
			row += w + 24;
		}
		for ( int i = first; i < s_nParts && !scale; ++i )
			s_Parts[i].x += PAGE_X + ( PAGE_WIDE - ( row - 24 ) ) / 2;
		if ( !scale && row )
			s_nBottom += 8;
	}
}

static void LayOut( KeyValues *data )
{
	s_nParts = s_nText = s_nBottom = 0;
	s_Scroll.at = s_Scroll.tall = s_flPush[0] = s_flPush[1] = 0;
	s_Paper.picture = s_Look.picture = NULL;
	if ( !data )
		return;
	KeyValues *ground = data->getFirstKeyByName( "BackgroundImage" ), *block = data->getFirstKeyByName( "TextBlock" );
	const char *name = ground ? ground->GetString( "Name" ) : "";
	float wide = ground ? max( ground->GetInt( "Wide", 1024 ), 1 ) : 1024, tall = ground ? max( ground->GetInt( "Tall", 768 ), 1 ) : 768;
	bool page = !Q_strnicmp( name, "interface/", 10 );	// a window of the game's, no thing in its world
	if ( *name && !page )
	{
		// so large that its text is as wide as the screen, from there down; one that is whole on the screen then, whole
		float scale = min( UI_UPPER_WIDE / wide, UI_TALL / tall ), top = ( UI_TALL - tall * scale ) / 2, left = ( UI_UPPER_WIDE - wide * scale ) / 2;
		float text = block ? UI_UPPER_WIDE / ( block->GetInt( "Wide", 200 ) + 40.0f ) : 0;
		if ( text * tall > UI_TALL )
		{
			scale = text;
			top = 8 - block->GetInt( "YPos", 50 ) * scale;
			left = -( block->GetInt( "XPos", 50 ) - 20 ) * scale;
		}
		Part paper = { NULL, name, UI_TEXT, 0, UI_LEFT, (int)left, (int)top, (int)( wide * scale ), (int)( tall * scale ) };
		s_Paper = paper;
		for ( ; block; block = block->getNextSection() )
		{
			const char *name = block->GetString( "Font" );
			UiFont font = !Q_stricmp( name, "Headline" ) ? UI_TITLE : !Q_stricmp( name, "Newsprint" ) ? UI_BOLD : UI_HAND;
			Color ink = StringToColor( block->GetString( "TextRGBA", "[0,0,0,0]" ) );
			float y = block->GetInt( "YPos", 50 ) * scale + top, w = block->GetInt( "Wide", 200 ) * scale;
			if ( font != UI_TITLE )
				w -= 18;	// the sheets are torn off where their blocks end
			else if ( text * tall <= UI_TALL )
				y += ( block->GetInt( "Tall", 0 ) * scale - Ui_Tall( font ) ) / 2;	// a plate's name
			AddText( block->GetString( "Text" ), font, UI_RGB( ink[0], ink[1], ink[2] ), (int)( block->GetInt( "XPos", 50 ) * scale + left ), (int)y, (int)w );
		}
		int photo = s_nParts;
		AddPictures( data, scale, left, top );
		if ( photo && photo == s_nParts )
			return;		// text alone
		s_Seen = s_Look = photo < s_nParts ? s_Parts[photo] : s_Paper;
		s_Look.w = photo < s_nParts ? UI_LOWER_WIDE : (int)( wide * max( 1.5f, UI_LOWER_WIDE / wide ) );
		s_Look.h = s_Look.w * s_Seen.h / s_Seen.w;
		bool written = s_Look.h > s_Look.w;		// a sheet: from its beginning
		s_Look.x = written ? 0 : ( s_Look.w - LOOK_WIDE ) / 2;
		s_Look.y = written ? 0 : ( s_Look.h - LOOK_TALL ) / 2;
		return;
	}
	AddPictures( data, 0, 0, 0 );
	for ( ; block; block = block->getNextSection() )
		AddText( block->GetString( "Text" ), UI_TEXT, UI_INK, PAGE_X + 4, 0, PAGE_WIDE - 12 );
	if ( s_nParts == 1 && s_nBottom == Ui_Tall( UI_TEXT ) )		// a single line: "You've suffered a Final Death."
		s_Parts[0].font = UI_HEAD;
}

static void Draw( const Part &part, int y )
{
	if ( part.picture )
		Ui_Picture( part.picture, part.x, part.y + y, part.w, part.h );
	else if ( part.font == UI_HEAD )
		Ui_Heading( part.x, part.y + y, part.w, part.text );
	else
		Ui_Lines( part.font, part.x, part.y + y, part.w, part.color, part.text, part.align );
}

static bool Below() { return s_Scroll.at + s_Scroll.view < s_Scroll.tall - 1; }

static void DrawSign()
{
	int y = 0;
	if ( s_Paper.picture )
	{
		Ui_ScrollBegin( &s_Scroll, 0, 0, UI_UPPER_WIDE, UI_TALL );
		Draw( s_Paper, 0 );
	}
	else
	{
		Ui_Frame( g_UiWindow, 0, 0, UI_UPPER_WIDE, UI_TALL );
		Ui_ScrollBegin( &s_Scroll, 0, PAGE_Y, UI_UPPER_WIDE - 8, PAGE_TALL );
		y = max( ( PAGE_TALL - s_nBottom ) / 2, 0 );
	}
	for ( int i = 0; i < s_nParts; ++i )
		Draw( s_Parts[i], y );
	if ( s_Look.picture )
		Ui_Frame( s_Mark, s_Seen.x + s_Look.x * s_Seen.w / s_Look.w, s_Seen.y + max( s_Look.y, 0 ) * s_Seen.h / s_Look.h,
			LOOK_WIDE * s_Seen.w / s_Look.w, min( (int)LOOK_TALL, s_Look.h ) * s_Seen.h / s_Look.h );
	Ui_ScrollEnd( s_nParts ? s_nBottom : 0 );
	if ( Below() )
		Ui_Picture( "interface/charactermaintenance/cm_dropdownbutton_dwn", UI_UPPER_WIDE - 30, UI_TALL - 24, 16, 16 );
}

// A part of a picture, large: dragged, or moved with the pad
static void LookClosely()
{
	static int s_nLast[2];
	static bool s_bDragged;
	int at[2], move[2] = { (int)Glide( 0, 60 * Step( GAMEPAD_DPAD_RIGHT, GAMEPAD_DPAD_LEFT ) ), (int)Glide( 1, 60 * Step( GAMEPAD_DPAD_DOWN, GAMEPAD_DPAD_UP ) ) };
	bool down = oe_touch_read( &at[0], &at[1] ) && ( s_bDragged || at[1] < LOOK_TALL );
	for ( int i = 0; down && i < 2; ++i )
	{
		if ( s_bDragged )
			move[i] -= at[i] - s_nLast[i];
		s_nLast[i] = at[i];
	}
	s_bDragged = down;
	s_Look.x = clamp( s_Look.x + move[0], 0, max( s_Look.w - LOOK_WIDE, 0 ) );
	if ( s_Look.h > LOOK_TALL )
		s_Look.y = clamp( s_Look.y + move[1], 0, s_Look.h - LOOK_TALL );
	float u = (float)s_Look.x / s_Look.w, v = (float)max( s_Look.y, 0 ) / s_Look.h;
	int tall = min( (int)LOOK_TALL, s_Look.h );
	Ui_Picture( s_Look.picture, 0, ( LOOK_TALL - tall ) / 2, LOOK_WIDE, tall, UI_RGB( 255, 255, 255 ), u, v, u + (float)LOOK_WIDE / s_Look.w, v + (float)tall / s_Look.h );
}

static bool Capsule( int id, int y, unsigned int button, const char *text, bool enabled )
{
	static const UiFrame s_Capsule = { "interface/pop_ups/pop_up_button", 256, 64, 43, 2, 170, 60, 30, 1 };
	int state = Ui_Spot( id, 45, y, 230, 60 ), wide = Ui_Wide( UI_HEAD, text ) + 22, x = ( UI_LOWER_WIDE - wide ) / 2;
	Ui_Frame( s_Capsule, 45, y, 230, 60, enabled ? UI_RGB( 255, 255, 255 ) : UI_RGB( 130, 130, 130 ) );
	Ui_Key( button, x, y + 22, enabled );
	Ui_Text( UI_HEAD, x + 22, y + 19, 0, enabled ? state & UI_DOWN ? UI_GOLD : UI_INK : UI_DIM, text );
	return enabled && ( ( state & UI_CHOSEN ) || Ui_Pressed( button ) );
}

// A lift's button, for the finger alone: the pad scrolls by itself
static bool Arrow( int id, int y, const char *picture )
{
	int state = Ui_Spot( id, 128, y, 64, 64, true );
	Ui_Picture( picture, 128, y, 64, 64, state & UI_DOWN ? UI_RGB( 255, 120, 90 ) : UI_RGB( 255, 255, 255 ) );
	return ( state & UI_CHOSEN ) != 0;
}

static void Sign( KeyValues *data, int number )
{
	if ( number != s_nSign )
	{
		s_nSign = number;
		LayOut( data );
	}
	bool page = SignUI_Open() == 2, may = SignUI_CanClose();
	bool close = false;
	Ui_Upper();
	Ui_Ground();
	Ui_Lower();
	Ui_Ground();
	if ( s_Look.picture )
	{
		LookClosely();
		Ui_Text( UI_TEXT, 90, UI_FOOTER + 7, 224, UI_DIM, "Drag it, or use the D-pad", UI_RIGHT );
		close = Ui_Action( GAMEPAD_B, UI_CLOSE ) || Ui_Pressed( GAMEPAD_A );
	}
	else
	{
		enum { STEP = 160 };
		s_Scroll.at += Glide( 1, 45 * Step( GAMEPAD_DPAD_DOWN, GAMEPAD_DPAD_UP ) );
		if ( s_Scroll.at > 0 && Arrow( 22, 18, "hud/context_icons/button_up" ) )
			s_flPush[1] -= STEP;
		if ( Below() && Arrow( 23, 158, "hud/context_icons/button_down" ) )
			s_flPush[1] += STEP;
		close = Capsule( 21, 90, page ? GAMEPAD_A : GAMEPAD_B, page ? "Continue" : UI_CLOSE, may ) || Ui_Pressed( GAMEPAD_B );
	}
	if ( ( close || Ui_Pressed( GAMEPAD_X ) || Ui_Pressed( GAMEPAD_START ) ) && may )	// X, use, closes a note as it opened it
		Oe_CloseSign();
	Ui_Upper();
	DrawSign();
}

// ---- the town's map: by taxi or through the sewers ----

static VMapScreenUI *TownMap() { return (VMapScreenUI *)gHUD.FindElement( "VMapScreenUI" ); }

// A place of the map: its two pictures, the part of them it takes and where they are on the map, 1024 wide
struct VMapPlace
{
	const char *picture, *chosen;
	float u, v;
	int x, y, wide, tall;
	bool here;
};

struct MapInfo { int width, height, x, y, wide, tall; };	// vmapscreenui.cpp's tables, for the taxi and for the sewers
extern MapInfo Oe_CityMapPlaces[12], Oe_WorldMapPlaces[12];
extern const char *Oe_CityMapPictures[12], *Oe_CityMapChosen[12], *Oe_WorldMapPictures[12], *Oe_WorldMapChosen[12];

static bool VMapScreenUI_Place( int i, VMapPlace *place )	// false: not open to the player yet
{
	VMapScreenUI *pMap = TownMap();
	if ( !pMap->m_pPanels[i] )
		return false;
	const MapInfo &info = pMap->m_bVisible ? Oe_CityMapPlaces[i] : Oe_WorldMapPlaces[i];
	place->picture = pMap->m_bVisible ? Oe_CityMapPictures[i] : Oe_WorldMapPictures[i];
	place->chosen = pMap->m_bVisible ? Oe_CityMapChosen[i] : Oe_WorldMapChosen[i];
	place->u = (float)info.x / info.width;
	place->v = (float)info.y / info.height;
	place->x = info.wide;
	place->y = info.tall;
	place->wide = info.x;
	place->tall = info.y;
	place->here = pMap->m_pPanels[i]->m_bUseMouse;
	return true;
}

// The painted map at half its size, 512 by 384, or as much of it as is in view; left, top: where its corner is
static void Paper( int left, int top ) { Ui_Picture( "interface/WorldMap/MapBack", left, top, 512, 512 ); }

// A place's sign on it: a picture that covers its piece of the map, with the name, which no text of the game has
static void MapSign( const VMapPlace &place, int left, int top, bool chosen, UiColor color = UI_RGB( 255, 255, 255 ) )
{
	const int EDGE = 4;		// without it: the clear part's magenta gets in there
	float u = place.u / place.wide, v = place.v / place.tall;
	int x = left + ( place.x + EDGE ) / 2, y = top + ( place.y + EDGE ) / 2, w = place.wide / 2 - EDGE, h = place.tall / 2 - EDGE;
	Ui_Picture( chosen || place.here ? place.chosen : place.picture, x, y, w, h, color, EDGE * u, EDGE * v, ( EDGE + 2 * w ) * u, ( EDGE + 2 * h ) * v );
	if ( !place.here )
		return;
	for ( int i = 0; i < 4; ++i )	// on the streets: with the light edge that the map's own names have
		Ui_Text( UI_BOLD, x + w / 2 - 51 + i % 2 * 2, y + h / 2 + 2 + i / 2 * 2, 100, UI_RGB( 238, 234, 220 ), "You are here", UI_CENTER );
	Ui_Text( UI_BOLD, x + w / 2 - 50, y + h / 2 + 3, 100, UI_BLOOD, "You are here", UI_CENTER );
}

static void Travel( VMapScreenUI *map )
{
	enum { PLACES = 12, TOP = 32, GAP = 4 };
	static float s_flAt[2];		// the corner of the map in view above
	static UiScroll s_Cut;		// never scrolls: a piece is cut out of the map by its area
	VMapPlace places[PLACES];
	int count = 0, seen = -1, first = -1, chosen = -1, order[PLACES];
	for ( int i = 0; i < PLACES; ++i )
		if ( VMapScreenUI_Place( i, &places[i] ) )
		{
			order[count++] = i;
			if ( i == Ui_Focus() )
				seen = i;
			if ( first < 0 || places[i].here )
				first = i;
		}
	bool opened = seen < 0;
	if ( opened )
		Ui_SetFocus( seen = first );	// where the player is

	Ui_Lower();
	Ui_Ground();
	Ui_Heading( 0, 3, UI_LOWER_WIDE, "Travel to" );
	int rows = ( count + 1 ) / 2, wide = ( UI_LOWER_WIDE - 3 * GAP ) / 2, step = min( ( UI_FOOTER - TOP ) / max( rows, 1 ), 88 );
	for ( int i = 0; i < count; ++i )
	{
		const VMapPlace &place = places[order[i]];
		int x = GAP + i % 2 * ( wide + GAP ), y = TOP + ( UI_FOOTER - TOP - rows * step ) / 2 + i / 2 * step, tall = step - 2;
		int state = Ui_Spot( order[i], x, y, wide, tall );
		int left = clamp( wide / 2 - ( place.x + place.wide / 2 ) / 2, wide - 512, 0 ), top = clamp( tall / 2 - ( place.y + place.tall / 2 ) / 2 - ( place.here ? 4 : 0 ), tall - 384, 0 );	// 4: with the line under the name in the middle
		Ui_ScrollBegin( &s_Cut, x, y, wide, tall );
		Paper( left, top );
		MapSign( place, left, top, order[i] == seen );
		Ui_ScrollEnd( 0 );
		if ( place.here )
			Ui_Fill( x, y, wide, tall, UI_RGBA( 8, 6, 6, 120 ) );
		else if ( state & UI_CHOSEN )
			chosen = order[i];
		if ( order[i] == seen )
			Ui_Frame( s_Mark, x - 2, y - 2, wide + 4, tall + 4 );
	}
	bool leave = Ui_Action( GAMEPAD_B, UI_CLOSE ) || Ui_Pressed( GAMEPAD_START );

	Ui_Upper();
	if ( seen >= 0 )
	{
		const VMapPlace &place = places[seen];
		float x = clamp( ( place.x + place.wide / 2 ) / 2 - UI_UPPER_WIDE / 2, 0, 512 - UI_UPPER_WIDE );
		float y = clamp( ( place.y + place.tall / 2 ) / 2 - UI_TALL / 2, 0, ( x > 44 ? 365 : 384 ) - UI_TALL );	// the corner under the old Exit button is black
		float part = opened ? 1 : 0.35f;
		s_flAt[0] += ( x - s_flAt[0] ) * part;
		s_flAt[1] += ( y - s_flAt[1] ) * part;
	}
	int left = -(int)( s_flAt[0] + 0.5f ), top = -(int)( s_flAt[1] + 0.5f );
	Paper( left, top );
	for ( int i = 0; i < count; ++i )
		MapSign( places[order[i]], left, top, order[i] == seen );

	if ( chosen >= 0 )
		map->m_pPanels[chosen]->OnMousePressed( vgui::MOUSE_LEFT );		// closes the map and travels
	else if ( leave )
		map->UserCmd_HideVMapScreenUI();
}

// ---- the screen ----

static bool Reading_Open()
{
	KeyValues *data;
	return SignUI_Shown( &data ) || ( TownMap() && TownMap()->m_bInitialized );
}

static void Reading_Run()
{
	KeyValues *data;
	int sign = SignUI_Shown( &data );
	if ( sign )
		Sign( data, sign );
	else
		Travel( TownMap() );
}

extern const UiScreen g_UiReading = { "reading", Reading_Open, Reading_Run, 0 };

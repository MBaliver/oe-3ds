// What people say in the world (cl_captions): where games have their subtitles, low in the middle over the picture.
#include "mod_names.h"
#include "client.h"
#include "cbase.h"
#include "cdll_int.h"
#include "ui.h"

extern IVEngineClient *engine;
bool __cdecl Oe_DialogueIsOpen();	// huddialog.cpp: a dialogue is open, which shows its own lines

enum { CAPTIONS = 3, LINES = 3, WIDE = 350, BOTTOM = UI_TALL - 8, TOP = BOTTOM - 90 };
static struct Caption
{
	char text[1024];	// a newscaster's is up to 17 lines: pages of three, each ending with a 0
	int page;			// where the one shown begins
	float until;
} s_Captions[CAPTIONS];	// the newest first
static int s_nTop = TOP;	// in this frame

void Captions_Under( int y ) { s_nTop = y; }

int Captions_Text( int bottom, UiColor color, const char *text )
{
	int tall = Ui_Lines( UI_SUBTITLE, 0, 0, WIDE, 0, text );
	return Ui_Lines( UI_SUBTITLE, ( UI_UPPER_WIDE - WIDE ) / 2, bottom - tall, WIDE, color, text, UI_CENTER );
}

int Captions_Pages( const char *text, short *starts, int most )
{
	int count = 0, start = strspn( text, " " );
	while ( text[start] && count < most )
	{
		char page[512];
		int length = 0, words = 0, sentence = 0;	// how far the words go that fit, and the last sentence among them
		starts[count++] = start;
		while ( text[start + length] )
		{
			length += strspn( text + start + length, " " );
			length += strcspn( text + start + length, " " );
			Q_strncpy( page, text + start, min( length + 1, (int)sizeof( page ) ) );
			if ( words && Ui_Lines( UI_SUBTITLE, 0, 0, WIDE, 0, page ) > LINES * Ui_Tall( UI_SUBTITLE ) )
				break;
			words = length;
			if ( !text[start + length] || strchr( ".?!", text[start + length - 1] ) )
				sentence = length;
		}
		start += sentence > words / 2 ? sentence : words;
		start += strspn( text + start, " " );
	}
	return count;
}

// How long a page stays: until the voice is through with it, nearly all say 20 letters a second or fewer; the last one
// as long as it takes to read at 14
static float Seconds( const char *page )
{
	int letters = strlen( page );
	return page[letters + 1] ? letters / 20.0f : 2 + letters / 14.0f;
}

void Captions_Add( const char *text )
{
	while ( *text && (unsigned char)*text <= ' ' )
		++text;
	if ( !*text )
		return;
	memmove( s_Captions + 1, s_Captions, sizeof( s_Captions ) - sizeof( s_Captions[0] ) );
	Caption &caption = s_Captions[0];
	memset( caption.text, 0, sizeof( caption.text ) );
	Q_strncpy( caption.text, text, sizeof( caption.text ) - 2 );
	caption.page = 0;
	short starts[16];
	for ( int i = Captions_Pages( caption.text, starts, ARRAYSIZE( starts ) ); --i > 0; )
		caption.text[starts[i] - 1] = 0;
	caption.until = engine->GetTime( 0 ) + Seconds( caption.text );
}

void Captions_Draw()
{
	float now = engine->GetTime( 0 );
	int y = BOTTOM, top = s_nTop;
	s_nTop = TOP;
	for ( int i = 0; i < CAPTIONS && !Oe_DialogueIsOpen(); ++i )
	{
		Caption &caption = s_Captions[i];
		if ( caption.until > now + 20 )		// a level loaded since has begun its clock anew
			memset( &caption, 0, sizeof( caption ) );
		const char *text = caption.text + caption.page;
		for ( ; *text && caption.until < now; text = caption.text + caption.page )
		{
			caption.page += strlen( text ) + 1;
			caption.until += Seconds( caption.text + caption.page );
		}
		if ( !*text )
			continue;
		if ( i && y - Captions_Text( 0, 0, text ) < top )
			break;
		y -= Captions_Text( y, i ? UI_DIM : UI_INK, text ) + 3;
	}
}

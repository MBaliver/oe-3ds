// A dialogue (huddialog.cpp). Above, over the picture and in step with the voice, what the speaker says; below, in the
// game's own dialogue box, the answers, or what was said so far while there are none. The two are two screens to the kit:
// a touch or a button held when the answers come picks none of them.
#include "mod_names.h"
#include "client.h"
#include "cbase.h"
#include "cdll_int.h"
#include "c_baseplayer.h"
#include "chartemplate.h"
#include "cliententitylist.h"
#include "huddialog.h"
#include "mouthinfo.h"
#include "sentence.h"
#include "ui.h"

extern IVEngineClient *engine;

static const UiColor SPEAKER = UI_RGB( 230, 180, 0 ), BEFORE = UI_RGB( 170, 128, 40 ), PLAYER = UI_RGB( 170, 170, 170 );
enum { GOES_ON = 0x20, ENDS = 0x10 };	// an m_nResponseInfo that is no answer: the talk goes on, or is over
enum { X = 8, TOP = 10, WIDE = UI_LOWER_WIDE - 2 * X, VIEW = UI_FOOTER - 2 * TOP };	// inside the box

static int s_nSaid;			// how long m_History was when the line came that is spoken
static float s_flSince;		// and the voices' clock
static bool s_bReading;		// what was said, though the answers are there

static bool Offered( const CHudDialog *dialog ) { return dialog->m_bResponsesEnabled && !dialog->m_bDrawLastPickEnabled && dialog->m_nResponses > 0; }

// ---- above ----

static int Words( const char *text, int length )
{
	int words = 0;
	for ( int i = 0; i < length; ++i )
		words += text[i] != ' ' && ( !i || text[i - 1] == ' ' );
	return words;
}

// The voice that speaks this line, with the time of each word, and how far it is; NULL: none, and how long the line is there
static CSentence *Voice( float *at )
{
	double now = engine->Oe_RealTime();
	C_BaseEntity *speaker = cl_entitylist->GetBaseEntity( C_BasePlayer::GetLocalPlayer()->m_Local.m_idxDialogNPC );
	CMouthInfo *mouth = speaker ? speaker->GetMouth() : NULL;
	for ( int i = 0; mouth && i < mouth->GetNumVoiceSources(); ++i )
	{
		CVoiceData *voice = mouth->GetVoiceSource( i );
		CSentence *sentence = engine->GetSentence( voice->m_pAudioSource );
		if ( voice->m_flVoiceStartTime < s_flSince - 0.3f || !sentence || !sentence->m_Words.Count() )	// the line before's, cut short
			continue;
		*at = now - voice->m_flVoiceStartTime;
		return sentence;
	}
	*at = now - s_flSince;
	return NULL;
}

// One word and another, whatever their case, quotes and points
static bool Same( const char *a, const char *b )
{
	for ( ;; ++a, ++b )
	{
		while ( *a && *a != ' ' && !isalnum( (unsigned char)*a ) )
			++a;
		while ( *b && !isalnum( (unsigned char)*b ) )
			++b;
		bool over = !*a || *a == ' ';
		if ( over || !*b || tolower( (unsigned char)*a ) != tolower( (unsigned char)*b ) )
			return over && !*b;
	}
}

// When the voice comes to a word of the text; without a voice it is read as the captions are
static float Due( CSentence *voice, const char *text, int place )
{
	if ( !voice )
		return place / 20.0f;
	// it laughs and stammers more than the text: from where the word should be, the nearest that is the same
	int count = voice->m_Words.Count(), about = count * Words( text, place ) / Words( text, strlen( text ) );
	for ( int i = 0; i < 2 * count; ++i )
	{
		int at = about + ( i & 1 ? i / 2 + 1 : -i / 2 );
		if ( at >= 0 && at < count && Same( text + place, voice->m_Words[at]->m_pszWord ) )
			return voice->m_Words[at]->m_flStartTime;
	}
	return voice->m_Words[about]->m_flStartTime;
}

// The page of the line being spoken; when the speaker is done all of it, or as much of its end as leaves the face free
static void Speech( CHudDialog *dialog )
{
	enum { PAGES = 16, BOTTOM = UI_TALL - 8, MOST_TALL = 90 };
	static short s_Pages[PAGES];
	static int s_nPages, s_nPage;
	const char *text = dialog->m_szDialogText;
	int said = dialog->m_History.Count();
	if ( said != s_nSaid && said && dialog->m_History[said - 1].m_type == 0 )
	{
		s_nSaid = said;
		s_flSince = engine->Oe_RealTime();
		s_nPages = Captions_Pages( text, s_Pages, PAGES );
		s_nPage = 0;
	}
	if ( !s_nPages )
		return;
	if ( Offered( dialog ) )
	{
		int first = 0;
		while ( first < s_nPages - 1 && Captions_Text( 0, 0, text + s_Pages[first] ) > MOST_TALL )
			++first;
		Captions_Text( BOTTOM, SPEAKER, text + s_Pages[first] );
		return;
	}
	float at;
	CSentence *voice = Voice( &at );
	while ( s_nPage < s_nPages - 1 && at >= Due( voice, text, s_Pages[s_nPage + 1] ) )
		++s_nPage;
	char page[512];
	int end = s_nPage < s_nPages - 1 ? s_Pages[s_nPage + 1] : strlen( text );
	Q_strncpy( page, text + s_Pages[s_nPage], min( end - s_Pages[s_nPage] + 1, (int)sizeof( page ) ) );
	Captions_Text( BOTTOM, SPEAKER, page );
}

// ---- below ----

static void Box()
{
	static const UiFrame s_Box = { "hud/dialogfrmcrnrs", 128, 128, 0, 0, 128, 128, 64, 2 };
	Ui_Lower();
	Ui_Picture( "interface/charactermaintenance/background", 0, 0, UI_LOWER_WIDE, UI_TALL, UI_RGB( 34, 30, 30 ) );
	Ui_Frame( s_Box, 0, 0, UI_LOWER_WIDE, UI_FOOTER, UI_RGB( 255, 196, 118 ) );
}

// A line of the talk; returns how tall it is, and only measures it if it is not to be drawn
static int Said( const CHudDialogHistoryLine &line, int y, bool draw )
{
	bool own = line.m_type == 3;
	const char *text = line.m_pText + strspn( line.m_pText, "\x7f " );	// without the drops a Discipline costs
	if ( !strcmp( text, "...." ) )		// no answer: the talk went on by itself
		return 0;
	int x = own ? 24 : 8;
	return 6 + Ui_Lines( UI_SPEECH, x, y, Ui_Inside( WIDE ) - x, !draw ? 0 : own ? PLAYER : line.m_type ? BEFORE : SPEAKER, text );
}

static bool Talk_Open()
{
	if ( !Oe_DialogueIsOpen() )
	{
		s_nSaid = 0;
		s_bReading = false;
	}
	return Oe_DialogueIsOpen();
}

static void Talk_Run()
{
	static UiScroll s_Scroll;
	static int s_nShown;
	CHudDialog *dialog = Oe_Dialogue();
	Speech( dialog );
	Box();
	int count = dialog->m_History.Count(), all = 0;
	for ( int i = 0; i < count; ++i )
		all += Said( dialog->m_History[i], 0, false );
	if ( Ui_Opened() || count != s_nShown )		// to the end of it
	{
		s_Scroll.at = s_Scroll.tall = all;
		s_nShown = count;
	}
	s_Scroll.at += 45 * ( Ui_Pressed( GAMEPAD_DPAD_DOWN ) - Ui_Pressed( GAMEPAD_DPAD_UP ) );
	Ui_ScrollBegin( &s_Scroll, X, TOP, WIDE, VIEW );
	for ( int i = 0, y = max( ( VIEW - all ) / 2, 0 ); i < count; ++i )
		y += Said( dialog->m_History[i], y, true );
	Ui_ScrollEnd( all );

	bool offered = Offered( dialog );
	if ( offered && ( dialog->m_nResponseInfo[0] & ENDS ) )
	{
		dialog->Pick( -1, false );
		dialog->setHudElementEnabled( false );
	}
	else if ( s_bReading )
		s_bReading = !Ui_Action( GAMEPAD_B, UI_RETURN ) && !Ui_Pressed( GAMEPAD_X );
	else if ( Ui_Action( GAMEPAD_A, offered ? "Continue" : "Skip" ) || ( Ui_Spot( 1, 0, 0, UI_LOWER_WIDE, UI_FOOTER, true ) & UI_CHOSEN ) )
		dialog->Pick( offered ? 0 : -2, false );
}

static bool Answers_Open()
{
	CHudDialog *dialog = Oe_Dialogue();
	return Oe_DialogueIsOpen() && !s_bReading && Offered( dialog ) && !( dialog->m_nResponseInfo[0] & ( GOES_ON | ENDS ) );
}

// How the game writes an answer (CHudDialog::GetFontForFlagsDependency), its blue and its red lighter for this screen
struct Look
{
	UiFont font, less;		// less: for a list that does not fit
	UiColor color;
};
static const Look &GetLook( int info, int dependency )
{
	static const Look s_Base = { UI_SPEECH, UI_SPEECH, UI_INK }, s_Malkavian = { UI_MALKAVIAN, UI_MALKAVIAN_LESS, UI_INK },
		s_Dominate = { UI_DOMINATE, UI_DOMINATE_LESS, UI_RGB( 255, 80, 70 ) }, s_Dement = { UI_DEMENT, UI_DEMENT, UI_RGB( 255, 80, 70 ) },
		s_Persuade = { UI_PERSUADE, UI_PERSUADE_LESS, UI_RGB( 96, 168, 255 ) }, s_Seduce = { UI_SEDUCE, UI_SEDUCE_LESS, UI_RGB( 255, 130, 255 ) },
		s_Intimidate = { UI_INTIMIDATE, UI_INTIMIDATE, UI_RGB( 60, 240, 110 ) };
	static int s_nMalkavian = g_cvCharTemplateList.Lookup( "Player_Malkavian" );
	if ( info & 1 )
		return dependency == 6 ? s_Dominate : s_Dement;
	if ( ( info & 2 ) && dependency >= 6 && dependency <= 8 )
		return dependency == 6 ? s_Intimidate : dependency == 7 ? s_Persuade : s_Seduce;
	return C_BasePlayer::GetLocalPlayer()->GetCharTemplate() == s_nMalkavian ? s_Malkavian : s_Base;
}

static void Answers_Run()
{
	enum { MOST = ARRAYSIZE( ( (CHudDialog *)0 )->m_szResponses ), NUMBER_X = 7, TEXT_X = 22, EDGE = 3 };	// EDGE: of its neighbours' room, the frame's
	static UiScroll s_Scroll;
	static int s_nShown;
	static double s_flCame;
	static bool s_bFocus;		// the player has seen which one A picks
	CHudDialog *dialog = Oe_Dialogue();
	Speech( dialog );
	Box();
	if ( Ui_Opened() || s_nShown != dialog->m_History.Count() )
	{
		s_nShown = dialog->m_History.Count();
		s_flCame = Plat_FloatTime();
		s_bFocus = false;
		s_Scroll.at = 0;
		Ui_SetFocus( 0 );
	}
	int inside = Ui_Inside( WIDE ), wide = inside - TEXT_X - 7, lines[MOST], tall[MOST], all, count = min( dialog->m_nResponses, (int)MOST ), picked = -1;
	UiFont fonts[MOST];
	for ( int close = 0; close < 3; ++close )	// when they do not fit closer together, then with smaller letters
	{
		all = 2 * EDGE;
		for ( int i = 0; i < count; ++i )
		{
			const Look &look = GetLook( dialog->m_nResponseInfo[i], dialog->m_nResponseInfo2[i] );
			fonts[i] = close == 2 ? look.less : look.font;
			lines[i] = Ui_Lines( fonts[i], 0, 0, wide, 0, dialog->m_szResponses[i] );
			all += tall[i] = max( lines[i] + ( close ? 8 : 14 ), (int)UI_TOUCH );
		}
		if ( all <= VIEW )
			break;
	}
	bool focus = false;
	Ui_ScrollBegin( &s_Scroll, X, TOP, WIDE, VIEW );
	for ( int i = 0, y = EDGE + max( ( VIEW - all ) / 2, 0 ); i < count; y += tall[i++] )
	{
		int state = Ui_Spot( i, 0, y, inside, tall[i] ), top = y + ( tall[i] - lines[i] ) / 2;
		UiColor ink = Ui_Plate( state, 0, y - EDGE, inside, tall[i] + 2 * EDGE ), color = GetLook( dialog->m_nResponseInfo[i], dialog->m_nResponseInfo2[i] ).color;
		char number[4];
		sprintf( number, "%d", i + 1 );
		Ui_Shaded( UI_NUMBER, NUMBER_X, top + ( Ui_Tall( fonts[i] ) - Ui_Tall( UI_NUMBER ) ) / 2, 0, UI_GOLD, number );
		Ui_Lines( fonts[i], TEXT_X, top, wide, color == UI_INK ? ink : color, dialog->m_szResponses[i] );
		focus |= ( state & UI_FOCUS ) != 0;
		if ( ( state & UI_CHOSEN ) && ( s_bFocus || !( state & UI_FOCUS ) ) )
			picked = i;
	}
	Ui_ScrollEnd( all );
	s_bFocus = focus;
	Ui_Action( GAMEPAD_A, "Say it", focus );
	s_bReading = Ui_Action( GAMEPAD_X, "What was said" );
	// a moment after they came: until then an A or a touch was for the line before them
	if ( picked >= 0 && Plat_FloatTime() - s_flCame > 0.4 )
		dialog->Pick( picked, false );
}

extern const UiScreen g_UiAnswers = { "answers", Answers_Open, Answers_Run, UI_WORLD };
extern const UiScreen g_UiDialogue = { "dialogue", Talk_Open, Talk_Run, UI_WORLD };

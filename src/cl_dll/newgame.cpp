// A new character: the game's questions, which lead to a clan, and its help windows (vcharwizardui.cpp); the choice of
// the clan and the history by hand, and the name (chareditcharpanel.cpp).
#include "mod_names.h"
#include "client.h"
#include "cbase.h"
#include "c_baseplayer.h"
#include "chartemplate.h"
#include "vpopupinfomgr.h"
#include "chareditpanel.h"
#include "chareditstatspanel.h"
#include "chareditcharpanel.h"
#include "vcharwizardui.h"
#include <vgui_controls/Button.h>
#include "vamp_support_general_strings.h"
#include "vfeat.h"
#include "vfeatlist.h"
#include "vstringtable.h"
#include "gamepad_navigation.h"
#include "sheet.h"

bool Oe_NameIsUnset();						// chareditpanel.cpp: whether the name is still "Unnamed"
char __cdecl Oe_WizardIsOpen();			// vcharwizardui.cpp: whether one of its windows is open

// The parts: an answer, a clan by its number, a history by its own and 1, the keyboard's 50
enum { PART_ANSWER = 10, PART_CHOICE = 20, PART_KEYS = 120 };

// ---- the wizard's windows ----

static Oe_PopUp *s_pLeaving;	// the game's question before a character is given up, over a window of the wizard

static VCharWizardUI *OldWizard() { return (VCharWizardUI *)gHUD.FindElement( "VCharWizardUI" ); }
static Oe_PopUp *CharWizard_Popup() { return Oe_PopUps.Get( OldWizard()->m_popup ); }	// the window open now

static void CharWizard_Answer( int index, bool tick )	// an answer to it, its box ticked or not
{
	VCharWizardUI *pWizard = OldWizard();
	for ( int i = 0; tick && i < 4; ++i )
		if ( pWizard->m_entries[i].active && pWizard->m_entries[i].a )
			static_cast<vgui::Button *>( pWizard->m_entries[i].a )->DoClick();
	pWizard->Oe_WizardAnswer( index );
}

static const char *Words( Oe_PopUpAnswer &answer )	// where the old window finds them
{
	const char *text = answer.Oe_OwnText();
	if ( text && *text )
		return text;
	if ( answer.Oe_TextId() != -1 )
		return answer.Oe_TextOfId();
	return answer.Oe_NameId() != -1 ? answer.Oe_NameOfId() : "";
}

// The clan it is about beside the text, or the loading tips' frame round it
static void Told( Oe_PopUp *popup )
{
	const char *text = GamepadGlyphs_Text( popup->Oe_PopUpText() );	// its mouse is a finger here (gamepad.cpp)
	int x = 142, w = 254, most = 224;
	UiFont font = UI_SPEECH;
	Ui_Ground();
	if ( popup->m_14 >= 0 )
	{
		const char *name = g_cvCharTemplateList.ClanName( popup->m_14 );
		Sheet_Painting( popup->m_14, 7, 40, 128 );
		Ui_Text( Sheet_Fit( name, 128 ), 7, 174, 128, UI_GOLD, name, UI_CENTER );
	}
	else
	{
		x = 39;
		w = 322;
		most = 176;
		if ( Ui_Lines( UI_HEAD, 0, 0, Ui_Inside( w ), 0, text ) <= most )
			font = UI_HEAD;
	}
	int tall = min( Ui_Lines( font, 0, 0, Ui_Inside( w ), 0, text ), most ), y = ( UI_TALL - tall ) / 2;
	if ( popup->m_14 < 0 )
	{
		Ui_Frame( g_UiWindow, x - 14, y - 11, w + 28, tall + 22 );
		if ( !Q_stricmp( STRING( popup->m_10 ), "interface/pop_ups/pop_up_8" ) )	// "this is where all information is displayed"
			Ui_Frame( g_SheetMark, x - 17, y - 14, w + 34, tall + 28 );
	}
	Sheet_TextBegin( (int)popup, x, y, w, y + tall );
	Sheet_Say( font, UI_INK, text );
	Sheet_TextEnd();
}

// Long answers, a line of the game's between them. Returns the one chosen, or -1.
static int Rows( const char *const *words, int count )
{
	enum { WIDE = 292 };
	static UiScroll s_Scroll;
	int tall[4], sum = 0, chosen = -1;
	for ( int i = 0; i < count; ++i )
		sum += tall[i] = Ui_Lines( UI_SPEECH, 0, 0, WIDE, 0, words[i] );
	int room = clamp( ( UI_FOOTER - sum ) / count, 10, 32 ), y = max( 0, ( UI_FOOTER - sum - count * room ) / 2 );
	Ui_ScrollBegin( &s_Scroll, 0, 0, UI_LOWER_WIDE, UI_FOOTER );
	for ( int i = 0; i < count; ++i )
	{
		int h = tall[i] + room, state = Ui_Spot( PART_ANSWER + i, 0, y, 313, h );
		bool meant = ( state & ( UI_FOCUS | UI_DOWN ) ) != 0;
		if ( i )
			Ui_Picture( "interface/pop_ups/pop_up_line", 28, y - 2, 256, 4 );
		if ( meant )
		{
			Ui_Fill( 1, y + 1, 311, h - 2, UI_RGB( 64, 12, 8 ) );
			Ui_Frame( g_UiPanel, 0, y, 313, h );
		}
		Ui_Lines( UI_SPEECH, 12, y + room / 2, WIDE, meant ? UI_GOLD : UI_INK, words[i] );
		if ( state & UI_CHOSEN )
			chosen = i;
		y += h;
	}
	Ui_ScrollEnd( sum + count * room );
	return chosen;
}

// "Ok", or "Yes" and "No", in the game's capsule
static int Capsules( const char *const *words, int count )
{
	int y = ( UI_FOOTER - 68 * count ) / 2 + 4, chosen = -1;
	for ( int i = 0; i < count; ++i, y += 68 )
	{
		int state = Ui_Spot( PART_ANSWER + i, 75, y, 169, 60 );
		Ui_Picture( "interface/pop_ups/pop_up_button", 75, y, 169, 60, UI_RGB( 255, 255, 255 ), 43 / 256.0f, 2 / 64.0f, 212 / 256.0f, 62 / 64.0f );
		Ui_Text( UI_HEAD, 75, y + 20, 169, state & ( UI_FOCUS | UI_DOWN ) ? UI_GOLD : UI_INK, words[i], UI_CENTER );
		if ( state & UI_CHOSEN )
			chosen = i;
	}
	return chosen;
}

static void Wizard()
{
	static Oe_PopUp *s_pShown;
	Oe_PopUp *popup = s_pLeaving ? s_pLeaving : CharWizard_Popup();
	const char *words[4], *box = NULL;
	int answers[4], count = 0;
	for ( int i = 0; i < 4; ++i )
	{
		Oe_PopUpAnswer &answer = popup->m_54[i];
		if ( !answer.Oe_IsOffered() )
			continue;
		if ( answer.m_byte_17 )
		{
			box = Words( answer );
			continue;
		}
		int at = count++;	// from the top down, as the old window has them: the last can stand in the first one's place
		for ( ; at && popup->m_54[answers[at - 1]].m_38.m_04 > answer.m_38.m_04; --at )
			answers[at] = answers[at - 1];
		answers[at] = i;
	}
	for ( int i = 0; i < count; ++i )
		words[i] = Words( popup->m_54[answers[i]] );
	if ( !count )	// a mod's mistake: its first answer, which is none, closes it
	{
		answers[count] = 0;
		words[count++] = "Ok";
	}
	bool question = popup->m_54[answers[0]].m_byte_1b;
	if ( Ui_Opened() || popup != s_pShown )
		Ui_SetFocus( PART_ANSWER + ( question ? 0 : count - 1 ) );	// "No" rather than "Yes"
	s_pShown = popup;
	Told( popup );

	Ui_Lower();
	Ui_Ground();
	int chosen = -1;
	if ( question )
		chosen = Rows( words, count );
	else if ( count > 1 || !Sheet_Show( STRING( popup->m_10 ) ) )
		chosen = Capsules( words, count );
	else if ( Ui_Action( GAMEPAD_A, words[0] ) )
		chosen = 0;
	Ui_Pressed( GAMEPAD_START );	// not the pause menu
	if ( question )
	{
		g_nSheetPage = SHEET_CLAN;	// where the sheet opens after them
		if ( Ui_Action( GAMEPAD_B, Sheet_String( "UIMiscStrs", 5 ) ) )
			s_pLeaving = Oe_PopUps.Find( "Misc_Popup_WarnCancel", 1 );
	}
	else if ( box ? Ui_Action( GAMEPAD_B, box ) : Ui_Pressed( GAMEPAD_B ) )
		chosen = count - 1;
	else
		box = NULL;
	if ( chosen < 0 )
		return;
	if ( !s_pLeaving )
	{
		bool nameless = !Q_stricmp( popup->GetName(), "Misc_Popup_NoName" );
		CharWizard_Answer( answers[chosen], box != NULL );
		if ( GetCharEditPanel()->IsVisible() )
			GetCharEditPanel()->m_pStats->OnCommand( "refresh" );	// it cancels or resets then: now, not with the paused server's next change
		if ( nameless )
			NewGame_Choose( PART_NAME );
		return;
	}
	bool leave = s_pLeaving->m_54[answers[chosen]].m_byte_1d;
	s_pLeaving = NULL;
	if ( leave )
		GetCharEditPanel()->m_pStats->ResetCharacter();
}

// ---- a line of the sheet's first page being filled in ----

static int s_nChoosing;		// its part, 0: none
static bool s_bBegun;
static int s_nSeen;			// the choice told about before a touch
static char s_szName[32];	// the engine's longest
static bool s_bMarked;		// the first key replaces it

void NewGame_Choose( int part )
{
	s_nChoosing = part;
	s_bBegun = true;
}

static void Begin()
{
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	s_bBegun = false;
	s_nSeen = s_nChoosing == PART_NAME ? PART_KEYS : PART_CHOICE + ( s_nChoosing == PART_CLAN ? player->GetCharTemplate() : player->m_iVHistoryID + 1 );
	Ui_SetFocus( s_nSeen );
	Oe_NameEntry->GetText( 0, s_szName, sizeof( s_szName ) );
	if ( Oe_NameIsUnset() )	// "Unnamed"
		*s_szName = 0;
	s_bMarked = *s_szName != 0;
}

static CharEditCharPanel *Old() { return static_cast<CharEditCharPanel *>( GetCharEditPanel()->Oe_m_pNewCharacter ); }

// Above: the clan's painting, and a heading for the text beside it
static void Painted( int clan, const char *heading )
{
	Ui_Ground();
	Sheet_Painting( clan, 8, 12, 128 );
	Ui_Heading( 146, 10, 246, "" );
	UiFont font = Sheet_Fit( heading, 246 );
	Ui_Shaded( font, 146, 20 - Ui_Tall( font ) / 2, 246, UI_GOLD, heading, UI_CENTER );
}

// A touch first tells about a choice, the next one takes it; the D-pad has told already
static bool Takes( int part, int state )
{
	bool seen = s_nSeen == part || state & UI_FOCUS;
	if ( state & ( UI_FOCUS | UI_CHOSEN ) )
		s_nSeen = part;
	return seen && state & UI_CHOSEN;
}

// B, and A for the finger; true when the choice meant is taken
static bool Footer( int now )
{
	if ( Ui_Action( GAMEPAD_B, UI_RETURN ) )
		s_nChoosing = 0;
	return Ui_Action( GAMEPAD_A, Sheet_String( "UIMiscStrs", 6 ), Ui_Focus() != now );
}

static void Clans()
{
	int now = C_BasePlayer::GetLocalPlayer()->GetCharTemplate(), meant = Ui_Focus() - PART_CHOICE, taken = -1;
	if ( meant < 2 || meant > 8 )
		meant = now;
	Painted( meant, g_cvCharTemplateList.ClanName( meant ) );
	for ( int i = 0, y = 150; i < g_cvDisciplineInfoList.m_iCount; ++i )
		if ( g_cvCharTemplateList[meant].m_pDisciplines[i] >= 0 && !g_cvDisciplineInfoList.GetInfo( i ).HiddenInCharEditor() )
		{
			Ui_Text( UI_BOLD, 8, y, 128, UI_INK, g_cvDisciplineInfoList.GetInfo( i ).m_name.ToCStr(), UI_CENTER );
			y += 18;
		}
	Sheet_TextBegin( meant, 146, 42, 248 );
	Sheet_Clan( meant );
	Sheet_TextEnd();

	Ui_Lower();
	Ui_Ground();
	for ( int i = 2; i <= 8; ++i )
	{
		int state, x = i < 6 ? ( i - 2 ) * 80 : ( i - 6 ) * 80 + 40, y = i < 6 ? 6 : 108;
		UiColor ink = Sheet_Cell( PART_CHOICE + i, x, y, 80, 98, &state );
		Sheet_Painting( i, x + 8, y + 7, 64 );
		Ui_Text( UI_BOLD, x, y + 77, 80, ink, g_cvCharTemplateList.ClanName( i ), UI_CENTER );
		if ( Takes( PART_CHOICE + i, state ) )
			taken = i;
	}
	if ( Footer( PART_CHOICE + now ) )
		taken = meant;
	if ( taken < 0 )
		return;
	s_nChoosing = 0;
	Old()->OnTextChanged( (char *)vamp_CharTemplateToStr( taken ) );	// it does nothing for the same clan
}

static void Histories()
{
	static UiScroll s_Scroll;
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	int now = player->m_iVHistoryID, meant = Ui_Focus() - PART_CHOICE - 1, taken = -2, y = 0;
	if ( meant < -1 || meant >= g_cvHistoryInfoList.m_nCount )
		meant = now;
	Painted( player->GetCharTemplate(), vamp_HistoryToStr( meant ) );
	Sheet_TextBegin( PART_HISTORY + meant, 146, 42, 248 );
	if ( meant >= 0 )
		Sheet_Say( UI_TEXT, UI_INK, g_cvHistoryInfoList[meant].m_Description.ToCStr() );
	Sheet_TextEnd();

	Ui_Lower();
	Ui_Ground();
	Ui_ScrollBegin( &s_Scroll, 0, 0, UI_LOWER_WIDE, UI_FOOTER );
	for ( int i = -1; i < g_cvHistoryInfoList.m_nCount; ++i )
		if ( Oe_HistoryIsAllowed( i ) )
		{
			int state;
			UiColor ink = Sheet_Cell( PART_CHOICE + 1 + i, 0, y, Ui_Inside( UI_LOWER_WIDE ), 30, &state );
			Ui_Text( UI_SPEECH, 14, y + 7, 290, ink, vamp_HistoryToStr( i ) );
			if ( Takes( PART_CHOICE + 1 + i, state ) )
				taken = i;
			y += 30;
		}
	Ui_ScrollEnd( y );
	if ( Footer( PART_CHOICE + 1 + now ) )
		taken = meant;
	if ( taken < -1 )
		return;
	s_nChoosing = 0;
	if ( taken != now )		// the points begin again with it
		Old()->OnTextChanged( (char *)( taken < 0 ? Sheet_String( "MiscStrs", 0 ) : vamp_HistoryToInternalStr( taken ) ) );
}

static void Name()
{
	int clan = C_BasePlayer::GetLocalPlayer()->GetCharTemplate();
	Painted( clan, *s_szName ? s_szName : "Name" );
	Sheet_TextBegin( clan, 146, 42, 248 );
	Sheet_Clan( clan );
	Sheet_TextEnd();

	Ui_Lower();
	Ui_Ground();
	Ui_Typewriter( "Name", s_szName, s_bMarked );
	int key = Ui_Keyboard( PART_KEYS, 61, false, NULL, true );
	if ( s_bMarked && key && key != '\n' )
	{
		*s_szName = 0;
		s_bMarked = false;
	}
	int length = strlen( s_szName );
	if ( key == '\b' && length )
		s_szName[length - 1] = 0;
	else if ( key >= ' ' && key != '"' && length < (int)sizeof( s_szName ) - 1 )	// it goes to the console between two "
	{
		s_szName[length] = key;
		s_szName[length + 1] = 0;
	}
	if ( key == '\n' )
		Oe_NameEntry->SetText( *s_szName ? s_szName : "Unnamed" );
	if ( Ui_Action( GAMEPAD_B, UI_RETURN ) || key == '\n' )
		s_nChoosing = 0;
}

// ---- the screen ----

static bool NewGame_Open()
{
	CharEditPanel *frame = GetCharEditPanel();
	if ( !frame || !frame->IsVisible() || !frame->Oe_m_bCreating || !frame->m_pStats )
		s_nChoosing = 0;
	return C_BasePlayer::GetLocalPlayer() && frame && ( s_nChoosing || Oe_WizardIsOpen() );
}

static void NewGame_Run()
{
	if ( Ui_Opened() )
		s_pLeaving = NULL;
	if ( Oe_WizardIsOpen() )
	{
		Wizard();
		return;
	}
	if ( s_bBegun )
		Begin();
	switch ( s_nChoosing )
	{
	case PART_NAME: Name(); break;
	case PART_CLAN: Clans(); break;
	case PART_HISTORY: Histories(); break;
	}
}

extern const UiScreen g_UiNewGame = { "newgame", NewGame_Open, NewGame_Run, 0 };

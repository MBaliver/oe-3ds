// The quest log: an area's quests on the lower screen, what the chosen one says on the upper. The old one
// (questlogpanel.cpp), a page in the character sheet's frame, stays alive unpainted: it keeps the area, and what is new.
#include "mod_names.h"
#include "client.h"
#include "cbase.h"
#include "c_baseplayer.h"
#include "chareditpanel.h"
#include "questlogpanel.h"
#include "game_shared/questjournal.h"
#include <vgui_controls/PropertySheet.h>
#include "sheet.h"

extern QuestJournal Oe_Quests;

enum { ACTIVE, COMPLETED, FAILED, KINDS };
struct Entry
{
	QuestInfo *quest;
	const char *text;
	int id, kind;
};
enum { ENTRIES = 64, FIRST = 10 };		// 21 quests in the game's largest area; ids: the tabs' are under FIRST
static Entry s_Entries[ENTRIES];

// As the old log has them: the open ones first, and of each kind the last changed first
static int Before( const void *a, const void *b )
{
	const Entry *left = (const Entry *)a, *right = (const Entry *)b;
	return left->kind != right->kind ? left->kind - right->kind : right->quest->m_iOrder - left->quest->m_iOrder;
}

static int Read( int area )
{
	int count = 0;
	for ( int i = 0; i < Oe_Quests.m_Details.Count() && count < ENTRIES; ++i )
	{
		QuestInfo *quest = Oe_Quests.GetQuest( i );
		if ( quest->m_iFileId != area || quest->m_iCurrentState < 0 || quest->m_iCompletionStates[quest->m_iCurrentState] < 0 )
			continue;
		QuestCompletionInfo *state = Oe_Quests.GetCompletionState( quest->m_iCompletionStates[quest->m_iCurrentState] );
		Entry entry = { quest, state->m_pDescription, FIRST + i, state->m_iType == 1 ? ACTIVE : state->m_iType == 2 ? COMPLETED : FAILED };
		s_Entries[count++] = entry;
	}
	qsort( s_Entries, count, sizeof( Entry ), Before );
	return count;
}

static const UiColor s_New = UI_RGB( 95, 255, 95 );
static const struct { const char *icon; UiColor name, frame; } s_Kinds[KINDS] = {
	{ "interface/charactermaintenance/cm_bubble_empty", UI_INK, UI_RGB( 255, 225, 120 ) },
	{ "hud/infobar_icons/quest_complete", UI_RGB( 150, 186, 96 ), UI_RGB( 190, 255, 110 ) },
	{ "hud/infobar_icons/botch", UI_RGB( 214, 74, 56 ), UI_RGB( 255, 110, 80 ) } };

// The old log's window for the quests of a kind
static void Window( int kind, int x, int y, int w, int h )
{
	// without the outermost line, where the clear part's magenta gets in
	static const UiFrame s_Open = { "interface/charactermaintenance/completedquest", 256, 128, 1, 1, 181, 126, 12, 2 };
	static const UiFrame s_Failed = { "interface/charactermaintenance/failedquest", 256, 128, 1, 1, 181, 126, 12, 2 };
	Ui_Frame( kind == FAILED ? s_Failed : s_Open, x, y, w, h, s_Kinds[kind].frame );
}

static void About( const Entry *entry, const char *title )
{
	enum { TITLE_X = 84, TITLE_WIDE = 308, TEXT_X = 14 };
	int kind = entry ? entry->kind : ACTIVE;
	UiColor color = entry && entry->quest->Oe_m_bNew ? s_New : UI_INK;
	Ui_Upper();
	Ui_Ground();
	Ui_Picture( "hud/questlogicon", 8, 4, 68, 53, UI_RGB( 255, 255, 255 ), 16 / 128.0f, 7 / 64.0f, 84 / 128.0f, 60 / 64.0f );
	int tall = Ui_Lines( UI_HEAD, 0, 0, TITLE_WIDE, 0, title );
	Ui_Lines( UI_HEAD, TITLE_X, 4 + ( 44 - tall ) / 2, TITLE_WIDE, color == s_New ? s_New : UI_GOLD, title, UI_CENTER );
	Ui_Picture( "interface/charactermaintenance/cm_divider", TITLE_X + ( TITLE_WIDE - 256 ) / 2, 47, 256, 16 );
	Window( kind, 1, 62, UI_UPPER_WIDE - 2, UI_TALL - 63 );
	static UiScroll s_Text;
	static int s_nEntry;
	if ( Ui_Opened() || s_nEntry != ( entry ? entry->id : 0 ) )
		s_Text.at = 0;
	s_nEntry = entry ? entry->id : 0;
	Ui_ScrollBegin( &s_Text, TEXT_X, 72, UI_UPPER_WIDE - 2 * TEXT_X, UI_TALL - 72 - 10 );
	int y = 0;
	if ( kind != ACTIVE )
	{
		Ui_Text( UI_BOLD, 0, 0, 0, s_Kinds[kind].name, Sheet_String( "UIQuestStrs", kind ) );
		y = 20;
	}
	if ( entry )
		y += Ui_Lines( UI_TEXT, 0, y, Ui_Inside( UI_UPPER_WIDE - 2 * TEXT_X ), color, entry->text );
	Ui_ScrollEnd( y );
}

static CharEditPanel *Frame()
{
	CharEditPanel *frame = GetCharEditPanel();
	return frame && frame->IsVisible() && frame->Oe_m_pQuestPage && frame->GetPropertySheet()->GetActivePage() == frame->Oe_m_pQuestPage ? frame : NULL;
}

static bool QuestLog_Open() { return C_BasePlayer::GetLocalPlayer() && Frame(); }

static void QuestLog_Run()
{
	static const UiFrame s_Mark = { "hud/selectionframe", 256, 256, 0, 55, 191, 127, 12, 1 };
	enum { TOP = UI_TOUCH + 4, AREAS = 4 };
	static UiScroll s_List;
	static int s_nArea, s_nChosen;
	CharEditPanel *frame = Frame();
	int area = C_BasePlayer::GetLocalPlayer()->Oe_m_nQuestArea;
	const char *areas[AREAS];
	for ( int i = 0; i < AREAS; ++i )
		areas[i] = Sheet_String( "UIQuestStrs", 3 + i );
	Ui_Lower();
	Ui_Ground();
	int turned = Ui_Tabs( 1, areas, AREAS, area );
	if ( turned != area )
		( (QuestLogPanel *)frame->Oe_m_pQuestPage )->Oe_ShowArea( area = turned );
	int count = Read( area ), chosen = -1;
	for ( int i = 0; i < count; ++i )
		if ( s_Entries[i].id == Ui_Focus() )
			chosen = i;
	bool other = Ui_Opened() || area != s_nArea;
	s_nArea = area;
	if ( count && ( chosen < 0 || other ) )
	{
		// it begins at the last that has changed since the log was closed
		chosen = 0;
		for ( int i = 0; i < count; ++i )
		{
			const QuestInfo *quest = s_Entries[i].quest, *best = s_Entries[chosen].quest;
			if ( quest->Oe_m_bNew && ( !best->Oe_m_bNew || quest->m_iOrder > best->m_iOrder ) )
				chosen = i;
		}
		s_List.at = 0;
		Ui_SetFocus( s_Entries[chosen].id );
	}

	if ( chosen != s_nChosen && ( chosen == 0 || chosen == count - 1 ) )
		s_List.at = chosen ? s_List.tall : 0;	// with its heading, or the window's end
	s_nChosen = chosen;
	Ui_ScrollBegin( &s_List, 0, TOP, UI_LOWER_WIDE, UI_FOOTER - 2 - TOP );
	int y = 0, wide = Ui_Inside( UI_LOWER_WIDE );
	for ( int i = 0; i < count; ++i )
	{
		const Entry &entry = s_Entries[i];
		if ( !i || entry.kind != s_Entries[i - 1].kind )
		{
			int last = i;
			while ( last < count && s_Entries[last].kind == entry.kind )
				++last;
			y += i ? 8 : 0;
			y += Ui_Heading( 0, y, wide, Sheet_String( "UIQuestStrs", entry.kind ) );
			Window( entry.kind, 0, y, wide, ( last - i ) * UI_TOUCH + 8 );
			y += 4;
		}
		Ui_Spot( entry.id, 4, y, wide - 8, UI_TOUCH );
		if ( i == chosen )
		{
			Ui_Fill( 5, y + 1, wide - 10, UI_TOUCH - 2, UI_RGB( 64, 12, 8 ) );
			Ui_Frame( s_Mark, 4, y, wide - 8, UI_TOUCH );
		}
		bool fresh = entry.quest->Oe_m_bNew;
		Ui_Picture( fresh && entry.kind == ACTIVE ? "hud/infobar_icons/quest_log_updated" : s_Kinds[entry.kind].icon, 12, y + 6, 16, 16 );
		Ui_Shaded( UI_TEXT, 34, y + ( UI_TOUCH - Ui_Tall( UI_TEXT ) ) / 2, wide - 43, fresh ? s_New : s_Kinds[entry.kind].name, entry.quest->m_pDisplayName );
		y += UI_TOUCH;
		if ( i + 1 == count || s_Entries[i + 1].kind != entry.kind )
			y += 4;
	}
	Ui_ScrollEnd( y );
	if ( !count )
		Ui_Text( UI_TEXT, 0, 112, UI_LOWER_WIDE, UI_DIM, "No quests here", UI_CENTER );

	// START closes it, as Escape did: under the menu it would stay, and the world would run on when the menu closes
	bool close = Ui_Action( GAMEPAD_B, UI_CLOSE ) || Ui_Pressed( GAMEPAD_START ), sheet = Ui_Action( GAMEPAD_BACK, Sheet_String( "UITabStrs", 1 ) );
	About( count ? &s_Entries[chosen] : NULL, count ? s_Entries[chosen].quest->m_pDisplayName : areas[area] );
	frame->Oe_m_bQuestAsked = 1;	// else the first hiding after "questlog" only sets this
	if ( close )
		frame->UserCmd_Hide( 1 );
	else if ( sheet )
		frame->SetActiveTab( 1 );
}

extern const UiScreen g_UiQuestLog = { "questlog", QuestLog_Open, QuestLog_Run, 0 };

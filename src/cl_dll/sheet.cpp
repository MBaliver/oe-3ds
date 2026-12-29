// The character sheet, in the game and for a new character. The old one (chareditpanel.cpp and its pages) stays alive
// unpainted: it keeps the points and the rules, and does what its buttons did.
#include "mod_names.h"
#include "client.h"
#include "cbase.h"
#include "cdll_int.h"
#include "c_baseplayer.h"
#include "chartemplate.h"
#include "vstringtable.h"
#include "vstatinfo.h"
#include "vfeat.h"
#include "vfeatlist.h"
#include "chareditpanel.h"
#include "chareditstatspanel.h"
#include "chareditcharpanel.h"
#include "vamp_support_general_strings.h"
#include "convar.h"
#include <vgui_controls/PropertySheet.h>
#include <vgui_controls/TextEntry.h>
#include "sheet.h"

extern IVEngineClient *engine;
extern CVStatInfoList_t g_cvAbilityInfoList;
extern ConVar vchar_edit_histories;

// vdata/system/stats.txt, its attributes in their order
enum { STAT_CLAN = 10, STAT_GENDER, STAT_HUMANITY = 27, STAT_MASQUERADE = 28, STAT_EXPERIENCE = 34 };
// The parts: a stat is 100 * its list + its index in it, its "+" 400 more
enum { PART_STAT = 100, PART_PLUS = 400, PART_FEAT = 900 };
enum { TOP = UI_TOUCH + 3, BOTTOM = UI_FOOTER };	// what the tabs and the footer leave

static const UiColor WHITE = UI_RGB( 255, 255, 255 ), DARK = UI_RGB( 80, 74, 70 ), BAD = UI_RGB( 236, 96, 72 );

int g_nSheetPage = SHEET_ATTRIBUTES;
static bool s_bShown;	// only to look at, under a help window

static bool Creating() { return GetCharEditPanel()->Oe_m_bCreating != 0; }

const char *Sheet_String( const char *table, int index ) { return g_cvStringTableList.GetTableByName( table )->NameOfIndex( index ); }

// ---- the stats, as the old sheet has them ----

static struct { CVStatInfoList_t *names; const int *bought, *now, *before; } s_Lists[3];	// before: when the sheet opened

static void ReadLists()
{
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	CharEditPanel *frame = GetCharEditPanel();
	s_Lists[0].names = &g_cvAttributeInfoList;
	s_Lists[0].bought = player->m_iVAttributesBase;
	s_Lists[0].now = player->m_iVAttributesCurrent;
	s_Lists[0].before = frame->Oe_m_Attributes;
	s_Lists[1].names = &g_cvAbilityInfoList;
	s_Lists[1].bought = player->m_iVAbilitiesBase;
	s_Lists[1].now = player->m_iVAbilitiesCurrent;
	s_Lists[1].before = frame->Oe_m_Abilities;
	s_Lists[2].names = &g_cvDisciplineInfoList;
	s_Lists[2].bought = player->m_iVDisciplinesBase;
	s_Lists[2].now = player->m_iVDisciplinesCurrent;
	s_Lists[2].before = frame->Oe_m_Disciplines;
}

static CVStatInfo_t &Info( int list, int stat ) { return s_Lists[list].names->GetInfo( stat ); }

// The category a new character's points for it come from: three of attributes, three of abilities, the Disciplines
static int Category( int list, int stat ) { return list == 0 ? ( stat - 1 ) / 3 : list == 1 ? 3 + ( stat - 1 ) / 4 : 6; }

static int Points( int category )
{
	return Creating() ? GetCharEditPanel()->m_pStats->m_records.m_entries[category].m_value : s_Lists[0].now[STAT_EXPERIENCE];
}

// What the next dot costs, 0 when there is none to buy
static int Cost( int list, int stat )
{
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	if ( s_Lists[list].bought[stat] >= Info( list, stat ).MaxBuy( player ) || ( Creating() && list == 0 && stat == STAT_HUMANITY ) )
		return 0;
	CVTSDependency data( list, stat );
	return Creating() ? 1 : data.Oe_RaiseCost( player );
}

// Whether a dot can be bought or given back: only one of this visit goes back
static bool Can( int list, int stat, bool more )
{
	if ( !more )
		return s_Lists[list].now[stat] > s_Lists[list].before[stat] && s_Lists[list].bought[stat] > ( list == 0 );
	int cost = Cost( list, stat );
	return cost && cost <= Points( Category( list, stat ) );
}

static void Change( int list, int stat, bool more )
{
	CharEditPanel *frame = GetCharEditPanel();
	const char *name = Info( list, stat ).m_lookupName.ToCStr();
	if ( list == 0 && stat == STAT_HUMANITY )
		frame->OnCommand( more ? "H 10" : "H 0" );
	else if ( more || Creating() )
	{
		char command[80];
		sprintf( command, "v %d %s", more ? 9 : 0, name );
		frame->m_pStats->Oe_m_nCategory = Category( list, stat );
		frame->m_pStats->OnCommand( command );
	}
	else	// in the game the old sheet takes no "v 0"
	{
		char command[80];
		sprintf( command, "vstats sell %s 1", name );
		engine->ServerCmd( command, true );
	}
}

// ---- what the pages are made of ----

// The street behind the old sheet, on the upper screen, in the dark from y down: there the text is
static void Street( int y )
{
	Ui_Picture( "interface/charactermaintenance/background", 0, 0, UI_UPPER_WIDE, UI_TALL, UI_RGB( 150, 150, 150 ), 0, 0, 1, 0.75f );
	for ( int i = 0; i < 8; ++i )
		Ui_Fill( 0, y + 2 * i, UI_UPPER_WIDE, i < 7 ? 2 : UI_TALL - y, UI_RGBA( 8, 6, 6, 26 * ( i + 1 ) ) );
}

void Sheet_Turn( int page )
{
	g_nSheetPage = page;
	// the old frame tells only its open page of a change
	CharEditPanel *frame = GetCharEditPanel();
	vgui::Panel *old = page != SHEET_CLAN ? (vgui::Panel *)frame->m_pStats : Creating() ? frame->Oe_m_pNewCharacter : frame->Oe_m_pClanPage;
	if ( frame->GetPropertySheet()->GetActivePage() != old )
		frame->GetPropertySheet()->SetActivePage( old );
}

static int Tabs( int page )
{
	const char *names[SHEET_PAGES] = { g_cvAttributeInfoList.GetInfo( STAT_CLAN ).m_name.ToCStr(), g_cvAttributeInfoList.m_Name.ToCStr(),
		g_cvAbilityInfoList.m_Name.ToCStr(), g_cvDisciplineInfoList.m_Name.ToCStr(), STRING( Oe_Feats.m_iName ) };
	return Ui_Tabs( 1, names, SHEET_PAGES, page );
}

// The clan's round painting; its symbol for one without
void Sheet_Painting( int clan, int x, int y, int size )
{
	const char *icon = g_cvCharTemplateList[clan].ClanIcon();
	char name[64];
	sprintf( name, "hud/catagory_icons/d%s", strrchr( icon, '_' ) );
	Ui_Picture( clan >= 2 && clan <= 8 ? name : icon, x, y, size, size );
}

UiFont Sheet_Fit( const char *text, int w )
{
	const UiFont fonts[] = { UI_HEAD, UI_BOLD, UI_TEXT };
	for ( int i = 0; i < ARRAYSIZE( fonts ); ++i )
		if ( Ui_Wide( fonts[i], text ) <= w )
			return fonts[i];
	return UI_SMALL;
}

static UiScroll s_Text;
static int s_nContent, s_nX, s_nBottom, s_nWide, s_nY;

void Sheet_TextBegin( int content, int x, int y, int w, int bottom )
{
	if ( content != s_nContent )
		s_Text.at = 0;
	s_nContent = content;
	s_nX = x;
	s_nBottom = bottom;
	s_nWide = Ui_Inside( w );
	s_nY = 0;
	Ui_ScrollBegin( &s_Text, x, y, w, bottom - y );
}

void Sheet_Say( UiFont font, UiColor color, const char *text )
{
	if ( *text )
		s_nY += Ui_Lines( font, 0, s_nY, s_nWide, color, text ) + 3;
}

void Sheet_TextEnd()
{
	Ui_ScrollEnd( s_nY - 3 );
	if ( s_Text.at >= s_Text.tall - s_Text.view )
		return;
	// more below: its last line fades under what shows it
	int right = s_nX + s_nWide, y = s_nBottom - 20;
	for ( int i = 0; i < 5; ++i )
		Ui_Fill( s_nX, y + 4 * i, s_nWide, 4, UI_RGBA( 8, 6, 6, 70 + 45 * i ) );
	Ui_Text( UI_SMALL, s_nX, y + 7, s_nWide - 14, UI_GOLD, "C-stick", UI_RIGHT );
	for ( int i = 0; i < 5; ++i )
		Ui_Fill( right - 10 + i, y + 12 + i, 9 - 2 * i, 1, UI_GOLD );
}

static const char *Bubble( int list, int stat, int dot )
{
	const auto &of = s_Lists[list];
	return dot >= of.now[stat] ? "interface/charactermaintenance/cm_bubble_empty" : dot >= of.before[stat] ? "interface/charactermaintenance/cm_bubble_pending" :
		dot >= of.bought[stat] ? "interface/charactermaintenance/cm_bubble_bonus" : "interface/charactermaintenance/cm_bubble_filled";
}

static void Dots( int x, int y, int count, int list, int stat, int step = 15 )
{
	for ( int i = 0; i < count; ++i )
		Ui_Picture( Bubble( list, stat, i ), x + i * step, y, 16, 16 );
}

// The one the upper screen tells about has a frame, thinner than a button's, and its name in gold
UiColor Sheet_Cell( int part, int x, int y, int w, int h, int *asked )
{
	int state = s_bShown ? 0 : Ui_Spot( part, x, y, w, h );
	if ( asked )
		*asked = state;
	if ( Ui_Focus() != part )
		return UI_INK;
	if ( state & UI_FOCUS )
		Ui_Fill( x + 1, y + 1, w - 2, h - 2, UI_RGB( 64, 12, 8 ) );
	Ui_Frame( g_UiPanel, x, y, w, h );
	return UI_GOLD;
}

// The red "+", in the left end of a place to touch
static void Plus( int list, int stat, int x, int y, int w, int h )
{
	int state = s_bShown ? 0 : Ui_Spot( PART_PLUS + 100 * ( list + 1 ) + stat, x, y, w, h, true );
	bool can = Can( list, stat, true );
	Ui_Picture( can && ( state & UI_DOWN ) ? "interface/charactermaintenance/cm_equipbuyarmor_dwn" : "interface/charactermaintenance/cm_equipbuyarmor_up",
		x - 1, y + ( h - 32 ) / 2, 32, 32, can ? WHITE : DARK );
	if ( !( state & UI_CHOSEN ) )
		return;
	Ui_SetFocus( PART_STAT * ( list + 1 ) + stat );
	if ( can )
		Change( list, stat, true );
}

// What the next dot costs. A new character pays with the points in the headings, one each.
static void Price( int list, int stat, int x, int y )
{
	int cost = Cost( list, stat );
	char text[16] = "--";
	if ( cost )
		sprintf( text, "%d XP", cost );
	if ( !Creating() )
		Ui_Text( UI_SMALL, x, y, 0, Can( list, stat, true ) ? UI_GOLD : UI_DIM, text );
}

static void Stat( int list, int stat, int x, int y, int w, int h )
{
	int gap = ( h - 40 ) / 4;
	UiColor ink = Sheet_Cell( PART_STAT * ( list + 1 ) + stat, x, y - 1, w, h + 1 );
	Ui_Text( UI_TEXT, x + 4, y + gap, w - 6, ink, Info( list, stat ).m_name.ToCStr() );
	Dots( x + 2, y + 2 * gap + 12, 5, list, stat, 14 );
	Price( list, stat, x + 5, y + 3 * gap + 27 );
	Plus( list, stat, x + w - 31, y + 12, 31, h - 12 );
}

// A column's name between the game's lines, as the old sheet has them
static void Heading( int x, int w, UiColor color, const char *text )
{
	const char *line = "interface/charactermaintenance/cm_divider";
	int side = ( w - Ui_Wide( UI_BOLD, text ) ) / 2 - 3;
	Ui_Text( UI_BOLD, x, TOP + 1, w, color, text, UI_CENTER );
	Ui_Picture( line, x, TOP + 4, side, 8, WHITE, 6 / 256.0f, 5 / 16.0f, ( 6 + side ) / 256.0f, 13 / 16.0f );
	Ui_Picture( line, x + w - side, TOP + 4, side, 8, WHITE, ( 252 - side ) / 256.0f, 5 / 16.0f, 252 / 256.0f, 13 / 16.0f );
}

// Three categories side by side
static void Grid( int list, int rows )
{
	const int HEAD = 17;
	int tall = ( BOTTOM - TOP - HEAD ) / rows;
	for ( int column = 0; column < 3; ++column )
	{
		int x = column * 107, points = Creating() ? Points( list * 3 + column ) : 0;
		char text[64];
		sprintf( text, points ? "%s (%d)" : "%s", Sheet_String( list ? "AbilityGroup" : "AttributeGroup", column ), points );
		Heading( x, 106, points ? UI_GOLD : UI_DIM, text );
		for ( int row = 0; row < rows; ++row )
			Stat( list, 1 + column * rows + row, x, TOP + HEAD + row * tall, 106, tall );
	}
}

static bool HasDiscipline( int i )
{
	return s_Lists[2].now[i] >= 0 && s_Lists[2].now[i] <= 5 && !Info( 2, i ).HiddenInCharEditor();
}

// hud/disciplines/auspex of hud/disciplines/auspex_sel
static const char *DisciplineArt( int i, const char *end )
{
	static char s_name[96];
	Q_strncpy( s_name, Info( 2, i ).m_iszGfxHud[0].ToCStr(), sizeof( s_name ) - 16 );
	char *tail = strrchr( s_name, '_' );
	strcpy( tail ? tail : s_name + strlen( s_name ), end );
	return s_name;
}

// Their medallions as they are, the dots in the five sockets on them
static void Disciplines()
{
	enum { WIDE = 106, TALL = BOTTOM - TOP };
	static const unsigned char s_Sockets[5][2] = { { 9, 87 }, { 26, 95 }, { 44, 99 }, { 62, 95 }, { 79, 87 } };
	static UiScroll s_Scroll;	// a clan has three; the console can give more
	int count = 0;
	Ui_ScrollBegin( &s_Scroll, 0, TOP, UI_LOWER_WIDE, TALL );
	for ( int i = 0; i < 17; ++i )
		if ( HasDiscipline( i ) )
		{
			int x = 1 + count % 3 * WIDE, y = count / 3 * TALL;
			++count;
			UiColor ink = Sheet_Cell( PART_STAT * 3 + i, x, y, WIDE, TALL );
			Ui_Picture( DisciplineArt( i, "_base" ), x, y + 4, WIDE, 116, WHITE, 11 / 128.0f, 11 / 128.0f, 117 / 128.0f, 127 / 128.0f );
			for ( int dot = 0; dot < min( s_Lists[2].now[i], 5 ); ++dot )
				Ui_Picture( Bubble( 2, i, dot ), x + s_Sockets[dot][0], y + 4 + s_Sockets[dot][1], 16, 16 );
			Ui_Text( UI_TEXT, x + 2, y + 122, WIDE - 4, ink, Info( 2, i ).m_name.ToCStr(), UI_CENTER );
			Plus( 2, i, x + 20, y + 137, WIDE - 22, TALL - 139 );
			Price( 2, i, x + 55, y + 151 );
		}
	Ui_ScrollEnd( ( count + 2 ) / 3 * TALL );
}

// ---- feats: what the stats add up to ----

struct FeatGroup
{
	int count, type, y, ids[5];
};
extern FeatGroup Oe_FeatGroups[5];	// chareditstatspanel.cpp; type 1 is a mortal's, 2 a vampire's

static bool HasGroup( int i ) { return !Oe_FeatGroups[i].type || ( Oe_FeatGroups[i].type == 2 ) == C_BasePlayer::GetLocalPlayer()->IsKindred(); }

static void FeatValue( char *text, CVFeat *feat )
{
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	int bonus = feat->Oe_BonusValue( player );
	sprintf( text, bonus ? "%d (+%d)" : "%d", feat->Oe_FullValue( player ), bonus );
}

static void Feats()
{
	int column = 0;
	for ( int i = 0; i < 5; ++i )
		if ( HasGroup( i ) )
		{
			const FeatGroup &group = Oe_FeatGroups[i];
			int x = column * 80;
			Heading( x, 79, UI_DIM, Sheet_String( "FeatGroup", column++ ) );
			for ( int j = 0; j < group.count; ++j )
			{
				CVFeat *feat = Oe_Feats.FindById( group.ids[j] );
				int y = TOP + 18 + j * 32;
				char text[32];
				FeatValue( text, feat );
				bool changed = feat->Oe_BaseValue( C_BasePlayer::GetLocalPlayer() ) != atoi( text ) || strchr( text, '+' );
				UiColor ink = Sheet_Cell( PART_FEAT + group.ids[j], x, y, 79, 31 );
				Ui_Text( UI_TEXT, x + 1, y + 2, 77, ink, STRING( feat->m_iName ), UI_CENTER );
				Ui_Text( UI_BOLD, x + 2, y + 16, 75, changed ? UI_RGB( 120, 150, 255 ) : UI_GOLD, text, UI_CENTER );
			}
		}
}

// ---- the clan's page in the game: Humanity, the Masquerade, and what the old sheet's other buttons did ----

static bool Button( int part, int x, const char *text, bool enabled )
{
	enum { Y = 178, WIDE = 159, TALL = 34 };
	if ( !s_bShown )
		return Ui_Button( part, x, Y, WIDE, TALL, text, enabled );
	Ui_Frame( g_UiPanel, x, Y, WIDE, TALL );
	Ui_Text( UI_BOLD, x, Y + 10, WIDE, UI_INK, text, UI_CENTER );
	return false;
}

static bool Changed()
{
	for ( int list = 0; list < 3; ++list )
		for ( int i = 0; i < s_Lists[list].names->m_iCount; ++i )
			if ( ( list != 0 || i < STAT_CLAN || i == STAT_HUMANITY ) && s_Lists[list].now[i] != s_Lists[list].before[i] )
				return true;
	return false;
}

static bool Unspent() { return Creating() && !GetCharEditPanel()->m_pStats->m_nSelection; }
static bool AutoLevels() { return Oe_AutoLevelKind( 0 ) != -1; }	// while the sheet is open the server has it switched off

static void Buttons()	// a new character's page has them too
{
	CharEditStatsPanel *old = GetCharEditPanel()->m_pStats;
	bool spend = Unspent();
	if ( Button( PART_RESET, 0, Sheet_String( "UIMiscStrs", spend ? 22 : 16 ), Creating() || Changed() ) )
		old->OnCommand( spend ? "AutoSpendPoints" : "reset" );
	if ( Button( PART_AUTO, 161, Sheet_String( "UIMiscStrs", AutoLevels() ? 21 : 20 ), !Creating() || !old->Oe_PointsLeft() ) )
		old->OnCommand( AutoLevels() ? "AutoLevelOff" : "AutoLevelOn" );
}

static void Clan()
{
	int clan = C_BasePlayer::GetLocalPlayer()->GetCharTemplate(), y = TOP;
	UiColor ink = Sheet_Cell( PART_CLAN, 0, y, UI_LOWER_WIDE, 46 );
	Ui_Picture( g_cvCharTemplateList[clan].ClanIcon(), 10, y + 7, 32, 32 );
	Ui_Text( UI_HEAD, 54, y + 12, 260, ink, g_cvCharTemplateList.ClanName( clan ) );
	y += 48;
	ink = Sheet_Cell( PART_STAT + STAT_HUMANITY, 0, y, UI_LOWER_WIDE, 48 );
	Ui_Text( UI_BOLD, 10, y + 6, 200, ink, Info( 0, STAT_HUMANITY ).m_name.ToCStr() );
	Dots( 8, y + 24, 10, 0, STAT_HUMANITY );
	Price( 0, STAT_HUMANITY, 240, y + 18 );
	Plus( 0, STAT_HUMANITY, 278, y, 42, 48 );
	y += 50;
	ink = Sheet_Cell( PART_STAT + STAT_MASQUERADE, 0, y, UI_LOWER_WIDE, 46 );
	Ui_Text( UI_BOLD, 10, y + 16, 100, ink, Info( 0, STAT_MASQUERADE ).m_name.ToCStr() );
	for ( int i = 0; i < 5; ++i )
	{
		int x = 124 + i * 38;
		bool broken = i < s_Lists[0].now[STAT_MASQUERADE];
		Ui_Picture( "hud/sneak_icon_obfuscated", x, y + 5, 24, 36, broken ? DARK : WHITE, 20 / 64.0f, 16 / 64.0f, 44 / 64.0f, 52 / 64.0f );
		if ( broken )
			Ui_Picture( "interface/charactermaintenance/cm_masquerade_strike", x - 4, y + 7, 32, 32 );
	}
	Buttons();
}

// ---- a new character's first page: lines to fill in ----

static bool Line( int part, int &y, int h, const char *label, const char *value, const char *icon = NULL )
{
	int state, x = 100, w = 212;
	UiColor ink = Sheet_Cell( part, 0, y, UI_LOWER_WIDE, h, &state );
	Ui_Text( UI_BOLD, 10, y + h / 2 - 8, 84, UI_DIM, label );
	Ui_Picture( "interface/pop_ups/pop_up_line", x - 4, y + h - 6, w, 4, WHITE, 22 / 256.0f, 0, ( 22 + w ) / 256.0f, 1 );
	if ( icon )
	{
		Ui_Picture( icon, x, y + h / 2 - 18, 32, 32 );
		x += 38;
		w -= 38;
	}
	UiFont font = Sheet_Fit( value, w );
	Ui_Text( font, x, y + ( h - Ui_Tall( font ) ) / 2 - 2, w, ink, value );
	y += h;
	return ( state & UI_CHOSEN ) != 0;
}

static void Front()
{
	CharEditPanel *frame = GetCharEditPanel();
	CharEditStatsPanel *old = frame->m_pStats;
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	int clan = player->GetCharTemplate(), history = player->m_iVHistoryID, other = !s_Lists[0].now[STAT_GENDER];
	bool histories = vchar_edit_histories.GetBool(), skips = old->m_pSkipIntroButton != NULL;
	int y = TOP + 1, h = min( 144 / ( 3 + histories + skips ), 40 );
	char name[64];
	Oe_NameEntry->GetText( 0, name, sizeof( name ) );
	if ( Line( PART_NAME, y, h, "Name", name ) )
		NewGame_Choose( PART_NAME );
	if ( Line( PART_CLAN, y, h, Info( 0, STAT_CLAN ).m_name.ToCStr(), g_cvCharTemplateList.ClanName( clan ), g_cvCharTemplateList[clan].ClanIcon() ) )
		NewGame_Choose( PART_CLAN );
	if ( Line( PART_GENDER, y, h, Info( 0, STAT_GENDER ).m_name.ToCStr(), vamp_GenderToStr( !other ) ) && vamp_GenderIsValid( other ) )
		static_cast<CharEditCharPanel *>( frame->Oe_m_pNewCharacter )->OnTextChanged( (char *)vamp_GenderToStr( other ) );
	if ( histories && Line( PART_HISTORY, y, h, STRING( g_cvHistoryInfoList.m_iName ), vamp_HistoryToStr( history ) ) )
		NewGame_Choose( PART_HISTORY );
	if ( skips )
	{
		bool skip = old->m_pSkipIntroButton->IsSelected();
		if ( Line( PART_SKIP, y, h, Sheet_String( "UIMiscStrs", 31 ), "" ) )
		{
			old->m_pSkipIntroButton->SetSelected( !skip );
			old->OnCommand( "SkipIntro" );
		}
		Ui_Picture( skip ? "interface/charactermaintenance/cm_bubble_filled" : "interface/charactermaintenance/cm_bubble_empty", 100, y - h / 2 - 10, 16, 16 );
	}
	Buttons();
}

// ---- the upper screen ----

static bool s_bTried;	// Accept, with points left

static int Count( const char *icon, int x, int y, int stat, int value )
{
	char text[64];
	sprintf( text, "%s %d", Info( 0, stat ).m_name.ToCStr(), value );
	Ui_Picture( icon, x, y, 16, 16 );
	return x + 20 + Ui_Text( UI_BOLD, x + 20, y + 1, 0, UI_INK, text ) + 14;
}

static void Header()
{
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	int clan = player->GetCharTemplate();
	char name[64];
	Oe_NameEntry->GetText( 0, name, sizeof( name ) );
	Sheet_Painting( clan, 4, 1, 64 );
	Ui_Shaded( Sheet_Fit( name, 316 ), 76, 4, 316, UI_GOLD, name );
	Ui_Text( UI_BOLD, 76, 28, 0, UI_INK, g_cvCharTemplateList.ClanName( clan ) );
	int left = Creating() ? GetCharEditPanel()->m_pStats->Oe_PointsLeft() : 0, x = 76;
	s_bTried &= left != 0;
	if ( s_bTried )
		Ui_Text( UI_BOLD, x, 45, 316, BAD, Sheet_String( "UIMiscStrs", 18 ) );
	else
		x = Count( "hud/infobar_icons/humanity_gain", x, 45, STAT_HUMANITY, s_Lists[0].now[STAT_HUMANITY] );
	if ( Creating() )
	{
		sprintf( name, "%s: %d", Sheet_String( "CostStrings", 5 ), left );
		Ui_Text( UI_BOLD, 200, 28, 192, left ? UI_GOLD : UI_DIM, name, UI_RIGHT );
	}
	else
	{
		Count( "hud/infobar_icons/masquerade_violation", x, 45, STAT_MASQUERADE, 5 - s_Lists[0].now[STAT_MASQUERADE] );
		Count( "hud/infobar_icons/experience_rewarded", 262, 27, STAT_EXPERIENCE, s_Lists[0].now[STAT_EXPERIENCE] );
	}
	Ui_Picture( "interface/charactermaintenance/cm_divider", 72, 58, 256, 16 );
}

static void AboutStat( int list, int stat )
{
	CVStatInfo_t &info = Info( list, stat );
	int bought = s_Lists[list].bought[stat], now = s_Lists[list].now[stat], count = list == 0 && stat == STAT_HUMANITY ? 10 : 5;
	int right = list == 2 ? 322 : 392, category = Category( list, stat );
	bool counts = list != 0 || stat != STAT_MASQUERADE;
	char text[64];
	Ui_Text( UI_HEAD, 10, 72, right - 10 - count * 15 - 66, UI_GOLD, info.m_name.ToCStr() );
	if ( counts )
	{
		Dots( right - count * 15, 74, count, list, stat );
		sprintf( text, now != bought ? "%d (%+d)" : "%d", now, now - bought );
		Ui_Text( UI_NUMBER, right - count * 15 - 66, 73, 60, UI_INK, text, UI_RIGHT );
		int cost = Cost( list, stat );
		if ( Creating() )
			sprintf( text, "Points for %s: %d", Sheet_String( "StatCategoryTitles", category ), Points( category ) );
		else if ( cost )
			sprintf( text, "%s: %d XP", Sheet_String( "CostStrings", bought > 0 ? 0 : 4 ), cost );
		else
			sprintf( text, "%s: --", Sheet_String( "CostStrings", 0 ) );
		Ui_Text( UI_BOLD, 10, 94, 0, UI_INK, text );
	}
	if ( list == 2 )
	{
		Ui_Picture( DisciplineArt( stat, "_base" ), 328, 74, 64, 64 );
		Ui_Picture( DisciplineArt( stat, "_fullbright" ), 328, 74, 64, 64 );
	}
	Sheet_TextBegin( PART_STAT * ( list + 1 ) + stat, 10, counts ? 112 : 96, right - 10 );
	Sheet_Say( UI_TEXT, UI_INK, info.m_iszHelpText.ToCStr() );
	Sheet_Say( UI_TEXT, UI_INK, info.m_iszHelpText2.ToCStr() );
	if ( list == 2 )
		for ( int i = 0; i < info.GetMaxValue() && i < 5; ++i )
		{
			UiColor color = i < now ? UI_INK : i == now ? UI_GOLD : UI_DIM;
			Sheet_Say( UI_BOLD, color, info.m_iszHelpTextH[i].ToCStr() );
			Sheet_Say( UI_TEXT, color, info.m_iszHelpTextL[i].ToCStr() );
		}
	else if ( list == 1 || stat < STAT_CLAN )
	{
		// the feats it counts for
		CVTSDependency self( list, stat );
		char feats[256] = "";
		for ( int i = 0; i < 5; ++i )
			for ( int j = 0; HasGroup( i ) && j < Oe_FeatGroups[i].count; ++j )
			{
				CVFeat *feat = Oe_Feats.FindById( Oe_FeatGroups[i].ids[j] );
				for ( int k = 0; k < feat->m_nBaseCount; ++k )
					if ( feat->m_pBase[k].Oe_DependsOn( self ) )
					{
						FeatValue( text, feat );
						int used = strlen( feats );
						Q_snprintf( feats + used, sizeof( feats ) - used, "%s%s %s", used ? ", " : "", STRING( feat->m_iName ), text );
					}
			}
		if ( *feats )
		{
			Sheet_Say( UI_BOLD, UI_GOLD, STRING( Oe_Feats.m_iName ) );
			Sheet_Say( UI_TEXT, UI_INK, feats );
		}
		Sheet_Say( UI_BOLD, UI_GOLD, Sheet_String( "StatCategoryTitles", category ) );
		int clan = C_BasePlayer::GetLocalPlayer()->GetCharTemplate();
		Sheet_Say( UI_TEXT, UI_DIM, Sheet_String( Creating() ? Sheet_String( "StatCategoryLine2", clan ) : "StatCategoryLine1", category ) );
	}
	Sheet_TextEnd();
}

static void AboutFeat( int id )
{
	CVFeat *feat = Oe_Feats.FindById( id );
	char text[64];
	FeatValue( text, feat );
	Ui_Text( UI_HEAD, 10, 72, 300, UI_GOLD, STRING( feat->m_iName ) );
	Ui_Text( UI_HEAD, 292, 72, 100, UI_GOLD, text, UI_RIGHT );
	Sheet_TextBegin( PART_FEAT + id, 10, 98, 382 );
	Sheet_Say( UI_TEXT, UI_INK, STRING( feat->m_iHelpText ) );
	for ( int i = 0; i < feat->m_nBaseCount; ++i )
	{
		sprintf( text, "%s %d", feat->m_pBase[i].ToStr(), feat->m_pBase[i].ToRank( C_BasePlayer::GetLocalPlayer() ) );
		Sheet_Say( UI_BOLD, UI_DIM, text );
	}
	Sheet_TextEnd();
}

void Sheet_Clan( int id )
{
	CVCharTemplate_t &clan = g_cvCharTemplateList[id];
	Sheet_Say( UI_TEXT, UI_GOLD, clan.m_shortDescription.ToCStr() );
	Sheet_Say( UI_TEXT, BAD, clan.m_shortPenaltyDescription.ToCStr() );
	Sheet_Say( UI_TEXT, UI_INK, clan.m_description.ToCStr() );
}

static void About( int part )
{
	if ( part >= PART_STAT && part < PART_STAT * 4 )
		AboutStat( part / 100 - 1, part % 100 );
	else if ( part >= PART_FEAT && part < PART_CLAN )
		AboutFeat( part - PART_FEAT );
	else
	{
		C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
		int history = player->m_iVHistoryID;
		int told = part == PART_AUTO ? AutoLevels() ? 23 : 24 : part == PART_RESET ? Unspent() ? 25 : 26 : part == PART_SKIP ? 32 : 0;
		Sheet_TextBegin( part, 10, 76, 382 );
		if ( told )
			Sheet_Say( UI_TEXT, UI_INK, Sheet_String( "UIMiscStrs", told ) );
		else if ( part != PART_HISTORY || history < 0 )
			Sheet_Clan( player->GetCharTemplate() );
		if ( !told && history >= 0 )
		{
			CVHistory_t &past = g_cvHistoryInfoList[history];
			Sheet_Say( UI_BOLD, UI_GOLD, past.m_Name.ToCStr() );
			if ( part == PART_HISTORY )
				Sheet_Say( UI_TEXT, UI_INK, past.m_Description.ToCStr() );
			else
			{
				Sheet_Say( UI_TEXT, UI_INK, past.m_ShortDescription.ToCStr() );
				Sheet_Say( UI_TEXT, BAD, past.m_ShortPenaltyDescription.ToCStr() );
			}
		}
		Sheet_TextEnd();
	}
}

// ---- the screen ----

static int s_nLine = -1;	// where the focus was on the first page: other screens fill in its lines

static bool Sheet_Open()
{
	CharEditPanel *frame = GetCharEditPanel();
	if ( !frame || !frame->IsVisible() || !frame->m_pStats || !C_BasePlayer::GetLocalPlayer() )
	{
		s_nLine = -1;
		return false;
	}
	return !( frame->Oe_m_pQuestPage && frame->GetPropertySheet()->GetActivePage() == frame->Oe_m_pQuestPage );	// the quest log
}

static void NewFooter()	// a new character's: cancel, accept
{
	CharEditStatsPanel *old = GetCharEditPanel()->m_pStats;
	if ( Ui_Action( GAMEPAD_B, Sheet_String( "UIMiscStrs", 5 ) ) )
		old->OnCommand( "cancel" );
	if ( Ui_Action( GAMEPAD_START, Sheet_String( "UIMiscStrs", 6 ) ) )
	{
		s_bTried = old->Oe_PointsLeft() != 0;
		for ( int i = 0; s_bTried && i < 7; ++i )	// to the first page with points left
			if ( Points( i ) )
			{
				Sheet_Turn( i < 3 ? SHEET_ATTRIBUTES : i < 6 ? SHEET_ABILITIES : SHEET_DISCIPLINES );
				break;
			}
		old->OnCommand( "accept" );
	}
}

static int First( int page )
{
	int i = 0;
	while ( page == SHEET_DISCIPLINES && i < 16 && !HasDiscipline( i ) )
		++i;
	return page == SHEET_CLAN ? s_nLine : page == SHEET_FEATS ? PART_FEAT + Oe_FeatGroups[0].ids[0] : page == SHEET_DISCIPLINES ? PART_STAT * 3 + i : PART_STAT * page + 1;
}

enum { GAME_CLAN = SHEET_PAGES };	// what SHEET_CLAN is in the game

static void Page( int page )
{
	switch ( page )
	{
	case SHEET_CLAN: Front(); break;
	case GAME_CLAN: Clan(); break;
	case SHEET_ATTRIBUTES: Grid( 0, 3 ); break;
	case SHEET_ABILITIES: Grid( 1, 4 ); break;
	case SHEET_DISCIPLINES: Disciplines(); break;
	case SHEET_FEATS: Feats(); break;
	}
}

const UiFrame g_SheetMark = { "interface/pop_ups/pop_up_3", 256, 256, 2, 32, 195, 116, 8, 1 };

// The old help windows' pictures, pop_up_2 to pop_up_9, each have a hole in a red frame over the part of the old sheet
// they tell about. Here that part's page, only to look at.
bool Sheet_Show( const char *picture )
{
	static const struct { int page, y, h; } s_Parts[] = { { SHEET_FEATS, TOP, BOTTOM - TOP }, { SHEET_ATTRIBUTES, TOP, BOTTOM - TOP },
		{ SHEET_ATTRIBUTES }, { SHEET_DISCIPLINES, TOP, BOTTOM - TOP }, { GAME_CLAN, 78, 50 }, { GAME_CLAN, 128, 48 }, { SHEET_ATTRIBUTES }, { SHEET_CLAN, 176, 36 } };
	const char *number = strrchr( picture, '_' );
	int i = number ? atoi( number + 1 ) - 2 : -1;
	if ( i < 0 || i >= ARRAYSIZE( s_Parts ) || !GetCharEditPanel()->m_pStats )
		return false;
	int page = s_Parts[i].page;
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	player->m_StatLists.Update( player->entindex() );
	ReadLists();
	Tabs( page == GAME_CLAN ? SHEET_CLAN : page );
	s_bShown = true;
	Page( page );
	s_bShown = false;
	if ( s_Parts[i].h )
		Ui_Frame( g_SheetMark, 0, s_Parts[i].y, UI_LOWER_WIDE, s_Parts[i].h );
	return true;
}

static void Sheet_Run()
{
	static int s_nPage = -1;
	if ( Ui_Opened() )
		Sheet_Turn( g_nSheetPage );
	ReadLists();
	int page = g_nSheetPage;
	if ( Ui_Opened() || page != s_nPage )
		Ui_SetFocus( First( page ) );
	s_nPage = page;
	int part = Ui_Focus();
	if ( page == SHEET_CLAN )
		s_nLine = part;
	Street( 62 );
	Header();
	About( part );

	Ui_Lower();
	Ui_Ground();
	int turned = Tabs( page );
	if ( turned != page )
		Sheet_Turn( turned );
	Page( page == SHEET_CLAN && !Creating() ? GAME_CLAN : page );
	int list = part / 100 - 1, stat = part % 100;
	bool raises = part >= PART_STAT && part < PART_STAT * 4 && part != PART_STAT + STAT_MASQUERADE;
	if ( Creating() )
		NewFooter();
	else if ( Ui_Action( GAMEPAD_B, UI_CLOSE ) || Ui_Pressed( GAMEPAD_START ) )	// the pause menu would close it unseen
	{
		GetCharEditPanel()->Oe_m_bQuestAsked = 1;	// after "questlog" it would take only the second time
		GetCharEditPanel()->UserCmd_Hide( 1 );
	}
	if ( !Sheet_Open() )	// closed just now
		return;
	if ( raises && Ui_Action( GAMEPAD_X, "+1", Can( list, stat, true ) ) )
		Change( list, stat, true );
	if ( raises && Ui_Action( GAMEPAD_Y, "-1", Can( list, stat, false ) ) )
		Change( list, stat, false );
	if ( !Creating() && Ui_Action( GAMEPAD_BACK, Sheet_String( "UITabStrs", 3 ) ) )
		Ui_Command( "questlog" );
}

extern const UiScreen g_UiSheet = { "sheet", Sheet_Open, Sheet_Run, 0 };

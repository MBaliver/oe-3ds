// The inventory, beside it a container's, a body's or a shop's, and what the quick slots hold (vbarterui.cpp,
// viteminfoui.cpp, vhotkeysui.cpp). Those panels go on holding the lists, the rules and an item's text.
#define VGUI_RETAIL_PANEL_SIZE	// the panels as their own files lay them out
#include "mod_names.h"
#include "client.h"
#include "cbase.h"
#include "cdll_int.h"
#include "c_baseplayer.h"
#include "c_basecombatweapon.h"
#include "hud.h"
#include "hud_sprite.h"
#include "hudinfobar.h"
#include "checksum_crc.h"
#include "vweaponinfo.h"
#include "vitemregistries.h"
#include "vstringtable.h"
#include "chartemplate.h"
#include "vbarterui.h"
#include "viteminfoui.h"
#include "vhotkeysui.h"
#include "vfeatlist.h"
#include "ui.h"

extern IVEngineClient *engine;
extern CUtlVector< CHandle< C_BaseCombatWeapon > > Oe_PlayersItems, Oe_OthersItems;	// what the player has, and the other
void WalletHack( C_BasePlayer *, C_BaseCombatWeapon * );
bool GamepadFeedback_Player( int *health, int *blood );		// gamepad_feedback.cpp

static VBarterUI *s_pBarter;
static VItemInfoUI *s_pInfo;
static VHotkeysUI *s_pSlots;

static const UiColor WHITE = UI_RGB( 255, 255, 255 ), DARK = UI_RGB( 100, 100, 100 );

// Whether the character can tell what an item is: by the rules of viteminfoui.cpp, which else put "Unknown" in its name's place
static bool ItemInfo_Known( C_BaseCombatWeapon *weapon )
{
	FileWeaponInfo_t *data = weapon->GetWpnData();
	if ( data->m_iOccultMin > 0 )
		return data->m_iOccultMin <= 9999;
	if ( Oe_Feats.FindById( 4 )->Oe_FullValue( g_pLocalPlayer ) < data->m_iKnowledgeMin )
		return false;
	if ( !data->m_iGrade || !data->m_iUpgradeAbility )
		return true;
	int level = g_pLocalPlayer->m_StatLists.GetStatList( 1 )->GetValue( data->m_iUpgradeAbility );
	return data->m_iGrade == 1 || ( data->m_iGrade == 2 && level >= 2 ) || ( data->m_iGrade == 3 && level >= 4 );
}

static const char *Word( const char *table, int index ) { return g_cvStringTableList.GetTableByName( table )->NameOfIndex( index ); }

static CHUDSprite *Icon( const char *name )
{
	CHudTexture *icon = gHUD.GetIcon( name );
	return icon ? icon->m_pObject : NULL;
}

static void Power( int power, int x, int y, int w, int h, UiColor color )	// m_iHotkeyData's: a Discipline, and over it which power
{
	Ui_Medallion( power & 0xffff, ( power >> 16 ) - 1, x, y, w, h, color );
}

// ---- tabs: pictures along the top ----

struct Tab
{
	CHUDSprite *picture;
	int power;
	char name[32];
};
enum { TABS = 50, FIRST_TAB = 0x8000 };

// L and R turn them. paintings: the game's of a category, a container... Returns the one open.
static int Tabs( const Tab *tabs, int count, int open, bool paintings )
{
	enum { ARROW = 32, PAINTING = 64 };
	int w = ( UI_LOWER_WIDE - 2 * ARROW ) / count;
	for ( int i = 0; i < count; ++i )
		if ( Ui_Spot( FIRST_TAB + i, ARROW + i * w, 0, w, TABS, true ) & UI_CHOSEN )
			open = i;
	for ( int right = 0; right < 2; ++right )
	{
		int x = right ? UI_LOWER_WIDE - ARROW : 0, state = Ui_Spot( FIRST_TAB + 8 + right, x, 0, ARROW, TABS, true );
		char name[40];
		sprintf( name, "hud/barter_loot/bart_catcycle_%c_%s", right ? 'r' : 'l', state & UI_DOWN ? "dwn" : "up" );
		Ui_Picture( name, x, 6, ARROW, ARROW );
		Ui_Shaded( UI_BOLD, x, 15, ARROW, UI_INK, right ? "R" : "L", UI_CENTER );
		if ( ( state & UI_CHOSEN ) || Ui_Pressed( right ? GAMEPAD_RIGHT_SHOULDER : GAMEPAD_LEFT_SHOULDER ) )
			open = ( open + ( right ? 1 : count - 1 ) ) % count;
	}
	for ( int i = 0; i < count; ++i )
	{
		int x = ARROW + i * w;
		CHUDSprite *picture = tabs[i].picture;
		UiColor color = i == open ? WHITE : DARK;
		if ( picture && paintings )	// without its frame's upper and lower ends
			Ui_Picture( picture->materialName(), x + ( w - PAINTING ) / 2, 0, PAINTING, TABS, color, 0, 14 / 128.0f, 1, 114 / 128.0f );
		else if ( picture && picture->m_height == 128 )
			Power( tabs[i].power, x + ( w - 30 ) / 2, 2, 30, 32, color );
		else if ( picture )			// an item's
			Ui_Sprite( picture, x + ( w - 50 ) / 2, 2, 50, 32, color );
		Ui_Shaded( UI_BOLD, x, TABS - 15, w, i == open ? UI_GOLD : UI_DIM, tabs[i].name, UI_CENTER );
	}
	return open;
}

// ---- cells: pictures in the game's item frame ----

struct Cell
{
	int id;							// the part's
	CHUDSprite *picture;
	int power;						// for a Discipline's
	const char *name;
	const char *group;				// a heading over it and those after it
	char count[24], price[24];
	bool dim, marked;
	short x, y;						// in the list
};
enum { CELLS = 80 };
static Cell s_Cells[CELLS];
static int s_nCells;
static int s_nChosen;				// the place in the list of the one the D-pad is on
static UiScroll s_List, s_Text;		// the cells, and on the upper screen the item's text
static double s_flGone;				// when the chosen one went and another took its place

static Cell &AddCell( int id, CHUDSprite *picture, const char *name )
{
	Cell &cell = s_Cells[s_nCells++];
	memset( &cell, 0, sizeof( cell ) );
	cell.id = id;
	cell.picture = picture;
	cell.name = name;
	return cell;
}

static void NewList()
{
	s_nChosen = 0;
	s_List.at = s_Text.at = 0;
	Ui_SetFocus( -1 );
}

static int Tall( const Cell &cell ) { return cell.picture && cell.picture->m_height == 128 && cell.picture->m_width == 100 ? 128 : 64; }	// armor

static void Picture( const Cell &cell, int x, int y )	// 100 wide
{
	UiColor color = cell.dim ? DARK : WHITE;
	if ( cell.picture && cell.picture->m_width == 128 )	// a Discipline's round one
		Power( cell.power, x + 24, y + 3, 53, 58, color );
	else
		Ui_Sprite( cell.picture, x, y, 100, Tall( cell ), color );
}

// Returns the one the D-pad is on or that was touched last, -1: there is none. touched: one a touch has just let go.
static int Cells( int *touched )
{
	enum { NAME = 15, GAP = 2, HEAD = 17, VIEW = UI_FOOTER - TABS };
	int chosen = 0;
	while ( chosen < s_nCells && s_Cells[chosen].id != Ui_Focus() )
		++chosen;
	if ( chosen == s_nCells && s_nCells )	// it has gone: the one now in its place
	{
		if ( Ui_Focus() >= 0 )
			s_flGone = Plat_FloatTime();
		chosen = min( s_nChosen, s_nCells - 1 );
		Ui_SetFocus( s_Cells[chosen].id );
	}
	if ( chosen != s_nChosen )
		s_Text.at = 0;
	s_nChosen = chosen;
	*touched = -1;

	bool few = s_nCells <= 4;	// two abreast, all in view
	for ( int i = 0; i < s_nCells; ++i )
		few &= Tall( s_Cells[i] ) == 64;
	int columns = few ? 2 : 3, w = few ? 154 : 102, y = 0, row = 0, column = 0;
	for ( int i = 0; i < s_nCells; ++i )
	{
		Cell &cell = s_Cells[i];
		if ( cell.group || column == columns )
		{
			y += row;
			row = column = 0;
		}
		if ( cell.group )
			y += HEAD;
		cell.x = GAP + column++ * ( w + GAP );
		cell.y = y + GAP;
		row = max( row, Tall( cell ) + NAME + GAP );
	}
	for ( int i = s_nCells - column; ( few || s_nCells < columns ) && !s_Cells[0].group && i < s_nCells; ++i )
		s_Cells[i].x += ( columns - column ) * ( w + GAP ) / 2;
	int tall = y + row, top = max( ( VIEW - tall ) / 2, 0 );

	Ui_ScrollBegin( &s_List, 0, TABS, UI_LOWER_WIDE, VIEW );
	for ( int i = 0; i < s_nCells; ++i )
	{
		const Cell &cell = s_Cells[i];
		int x = cell.x, y = top + cell.y, bottom = y + Tall( cell );
		if ( cell.group )
			Ui_Shaded( UI_BOLD, x + 2, y - HEAD, 0, UI_GOLD, cell.group );
		if ( ( Ui_Spot( cell.id, x, y, w, Tall( cell ) + NAME ) & UI_CHOSEN ) && !Ui_Pressed( GAMEPAD_A ) )
			*touched = i;
		Ui_Frame( i == chosen ? g_UiCellOn : g_UiCell, x, y, w, Tall( cell ) + NAME );
		Picture( cell, x + ( w - 100 ) / 2, y );
		Ui_Shaded( UI_BOLD, x + 6, bottom - 15, w - 12, UI_INK, cell.count, *cell.price ? UI_LEFT : UI_RIGHT );
		Ui_Shaded( UI_BOLD, x + 6, bottom - 15, w - 12, cell.dim ? UI_DIM : UI_GOLD, cell.price, UI_RIGHT );
		if ( cell.marked )
			Ui_Picture( "interface/charactermaintenance/cm_bubble_filled", x + 5, y + 5, 16, 16 );
		Ui_Shaded( few ? UI_TEXT : UI_SMALL, x + 3, bottom - 1, w - 6, i == chosen ? UI_INK : UI_DIM, cell.name, UI_CENTER );
	}
	if ( !s_nCells )
		Ui_Text( UI_TEXT, 0, 70, UI_LOWER_WIDE, UI_DIM, Word( "UIBarterStrs", 0 ), UI_CENTER );
	Ui_ScrollEnd( tall );
	return s_nCells ? chosen : -1;
}

// ---- the upper screen ----

// The item window's text: its first line is the item's name
static struct { UiColor color; const char *text; } s_Lines[256];
static int s_nLines;

static UiColor Shade( unsigned char r, unsigned char g, unsigned char b )
{
	return r < 128 ? UI_RGB( 120, 200, 104 ) : b > 128 ? g > 128 ? UI_INK : UI_RGB( 206, 120, 214 ) : g > 128 ? UI_GOLD : UI_RGB( 224, 72, 56 );
}

static void ReadInfo()
{
	static char s_text[0x2400];		// a description has 0x2000 at most
	vgui::Dar<char> &stream = s_pInfo->m_Text.m_TextStream;
	int used = 0, start = 0;
	UiColor color = UI_INK;
	s_nLines = 0;
	for ( int i = 0; i < stream.GetCount() && s_nLines < ARRAYSIZE( s_Lines ) - 1 && used < ARRAYSIZE( s_text ) - 1; ++i )
	{
		char c = stream[i];
		if ( c == 1 )	// a code (TextEntry::DrawColoredText): 1 a color, 2 an indent, 5 a font
		{
			int code = stream[++i];
			if ( code == 1 )
				color = Shade( stream[i + 1], stream[i + 2], stream[i + 3] );
			i += code == 1 ? 4 : code == 2 ? 1 : code == 5 ? 2 : 0;
			continue;
		}
		if ( used == start )
			s_Lines[s_nLines].color = color;
		if ( (unsigned char)c >= ' ' )	// not the tabs and returns that the items' files begin and end a line with
			s_text[used++] = c;
		else if ( c == '\n' )
		{
			s_text[used++] = 0;
			s_Lines[s_nLines++].text = s_text + start;
			start = used;
		}
	}
	if ( used > start )
	{
		s_text[used] = 0;
		s_Lines[s_nLines++].text = s_text + start;
	}
}

// The upper screen's, so far from its edges; a long one (a book's title) has two lines. Returns where what is under it begins
static int Heading( const char *text, int x = 8 )
{
	int y = 4, wide = UI_UPPER_WIDE - 2 * x;
	char line[128], *space;
	Q_strncpy( line, text, sizeof( line ) );
	while ( Ui_Wide( UI_HEAD, line ) > wide && ( space = strrchr( line, ' ' ) ) != NULL )
		*space = 0;
	if ( text[strlen( line )] )
	{
		Ui_Shaded( UI_HEAD, x, y, wide, UI_GOLD, line, UI_CENTER );
		y += Ui_Tall( UI_HEAD );
		text += strlen( line ) + 1;
	}
	return y + Ui_Heading( x, y, wide, text ) + 6;
}

// The info bar's lines (Inventory Full...): it is not painted under these screens, so its clock runs here
// Returns how much of the screen's lower end, from x on, one takes
static int Message( int x, int right )
{
	CHudInfoBar *bar = CHudInfoBar::GetHandle();
	if ( !bar )
		return 0;
	if ( bar->m_items.Count() )
	{
		bar->Oe_m_flShown = bar->Oe_m_flShownWanted;
		bar->UpdateList();
	}
	const char *text = NULL;
	CHUDSprite *icon = NULL;
	if ( bar->m_items.Count() )
	{
		text = bar->m_items[0].text;
		icon = bar->m_sprite;
	}
	else if ( bar->m_pending.Count() && engine->GetTime( 1 ) < bar->m_field180 - 8 )	// put in 12 seconds before that
		text = bar->m_pending[bar->m_pending.Count() - 1].text;
	if ( !text )
		return 0;
	int w = right - 4 - ( x + 40 );
	Ui_Sprite( icon, x, UI_TALL - 36, 32, 32 );
	Ui_Lines( UI_BOLD, x + 40, UI_TALL - 20 - Ui_Lines( UI_BOLD, 0, 0, w, 0, text ) / 2, w, UI_INK, text );
	return 42;
}

// What the item window has to say, with the cell's picture. cell NULL: without one; painting: for when there is nothing;
// bars: health and blood at the edges, for what drinking or reading does to them
static void Upper( C_BasePlayer *player, const Cell *cell, const char *const *under, CHUDSprite *painting = NULL, bool bars = false )
{
	bool shop = s_pInfo->Oe_m_bShop;
	int left = bars ? 34 : 16, right = UI_UPPER_WIDE - ( bars ? 36 : 4 );	// the picture's, which leaves its stone frame room; the text's end
	Ui_Upper();
	Ui_Ground();
	ReadInfo();
	int y = s_nLines ? Heading( s_Lines[0].text, bars ? 26 : 8 ) : 40, first = 1, x = cell ? left + ( shop ? 138 : 116 ) : bars ? 50 : 12;
	if ( cell )
	{
		int tall = Tall( *cell );
		bool armor = tall == 128;
		Ui_Frame( g_UiCell, left, y, 100, tall );
		Picture( *cell, left, y );
		Ui_Picture( "hud/barter_loot/bart_selectionframe", left - 30, y - 28, 160, tall + 58, WHITE, 0, armor ? 212 / 512.0f : 0, 1, armor ? 1 : 196 / 512.0f );
		if ( shop )	// the arrow says whether it can be had, or sold
			Ui_Picture( cell->dim ? "hud/selectionframe_nosell" : "hud/selectionframe_sell", left + 100, y, 34, 64, WHITE, 188 / 256.0f, 57 / 256.0f, 1, 185 / 256.0f );
		for ( int at = y + tall + 14; *under; ++under, at += Ui_Tall( UI_BOLD ) )
			Ui_Shaded( UI_BOLD, left, at, 100, UI_INK, *under, UI_CENTER );
	}
	else
		Ui_Sprite( painting, ( UI_UPPER_WIDE - 128 ) / 2, ( UI_TALL - 128 ) / 2, 128, 128 );
	if ( cell && shop )	// its price stays in view
	{
		while ( first < s_nLines && !*s_Lines[first].text )
			++first;
		if ( first < s_nLines )
			y += Ui_Lines( UI_BOLD, x, y, right - 4 - x, cell->dim ? UI_RGB( 224, 72, 56 ) : UI_INK, s_Lines[first].text ) + 4;	// its own color is the gun's, not the ammunition's
		++first;
	}

	Ui_ScrollBegin( &s_Text, x, y, right - x, UI_TALL - 4 - Message( x, right ) - y );
	int w = Ui_Inside( right - x ) - 3;
	y = 0;
	for ( int i = first; i < s_nLines; ++i )
	{
		const char *text = s_Lines[i].text, *value = strstr( text, " ~ " );
		if ( !*text )
		{
			if ( y && *s_Lines[i - 1].text )
				y += 8;
		}
		else if ( value )
		{
			char label[64];
			Q_strncpy( label, text, min( (int)( value - text ) + 1, (int)sizeof( label ) ) );
			Ui_Text( UI_TEXT, 0, y, 0, UI_DIM, label );
			Ui_Text( UI_TEXT, Ui_Wide( UI_TEXT, label ) + 8, y, 0, UI_INK, value + 3 );
			y += Ui_Tall( UI_TEXT );
		}
		else
		{
			if ( i > first && strstr( s_Lines[i - 1].text, " ~ " ) )
				y += 8;
			y += Ui_Lines( UI_TEXT, 0, y, w, s_Lines[i].color, text );
		}
	}
	Ui_ScrollEnd( y );

	if ( bars )
	{
		int health = 0, blood = 0;
		GamepadFeedback_Player( &health, &blood );
		Ui_HealthBar( health );
		Ui_BloodBar( UI_UPPER_WIDE - 46, blood );
	}
	if ( shop )
	{
		char money[32];
		sprintf( money, "%s %d", Word( "UIInfoStrs", 4 ), player->m_iMoney );
		Ui_Picture( "hud/infobar_icons/money_gained", left, UI_TALL - 36, 32, 32 );
		Ui_Shaded( UI_NUMBER, left + 40, UI_TALL - 30, 0, UI_INK, money );
	}
}

// ---- the inventory and the exchange ----

static struct { C_BaseCombatWeapon *weapon; int packs; } s_Items[CELLS];	// the cells'; packs: of ammunition for one that is owned
static int s_nTab;		// the inventory's, or 0 the other's things, 1 the player's
static int s_nMode = -1;
static bool s_bBack;	// the quick slots were opened from the inventory

// The inventory's tabs: the sections of the item list in them, and the category that shows them in the panel
static const struct { int first, last, category; } s_Sections[] = { { 0, 0, 1 }, { 1, 2, 2 }, { 3, 3, 4 }, { 4, 5, 5 } };

// "Weapon (Melee)": Melee
static const char *SectionName( int section, char ( &out )[32] )
{
	const char *name = Oe_InventorySections.m_ppItems[section + 1]->m_pName.ToCStr(), *inner = strchr( name, '(' );	// 0: none
	Q_strncpy( out, inner ? inner + 1 : name, sizeof( out ) );
	if ( char *end = inner ? strchr( out, ')' ) : NULL )
		*end = 0;
	return out;
}

static void AddItem( C_BasePlayer *player, C_BaseCombatWeapon *weapon, int packs, bool own )
{
	const CHudTexture *icon = packs ? weapon->GetWpnData()->m_i5ebd0 : weapon->GetSpriteActive();
	if ( s_nCells == CELLS || !icon || !icon->m_pObject )
		return;
	FileWeaponInfo_t *data = weapon->GetWpnData();
	s_Items[s_nCells].weapon = weapon;
	s_Items[s_nCells].packs = packs;
	Cell &cell = AddCell( weapon->entindex(), icon->m_pObject,
		!ItemInfo_Known( weapon ) ? Word( "UIRequirementStrs", 5 ) : packs ? data->m_Magazines[0].m_szAmmoPrintName : data->m_szPrintName );
	cell.marked = weapon == player->GetActiveArmor() || weapon == GetActiveWeapon();
	int ammo = weapon->m_iAmmoTypes[0];
	if ( weapon->IsStackable() && own )
		sprintf( cell.count, "%d / %d", weapon->m_iItemCount, data->m_iStackLimit );
	else if ( weapon->IsStackable() )
		sprintf( cell.count, "%d", weapon->m_iItemCount );
	else if ( packs && ammo >= 0 )
		sprintf( cell.count, "%d", packs * data->m_Magazines[0].m_iSize );
	else if ( own && ammo >= 0 )
		sprintf( cell.count, "%d / %d", max( weapon->m_iMagazineCurAmts[0], 0 ), player->GetAmmoCount( ammo ) );
	if ( !s_pInfo->Oe_m_bShop )
		return;
	C_BaseCombatCharacter *partner = static_cast<C_BaseCombatCharacter *>( cl_entitylist->GetBaseEntity( player->m_Local.m_iBarterTgtEntIdx ) );
	cell.dim = !partner || !( own ? weapon->CanSell( player, partner, 0 ) : weapon->CanBuy( player, partner, packs != 0 ) );
	if ( !own || !cell.dim )
		sprintf( cell.price, "%s%d", Word( "UIInfoStrs", 4 ), own ? weapon->WorthToSell( player, 0, false ) : weapon->WorthToBuy( player, partner, packs != 0 ) );
}

// The player's things of these sections, in the order of their places. trade: under the names of the inventory's tabs
static void Own( C_BasePlayer *player, int first, int last, bool trade )
{
	C_BaseCombatWeapon *found[CELLS];
	int count = 0, tab = -1;
	for ( int i = 0; i < Oe_PlayersItems.Count() && count < CELLS; ++i )
	{
		C_BaseCombatWeapon *weapon = Oe_PlayersItems[i];
		if ( !s_pBarter->Oe_IsListed( weapon ) || weapon->m_iInvenPos == 0xff || weapon->GetSlot() < first || weapon->GetSlot() > last )
			continue;
		int at = count++;
		for ( ; at && found[at - 1]->m_iInvenPos > weapon->m_iInvenPos; --at )
			found[at] = found[at - 1];
		found[at] = weapon;
	}
	static char s_names[ARRAYSIZE( s_Sections )][32];
	for ( int i = 0; i < count; ++i )
	{
		int cells = s_nCells;
		WalletHack( player, found[i] );
		AddItem( player, found[i], 0, true );
		if ( trade && s_nCells > cells && ( tab < 0 || found[i]->GetSlot() > s_Sections[tab].last ) )
		{
			while ( tab < 0 || found[i]->GetSlot() > s_Sections[tab].last )
				++tab;
			s_Cells[cells].group = SectionName( s_Sections[tab].first, s_names[tab] );
		}
	}
}

static void Theirs( C_BasePlayer *player )
{
	for ( int i = 0; i < ARRAYSIZE( s_pBarter->m_otherSlots ); ++i )
	{
		VBarterLabel *label = s_pBarter->m_otherSlots[i].m_pFirst;
		C_BaseCombatWeapon *weapon = label && label->IsVisible() ? label->Oe_m_hItem.Get() : NULL;
		if ( weapon )
			AddItem( player, weapon, weapon->IsStackable() ? 0 : label->Oe_m_nItemCount, false );
	}
}

static VBarterLabel *PanelLabel( int i ) { return i < 24 ? s_pBarter->m_playerSlots[i].m_pFirst : s_pBarter->m_otherSlots[i - 24].m_pFirst; }
enum { LABELS = 24 + 32 };

// Marks the item in the old panel, which then says what can be done with it and has the item window describe it
static void Choose( C_BasePlayer *player, C_BaseCombatWeapon *weapon, int category )
{
	static int s_nMoney;	// what it says of a price depends on it
	bool chosen = s_pBarter->m_44c == category && s_nMoney == player->m_iMoney;
	s_nMoney = player->m_iMoney;
	for ( int i = 0; i < LABELS; ++i )
		chosen &= PanelLabel( i )->Oe_m_bChosen == ( weapon && PanelLabel( i )->IsVisible() && PanelLabel( i )->Oe_m_hItem.Get() == weapon );
	if ( chosen )
		return;
	s_pBarter->DeselectWeapon();
	s_pBarter->m_44c = category;
	s_pBarter->Update();
	for ( int i = 0; weapon && i < LABELS; ++i )
		if ( PanelLabel( i )->IsVisible() && PanelLabel( i )->Oe_m_hItem.Get() == weapon )
		{
			PanelLabel( i )->Oe_m_bChosen = true;
			s_pBarter->Update();
			break;
		}
}

static void TakeAll()
{
	int commands = 0;	// shortcut: what fits into one message to the server, more than a hundred things take a second press
	for ( int place = 0xff; place-- > 0; )	// from the last: what lies behind a taken one moves up a place
		for ( int i = 0; i < Oe_OthersItems.Count(); ++i )
		{
			C_BaseCombatWeapon *weapon = Oe_OthersItems[i];
			if ( !weapon || weapon->m_iInvenPos != place )
				continue;
			int cell = 0;	// the panel leaves out what the player has and cannot have twice
			while ( cell < s_nCells && Q_stricmp( s_Items[cell].weapon->GetName(), weapon->GetName() ) )
				++cell;
			if ( cell == s_nCells )
				continue;
			for ( int n = weapon->IsStackable() ? weapon->m_iItemCount : 1; n > 0 && commands < 100; --n, ++commands )
				s_pBarter->BarterItem( weapon, false );
		}
}

static void Exchange( C_BasePlayer *player, bool opened )
{
	bool trade = !s_pBarter->m_181, shop = s_pInfo->Oe_m_bShop;
	Tab tabs[4];
	int count = trade ? 2 : ARRAYSIZE( s_Sections ), tab = s_nTab;
	if ( opened )
	{
		tab = 0;
		for ( int i = 0; !trade && i < count; ++i )
			if ( s_Sections[i].category == ( s_pBarter->m_44c < 0 ? s_pBarter->m_184 : s_pBarter->m_44c ) )
				tab = i;
	}
	if ( trade )
	{
		char name[48];
		sprintf( name, "Category_0_%s", g_cvCharTemplateList.ClanName( player->GetCharTemplate() ) );
		tabs[0].picture = s_pBarter->m_4e4;
		tabs[1].picture = Icon( player->IsKindred() ? name : "Category_0" );
		Q_strncpy( tabs[0].name, Word( "UIBarterActionStrs", shop ? 3 : 1 ), sizeof( tabs[0].name ) );
		Q_strncpy( tabs[1].name, Word( "UIBarterActionStrs", shop ? 4 : 2 ), sizeof( tabs[1].name ) );
	}
	else for ( int i = 0; i < count; ++i )
	{
		char name[16];
		sprintf( name, "Category_%d", s_Sections[i].category );
		tabs[i].picture = Icon( name );
		SectionName( s_Sections[i].first, tabs[i].name );
	}

	Ui_Lower();
	Ui_Ground();
	tab = Tabs( tabs, count, tab, true );
	if ( opened || tab != s_nTab )
		NewList();
	s_nTab = tab;
	bool own = !trade || tab == 1;
	s_nCells = 0;
	if ( !own )
		Theirs( player );
	else if ( trade )
		Own( player, 0, 5, true );
	else
		Own( player, s_Sections[tab].first, s_Sections[tab].last, false );
	int touched, chosen = Cells( &touched );
	C_BaseCombatWeapon *weapon = chosen < 0 ? NULL : s_Items[chosen].weapon;
	Choose( player, weapon, weapon ? ( own ? weapon->GetSlot() : weapon->InvenSection() ) + 1 : trade ? 5 : s_Sections[tab].category );

	char text[64] = "";
	bool enabled = false;
	bool meant = Plat_FloatTime() > s_flGone + 0.3;	// not the second press of two at the one before
	if ( weapon )
	{
		s_pBarter->m_p438->GetText( text, sizeof( text ) );
		enabled = s_pBarter->IsGetButtonEnabled();
		if ( enabled && *s_Cells[chosen].price )
			sprintf( text + strlen( text ), " %s", s_Cells[chosen].price );
		for ( int i = 8; !trade && i <= 12; i += 2 )	// "Can't Equip", "Can't Read": the grey says it, in less room
			if ( !strcmp( text, Word( "UIBarterActionStrs", i ) ) )
				Q_strncpy( text, Word( "UIBarterActionStrs", i - 1 ), sizeof( text ) );
		if ( !trade && weapon->IsStackable() )	// a blood pack is drunk
			Q_strncpy( text, Word( "UIBarterActionStrs", 11 ), sizeof( text ) );
		if ( Ui_Action( GAMEPAD_A, text, enabled ) && meant )
		{
			if ( trade )
				s_pBarter->BarterItem( weapon, own );
			else
				s_pBarter->OnActionClicked();
		}
		if ( own && Ui_Action( GAMEPAD_X, Word( "UIBarterStrs", 2 ), s_pBarter->m_p43c->IsMouseClickEnabled( (vgui::MouseCode)0 ) ) && meant )
			s_pBarter->OnDropClicked();
	}
	if ( weapon && !own && !shop && Ui_Action( GAMEPAD_X, "Take all" ) )
		TakeAll();
	if ( !trade && Ui_Action( GAMEPAD_Y, "Quick slots" ) )
	{
		s_bBack = true;
		Ui_Command( "showhotkeys" );
	}
	if ( Ui_Action( GAMEPAD_B, UI_CLOSE ) || Ui_Pressed( GAMEPAD_START ) )
		s_pBarter->OnExitClicked();

	const char *under[3] = { NULL };
	char line[48];
	int n = 0;
	if ( weapon && s_Cells[chosen].marked )
		under[n++] = weapon->ItemIsArmor() ? "Worn" : "In hand";
	C_BaseCombatWeapon *had = !weapon || own ? weapon : player->Weapon_OwnsThisType( weapon->GetName(), weapon->GetSubType() );
	if ( had && ( had->IsStackable() ? !own : had->m_iAmmoTypes[0] >= 0 ) )
	{
		if ( had->IsStackable() )
			sprintf( line, "You have %d", had->m_iItemCount );
		else
			sprintf( line, "Ammo %d / %d", max( had->m_iMagazineCurAmts[0], 0 ), player->GetAmmoCount( had->m_iAmmoTypes[0] ) );
		under[n++] = line;
	}
	under[n] = NULL;
	Upper( player, weapon ? &s_Cells[chosen] : NULL, under, tabs[tab].picture, !trade );
}

// ---- the quick slots ----

static struct { int type, data; } s_Choices[CELLS], s_Slots[10];	// as C_BasePlayer's m_iHotkeyTypes and m_iHotkeyData
static int s_nSlot;

static CHUDSprite *PictureOfClass( const char *name )
{
	for ( int i = 0; i < Oe_PlayersItems.Count(); ++i )
	{
		C_BaseCombatWeapon *weapon = Oe_PlayersItems[i];
		if ( weapon && !Q_stricmp( weapon->GetWpnData()->m_szClassName, name ) && weapon->GetSpriteActive() )
			return weapon->GetSpriteActive()->m_pObject;
	}
	return NULL;
}

static void AddChoice( int type, int data, CHUDSprite *picture, const char *name )
{
	if ( s_nCells == CELLS )
		return;
	s_Choices[s_nCells].type = type;
	s_Choices[s_nCells].data = data;
	AddCell( s_nCells + 1, picture, name ).power = data;
}

static void Choices()
{
	static CHUDSprite *s_pBlood;
	if ( !s_pBlood )
		s_pBlood = new CHUDSprite( "hud/inventory_images/general_items/bloodpack", 0, 0, 100, 64, 128, 64 );
	s_nCells = 0;
	for ( int i = 0; i < s_pSlots->m_categoryCount; ++i )
	{
		const HotkeyCategory &category = s_pSlots->m_categories[i];
		char icon[32];
		sprintf( icon, "discipline_%d", category.value );
		if ( category.type == 1 && !category.count )
			AddChoice( 1, category.value, Icon( icon ), category.name );
		else if ( category.type == 0 || category.type > 3 )
			AddChoice( category.type, 0, category.type ? s_pBlood : NULL, category.name );
		for ( int j = 0; j < category.count; ++j )
		{
			const HotkeyChoice &choice = s_pSlots->m_choices[category.first + j];
			if ( category.type == 1 )
				AddChoice( 1, ( j + 1 ) << 16 | category.value, Icon( icon ), choice.name );
			else
			{
				CRC32_t crc;
				CRC32_Init( &crc );
				CRC32_ProcessBuffer( &crc, choice.value + 1, strlen( choice.value + 1 ) );
				CRC32_Final( &crc );
				AddChoice( category.type, crc, PictureOfClass( choice.value + 1 ), choice.name );
			}
		}
	}
}

static void Assign( int type, int data )
{
	s_Slots[s_nSlot].type = type;
	s_Slots[s_nSlot].data = data;
	char command[256] = "sethotkeys";
	for ( int i = 0; i < ARRAYSIZE( s_Slots ); ++i )
		sprintf( command + strlen( command ), " %d %d", s_Slots[i].type, s_Slots[i].data );
	engine->ClientCmd( command );
}

static void QuickSlots( C_BasePlayer *player, bool opened )
{
	static const struct
	{
		short x, y, wordX, wordY;
		UiAlign align;
		const char *key;	// with SELECT held (gamepad.cpp)
	} s_Places[4] = { { 150, 36, 150, 116, UI_CENTER, "Up" }, { 278, 97, 173, 130, UI_RIGHT, "Right" }, { 150, 160, 150, 144, UI_CENTER, "Down" },
		{ 22, 97, 134, 130, UI_LEFT, "Left" } };
	if ( opened )
	{
		for ( int i = 0; i < ARRAYSIZE( s_Slots ); ++i )
		{
			s_Slots[i].type = player->m_Local.m_iHotkeyTypes[i];
			s_Slots[i].data = player->m_Local.m_iHotkeyData[i];
		}
		s_nSlot = 0;
		while ( s_nSlot < 3 && s_Slots[s_nSlot].type )	// the first empty one
			++s_nSlot;
		s_nSlot = s_Slots[s_nSlot].type ? 0 : s_nSlot;
		NewList();
	}
	Choices();
	Tab tabs[4];
	int in[4];	// the choice in each slot
	for ( int i = 0; i < 4; ++i )
	{
		in[i] = max( s_nCells - 1, 0 );
		while ( in[i] && ( s_Choices[in[i]].type != s_Slots[i].type || s_Choices[in[i]].data != s_Slots[i].data ) )
			--in[i];	// down to the first, None: also for one that is not at hand
		tabs[i].picture = s_Cells[in[i]].picture;
		tabs[i].power = s_Cells[in[i]].power;
		sprintf( tabs[i].name, "%d %s", i + 1, s_Places[i].key );
	}

	Ui_Lower();
	Ui_Ground();
	s_nSlot = Tabs( tabs, 4, s_nSlot, false );
	s_Cells[in[s_nSlot]].marked = true;

	Ui_Upper();
	Ui_Ground();
	Heading( "Quick slots" );
	Ui_Shaded( UI_BOLD, 150, 130, 100, UI_DIM, "SELECT +", UI_CENTER );
	for ( int i = 0; i < 4; ++i )
	{
		const Cell &cell = s_Cells[in[i]];
		int x = s_Places[i].x, y = s_Places[i].y;
		Ui_Frame( i == s_nSlot ? g_UiCellOn : g_UiCell, x, y, 100, 79 );
		Picture( cell, x, y );
		Ui_Shaded( UI_BOLD, s_Places[i].wordX, s_Places[i].wordY, 100, i == s_nSlot ? UI_GOLD : UI_DIM, s_Places[i].key, s_Places[i].align );
		Ui_Shaded( UI_SMALL, x + 3, y + 63, 94, i == s_nSlot ? UI_INK : UI_DIM, cell.name, UI_CENTER );
	}

	Ui_Lower();
	int touched, chosen = Cells( &touched );
	if ( Ui_Action( GAMEPAD_A, "Put in" ) )
		touched = chosen;
	if ( touched >= 0 )
		Assign( s_Choices[touched].type, s_Choices[touched].data );
	if ( Ui_Action( GAMEPAD_X, "Empty", s_Slots[s_nSlot].type != 0 ) )
		Assign( 0, 0 );
	if ( Ui_Action( GAMEPAD_B, UI_RETURN ) || Ui_Pressed( GAMEPAD_START ) )
	{
		Ui_Command( "hidehotkeys" );
		if ( s_bBack )
			Ui_Command( "showinventory %d", s_Sections[s_nTab].category );
		s_bBack = false;
	}
}

// ----

enum { NONE = -1, ITEM, SLOTS, EXCHANGE };

static int Mode()
{
	if ( !s_pBarter )
	{
		s_pBarter = static_cast<VBarterUI *>( gHUD.FindElement( "VBarterUI" ) );
		s_pInfo = static_cast<VItemInfoUI *>( gHUD.FindElement( "VItemInfoUI" ) );
		s_pSlots = static_cast<VHotkeysUI *>( gHUD.FindElement( "VHotkeysUI" ) );
	}
	if ( !s_pBarter || !engine->IsInGame() || !C_BasePlayer::GetLocalPlayer() )
		return NONE;
	return s_pBarter->IsActive() ? EXCHANGE : s_pSlots->Oe_IsChoosing() ? SLOTS : s_pInfo->Oe_m_bItemOpen ? ITEM : NONE;
}

static bool Inventory_Open()
{
	int mode = Mode();
	if ( mode == NONE )
		s_nMode = NONE;
	return mode != NONE;
}

static void Inventory_Run()
{
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	int mode = Mode();
	bool opened = mode != s_nMode;
	s_nMode = mode;
	if ( mode == EXCHANGE )
	{
		Exchange( player, opened );
		return;
	}
	if ( mode == SLOTS )
	{
		QuickSlots( player, opened );
		return;
	}
	static const char *const s_Nothing[] = { NULL };	// an item described from the choice at the screen's side
	Upper( player, NULL, s_Nothing );
	Ui_Lower();
	Ui_Ground();
	if ( Ui_Action( GAMEPAD_B, UI_CLOSE ) )
		Ui_Command( "hideiteminfo" );
}

extern const UiScreen g_UiInventory = { "inventory", Inventory_Open, Inventory_Run, 0 };

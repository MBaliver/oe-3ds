// What the character sheet's two files share: sheet.cpp has its pages; newgame.cpp asks a new character's questions and
// what is written on the first page's lines: the name, the clan, the history.
#pragma once
#include "ui.h"

enum { SHEET_CLAN, SHEET_ATTRIBUTES, SHEET_ABILITIES, SHEET_DISCIPLINES, SHEET_FEATS, SHEET_PAGES };
extern int g_nSheetPage;
void Sheet_Turn( int page );
bool Sheet_Show( const char *picture );	// under a help window with that picture, on the lower screen; false: it tells of no page
extern const UiFrame g_SheetMark;		// the red one around what a help window tells about

// The first page's parts. A stat's part is 100 * its list + its index in it, a feat's 900 + its number.
enum { PART_CLAN = 1000, PART_AUTO, PART_RESET, PART_NAME, PART_GENDER, PART_HISTORY, PART_SKIP };
void NewGame_Choose( int part );		// newgame.cpp: PART_NAME, PART_CLAN or PART_HISTORY

const char *Sheet_String( const char *table, int index );
UiFont Sheet_Fit( const char *text, int w );	// the largest letters in which a name is no wider
void Sheet_Painting( int clan, int x, int y, int size );	// 128, or 64
// A place on the lower screen: only the one meant has a frame, and its words are in the colour returned
UiColor Sheet_Cell( int part, int x, int y, int w, int h, int *state = NULL );

// The text on the upper screen, which the C-stick scrolls: from its top again when its content is another
void Sheet_TextBegin( int content, int x, int y, int w, int bottom = UI_TALL - 2 );
void Sheet_Say( UiFont font, UiColor color, const char *text );
void Sheet_Clan( int id );				// what the game says of a clan
void Sheet_TextEnd();

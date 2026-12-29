// The title and pause menu, Load and Save Game, the options, and what the engine has to tell. The old menu (vmainmenu.h)
// goes on saying whether one is open and what its entries do, GameUI lists the saved games.
#include "mod_names.h"
#include "client.h"
#include "cbase.h"
#include "cdll_int.h"
#include "cdll_client_int.h"
#include "c_baseplayer.h"
#include "icvar.h"
#include "filesystem.h"
#include "GameUI/IGameUI.h"
#include "IGameUIFuncs.h"
#include "utlbuffer.h"
#include "interface.h"
#include "../gameui/isavedgames.h"
#include "vmainmenu.h"
#include "oe_sys.h"
#include "ui.h"
#include <time.h>

extern IVEngineClient *engine;

enum { ENTRY = 1, YES = 20, NO, OPTION = 30, TAB = 40, KEY = 100, ROW = 200 };	// the parts' ids
enum { CONTINUE, NEWGAME, SAVE, QUICKSAVE, LOAD, OPTIONS, MAINMENU, QUIT };		// from ENTRY on
enum Page { PAGE_ENTRIES, PAGE_LOAD, PAGE_SAVE, PAGE_NAME, PAGE_OPTIONS, PAGE_BUTTONS };
static Page s_Page;

static SavedGame_t s_Games[99];	// the kit has 128 parts
static int s_nGames;				// below 0: pictures until they are listed
static int s_nGame;				// the one meant; -1: a new one, -2: none yet
static UiScroll s_Scroll;
static char s_szName[sizeof( s_Games[0].name )];	// of the one to be saved
static bool s_bMarked;	// it is the name it had, as a marked text: the first key replaces it

typedef void (*Deed)();
static Deed s_pDeed;			// what the question is about
static const char *s_pszQuestion, *s_pszAnswer;
static int s_nAskedFrom;		// the part it, or a notice, came from
static char s_szSave[256];		// the command that saves
static int s_nSaving;			// 1: it is to be given, 2: it is carried out

// GameUI's part of this mod (gameui/savedgames.cpp), once the client has GameUI itself
static ISavedGames *SavedGames()
{
	static ISavedGames *s_pSavedGames;
	if ( !s_pSavedGames )
		s_pSavedGames = (ISavedGames *)Sys_GetFactory( "gameui.dll" )( SAVEDGAMES_INTERFACE_VERSION, NULL );
	return s_pSavedGames;
}

static bool Menu_Open() { return ( g_pMainMenu && g_pMainMenu->IsVisible() ) || ( gameuifuncs && *SavedGames()->Notice() ); }
static bool Paused() { return g_pMainMenu->Mode() != 0; }

// ---- what it is made of ----

static const char *Word( const char *token )	// without the & of its key
{
	char *text = (char *)Ui_Local( token ), *mark = strchr( text, '&' );
	if ( mark )
		memmove( mark, mark + 1, strlen( mark ) );
	return text;
}

static void Painting( int wide )	// the title's, without the ankh
{
	Ui_Picture( "console/console_background", 0, 0, wide, UI_TALL, UI_RGB( 110, 110, 110 ), 0.01f, 0.2f, 0.6f, 0.8f );	// from 0 on it has a line
}

// The capsule with the scrolls around the middle of a line h high, whole (60 pixels) or halved; as long as it takes
static void Capsule( int x, int y, int w, int line )
{
	const char *material = "interface/pop_ups/pop_up_button";
	const UiColor all = UI_RGB( 255, 255, 255 );
	const float top = 2 / 64.0f, bottom = 62 / 64.0f;
	bool half = line < 44;
	int end = half ? 28 : 56, h = half ? 30 : 60;
	y += ( line - h ) / 2;
	Ui_Picture( material, x, y, end, h, all, 43 / 256.0f, top, 99 / 256.0f, bottom );
	Ui_Picture( material, x + end, y, w - 2 * end, h, all, 99 / 256.0f, top, 156 / 256.0f, bottom );
	Ui_Picture( material, x + w - end, y, end, h, all, 156 / 256.0f, top, 212 / 256.0f, bottom );
}

// A word on black, in the capsule while it is the one meant
static bool Entry( int id, int x, int y, int w, int h, const char *text, bool enabled = true, bool always = false )
{
	int state = enabled ? Ui_Spot( id, x, y, w, h ) : 0;
	bool meant = enabled && Ui_Focus() == id;
	if ( meant || always )
		Capsule( x, y, w, h );
	Ui_Text( UI_HEAD, x, y + ( h - Ui_Tall( UI_HEAD ) ) / 2, w, meant ? UI_GOLD : enabled ? UI_INK : UI_EDGE, text, UI_CENTER );
	if ( !( state & UI_CHOSEN ) )
		return false;
	Ui_Sound( "Interface/mm_click_on.wav" );
	return true;
}

// A line of a list, the same way. Returns Ui_Spot's state; its words are in Ink( id ).
static UiColor Ink( int id ) { return Ui_Focus() == id ? UI_GOLD : UI_INK; }
static int Row( int id, int x, int y, int w, int h )
{
	int state = Ui_Spot( id, x, y, w, h );
	if ( Ui_Focus() == id )
		Capsule( x, y, w, h );
	return state;
}

// The city's map where it was saved, right-aligned; returns how wide it is
static int Map( const char *map, int right, int y )
{
	static const struct { const char *prefix, *picture; short w, h; } s_Maps[] = {
		{ "la_museum", "museum", 118, 81 }, { "la_dane", "dane", 180, 82 }, { "la_malkavian", "groutmansion", 190, 85 },
		{ "hw_609", "609", 166, 85 }, { "sp_soc", "society", 204, 80 }, { "sp_observatory", "griffith", 156, 82 },
		{ "sm_", "santamonica", 172, 172 }, { "la_", "downtown", 172, 172 }, { "hw_", "hollywood", 172, 172 }, { "ch_", "chinatown", 172, 172 } };
	for ( int i = 0; i < ARRAYSIZE( s_Maps ); ++i )
		if ( !Q_strnicmp( map, s_Maps[i].prefix, strlen( s_Maps[i].prefix ) ) )
		{
			int w = s_Maps[i].w, h = s_Maps[i].h;
			char material[64];
			Q_snprintf( material, sizeof( material ), "interface/worldmap/%s", s_Maps[i].picture );
			Ui_Picture( material, right - w, y, w, h, UI_RGB( 255, 255, 255 ), 0, 0, w / 256.0f, h / ( h > 128 ? 256.0f : 128.0f ) );
			Ui_Frame( g_UiWindow, right - w - 6, y - 6, w + 12, h + 12 );
			return w;
		}
	return 0;
}

// When it was saved and how long was played
static void Times( const SavedGame_t &game, char *saved, char *played, int size )
{
	time_t time = game.time;
	const tm *at = localtime( &time );
	*saved = 0;
	if ( at->tm_year > 100 )	// Azahar says 2000 of every file
		strftime( saved, size, "%b %d, %H:%M", at );
	Q_snprintf( played, size, "%d:%02d:%02d", game.seconds / 3600, game.seconds / 60 % 60, game.seconds % 60 );
}

static void Details( const SavedGame_t &game, const char *name, int x, int y, int w )
{
	char saved[32], played[32], text[64];
	Times( game, saved, played, sizeof( saved ) );
	y += Ui_Lines( UI_HEAD, x, y, w, UI_INK, name ) + 6;
	if ( Q_stricmp( name, game.place ) )
		y += Ui_Lines( UI_TEXT, x, y, w, UI_INK, game.place ) + 4;
	if ( *saved )
	{
		filesystem->FileTimeToString( saved, sizeof( saved ), game.time );	// as the PC's list writes it, with a line's end
		y += Ui_Lines( UI_TEXT, x, y, w, UI_INK, saved ) - Ui_Tall( UI_TEXT ) + 4;
	}
	Q_snprintf( text, sizeof( text ), "%s  %s", Word( "#GameUI_ElapsedTime" ), played );
	Ui_Lines( UI_TEXT, x, y, w, UI_DIM, text );
}

// ---- what is done ----

static void List( int wanted ) { s_nGames = SavedGames()->ListSavedGames( s_Games, ARRAYSIZE( s_Games ), wanted ); }

static void Turn( Page page, int focus )
{
	s_Page = page;
	s_Scroll.at = 0;
	Ui_SetFocus( focus );
}

static void Ask( Deed deed, const char *question, const char *answer )
{
	s_pDeed = deed;
	s_pszQuestion = question;
	s_pszAnswer = answer;
	Ui_SetFocus( NO );
}

static void Resume() { g_pMainMenu->HandleCMD( 11 ); }

static void Load()
{
	const char *file = s_Games[s_nGame].file;
	if ( !SavedGames()->SavedGameWhole( file ) )	// the engine would leave this game for it
	{
		strcpy( SavedGames()->Notice(), "This saved game is damaged: a part of its file is missing. Load another one." );
		return;
	}
	Ui_Command( "vloadtips \"\" 0 0 -1" );
	Ui_Command( "load \"%s\"", file );	// the new level hides the menu: until then it is what is seen
}

static void Save()
{
	char slot[64];
	Q_strncpy( slot, s_nGame < 0 ? SavedGames()->FreeSaveSlot() : s_Games[s_nGame].file, sizeof( slot ) );
	Q_snprintf( s_szSave, sizeof( s_szSave ), "save \"%s\" \"%s\"", slot, s_szName );
	s_nSaving = 1;
}

static void SaveOver()	// asks first where there is one
{
	if ( s_nGame < 0 )
		Save();
	else
		Ask( Save, "#GameUI_ConfirmOverwrite", "Overwrite" );
}

static void Delete()
{
	char path[80];
	Q_snprintf( path, sizeof( path ), "save/%s", s_Games[s_nGame].file );
	filesystem->RemoveFile( path, NULL );
	if ( filesystem->FileExists( path ) )
		return;
	--s_nGames;
	memmove( &s_Games[s_nGame], &s_Games[s_nGame + 1], ( s_nGames - s_nGame ) * sizeof( s_Games[0] ) );
	s_nGame = -2;
}

static void ToTitle()
{
	g_pMainMenu->HandleCMD( 9 );
	g_pMainMenu->Hide();
	Ui_SetFocus( ENTRY + CONTINUE );
}

static void Quit() { g_pMainMenu->HandleCMD( 10 ); }

// ---- the pages ----

static void Question()
{
	Ui_Lines( UI_SPEECH, 20, 30, 280, UI_INK, Ui_Local( s_pszQuestion ), UI_CENTER );
	bool yes = Entry( YES, 40, 104, 240, 60, Word( s_pszAnswer ), true, true );
	if ( !Entry( NO, 40, 170, 240, 60, Word( "#GameUI_Cancel" ), true, true ) && !Ui_Pressed( GAMEPAD_B ) && !yes )
		return;
	Deed deed = s_pDeed;
	s_pDeed = NULL;
	Ui_SetFocus( s_nAskedFrom );
	if ( yes )
		deed();
}

static void Notice()
{
	char *text = SavedGames()->Notice();
	Ui_Lines( UI_SPEECH, 20, 20, 280, UI_INK, text, UI_CENTER );
	if ( !Entry( YES, 40, 170, 240, 60, Word( "#GameUI_OK" ), true, true ) && !Ui_Pressed( GAMEPAD_B ) )
		return;
	*text = 0;
	Ui_SetFocus( s_nAskedFrom );
	if ( !g_pMainMenu->IsVisible() )
		gameuifuncs->Oe_GameUIClosed( true );	// it was told in the game, which goes on
}

static void Entries()
{
	static const char *const s_Words[] = { "CONTINUE", "NEWGAME", "SAVEGAME", NULL, "LOADGAME", "OPTIONS", "MAINMENU", "QUIT" };
	static const int s_Title[] = { CONTINUE, NEWGAME, LOAD, OPTIONS, QUIT }, s_Pause[] = { CONTINUE, SAVE, QUICKSAVE, LOAD, OPTIONS, MAINMENU, QUIT };
	bool paused = Paused(), saves = paused && g_pMainMenu->Mode() == 1 && g_pLocalPlayer->IsAlive();
	const int *entries = paused ? s_Pause : s_Title;
	int count = paused ? ARRAYSIZE( s_Pause ) : ARRAYSIZE( s_Title ), chosen = -1;
	int tall = min( 236 / count, 46 ), y = ( UI_TALL - tall * count ) / 2;
	for ( int i = 0; i < count; ++i, y += tall )
	{
		int entry = entries[i];
		char token[32];
		Q_snprintf( token, sizeof( token ), "#VMainMenu_BTN_%s", s_Words[entry] );
		bool enabled = entry == SAVE || entry == QUICKSAVE ? saves : paused || s_nGames || ( entry != CONTINUE && entry != LOAD );
		if ( Entry( ENTRY + entry, 40, y, 240, tall, Word( entry == QUICKSAVE ? "#GameUI_QuickSave" : token ), enabled ) )
			chosen = entry;
	}
	if ( paused && ( Ui_Pressed( GAMEPAD_B ) || Ui_Pressed( GAMEPAD_START ) ) )
		chosen = CONTINUE;
	s_nAskedFrom = ENTRY + chosen;
	switch ( chosen )
	{
	case CONTINUE:
		s_nGame = 0;
		if ( paused )
			Resume();
		else
			Load();
		break;
	case NEWGAME:
		Ui_Command( "vloadtips \"\" 0 -6 -1" );
		Ui_Command( "map sp_genesisdevice_1" );	// as Load: the level hides the menu
		break;
	case SAVE:
	case LOAD:
		s_nGames = s_nGame = -2;
		Turn( chosen == SAVE ? PAGE_SAVE : PAGE_LOAD, -1 );
		break;
	case QUICKSAVE:
		strcpy( s_szSave, "save quick" );
		s_nSaving = 1;
		break;
	case OPTIONS:
		Turn( PAGE_OPTIONS, OPTION );
		break;
	case MAINMENU:
	case QUIT:
		if ( paused )
			List( 1 );	// the last one is shown with the question
		if ( chosen == QUIT )
			Ask( Quit, paused ? "#GameUI_ConfirmProgress" : "#GameUI_ConfirmQuit", "#VMainMenu_BTN_QUIT" );
		else
			Ask( ToTitle, "#GameUI_ConfirmProgress", "#VMainMenu_BTN_MAINMENU" );
		break;
	}
}

// Its own saves are the game's to write over: quick and automatic ones
static bool Own( const SavedGame_t &game ) { return !Q_strnicmp( game.file, "quick", 5 ) || !Q_strnicmp( game.file, "autosave", 8 ); }

static void Games()
{
	bool saving = s_Page == PAGE_SAVE;
	if ( s_nGames < 0 )	// the page is seen before the card is read
	{
		if ( ++s_nGames < 0 )
			return;
		List( ARRAYSIZE( s_Games ) );
		Ui_SetFocus( ROW + !saving );
	}
	int meant = Ui_Focus() - ROW - 1;
	if ( meant != s_nGame && meant >= -1 && meant < s_nGames )
	{
		s_nGame = meant;
		if ( meant < 0 )
			SavedGames()->PlaceName( s_szName, sizeof( s_szName ) );
		else
			strcpy( s_szName, s_Games[meant].name );
	}

	const int wide = Ui_Inside( UI_LOWER_WIDE - 4 ), tall = 34, in = 24;
	int y = 0;
	Ui_ScrollBegin( &s_Scroll, 2, 2, UI_LOWER_WIDE - 4, UI_FOOTER - 4 );
	if ( saving )
	{
		Row( ROW, 0, y, wide, tall );
		Ui_Text( UI_BOLD, in, y + 10, 0, Ink( ROW ), Word( "#GameUI_NewSavedGame" ) );
		y += tall;
	}
	for ( int i = 0; i < s_nGames; ++i )
	{
		const SavedGame_t &game = s_Games[i];
		if ( saving && Own( game ) )
			continue;
		char saved[32], played[32];
		Times( game, saved, played, sizeof( saved ) );
		Row( ROW + 1 + i, 0, y, wide, tall );
		int when = Ui_Text( UI_SMALL, in, y + 11, wide - 2 * in, UI_DIM, *saved ? saved : played, UI_RIGHT );
		Ui_Text( UI_BOLD, in, y + 10, wide - 2 * in - when - 6, Ink( ROW + 1 + i ), game.name );
		y += tall;
	}
	if ( !y )
		Ui_Text( UI_TEXT, 0, 90, UI_LOWER_WIDE - 8, UI_DIM, "No saved games", UI_CENTER );
	Ui_ScrollEnd( y );

	s_nAskedFrom = Ui_Focus();
	bool any = s_nGame >= ( saving ? -1 : 0 );
	if ( any && Ui_Action( GAMEPAD_A, saving ? "Save" : "Load" ) )
	{
		if ( saving )
			SaveOver();
		else if ( Paused() )
			Ask( Load, "#GameUI_ConfirmProgress", "#VMainMenu_BTN_LOADGAME" );
		else
			Load();
	}
	if ( any && s_nGame >= 0 && Ui_Action( GAMEPAD_X, "Delete" ) )
		Ask( Delete, "#GameUI_ConfirmDelete", "Delete" );
	if ( saving && Ui_Action( GAMEPAD_Y, "Name" ) )
	{
		Turn( PAGE_NAME, KEY + 10 );
		s_bMarked = true;
	}
	if ( Ui_Action( GAMEPAD_B, UI_RETURN ) )
		Turn( PAGE_ENTRIES, ENTRY + ( saving ? SAVE : LOAD ) );
}

static void Name()
{
	const char *shown = s_szName;
	while ( Ui_Wide( UI_HEAD, shown ) > 288 )
		++shown;
	if ( s_bMarked )
		Ui_Fill( 9, 13, Ui_Wide( UI_HEAD, shown ) + 6, 22, UI_RGB( 126, 24, 12 ) );
	Ui_Fill( 14 + Ui_Shaded( UI_HEAD, 12, 14, 0, UI_INK, shown ), 32, 9, 2, UI_GOLD );
	Ui_Picture( "interface/charactermaintenance/cm_divider", 32, 34, 256, 16 );
	int key = Ui_Keyboard( KEY, 56 );
	if ( s_bMarked && key && key != '\n' )
	{
		s_szName[0] = 0;
		s_bMarked = false;
	}
	int length = strlen( s_szName );
	if ( key == '\b' && length )
		s_szName[length - 1] = 0;
	else if ( key >= ' ' && key != '"' && length < (int)sizeof( s_szName ) - 1 )	// the command that saves has it in quotes
	{
		s_szName[length] = key;
		s_szName[length + 1] = 0;
	}
	s_nAskedFrom = Ui_Focus();
	if ( Ui_Action( GAMEPAD_B, Word( "#GameUI_Cancel" ) ) )
	{
		Turn( PAGE_SAVE, ROW + 1 + s_nGame );
		s_nGame = -2;	// the name it had
	}
	else if ( key == '\n' )
		SaveOver();
}

// What each button does in the game, as the PC's Gamepad tab tells it (gameui/OptionsSubController.cpp): a button's key
// as cfg/joystick.cfg names it, read for what it is bound to now, or an action that is no binding. The first UPPER are
// the buttons alone, on the upper screen, in two columns; then what SELECT and L do while held (in_joystick.cpp), on the
// lower one.
static const struct { const char *name, *key, *action; } s_Buttons[] = {
	{ "A", "JOY1" }, { "B", "JOY2" }, { "X", "JOY3" }, { "Y", "JOY4" }, { "L", "AUX5" }, { "R", "AUX6" }, { "ZL", "AUX11" }, { "ZR", "AUX12" },
	{ "Circle Pad", NULL, "Move" }, { "C-Stick", NULL, "Look" }, { "D-pad up", "AUX29" }, { "D-pad right", "AUX30" },
	{ "D-pad down", "AUX31" }, { "D-pad left", "AUX32" }, { "START", NULL, "Menu" }, { "SELECT", "AUX7" },
	{ "SELECT + A", "AUX9" }, { "SELECT + X", "AUX10" }, { "SELECT + Y", NULL, "Fill the quick slots" },
	{ "SELECT + D-pad", NULL, "Quick slots 1 to 4" }, { "L held", NULL, "Choose a Discipline" } };
enum { UPPER = 16 };
static char s_szDoes[ARRAYSIZE( s_Buttons )][48];

// What a key is bound to, by its name as bind takes it: one character is that character's key
static const char *Binding( const char *key )
{
	static IGameUIFuncs *s_pKeys = (IGameUIFuncs *)Sys_GetFactory( "engine.dll" )( VENGINE_GAMEUIFUNCS_VERSION, NULL );
	if ( !key[1] )
		return s_pKeys->Key_BindingForKey( (unsigned char)key[0] );
	for ( int k = 0; k < 256; ++k )
	{
		const char *name = s_pKeys->Key_NameForKey( k );
		if ( name && !Q_stricmp( name, key ) )
			return s_pKeys->Key_BindingForKey( k );
	}
	return NULL;
}

// Each one's action in the words the game's options have for it (scripts/kb_act.lst: a command, with or without its +,
// then its words), else the command itself. Read when the page opens.
static void ReadButtons()
{
	static char command[1024], words[1024];		// a token's most (COM_ParseFile)
	CUtlBuffer list;
	if ( FileHandle_t file = filesystem->Open( "scripts/kb_act.lst", "rb" ) )
	{
		int size = filesystem->Size( file );
		list.EnsureCapacity( size + 1 );
		( (char *)list.Base() )[filesystem->Read( list.Base(), size, file )] = 0;
		filesystem->Close( file );
	}
	for ( int i = 0; i < ARRAYSIZE( s_Buttons ); ++i )
	{
		const char *does = s_Buttons[i].key ? Binding( s_Buttons[i].key ) : s_Buttons[i].action;
		if ( does && !Q_strnicmp( does, "+key_as ", 8 ) )
			does = Binding( does + 8 );		// the key it does as (the engine's keys.cpp)
		if ( !does || !*does )
			does = "-";
		Q_strncpy( s_szDoes[i], does, sizeof( s_szDoes[i] ) );
		for ( char *at = (char *)list.Base(); at && ( at = engine->COM_ParseFile( at, command ) ) != NULL && ( at = engine->COM_ParseFile( at, words ) ) != NULL; )
			if ( !Q_stricmp( command, does ) || ( *does == '+' && !Q_stricmp( command, does + 1 ) ) )
				Q_strncpy( s_szDoes[i], words, sizeof( s_szDoes[i] ) );
	}
}

static void Button( int i, int x, int y, int name, int wide )	// its name ends where its action begins
{
	Ui_Text( UI_BOLD, x, y, name, UI_GOLD, s_Buttons[i].name, UI_RIGHT );
	Ui_Text( UI_TEXT, x + name + 8, y, wide - name - 8, UI_INK, s_szDoes[i] );
}

static void Buttons()
{
	for ( int i = UPPER; i < ARRAYSIZE( s_Buttons ); ++i )
		Button( i, 4, 24 + ( i - UPPER ) * 26, 112, 312 );
	Ui_Lines( UI_SMALL, 12, 164, 296, UI_DIM, "The buttons are bound in open-elysium/n3ds/cfg/joystick.cfg on the SD card.", UI_CENTER );
	if ( Ui_Action( GAMEPAD_B, UI_RETURN ) )
		Turn( PAGE_OPTIONS, OPTION );
}

struct Option
{
	const char *name, *cvar;
	float low, high, step;	// step 0: on or off
	const char *hint;
	const char *const *words;	// the values' names, for one that is a choice
};
static const char *const s_Tabs[] = { "#GameUI_Audio", "Controls", "#GameUI_Gameplay" };
static const char *const s_Gyro[] = { "Off", "Firearms", "Always" };
static const Option s_Options[ARRAYSIZE( s_Tabs )][7] = {
	{ { "#GameUI_SoundEffectVolume", "volume", 0, 1, 0.1f, "How loud the whole game is." },
		{ "Effects", "snd_effectsvolume", 0, 1, 0.1f, "How loud voices, steps and shots are beside the music." },
		{ "Music", "snd_musicvolume", 0, 1, 0.1f, "How loud the music is." },
		{ "#GameUI_EnableCaptions", "cl_captions", 0, 1, 0, "What people say outside of dialogues is written on the upper screen." } },
	{ { "C-stick speed", "joy_xinput_yawspeed", 40, 320, 20, "How fast the C-stick turns the view: degrees a second when it is pushed all the way." },
		{ "Touch speed", "sensitivity", 1, 10, 1, "How far a drag on the touch screen turns the view." },
		{ "Inverted view", "joy_xinput_invert", 0, 1, 0, "Up looks down, with the C-stick and on the touch screen." },
		{ "Aim assist", "joy_xinput_aim_assist", 0, 1, 0.1f, "With a gun out, how much the C-stick slows down on a target near the aim." },
		{ "Gyro aiming", "joy_gyro", 0, 2, 1, "Turning the console turns the view: never, only with a gun out, or always. If the view drifts, lay the console down for some seconds.", s_Gyro },
		{ "Gyro speed", "joy_gyro_speed", 50, 500, 25, "How far the view turns when the console is turned: 100 is as far, 200 twice as far." },
		{ "Inverted gyro", "joy_gyro_invert", 0, 1, 0, "Leaning the console back looks down." } },
	{ { "#GameUI_Brightness", "cl_v_gamma", 1.3f, 2.1f, 0.1f, "How much is seen in the shadows." },
		{ "#GameUI_AutoDisc", "vdiscipline_allow_renewables", 0, 1, 0, "#GameUI_RenewDisciplines_Tip" },
		{ "#GameUI_DamageFloaters", "damage_floaters", 0, 1, 0, "#GameUI_DmgFloats_Tip" },
		{ "Frame counter", "cl_showfps", 0, 1, 0, "How many pictures a second the console draws, in a corner of the upper screen." } } };
static int s_nTab;

static ConVar *Var( const char *name ) { return const_cast<ConVar *>( cvar->FindVar( name ) ); }

static void Change( const Option &option, float value )
{
	Var( option.cvar )->SetValue( value );
	if ( !strcmp( option.cvar, "joy_xinput_yawspeed" ) )
		Var( "joy_xinput_pitchspeed" )->SetValue( value * 110 / 160 );	// as joystick.cfg had the two
	if ( !strcmp( option.cvar, "joy_xinput_invert" ) )
		Var( "m_pitch" )->SetValue( value ? -0.022f : 0.022f );
}

static void Options()
{
	const int count = ARRAYSIZE( s_Tabs );
	int turned = ( s_nTab + Ui_Pressed( GAMEPAD_RIGHT_SHOULDER ) - Ui_Pressed( GAMEPAD_LEFT_SHOULDER ) + count ) % count;
	Ui_Key( GAMEPAD_LEFT_SHOULDER, 4, 7 );
	Ui_Key( GAMEPAD_RIGHT_SHOULDER, UI_LOWER_WIDE - 22, 7 );
	int x = 26, spare = UI_LOWER_WIDE - 2 * x;	// what the words leave between the two signs
	for ( int i = 0; i < count; ++i )
		spare -= Ui_Wide( UI_HEAD, Ui_Local( s_Tabs[i] ) );
	for ( int i = 0; i < count; ++i )
	{
		int w = Ui_Wide( UI_HEAD, Ui_Local( s_Tabs[i] ) ) + spare / count;
		if ( Ui_Spot( TAB + i, x, 0, w, 32, true ) & UI_CHOSEN )
			turned = i;
		Ui_Text( UI_HEAD, x, 6, w, i == s_nTab ? UI_GOLD : UI_DIM, Ui_Local( s_Tabs[i] ), UI_CENTER );
		x += w;
	}
	if ( turned != s_nTab )
		s_Scroll.at = 0;
	s_nTab = turned;

	const int top = 34;
	int rows = 0, y = 0;
	while ( rows < ARRAYSIZE( s_Options[0] ) && s_Options[s_nTab][rows].name )
		++rows;
	const bool scrolls = rows * 44 > UI_FOOTER - top;	// then five are seen, in the small capsule, a tube beside its name
	const int tall = scrolls ? 35 : 44, line = ( tall - 14 ) / 2;
	static int s_nSliding, s_nFrom, s_nAt;	// the slider touched (0: none), where, and where the touch is
	static bool s_bSlides;
	bool touched = false;
	Ui_ScrollBegin( &s_Scroll, 0, top, UI_LOWER_WIDE, UI_FOOTER - top );
	for ( int i = 0; i < rows; ++i, y += tall )
	{
		const Option &option = s_Options[s_nTab][i];
		float value = Var( option.cvar )->GetFloat(), was = value;
		int state = Row( OPTION + i, 2, y, ( scrolls ? Ui_Inside( UI_LOWER_WIDE ) : UI_LOWER_WIDE ) - 4, tall );
		const int left = 44, wide = 232, tube = scrolls ? left + 96 : left, tubeWide = scrolls ? 96 : wide;
		const bool slider = option.step && !option.words;
		Ui_Text( UI_BOLD, left, slider && !scrolls ? y + 6 : y + line, 0, Ink( OPTION + i ), Ui_Local( option.name ) );
		if ( option.words )		// A or a touch: the next one, round and round
		{
			const int last = (int)option.high;
			int at = clamp( (int)value, 0, last ), to = at;
			if ( Ui_Focus() == OPTION + i )
				to = clamp( at + Ui_Pressed( GAMEPAD_DPAD_RIGHT ) - Ui_Pressed( GAMEPAD_DPAD_LEFT ), 0, last );
			if ( state & UI_CHOSEN )
				to = ( at + 1 ) % ( last + 1 );
			if ( to != at )
				value = to;
			Ui_Text( UI_BOLD, left, y + line, wide, Ink( OPTION + i ), option.words[to], UI_RIGHT );
		}
		else if ( !option.step )
		{
			if ( state & UI_CHOSEN )
				value = !value;
			Ui_Picture( value ? "interface/charactermaintenance/cm_bubble_filled" : "interface/charactermaintenance/cm_bubble_empty", left + wide - 16, y + line - 1, 16, 16 );
		}
		else
		{
			const float steps = ( option.high - option.low ) / option.step;
			float at = ( value - option.low ) / option.step, to = at;
			if ( Ui_Focus() == OPTION + i )
				to += Ui_Pressed( GAMEPAD_DPAD_RIGHT ) - Ui_Pressed( GAMEPAD_DPAD_LEFT );
			// Where the rows scroll, a touch on a tube may be the start of that: it slides when it goes sideways or is lifted
			int x, above;
			if ( ( state & UI_DOWN ) && oe_touch_read( &x, &above ) )
			{
				if ( s_nSliding != OPTION + i )
				{
					s_nSliding = OPTION + i;
					s_nFrom = x;
					s_bSlides = !scrolls;
				}
				s_nAt = x;
				s_bSlides |= abs( x - s_nFrom ) > 3;
				touched = true;
			}
			if ( s_nSliding == OPTION + i && ( touched ? s_bSlides : ( state & UI_CHOSEN ) != 0 ) )
				to = steps * ( s_nAt - tube - 10 ) / ( tubeWide - 20 );	// the tube's ends hold nothing
			if ( to != at )
				value = option.low + option.step * clamp( floorf( to + 0.5f ), 0.0f, steps );
			char text[16];
			float part = ( value - option.low ) / ( option.high - option.low );
			Q_snprintf( text, sizeof( text ), option.step < 1 ? "%.0f%%" : "%.3g", option.step < 1 ? part * 100 : value );
			Ui_Text( UI_BOLD, left, scrolls ? y + line : y + 6, wide, Ink( OPTION + i ), text, UI_RIGHT );
			Ui_Bar( tube, scrolls ? y + 12 : y + 25, tubeWide, 11, part, UI_BLOOD );
		}
		if ( value != was )
			Change( option, value );
	}
	Ui_ScrollEnd( y );
	if ( !touched )
		s_nSliding = 0;
	if ( Ui_Action( GAMEPAD_B, UI_RETURN ) )
	{
		Ui_Command( "host_writeconfig" );
		Turn( PAGE_ENTRIES, ENTRY + OPTIONS );
	}
	if ( s_nTab == 1 && Ui_Action( GAMEPAD_Y, "Buttons" ) )	// with the controls' settings
	{
		ReadButtons();
		Turn( PAGE_BUTTONS, -1 );
	}
}

static void Title()
{
	Ui_Picture( "console/console_background", 0, 0, UI_UPPER_WIDE, UI_TALL, UI_RGB( 255, 255, 255 ), 0.01f, 0.08f, 0.99f, 0.92f );
	Ui_Picture( "interface/mainmenu/vtm_title", 14, 14, 256, 128 );
	Ui_Text( UI_TITLE, 14, 138, 256, UI_BLOOD, "Bloodlines", UI_CENTER );
}

// The first start of all keeps a title without entries, which the next ones show until the game draws
static bool KeepTitle()
{
	static int s_nLeft = oe_title_wanted() ? 4 : 0;
	if ( !s_nLeft )
		return false;
	Title();
	Ui_Lower();
	Painting( UI_LOWER_WIDE );
	Ui_Text( UI_HEAD, 0, 104, UI_LOWER_WIDE, UI_GOLD, "Loading...", UI_CENTER );
	if ( !--s_nLeft )	// the pictures before this one are on the screens
		oe_title_keep();
	return true;
}

// What the upper screen shows
static void Above()
{
	Ui_Upper();
	if ( s_Page == PAGE_ENTRIES )
	{
		Title();
		if ( s_nGames )		// what Continue loads, or what is left when the game is left
		{
			char saved[32], played[32], text[96];
			Times( s_Games[0], saved, played, sizeof( saved ) );
			Q_snprintf( text, sizeof( text ), "%s%s%s %s", saved, *saved ? "   " : "", Word( "#GameUI_ElapsedTime" ), played );
			Ui_Text( UI_BOLD, 14, 196, 256, UI_INK, s_Games[0].name, UI_CENTER );
			Ui_Text( UI_SMALL, 4, 214, 276, UI_DIM, text, UI_CENTER );
		}
		return;
	}
	int i = Ui_Focus() - OPTION;
	const Option *option = s_Page == PAGE_OPTIONS && i >= 0 && i < ARRAYSIZE( s_Options[0] ) ? &s_Options[s_nTab][i] : NULL;
	if ( option && option->name && Paused() && !strcmp( option->cvar, "cl_v_gamma" ) && Ui_ShowWorld() )
		return;		// what it changes
	Painting( UI_UPPER_WIDE );
	if ( s_Page == PAGE_OPTIONS )
	{
		Ui_Heading( 12, 8, 376, Word( "#VMainMenu_BTN_OPTIONS" ) );
		if ( !option || !option->name )
			return;
		Ui_Lines( UI_HEAD, 12, 60, 376, UI_INK, Ui_Local( option->name ) );
		Ui_Lines( UI_TEXT, 12, 90, 376, UI_INK, Ui_Local( option->hint ) );
		return;
	}
	if ( s_Page == PAGE_BUTTONS )
	{
		Ui_Heading( 12, 8, 376, "Buttons" );
		for ( int i = 0; i < UPPER; ++i )
			if ( i < UPPER / 2 )
				Button( i, 14, 48 + i * 23, 22, 166 );		// letters: the room is the actions'
			else
				Button( i, 180, 48 + ( i - UPPER / 2 ) * 23, 76, 220 );
		return;
	}
	Ui_Heading( 12, 8, 376, Word( s_Page == PAGE_LOAD ? "#VMainMenu_BTN_LOADGAME" : "#VMainMenu_BTN_SAVEGAME" ) );
	if ( s_nGame >= 0 )
		Details( s_Games[s_nGame], s_szName, 12, 52, 376 - 8 - Map( s_Games[s_nGame].map, 392, 52 ) );
	else if ( s_nGame == -1 )
	{
		char map[64];
		Q_FileBase( engine->GetLevelName(), map, sizeof( map ) );
		Ui_Lines( UI_HEAD, 12, 52, 376 - 8 - Map( map, 392, 52 ), UI_INK, s_szName );
	}
}

static void Menu_Run()
{
	if ( Ui_Opened() )
	{
		s_Page = PAGE_ENTRIES;
		s_pDeed = NULL;
		s_nSaving = 0;
		s_nGames = 0;
		if ( !Paused() )
			List( 1 );	// for Continue
		Ui_SetFocus( ENTRY + ( Paused() || s_nGames ? CONTINUE : NEWGAME ) );
	}
	if ( !Paused() )
	{
		g_pMainMenu->m_alpha = min( g_pMainMenu->m_alpha + 127.5f * (float)engine->GetFrameTime( true ), 255.0f );
		g_pMainMenu->Oe_PlayTitleMusic();	// the title's music, at that volume
	}
	if ( KeepTitle() )
		return;
	Above();
	Ui_Lower();
	Painting( UI_LOWER_WIDE );
	if ( *SavedGames()->Notice() )
	{
		s_nSaving = 0;
		Notice();
	}
	else if ( s_nSaving )	// the command is carried out before the next frame, which this picture waits for
	{
		Ui_Text( UI_HEAD, 0, 104, UI_LOWER_WIDE, UI_GOLD, "Saving...", UI_CENTER );
		if ( s_nSaving++ == 1 )
			Ui_Command( "%s", s_szSave );
		else
		{
			s_nSaving = 0;
			Resume();
		}
	}
	else if ( s_pDeed )
		Question();
	else if ( s_Page == PAGE_ENTRIES )
		Entries();
	else if ( s_Page == PAGE_NAME )
		Name();
	else if ( s_Page == PAGE_OPTIONS )
		Options();
	else if ( s_Page == PAGE_BUTTONS )
		Buttons();
	else
		Games();
}

extern const UiScreen g_UiMenu = { "menu", Menu_Open, Menu_Run, 0 };

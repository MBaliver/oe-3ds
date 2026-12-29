// The saved games for this mod's menu (isavedgames.h), read by the card's own names and times.
#include "mod_names.h"
#include "EngineInterface.h"
#include "GameUI_Interface.h"
#include <vgui/KeyValues.h>
using vgui::KeyValues;
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <io.h>
#include <filesystem.h>
#include <vgui_controls/Controls.h>
#include <vstdlib/strtools.h>
#include "savegame_version.h"
#include "globalvars.h"
#include "interface.h"
#include "isavedgames.h"

class CSavedGames : public ISavedGames
{
public:
	int ListSavedGames( SavedGame_t *games, int most, int wanted );
	bool SavedGameWhole( const char *file );
	const char *FreeSaveSlot( void );
	void PlaceName( char *name, int nameSize );
	char *Notice( void );
};
EXPOSE_SINGLE_INTERFACE( CSavedGames, ISavedGames, SAVEDGAMES_INTERFACE_VERSION );

// GameUI gives its message here and opens no box (g_pfnGameUINotice in Open Elysium's GameUI_Interface.cpp). Only a save
// that failed is told this way.
static char s_szNotice[256];
static void TakeNotice( const char *text )
{
	Q_snprintf( s_szNotice, sizeof( s_szNotice ), "%s\n\nIf the SD card is full, an old saved game deleted makes room.", text );
}
static struct CNoticeSet { CNoticeSet() { g_pfnGameUINotice = TakeNotice; } } s_NoticeSet;

char *CSavedGames::Notice()
{
	return s_szNotice;
}

static KeyValues *MapNames()
{
	KeyValues *mapNames = new KeyValues("MapNames");
	mapNames->LoadFromFile(vgui::filesystem(), "vdata/system/MapNames_Localized.txt");
	return mapNames;
}

// The folder of the saved games: the one written to, which is not the mod's when its gameinfo.txt names another.
static const char *SaveFolder()
{
	static char folder[260];
	if (vgui::filesystem()->GetLocalPathLen("save") < (int)sizeof(folder) && vgui::filesystem()->GetLocalPath("save", folder))
		return folder;
	Q_snprintf(folder, sizeof(folder), "%s/save", engine->GetGameDirectory());
	return folder;
}

// What the start of a saved game says of it (its GameHeader): the level, the player's name for it and the comment that ends
// with the time played. False when it is none: a card pulled out while it was written to leaves a file that ends anywhere.
static bool ReadSavedGame(FILE *file, int fileSize, SavedGame_t *game, char *comment, int commentSize)
{
	struct { int tag, version, size, tokenCount, tokenSize; } header;
	int left = fileSize - (int)sizeof(header);
	if (left <= 0 || fread(&header, 1, sizeof(header), file) != sizeof(header) || header.tag != MAKEID('J','S','A','V') ||
		!SaveGameVersionSupported(header.version) || header.tokenSize < 0 || header.tokenSize > left || header.size < 0 ||
		header.size > left - header.tokenSize)
		return false;

	static const char *const s_pszFields[3] = { "mapName", "comment", "userName" };
	char *const fields[3] = { game->map, comment, game->name };
	const int sizes[3] = { sizeof(game->map), commentSize, sizeof(game->name) };
	int tokens[3] = { -1, -1, -1 }, total = header.tokenSize + header.size;
	char *pSaveData = new char[total + 1], *p = pSaveData;
	const char *end = pSaveData + fread(pSaveData, 1, total, file);
	pSaveData[end - pSaveData] = 0;
	for (int i = 0; i < header.tokenCount && p < pSaveData + header.tokenSize && p < end; i++, p += strlen(p) + 1)
	{
		for (int j = 0; j < 3; j++)
		{
			if (!stricmp(p, s_pszFields[j]))
				tokens[j] = i;
		}
	}

	// the GameHeader: its size, its name and how many fields, then for each its size, its name and what it holds
	game->map[0] = comment[0] = game->name[0] = 0;
	for (p = pSaveData + header.tokenSize + 8; p + 4 <= end; )
	{
		int size = ((short *)p)[0], token = ((short *)p)[1];
		p += 4;
		if (size < 0 || size > end - p)
			break;
		for (int j = 0; j < 3; j++)
		{
			if (token == tokens[j])
				Q_strncpy(fields[j], p, min(size, sizes[j]));
		}
		p += size;
	}
	delete[] pSaveData;
	return game->map[0] && comment[0];
}

// By the card's own names and times, as the file system opens a file five times to find it, its size and its time. Only
// what is wanted is opened then, the newest first.
int CSavedGames::ListSavedGames(SavedGame_t *games, int most, int wanted)
{
	char path[256];
	Q_snprintf(path, sizeof(path), "%s/*.sav", SaveFolder());
	_finddata_t found;
	int files = 0, count = 0;
	intptr_t search = _findfirst(path, &found);
	for (bool more = search != -1; more; more = !_findnext(search, &found))
	{
		if (!found.size || !strnicmp(found.name, "HLSave", strlen("HLSave")) || strlen(found.name) >= sizeof(games->file))
			continue;
		int at = 0;	// Azahar gives every file the same time: by its name then, the last first
		while (at < files && (games[at].time != found.time_write ? games[at].time > found.time_write : stricmp(games[at].file, found.name) > 0))
			at++;
		if (at == most)
			continue;
		files = min(files + 1, most);
		memmove(&games[at + 1], &games[at], (files - at - 1) * sizeof(games[0]));
		strcpy(games[at].file, found.name);
		games[at].time = found.time_write;
		games[at].seconds = found.size;	// until it is read
	}
	if (search != -1)
		_findclose(search);

	KeyValues *mapNames = MapNames();
	for (int i = 0; i < files && count < wanted; i++)
	{
		SavedGame_t game = games[i];
		char comment[80];
		Q_snprintf(path, sizeof(path), "%s/%s", SaveFolder(), game.file);
		FILE *file = fopen(path, "rb");
		if (!file)
			continue;
		bool whole = ReadSavedGame(file, game.seconds, &game, comment, sizeof(comment));
		fclose(file);
		if (!whole)
			continue;

		const char *kind = strstr(game.file, "quick") ? "Quick" : strstr(game.file, "autosave") ? "Autosave" : NULL;
		if (kind)
			Q_strncpy(game.name, mapNames->GetString(kind, game.name), sizeof(game.name));
		Q_strncpy(game.place, mapNames->GetString(game.map, game.map), sizeof(game.place));
		if (!strcmp(game.name, "---"))	// what the engine writes when it was given none
			strcpy(game.name, game.place);
		// the comment ends with the time played: more than two digits of minutes make it longer
		int minutes = 0, seconds = 0;
		const char *played = strrchr(comment, ' ');
		if (played)
			sscanf(played, "%d:%d", &minutes, &seconds);
		game.seconds = minutes * 60 + seconds;
		games[count++] = game;
	}
	mapNames->deleteThis();
	return count;
}

// After the header (ReadSavedGame) come the levels' files: a name of 260 bytes and a size each, then what they
// hold in pieces of 512 KB, packed, each with its packed size 
bool CSavedGames::SavedGameWhole(const char *fileName)
{
	char path[256];
	Q_snprintf(path, sizeof(path), "save/%s", fileName);
	FileHandle_t file = vgui::filesystem()->Open(path, "rb");
	if (!file)
		return false;
	int header[5] = { 0 }, end = vgui::filesystem()->Size(file);
	vgui::filesystem()->Read(header, sizeof(header), file);
	int at = sizeof(header) + header[2] + header[4];
	while (at > 0 && at < end)
	{
		int sizes[2] = { -1, 0 };	// the file's, and its first piece's
		vgui::filesystem()->Seek(file, at + 260, FILESYSTEM_SEEK_HEAD);
		vgui::filesystem()->Read(sizes, sizeof(sizes), file);
		at = sizes[0] < 0 ? -1 : at + 260 + (int)sizeof(int);
		for (int left = sizes[0]; at > 0 && left > 0; left -= 0x80000)
		{
			if (left < sizes[0])
			{
				vgui::filesystem()->Seek(file, at, FILESYSTEM_SEEK_HEAD);
				vgui::filesystem()->Read(&sizes[1], sizeof(int), file);
			}
			at = sizes[1] <= 0 || sizes[1] > end - at ? -1 : at + (int)sizeof(int) + sizes[1];
		}
	}
	vgui::filesystem()->Close(file);
	return at == end;
}

const char *CSavedGames::FreeSaveSlot()	// CSaveGameDialog::FindSaveSlot by the card's own names, as above
{
	static char path[256];
	for (int i = 0; i < 1000; i++)
	{
		Q_snprintf(path, sizeof(path), "%s/Vampire-%03i.sav", SaveFolder(), i);
		if (_access(path, 0))
			return strrchr(path, '/') + 1;
	}
	return "error.sav";
}

void CSavedGames::PlaceName(char *name, int nameSize)
{
	KeyValues *mapNames = MapNames();
	const char *map = !Oe_GameUIGlobals->mapname ? "" : STRING(Oe_GameUIGlobals->mapname);
	Q_strncpy(name, mapNames->GetString(map, map), nameSize);
	mapNames->deleteThis();
}

// What this mod's menu (cl_dll/menu.cpp) asks of GameUI, in place of its Load Game and Save Game dialogs: the module
// exposes it beside Open Elysium's own interface, which stays as it is.
#ifndef ISAVEDGAMES_H
#define ISAVEDGAMES_H

struct SavedGame_t
{
	char file[64];		// in save/
	char name[80];		// the player's own, or the kind of save it is
	char map[32];
	char place[64];		// the map's name for the player
	int seconds;		// played
	long time;			// saved at
};

class ISavedGames
{
public:
	// The saved games with a header, the newest first, until there are as many as wanted; returns how many. games has room
	// for most.
	virtual int ListSavedGames( SavedGame_t *games, int most, int wanted ) = 0;
	// Whether one is whole to its end: the engine ends the program at one that is cut short
	virtual bool SavedGameWhole( const char *file ) = 0;
	// The file for a new one, and what the level played is called
	virtual const char *FreeSaveSlot( void ) = 0;
	virtual void PlaceName( char *name, int nameSize ) = 0;
	// What GameUI was to tell the player in a message box (a save that failed), empty when nothing is: the menu shows it,
	// then empties it
	virtual char *Notice( void ) = 0;
};

#define SAVEDGAMES_INTERFACE_VERSION "OE3DSSavedGames001"

#endif

# Developing oe-3ds

Open Elysium holds the platform: the toolchain, the runtime under the game (memory, files on the SD card, sound,
input, the PICA200 renderer) and the modules linked into one program. This repository holds what is the console's own
game: its screens, its menus, its settings and buttons, and builds Open Elysium with that code compiled in. No file of
the game is here, and no code of Open Elysium, whose source is not public: a build needs a checkout of it.

```
oe-3ds/
├─ external/open-elysium/   # not here: where the build looks for Open Elysium, unless OPEN_ELYSIUM says otherwise
├─ docs/                    # this file, and the project's web page (index.html, images/)
├─ assets/banner/           # the HOME Menu's banner and jingle, and the scripts that make them
├─ src/
│  ├─ cl_dll/               # the 2D screens of the two displays, touch and buttons: compiled into the client
│  └─ gameui/               # the saved games for the menu: compiled into GameUI
├─ mod/                     # the content mod on the card: gameinfo.txt, cfg/ (settings for speed, buttons)
├─ tools/
│  └─ prepare_sd.py         # makes the card's vampire/ folder from an installed game: what a player runs
├─ CMakeLists.txt           # builds Open Elysium with src/ swapped in -> .cia, .cci, and the card's folder
└─ README.md                # the player's instructions; its part above "Building from source" is the zip's README.txt
```

## Building

Needs what Open Elysium's 3DS build needs: clang, CMake 3.28, Ninja, Python 3, devkitARM with libctru and citro3d,
Wine's Windows headers, and makerom.

    cmake -B build -DOPEN_ELYSIUM=<a checkout>      # -DELYSIUM_MAKEROM=<path> when makerom is not on the PATH
    cmake --build build

`build/out/` then holds `open-elysium.cia` (to install on a console), `open-elysium.cci` (for Azahar) and
`sdcard/open-elysium/n3ds/`. There is no `.3dsx`: only an installed program gets the New 3DS's 178 MB of memory.

`-DOPEN_ELYSIUM_BUILD=<folder>` builds it where it was built before.

## The SD card

    sdmc:/open-elysium/vampire/      # the game's files, converted: tools/prepare_sd.py
    sdmc:/open-elysium/n3ds/         # this repository's mod/
    sdmc:/open-elysium/args.txt      # optional: more of the command line

    python3 tools/prepare_sd.py "<the installed game>" --out build/sd      # build/sd/open-elysium/vampire/, 1.83 GB
    python3 tools/prepare_sd.py "<the installed game>" --out build/sd --check

`prepare_sd.py` is one file and needs Python 3.10 and numpy. It reads the game's `Vampire` folder with Open Elysium's
own files over it (`external/open-elysium/gamedata/Vampire` here, `gamedata/` beside it in a release), writes packs
of the game's own format with smaller textures, sounds and models (its docstring says what changes), and reads the
result back. It leaves out the PC's `config.cfg`, `autoexec.cfg` and saved games. The program starts the mod's folder
(`-game n3ds`) and stops with a message when a folder is missing. Saved games and `config.cfg` stay in `vampire/`.

The controls are in `mod/cfg/joystick.cfg`, the settings for speed in `mod/cfg/n3ds.cfg`. To change one on a card,
set it again in `vampire/cfg/autoexec.cfg` or in `args.txt`, which run after them.

## How the code meets Open Elysium

- **`ELYSIUM_MOD`**: Open Elysium's build compiles every `.cpp` of `src/<a project's folder>/` into that project, with
  the project's own headers in reach. A file here replaces the project's file of the same name.
- **The screens** are a table of `UiScreen` in `src/cl_dll/ui.cpp`; `ui.h` is the kit they are made of and says how
  one is written. The game's panels live on unpainted, as the data behind them. The client reaches the screens through
  `IClientScreens` (its `cl_dll/iclientscreens.h`), which `screens.cpp` implements.
- **The saved games** come from GameUI through this mod's own interface, `ISavedGames` (`src/gameui/isavedgames.h`).
  Open Elysium's `IGameUI` is not changed.
- **The timer and the credits** stay Open Elysium's: it hands the timer's text to `world.cpp` to draw, and
  `credits_screen.cpp` draws the lines its credits hold.
- **Names that start with `Oe_`** are Open Elysium's own, under a readable name for a mod (its `mod_names.h`).

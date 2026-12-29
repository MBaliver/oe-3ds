# oe-3ds

<p align="center"><img src="images/banner.png" width="400" alt="Open Elysium: an ankh before a red moon over a city's skyline"></p>

**Vampire: The Masquerade - Bloodlines on the New Nintendo 3DS.** A native port built on
[Open Elysium](https://github.com/OpenElysium/open-elysium-issues), the project that rebuilds the game's engine from
source, with the interface remade for two screens: the world is on the upper screen, and the touch screen holds
health, blood, Disciplines, weapons and quick slots.

**Alpha 1, build 61.** Read this before you spend an evening on it:

- **Build 61 has run only in the Azahar emulator**, not yet on a console. Its automated runs pass there: saving and
  loading, changes of level, the street of Santa Monica dry and in the rain. Builds up to 60 ran on a New Nintendo
  2DS XL, the only model tried. See [Compatibility](#compatibility).
- Nobody has played the game through on it. Expect bugs, and keep a copy of your saved games.
- Speed measured on that console with older builds: 54 frames a second on average on the street of Santa Monica (35 in
  its slowest ten seconds) and 59 in the first apartment. The Santa Monica beach is the slowest place known: 40 to 48,
  down to 32. Build 61 has less to do there, but it was not measured on a console.

> This repository contains no game data. You need your own copy of Vampire: The Masquerade - Bloodlines for PC.

## Screens

The upper screen is the world; the lower one is where you act. These are pictures from the Azahar emulator, not from
a console.

| | |
|:---:|:---:|
| <img src="images/01-title.png" width="400" alt="Title menu on both screens"> | <img src="images/02-street.png" width="400" alt="A street in Santa Monica, health, blood and quick slots below"> |
| **Title** | **Playing**: health, blood, weapon, quick slots and the menus on the touch screen |
| <img src="images/03-dialogue.png" width="400" alt="A dialogue with the answers on the lower screen"> | <img src="images/04-discipline-wheel.png" width="400" alt="The wheel of Disciplines"> |
| **Dialogue**: touch your answer | **Disciplines**: hold L and point with the C-Stick |
| <img src="images/05-character-sheet.png" width="400" alt="Character creation"> | <img src="images/06-load-game.png" width="400" alt="The list of saved games"> |
| **Character sheet**: what a stat does above, the stats below | **Load game** |
| <img src="images/08-television.png" width="400" alt="The news on a television"> | <img src="images/09-haven.png" width="400" alt="The first apartment"> |
| **Television**: live while you watch it | **The first apartment** |

## What you need

- A **New** Nintendo 3DS, New 3DS XL or New 2DS XL with [custom firmware](https://3ds.hacks.guide/) (Luma3DS) and FBI
  to install a `.cia`. The older 3DS, 3DS XL and 2DS cannot run it: the program needs the 178 MB of memory only the
  New models have, and stops with "Not enough memory" without them. See [Compatibility](#compatibility).
- Your own installed copy of **Vampire: The Masquerade - Bloodlines 1.2** for PC. The files were converted from the
  Steam edition only; the GOG edition has not been tried. The Unofficial Patch is neither needed nor used: only the
  game's own `Vampire` folder is read.
- A PC with [Python](https://www.python.org/downloads/) 3.10 or later and numpy, and 2.2 GB free on it. The
  conversion was run on Linux, and with Windows' Python under Wine; not yet on Windows itself or on macOS.
- **2 GB free on the SD card**: the game's folder is 1.83 GB.
- For sound, the console's own `sdmc:/3ds/dspfirm.cdc`. Without it the game is silent. Luma3DS dumps it: hold
  `L` + `D-pad Down` + `SELECT` for the Rosalina menu, then *Miscellaneous options* > *Dump DSP firmware*.

## Install

The QR code alone is not enough: the program needs the folder you make from your own game in steps 2 and 3.

1. Download `open-elysium-3ds-<version>.zip` from the [latest release](../../releases/latest) and unpack it on your PC.
2. Make the game's folder. In the unpacked folder, run `prepare_sd.py` with the folder of your installed game, the
   one that holds `Vampire.exe`:

   **Windows** (in a terminal opened in the unpacked folder):

   ```
   py -m pip install numpy
   py prepare_sd.py "C:\Program Files (x86)\Steam\steamapps\common\Vampire The Masquerade - Bloodlines"
   ```

   **Linux / macOS:**

   ```bash
   python3 -m pip install numpy        # or your distribution's python-numpy package
   python3 prepare_sd.py "$HOME/.local/share/Steam/steamapps/common/Vampire The Masquerade - Bloodlines"
   ```

   Your game is only read. It takes a minute or two on a desktop PC with an SSD. The program checks what it wrote
   and ends with `0 errors` and `Done`. The folder `sd/open-elysium` then holds `vampire` (your game's files,
   converted) and `n3ds` (the console's settings and buttons, which came with the zip).
3. Copy the folder `sd/open-elysium` to the root of the SD card. You should end up with
   `sdmc:/open-elysium/vampire/pack000.vpk` and `sdmc:/open-elysium/n3ds/gameinfo.txt`.
4. Check that `sdmc:/3ds/dspfirm.cdc` is on the card (see above), or there will be no sound.
5. Install the program with FBI. Either copy `open-elysium.cia` from the unpacked folder to the SD card and install it
   from there, or open FBI > *Remote Install* > *Scan QR Code* and scan this code (the console downloads the latest
   release over Wi-Fi):

   <img src="images/qr-cia.png" width="180" alt="QR code for FBI: the latest open-elysium.cia">
6. Start **Open Elysium** from the HOME Menu. The first start takes longer than
   the ones after it.

Saved games and your options are kept in `sdmc:/open-elysium/vampire/save` and `vampire/cfg/config.cfg`.

### What you download and what you make

| | Where it comes from |
|---|---|
| `open-elysium.cia`, the program | the release |
| `sd/open-elysium/n3ds/`, the console's settings and buttons | the release's zip |
| `gamedata/`, Open Elysium's own menu texts and button pictures | the release's zip; `prepare_sd.py` puts them in |
| `sd/open-elysium/vampire/`: smaller textures, sounds and models, the animation file, the levels | **made on your PC by `prepare_sd.py` from your own game**. It is the game's data, so it is not offered here: please do not share yours |

**Updating:** install the new `.cia` over the old one and replace the `n3ds` folder with the new zip's. Make the
`vampire` folder again only when the release says so, and then copy it over the one on the card without deleting
that one first: your saved games and options are in it.

## Controls

| Button | In the game | On a screen (menu, character sheet, inventory, shop) |
|---|---|---|
| Circle Pad | Move | Move the pointer |
| C-Stick | Look | Scroll |
| Turning the console | Look, when gyro aiming is on in the options | |
| Touch screen | Drag to look; its buttons are listed below | Touch to choose, drag to scroll |
| D-pad | Up: feed. Left: melee weapons. Right: ranged weapons. Down: inventory | Go from one control to the next |
| A | Jump | Confirm |
| B | Crouch | Back, close |
| X | Use, talk | +1 to a stat |
| Y | Reload | -1 to a stat |
| L | Tap: use the selected Discipline. Hold: pick one of them all on the lower screen with the C-Stick | Previous tab |
| R | Select the next Discipline | Next tab |
| ZL | Block; a gun's other way to fire | Zoom in or out |
| ZR | Attack | Next section of the character sheet |
| START | Menu | Back, close |
| SELECT | Character sheet. Held: D-pad uses quick slots 1 to 4, Y fills them, A puts the weapon away, X changes between first and third person | From the sheet to the quest log and back |

While you play, the lower screen shows health (left) and blood (right), the selected Discipline (touch it to use
it), the weapon in hand with its ammunition (touch it for the list of weapons), quick slots 1 to 4, a View button
(first or third person) and buttons for the inventory, the character sheet, the quest log and the menu.

In a dialogue the answers are on the lower screen: touch one, or choose with the D-pad and press A. A also skips
the line being spoken. Names and passwords are typed on a keyboard on the lower screen.

Nothing needs a click of the Circle Pad or the C-Stick.

## Settings

- **In the game:** START > Options. L and R change the tab, left and right change a value. The speed of the view,
  its inversion, the aim assist and the brightness are there. The game keeps them in `vampire/cfg/config.cfg`.
- **Gyro aiming:** START > Options > Controls, off at first. "Firearms" turns the view with the console while a gun is
  out, "Always" with any weapon or none. Its speed and inversion are beside it. If the view drifts, lay the console
  down for some seconds. It is new in this build and was only tried with the emulator's motion: if an axis turns the
  wrong way on your console, please [report it](#reporting-a-problem).
- **Buttons:** `sdmc:/open-elysium/n3ds/cfg/joystick.cfg`, a text file with one line per button. What each button
  does now is listed in the game: on the Controls tab of the options, press Y.
- **Settings for speed:** `sdmc:/open-elysium/n3ds/cfg/n3ds.cfg`, with a comment on each. To change one, do not edit
  it there (an update replaces that folder): set it again in `sdmc:/open-elysium/vampire/cfg/autoexec.cfg`, a text
  file you create, which runs after it at every start.
- **More of the command line:** `sdmc:/open-elysium/args.txt`, for example `+cl_showfps 1` to see the frame rate.

## If it does not start

The program writes what it does to `sdmc:/open-elysium/oe.log`. When it cannot go on, it says why on the lower
screen and waits for START:

| It says | What to do |
|---|---|
| Not enough memory | It is not a New 3DS / New 2DS XL, or the program was not started from the installed `.cia`. |
| The game's files are missing | `sdmc:/open-elysium/vampire/pack000.vpk` or `sdmc:/open-elysium/n3ds/gameinfo.txt` is not there: copy the whole `sd/open-elysium` folder that `prepare_sd.py` filled (step 3). |
| Animations: `models.ani` is missing or not this version's | The `vampire` folder was made for another release: make it again with this release's `prepare_sd.py`. |
| The SD card cannot be read | Check the card. |
| The graphics chip has stopped; The game ran out of memory | A bug: please [report it](#reporting-a-problem). |

- **No sound:** `sdmc:/3ds/dspfirm.cdc` is missing. `oe.log` then has a line that starts with `No sound`.
- **Luma3DS shows "An exception occurred":** a crash. Luma3DS wrote a dump to `sdmc:/luma/dumps/arm11/`: report it.
- **The picture stands still:** wait 15 seconds, then turn the console off and look at the end of `oe.log`.

## Known problems

Seen on a New 2DS XL with older builds, and not known to be fixed:

- Black bands across the picture in the scene with Mercurio.
- Lights showing on the cliff at the Santa Monica pier.
- A wall that flickers or disappears.

The water in sewers and temples, invisible up to build 60, shows again in build 61.

By design or not done yet:

- The picture is much plainer than on PC, so that the game fits the console: textures are reduced to 128 pixels (the
  interface's to 256, signs and notes to 512), there is no bump mapping, no grass and no distant scenery in the sky.
  Sound effects are 22 kHz mono (music and speech are not changed). There is no stereoscopic 3D.
- A TV or monitor shows a still of what its camera sees, taken anew every 3 seconds; while you watch one up close
  it is live.
- The intro movies are not played.
- A screen that has not been remade for the console yet shows the PC game's own window at half size on the upper
  screen: ZL zooms in, the touch screen moves the pointer.
- Locking the view on a target has no button yet.
- The Unofficial Patch and other mods have not been tried.

## Reporting a problem

Open an [issue](../../issues) here. This port's problems do not belong in Open Elysium's own tracker, which is for
the PC game. Please attach:

- `sdmc:/open-elysium/oe.log`. Copy it before you start the game again: the next start renames it to `oe.1.log`
  (send that one if you already restarted).
- After a crash, the newest file in `sdmc:/luma/dumps/arm11/`.
- Your console's model, the name of the zip you installed, and where in the game it happened and what you did.
- A saved game from just before the problem, if you have one (`sdmc:/open-elysium/vampire/save`).

If you measure a frame rate on your console (`+cl_showfps 1` in `args.txt`), say where: few places have been measured.

## Compatibility

| Console | Status |
|---|---|
| New Nintendo 2DS XL | Builds up to 60 ran on one. Build 61 has run only in the emulator |
| New Nintendo 3DS, New Nintendo 3DS XL | Same hardware, not tested |
| Nintendo 3DS, 3DS XL, 2DS | Cannot run it: not enough memory |

## Credits and legal

- 3DS port by MBaliver.
- Built on Open Elysium and the work of its contributors, and through it on that of Troika Games, Valve, the
  Unofficial Patch and the others its credits name.
- The program is built with devkitARM, libctru and citro3d, and holds Python 2.7, zlib, libdeflate and minimp3: their
  licenses are in the zip's `licenses` folder. The button pictures are Kenney's Input Prompts (CC0). The zip also holds
  Open Elysium's controller drawings, from Wikimedia Commons: "Xbox Controller" by Jishenaz (CC0) and "Dualshock 4
  Layout" by Tokyoship ([CC BY 3.0](https://creativecommons.org/licenses/by/3.0/), scaled).
- Vampire: The Masquerade - Bloodlines was developed by Troika Games and published by Activision. Vampire: The
  Masquerade is a trademark of Paradox Interactive AB. This is an unofficial, non-commercial fan project, not
  affiliated with or endorsed by any of them, by Valve or by Nintendo. The game's files are not distributed here:
  you must supply your own copy.

## Building from source

This repository holds the console's own part of the game: its screens, menus, settings and buttons, built as a mod of
Open Elysium, and the program that converts your game's files. **Open Elysium's source is not public**, so today only
those who have it can build the `.cia`; everybody else can read this part, change the settings and buttons in `mod/`,
and use `tools/prepare_sd.py`, which needs no build.

With a checkout of Open Elysium that has the 3DS platform, on Linux:

1. Install clang, CMake 3.28 or later, Ninja, Python 3.10 or later, Wine's Windows headers (in
   `/usr/include/wine/windows`), [devkitPro](https://devkitpro.org/wiki/Getting_Started) with `3ds-dev`, and
   [makerom](https://github.com/3DSGuy/Project_CTR).
2. Build:

   ```bash
   cmake -B build -DOPEN_ELYSIUM=/path/to/open-elysium   # -DELYSIUM_MAKEROM=/path/to/makerom when it is not on the PATH
   cmake --build build
   ```

3. `build/out/` then holds `open-elysium.cia` (console), `open-elysium.cci` (Azahar) and `sdcard/open-elysium/n3ds/`.
   There is no `.3dsx`: only an installed program gets the New 3DS's 178 MB of memory.
4. For the card's game folder: `python3 tools/prepare_sd.py "/path/to/the game" --out build/sd`.

[docs/development.md](docs/development.md) has the layout and how the code meets Open Elysium.

### The banner

The HOME Menu's 3D banner and its jingle were made for this port and are in [assets/banner](assets/banner). They are
drawn and sounded by a script, which needs Python with Pillow and gltflib, the font P052 Bold (its path is at the
script's top), [pycgfx](https://github.com/skyfloogle/pycgfx) and [bannertool](https://github.com/Steveice10/bannertool):

```bash
cd assets/banner
python3 make_scene.py banner.glb jingle.wav
PYCGFX=/path/to/pycgfx python3 to_cgfx.py banner.glb banner.cgfx
bannertool makebanner -ci banner.cgfx -a jingle.wav -o banner.bnr
```

## License

No license has been chosen for this repository yet: the code is there to be read, and all rights stay with its
authors.

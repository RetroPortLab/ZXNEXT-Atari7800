# ZXNEXT-Atari7800

The Atari 7800 ProSystem, and the Atari 2600 inside it, for the ZX Spectrum Next (KS3).

## What's new

**v0.5**:
- Dual POKEY: games with two POKEY sound chips play both, one in each speaker (or both in the middle, from the Sound page).
- Games with the newer (v4) .a78 header get their sound chips and interrupts from it.
- New options:
  - POKEY at $440: as the game says, or always on, for dual-POKEY games with an older header
  - sound chip interrupts: automatic, on or off

**v0.4**:
- The menu opens more reliably from a pad, and a game no longer sees the button presses that open or close it.
- Pressing Start alone still works as Reset, but Start pressed on its way to Start + Z no longer resets the game.
- New controllers: light gun (Alien Brigade, Barnyard Blaster, Crossbow, Meltdown) and trakball, both played with a PS/2 mouse, and the SaveKey, which keeps homebrew games' saves on the SD card.
- The XEGS keyboard works with games that use it, through a PS/2 keyboard.
- New options:
  - swap a port's paddles A and B
  - choose the 2600 cartridge type by hand, when the automatic choice gets it wrong
  - show the 7800's overscan
  - start with random RAM
  - pause the game while the menu is open
- F6 pauses and unpauses the game.

**v0.3**: more fixes so the core builds.

**v0.1**: the first build.
- Plays Atari 7800 games (.a78) and Atari 2600 games (.a26, .bin).
- 7800 extras: POKEY sound, the YM2151, the XM and the High Score Cartridge, which saves your scores to the SD card.
- 2600 extras: most kinds of bank switching (found by themselves), the Starpath Supercharger, and flicker blend for games whose sprites flicker.
- Picture: 720p or 480p over HDMI, VGA, or 15 kHz RGB, with scanlines, composite blend and three palettes.
- Not supported yet: save states, and 2600 games that need an ARM chip in the cartridge (DPC+, CDF, BUS). Those games show an "Out of Order" screen.

## Installing

Copy the zip's folders to the root of your Next's SD card:
- `machines/a7800/` holds the core (`core3.bit`, `core.cfg`, `core.nxi`).
- `a7800/` is for your games.

Then choose **Atari 7800** from the Next's cores menu.

## SD card files

Put these in `/a7800` (subfolders are fine):
- 7800 games as `.a78`, with their 128-byte header. The header tells the core the game's bank switching, sound chips and controllers. Correctly headered ROMs, such as Trebor's 7800 ProPack, work best.
- 2600 games as `.a26` or `.bin`.
- The 7800 BIOS, if you have it, named `boot0.rom`. It is optional: games start without it. Turn it on in **Machine > 7800 BIOS** to see the Atari logo at start-up.

The core also keeps these files in `/a7800`:
- `next7800.cfg`: your settings.
- `hsc.sav`: the High Score Cartridge's scores. As on a real one, it is one file shared by every game.
- `savekey.sav`: the SaveKey's contents, which homebrew games save to. Also one file shared by every game, as with a real SaveKey.

## Controls

Mega Drive pads are on by default. To use Atari sticks, turn **Controls > Mega Drive pads** off.

Default buttons:

| Pad button | Job |
|---|---|
| B | Fire 1 (right button on a 7800 Pro-Line) |
| C | Fire 2 (left button) |
| A | Select |
| Start | Reset (starts most games) |
| X | Pause (7800), or colour / black & white (2600) |
| Y | Left difficulty |
| Mode | Right difficulty |

To give a job a different button, open **Controls**, choose the job, press Enter, then press the pad button you want. **Default buttons** puts them all back.

**Ports:** 7800 games say in their header what they need in each port, so leaving **Ports > Port 1** and **Port 2** on *as the game says* is usually right. Change it for 2600 games, or for a game whose header is wrong:
- **Paddles:** the d-pad turns the paddle, and Fire 1 is its button. A PS/2 mouse also turns player 1's paddle. Astroblast and Demons to Diamonds use paddle B of port 1, and Tac Scan paddle B of port 2. For those, set that port's paddles to *A, B swapped*.
- **Light gun:** aim with a PS/2 mouse and fire with its left button. A crosshair shows where you're aiming; its size, or none, is set on the Ports page.
- **Trakball:** roll the mouse; either mouse button is fire.
- **SaveKey:** set the port the game expects it in.

**Keyboard:** the cursor keys move player 1's stick. Space or Ctrl is fire 1 and Alt is fire 2. The other keys:

| Key | Job |
|---|---|
| Enter or F2 | Reset |
| Tab or F1 | Select |
| F3 | Pause / black & white |
| F4 | Left difficulty |
| F5 | Right difficulty |
| F6 | Pause and unpause the game |

**Opening the menu:** press F12, the Next's Drive button, Extend + Enter, or Start + Z on a pad.

**Other Next buttons:**
- NMI is Pause.
- Holding the Reset button for 2 seconds returns to the Next.

## The menu

- **Cartridge**: choose a game.
- **Reset the console**: starts the game again.
- **Console switches**: the two difficulty switches and the 2600's colour / black & white switch.
- **Machine**:
  - Region: automatic, NTSC or PAL.
  - The 7800 BIOS.
  - The High Score Cartridge: automatic, on or off.
  - POKEY at $440 (the second POKEY): automatic, or always on.
  - Sound chip interrupts (POKEY and YM2151): automatic, on or off.
  - 2600 cartridge type: automatic (showing what was found), or one chosen by hand.
  - 2600 flicker blend.
  - The palette: warm, cool or hot.
  - Overscan (7800): shown or hidden.
  - RAM at start: zero or random.
  - Pause with the menu.
- **Controls**:
  - Mega Drive pads.
  - Which port is player 1.
  - The buttons' jobs.
- **Ports**:
  - What is plugged into each port: what the game says, joystick, paddles, light gun, trakball or SaveKey.
  - Each port's paddles A and B, swapped or not.
  - The light gun's crosshair: small, medium, big or none.
- **Picture**:
  - HDMI 720p or 480p.
  - Shape (4:3 or wide) and sharp pixels, at 720p.
  - Scanlines.
  - Composite blend, which helps games such as Tower Toppler.
  - PAL games at 576p.
  - VGA: 31 kHz or 15 kHz RGB.
- **Sound**:
  - Stereo or mono.
  - The TIA's two voices left and right, or both in the middle.
  - Two POKEYs left and right, or both in the middle.
  - Low-pass filter.
  - HDMI audio on or off.
- **At start**: start the last game, or open this menu.

## Credits

- Port to the ZX Spectrum Next: Tyke (Retro Port Lab).
- Atari 7800 and 2600 core: [Atari7800_MiSTer](https://github.com/MiSTer-devel/Atari7800_MiSTer) by Kitrinx (Jamie Blanks) and contributors, MIT licence. It includes:
  - the light gun from the MiSTer project.
  - the YM2151 (JT51) by Jose Tejada.
  - the Supercharger and 2600 bank switching work by Alan Steremberg and others.
  - Robert Tuccitto's palettes.
- The Next's side (menu, video, SD card) is from Retro Port Lab's other Next cores, GPL v3.
- Cores-screen picture: from "Atari-7800-Console-Set.jpg" by Evan-Amos, [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/), via Wikimedia Commons. It was cut out, scaled and reduced to the Next's colours, and the result (`core.nxi`) is shared under the same licence.

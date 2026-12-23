<img src="docs/images/title.gif" width="400" alt="ROGUE, spelled in neon letters that sway from side to side on the title screen">

# Rogue for the Nintendo 3DS

This is a port of Rogue 5.4.4, the 1980s Unix dungeon crawler, to the Nintendo 3DS. The dungeon is in 3D on the top
screen, and the map, your health and the touch menus are on the bottom screen.

![Fighting an emu, in the neon colors](docs/images/fight.png)

The original game's bugs are repaired, and [FIXES.md](games/rogue/release/FIXES.md) lists every change. There are
several color modes, the glow can be turned up, down or off, and walls can be drawn as lines like on DOS or as letters
like on Unix.

You can play Rogue as it comes or build it from source yourself.

- **To play:** [download it](https://github.com/adarkerforestry/rogue3ds/releases/latest/download/rogue-3ds.zip)
  and [install it on your 3DS](#play-rogue).
- **To change the code:** see [Build it from source](#build-it-from-source-optional). Players can skip that part.

<a id="installing"></a>

## Play Rogue

**[Download Rogue](https://github.com/adarkerforestry/rogue3ds/releases/latest/download/rogue-3ds.zip)**, ready to play.
All you need is a 3DS that runs homebrew.

There are two ways to install it, and both put Rogue in the Homebrew Launcher.

**With a QR code:** on the 3DS, open [FBI](https://github.com/Steveice10/FBI/releases), choose Remote Install, then
Scan QR Code, and point the camera at this:

![QR code for the newest rogue.3dsx](docs/images/qr.png)

It always downloads the newest version. To update, scan it again. Your save, scores and options stay as they are.

If the download stops or shows an error, press B and scan the code again. Rogue won't start until a scan finishes, but
your save is safe.

**With the SD card in a computer:** unpack the
[download](https://github.com/adarkerforestry/rogue3ds/releases/latest/download/rogue-3ds.zip) onto the card, so that
its `3ds` folder joins the one that's already there. Put the card back, and start Rogue from the Homebrew Launcher.

It was made and tested on a New 3DS XL. Nobody has tried it on an original 3DS yet.

## Controls

| Button | What it does |
|---|---|
| D-pad or Circle Pad | Walk, and fight what you walk into |
| B + direction | Run |
| A | Rest, or go down the stairs you're standing on |
| X | Search |
| Y | Items |
| L + direction | Keep fighting until the monster is dead or its next hit could kill you |
| START | Menu, with the display and game options, and Save and quit |

Hold A to rest until you're healed, or X to keep searching. The rest is in the manual on the title screen.

## Build it from source (optional)

This is only for people who want to change Rogue's code. If you just want to play, use the download above.

To build your own copy, you need Python 3 and [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the
`3ds-dev` group, and `DEVKITPRO` set to its folder. The first command makes `build/rogue/rogue.3dsx`, and the second
makes `build/rogue/rogue-3ds.zip`.

```
python tools/build.py games/rogue/game.json
python tools/package.py games/rogue/game.json
```

The code for Rogue itself is in `games/rogue`. `engine` has the screens, menus, saves and drawing, which would work for
other games drawn with letters. `compat` replaces the Unix headers that old games include, and `vendor` has Rogue and
the fonts as their authors published them.

## Credits and license

Rogue is by Michael Toy, Ken Arnold and Glenn Wichman. Version 5.4.4 is from the Roguelike Restoration Project, with
portions by Nicholas J. Kisseberth and David Burren, under [BSD style licenses](vendor/rogue/LICENSE.TXT).

The letters are the Atari ST's system font, from a [file by ntwk](https://github.com/ntwk/atarist-font)
([BSD 3-clause](vendor/atarist/LICENSE)). The boxes and lines are from [Spleen](https://github.com/fcambus/spleen) by
Frederic Cambus ([BSD 2-clause](vendor/spleen/LICENSE)). The program is linked with libctru and citro3d by devkitPro and
contributors ([zlib](games/rogue/release/devkitPro.txt)).

The port's own code is under the [MIT license](LICENSE). This is a fan port and isn't connected with Nintendo or with
Rogue's authors.

<p align="center">
  <img src="branding/banner.svg" alt="PlanetPort: native recompilation for PC, Android and iPhone" width="100%">
</p>

<p align="center">
  <b>Kirby: Planet Robobot as a native program, without an emulator.</b><br>
  A fan project, open to everyone.
</p>

<p align="center">
  <b>English</b> · <a href="README.it.md">Italiano</a>
</p>

<p align="center">
  <a href="#quick-start-on-windows">Quick start</a> ·
  <a href="#where-we-are">Where we are</a> ·
  <a href="#how-it-works">How it works</a> ·
  <a href="#what-you-need">What you need</a> ·
  <a href="#get-involved">Get involved</a>
</p>

<p align="center">
  <a href="https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/releases/latest"><b>⬇ Download the beta</b></a> ·
  <a href="ROADMAP.md"><b>Roadmap: what is in, what comes next</b></a> ·
  <a href="https://recomplauncher.com/game/porting-kirby-planet-robobot">Get it on RecompLauncher</a>
</p>

<p align="center">
  <img src="branding/launcher-en.png" alt="PlanetPort launcher: start, hard story, saves and settings" width="49%">
  <img src="branding/settings-en.png" alt="PlanetPort graphics settings: frame rate, resolution, anti-aliasing and upscaling" width="49%">
</p>

> **This is a beta.** You need a dump of your own European copy. The game has not been tested to the end yet, and the
> phone apps are experimental: read the [known issues](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/releases) first.

## Quick start on Windows

1. Download `PlanetPort-windows-x64.zip` from [Releases](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/releases/latest) and extract the whole folder.
2. Open `PlanetPort.exe` and choose your game file. PlanetPort translates it on your computer, in about a minute and a
   half on a recent PC.
3. Play.

## What it is

PlanetPort brings *Kirby: Planet Robobot*, released in 2016 for Nintendo 3DS, to **PC, Android and iPhone** as a
**native recompilation**: the game's code is translated into a program made for your device.

An emulator reproduces the whole console while you play. A recompilation can be lighter, and makes room for things that
are hard to get from an emulator. On Windows there are already 120 frames per second, a harder story, and online co-op
for two, which is still experimental.

## Where we are

| Step | Status |
|---|---|
| Engine running our own 3DS test program on Windows, Mac, Linux and the Android emulator | Done |
| Robobot from a dump on Windows: menus, new game and opening movie | Done |
| Robobot: three minutes of the first level on Windows, at about 60 fps | Done |
| PC launcher, sharper graphics and 120 fps | Tested with Robobot in the first level |
| Hard story, with its own save | Tested in the first level and against two bosses |
| Online co-op | Tested on a single computer, not yet between two homes |
| Guided setup on Windows: choose the dump, PlanetPort does the rest | Tested with Robobot on one Windows PC: about 97 seconds from dump to launcher |
| Game playable to the end on PC | To do |
| Android and iPhone apps without the game, which your computer adds from your dump | Tested with our own program, on an emulator and a simulator |
| Kirby on a real phone | The game compiles for Android and iPhone; running it is still to be tested |

A row changes only once a step has really been tested.

### What about the emulator version?

Before starting over, PlanetPort was an app built on the [Azahar](https://github.com/azahar-emu/azahar) emulator. It is
no longer developed or distributed; its code remains in the
[history](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/tree/cba66f3).

## Roadmap

**Already in the game:** Full HD and 4K textures, texture packs, mods and skins, resolution up to 4K, 120 frames per
second, graphics prepared at the first start, "Lowest delay", full screen with the game's own shape, remappable
controls, motion controls, achievements, hard story and experimental online co-op.

**Next, in 0.2.5:** Linux and Mac.

**Later, without a date:** everything on a single screen, 16:9 and wider screens, 3D, new graphics beyond stage 1-1, and
the American edition of the game.

**Asked for, not decided:** HDR, amiibo and StreetPass.

Where to find each feature, and what has not been tested: [full roadmap](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/blob/main/ROADMAP.md).

## How it works

1. **Translation.** A tool reads the game's ARM code and turns it into code that can be compiled for PC, Android and
   iPhone. This happens on your computer.
2. **Native parts.** What the 3DS itself does (graphics, sound, controls, files and saves) is rewritten for modern
   systems.
3. **Your game.** Levels, music and artwork come from your copy and are never included.

## What you need

A **dump of your own European copy** of *Kirby: Planet Robobot*, made with your console. You will never find the ROM,
keys, artwork, music or code of the game here: please do not ask for them or attach them.

PlanetPort reads both **`.3ds` and `.cia`** files, and also `.cci`, `.cxi` and `.app`. Choose the decrypted format when you
copy the game from your console. An encrypted file works only with your own console's keys (`boot9.bin`, `aes_keys.txt`)
next to it.

Developers can build the engine: see [engine/README.md](engine/README.md). The technical notes are in
[docs/PROGETTO.md](docs/PROGETTO.md), in Italian for now.

## Get involved

- **Follow the project:** a star helps other fans find it.
- **Lend a hand:** if you know C or C++, ARM code, 3DS graphics or the game's file formats, open an
  [issue](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/issues) and tell us what you would like to work on.
- **Report a problem or suggest an idea:** issues are welcome in English or Italian. Never attach game files.

## Licence and trademarks

The code is free software under the [EUPL-1.2](LICENSE). The engine derives from
[3dsrecomp](https://github.com/nathsou/3dsrecomp) by nathsou and its
[Windows branch](https://github.com/tsapZ/3dsrecomp) by tsapZ: credits and changes are in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). The logo is original; its lettering uses the
[Outfit](https://github.com/Outfitio/Outfit-Fonts) typeface (SIL Open Font License).

Kirby, Nintendo 3DS and the related trademarks belong to Nintendo and HAL Laboratory. PlanetPort is an amateur project,
not affiliated with or endorsed by them.

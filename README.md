<div align="center">

<img src="assets/logo.png" width="160" alt="AimHaven">

# AimHaven

Practice aim, movement and matches with friends on the VALORANT maps you already have, in a small Windows program of its own.

[Play](#play) · [In the game](#in-the-game) · [Build](#build) · [License](LICENSE)

<img src="assets/screenshot.jpg" width="900" alt="Jett holding the gold Forsaken Operator on Ascent, with an enemy ahead">

</div>

- **Every map**, to walk, with its doors, glass and ropes
- **Deathmatch** and **skirmish 1v1**, against bots or friends, from the first page of the menu
- **Drills** of attack and defense, with an editor to make your own
- **Every skin** of the weapons, and a rhythm mode

Models, sounds and stats are read from the game installed on your computer. The game itself is never changed or opened, and nothing of
it is distributed here.

AimHaven is a modified copy of [ValEngine, by koalabrezo](https://github.com/koalabrezo/ValEngine), changed in 2026 and 2027 and under the same license.
Both are free projects made by fans. AimHaven is not affiliated with Riot Games nor endorsed by it. VALORANT and everything read from it belong to
Riot Games.

## Play

You need 64-bit Windows 10 or 11 and VALORANT installed.

1. Download the `.zip` of the [latest release](https://github.com/V3rkku1/ValEngine/releases/latest) and extract it to a folder of its own.
2. Copy `.env.example` to `.env` and fill in the key of the installed game version. Put its type mappings in `local/valorant.usmap`. This project does not
   provide either, and some game updates change them.
3. Open `AimHaven.exe`.

The first time, everything but the skins is read from your VALORANT before the game opens: the maps, the weapons, the agents, the voices and the
sounds. It can take a while, and the screen shows what is being read and what went wrong, if anything. It happens only once. Each skin is read when you
choose it.

### Updates

When the game opens it asks GitHub whether there is a new version, and says so in the main menu and in the Esc menu. Nothing is downloaded or installed
until you press **Update**: then it is downloaded, checked and opened in the place of the old one. Your settings, drills, songs, chosen skins, key and
mappings stay as they are, and if the new version does not open, the previous one comes back.

What is read from VALORANT is not read all over again: each version knows which of those files it changed, and only these are read again, while
you play with the ones you had.

The application is not signed, so Windows may warn about it. To know that a file came from here, compare its SHA-256 with the one of the release, in
PowerShell:

```powershell
Get-FileHash AimHaven-*.zip
```

Releases are built by GitHub from the code of this repository. With the [GitHub CLI](https://cli.github.com), this checks it:

```powershell
gh attestation verify <file.zip> --repo V3rkku1/ValEngine
```

## In the game

B opens the buy menu, which changes the weapon and lets you keep walking, and Esc the menu with everything else: the match, the Collection, where the
skins are chosen, and the settings. The chat, on the left, says what is being read, how each round went and what went
wrong; Enter opens it, with everything said so far, and the mouse wheel scrolls it. With "Show Chat" or
"Show HUD" off no message comes up, but Enter still opens it. `data/chat.log` keeps all of it.

### Matches

**Match**, in the main menu, has a **deathmatch** (up to 14, the first to 40 kills in 9 minutes) and a **skirmish 1v1** (the first to 10 rounds, in the arenas of the
game), with the times, the life and the places of VALORANT and without abilities. Alone, it is played against bots.
Before it begins, a barrier shows how far you can walk. In the 1v1, the kill that ends a round plays what your skin keeps for the last one (ORA, for
example) and the finisher of the skin: what it does to the body, its effects, its animated models and its sound. What a finisher does to the
screen, to the arena or to the look of the body is left out, and so are the models that do not move by an animation. Each one is read from the
game the first time the skin is worn. Without one, and when the other player wins, light rises where the body fell.

The first page has them too, next to **WALK THE MAP**: **DEATHMATCH** (**SKIRMISH 1V1** in an arena), **HOST** and **JOIN**, for the map chosen.

To play with friends, one of them presses **HOST**. While that match lasts, UDP port 27815 of the router is opened by UPnP, and the Match page of the Esc menu
shows the address to send them; they write it under **JOIN**. If the router does not allow it, open that port by hand. Everybody needs the same version
and the map already read. Whoever hosts shares the address of their connection, and the host trusts what each player says it hit: play with people you know.

In the rhythm mode you shoot orbs that follow a music video. The menu creates a song from any MP4 and opens its editor; the songs
are saved in `beatmaps/`, and the ones put there by hand show up in the list ([file format](docs/BEATMAPS.md)).

A map has drills: rounds in one part of it, which the main menu lists by side, attack or defense, and by bomb site. F5 starts one again.

You make them yourself: choose "Walk the map" in the main menu, and in the Match page of the Esc menu open the editor. There you fly over the map, click where each bot may be, and say its weapon, where it
looks and where it comes out. Each round draws some of those places and ends when you clear them, die or run out of time. In a defense
drill the bots come to you instead: you draw the path of each one, and they keep coming, a few at once and always at the same pace,
until you leave.

Any of them can have the spike already planted: point at a bomb site and press G in the editor, and say in the menu how long until it
explodes. In an attack drill it is yours, and they come to defuse it; in a defense drill it is theirs, and only defusing it (hold 4) wins.

Some pieces of a map move or break, as in the game: on Ascent, the doors of A and B start open and F at their switch ("Use Object" in the
Controls page) closes and opens them, bullets turn them red and then destroy them, and the plates in mid and the glass of A break. Each round puts everything back.

F also takes a rope, such as the ones of Abyss, and lets it go. On it, W climbs, or goes down when you look down, and S does the opposite; on a rope that lies, the
keys take you along it. The walk key slows you down and makes no noise, and a jump takes you off. Keep climbing at the top, facing a ledge, and you step onto it; at the bottom you step
down to the ground. The bots do not use them.

You play as Jett in every mode but the rhythm one: smoke (C, hold to bend it), Updraft (Q), Tailwind (E, then E again to dash) and
Blade Storm (X, left button for one knife, right button for all of them), and holding the jump key glides. The keys are in the Controls
page. Smokes also hide you from the bots.

### Planned

- **Horde, as a drill.** Enemies that come from every side, without end, used to be a mode of its own. It was removed because it is not
  worth a whole mode: it is planned to come back as a drill, next to the others.

## Build

You need Git, Visual Studio with C++ and the .NET 10 SDK, besides the `.env` of "Play".

```powershell
git clone https://github.com/V3rkku1/ValEngine.git AimHaven
cd AimHaven
powershell -ExecutionPolicy Bypass -File tools/dev.ps1 setup
powershell -ExecutionPolicy Bypass -File tools/dev.ps1 build
```

Then open `AimHaven.exe`, which the build leaves in the folder of the project. `dev.ps1 package` makes the same `.zip` of a release, in `build/package`.

## Structure

- `src/engine`: video, sound, collision and files
- `src/game`: player, weapons, bots, maps and modes
- `src/net`: matches with others: packets, and the port of the router
- `src/app`: window, menus and the main loop
- `tools/extractor`: reads the game files into `data/`
- `tests`: automatic tests

See [Architecture](docs/ARCHITECTURE.md) to change or add something, and [Testing](docs/TESTING.md) to check it. The game can stay
open meanwhile: what is played and what is worked on are separate copies.

Nothing read from the game goes into this repository: not the key, the mappings, or anything in `data/`. The only numbers of it here are
the table of the weapons that the tests use, `tests/weapon_stats.txt`. `tools/check_clean.ps1` looks for what must not be published, and GitHub
runs it on every change.

## Helping

Problems and ideas go in [Issues](https://github.com/V3rkku1/ValEngine/issues), and changes in a pull request. Never send a key, a mappings file or anything
extracted from the game, not even in an issue.

## License

[GNU GPL 3.0](LICENSE). What it uses from others is in [THIRD_PARTY.md](THIRD_PARTY.md).

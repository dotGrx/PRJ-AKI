# PRJ AKI

PRJ AKI recreates the AKI wrestling engine, the one behind the Nintendo 64 classics, in Unreal Engine 5. The grappling, strikes, reversals, spirit meter, CPU behaviour and match rules are rebuilt in C++ from studying how the original games work, and *WWF No Mercy* is the base everything else plugs into.

PRJ AKI was made by the team at **[dot.DISCOVERY](https://discovery.onl/)**.

> **The game content is a separate download.** This repository holds the code only, and the game can't be played without the content files. See [Required content files](#required-content-files).

## What's in it

**Rosters, movesets, entrances and arenas from four games**

- *WWF No Mercy*
- *Virtual Pro Wrestling 2*
- *WCW/nWo Revenge*
- *WWF WrestleMania 2000*

That comes to close to 300 characters. Wrestlers from different games can face each other, and each one keeps the body, moves and entrance of the game they came from. There are also extras from other wrestling and fighting games, including arenas from *Def Jam: Vendetta* and *Def Jam: Fight for NY*.

**Modes**

- Exhibition, Royal Rumble, Pay Per View, King of the Ring, Guest Referee, Ladder Match and Ironman Match
- Singles, tag team, triple threat, handicap and steel cage matches
- *No Mercy*'s Championship story mode
- Fights that leave the arena for the backstage areas

*No Mercy*'s Survival mode and Smackdown Mall are not available yet.

## Required content files

**Download: [PRJ AKI content (MEGA)](https://mega.nz/file/0pczBLzT#nhbVkRupL2g4h4Btn2JL-l1LUdJTwSRJImCxsMhap2Y)**

The archive holds the project's `Content` folder: the maps, characters, animations, move and wrestler data, menus, sounds, music, movies and materials. The code loads all of these when the game starts, so they are required both to play the game and to work on it in the editor. Without them the code still compiles, but there is no menu to open, no arena to load and no wrestler to pick.

They are not in the repository because of their size: about 8.5 GB and more than 60,000 files once extracted.

**To install them,** extract the archive into the folder that contains `PRJAKI.uproject`, so that it looks like this:

```
PRJ-AKI/
├── Config/
├── Content/        <- from the download
│   ├── Characters/
│   ├── Core/
│   ├── NoMercy/
│   └── ...
├── Plugins/
├── Source/
└── PRJAKI.uproject
```

If you end up with `Content/Content`, move the inner folder up one level.

**This download is temporary.** We are looking for a better way to distribute these files. If you have a suggestion, please open an issue.

## Getting started

**You need**

- Windows 10 or 11, 64-bit
- Unreal Engine 5.8 from the Epic Games Launcher. Other versions, and engines built from source, won't load the bundled CrowdVAT plugin.
- Visual Studio 2022 or later, with the **Desktop development with C++** and **Game development with C++** workloads
- About 30 GB of free disk space for the project, on top of Unreal and Visual Studio

**Steps**

1. Clone the repository:

   ```
   git clone https://github.com/dotGrx/PRJ-AKI.git
   ```

2. Download the [content files](#required-content-files) and extract them into the cloned folder.
3. Open `PRJAKI.uproject`. When Unreal says modules are missing and offers to rebuild them, choose **Yes**. The first build takes several minutes, and the first launch also has to compile shaders.
4. The front end map, `NM_FrontEnd`, opens by default. Press **Play**.

If the rebuild fails, right-click `PRJAKI.uproject`, choose **Generate Visual Studio project files**, open the solution and build **Development Editor**. Visual Studio shows the actual error.

## Controls

These are the defaults. You can change them for the keyboard and for each controller under **Options > Controller**.

| N64 button | Keyboard | Controller |
|---|---|---|
| D-pad (move) | W A S D | D-pad |
| Control stick (taunts and specials) | Arrow keys | Right stick |
| A (grapple) | J | Bottom button |
| B (strike) | K | Left button |
| C-Up | I | Top button |
| C-Down (run) | Space | Right button |
| C-Left | E | Right trigger |
| C-Right | Q | Left trigger |
| L | U | Left bumper |
| R | L | Right bumper |
| Z | Z | Left stick click |
| Start | Enter or Escape | Menu |

The left stick also moves your wrestler. **Tab**, or **View** on a controller, opens the debug menu during a match.

Resolution, display mode, frame limit, anti-aliasing and quality are under **Options > Graphics**. They only apply when the game runs on its own, not inside the editor.

## What's in the repository

| Folder | Contents |
|---|---|
| `Source` | The game code (`PRJAKI`) and the editor tools (`PRJAKIEditor`) |
| `Plugins/CrowdVAT` | The animated 3D crowds. It is supplied as compiled files, without its implementation source |
| `Config` | Project settings |

## Build your own game with Claude

**You don't need to be an experienced programmer to make something with this project.** With the help of [Claude](https://claude.com/claude-code), people who are new to code can build their own games from PRJ AKI. You describe what you want in plain language, and Claude finds the right code, changes it and explains what it did. Other AI coding assistants can help in the same way.

**Why Claude can follow it**

The project is laid out so that an AI assistant can find its way around, change the right thing and tell you what happened:

- **One folder per system.** `Arena`, `Audio`, `Camera`, `Entrance`, `Match`, `Story`, `Wrestler` and the rest of `Source/PRJAKI` each hold one part of the game. Match types such as Ladder and Royal Rumble have their own folders under `Match/Types`. Claude can go straight to the part you're asking about.
- **Files explain themselves.** Most header files open with a short comment saying what they are for.
- **Plain names.** The settings you see in Unreal use everyday English, and hundreds of them have a tooltip that says what they do. What you read on screen is also what Claude finds in the code.
- **Settings are kept apart from code.** Wrestlers, arenas, match rules and menus are assets you edit in Unreal, so many changes need no programming at all. The computer opponents' decisions are Behavior Trees you can open and look at.
- **One list of content folders.** `Source/PRJAKI/Core/NMPaths.h` holds every content path the game code uses.
- **The log says what went wrong.** Each system writes to the log under its own name, and messages about missing content name the asset. Paste the log to Claude and it can usually tell where to look.
- **Notes point back to the original.** Where the code follows a routine from the original game, comments often give its name, so Claude can tell deliberate behaviour from a mistake.

**Getting set up**

1. Follow [Getting started](#getting-started) until the game runs.
2. Make a copy of your whole project folder, including `Content`. Git doesn't track `Content`, so it can't undo changes there.
3. Install [Claude Code](https://claude.com/claude-code) and open it in your project folder.
4. Give it the briefing below, then tell it what you want to make.

**The briefing**

Paste this in as your first message, or save it in the project folder as `CLAUDE.md` so Claude reads it every time:

```
This is PRJ AKI, an Unreal Engine 5.8 C++ project that recreates the AKI wrestling engine.
I'm not an experienced programmer. Explain things in plain language, tell me what you are about to change before you change it, and give me exact steps for anything I have to do myself in Unreal.

- Game code is in Source/PRJAKI, editor tools are in Source/PRJAKIEditor. Classes start with NM.
- Characters, moves, arenas and menus are assets in Content, a separate download that is not in git. Make sure I have a backup before changing any.
- Comments and error messages mention Scripts and Docs folders. They are not part of this repository.
- Never write a /Game path in code. Use Source/PRJAKI/Core/NMPaths.h.
- Keep game data in assets, not in C++.
- Source files mix Windows and Unix line endings. Keep each file's own.
- Plugins/CrowdVAT is compiled only. Use its public headers; its source is not here.
- Close the Unreal editor before building. Afterwards, tell me how to test the change in a match.
```

**Things you can ask**

- "Show me where a wrestler's stats and moves are set, and walk me through changing them in Unreal."
- "How does the game decide when a wrestler kicks out of a pin?"
- "Make running faster for everyone. What would you change?"
- "The project won't build. Here is the error."

**Tips**

- Ask for one thing at a time, and test it in a match before moving on.
- If something looks wrong, describe what you saw: who was wrestling, which move, and what happened. The log in `Saved/Logs/PRJAKI.log` helps too.
- If you don't understand an answer, say so and ask for it more simply.

## Credit

This project was achieved by the team at **[dot.DISCOVERY](https://discovery.onl/)**. You're welcome to build your own non-commercial game from it under the licence below, and all we ask is that you credit us. For example:

> Built with PRJ AKI by dot.DISCOVERY (https://discovery.onl/)

## Licence and Disclaimer

This project is a community-driven, non-commercial recreation of the original game using a modern engine.

The project is provided free of charge for personal enjoyment, preservation, education and community development.

Commercial use, resale, paid redistribution and commercial exploitation of the project's source code are prohibited.

Original source code created for this project is licensed under the **[PolyForm Noncommercial License 1.0.0](https://polyformproject.org/licenses/noncommercial/1.0.0/)**.

All third-party intellectual property remains the property of its respective copyright holders. This project is unofficial and is not affiliated with or endorsed by the original developers or publishers.

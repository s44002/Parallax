<div align="center">

<img src="parallax/webui/assets/parallax.png" width="96" alt="Parallax logo">

# Parallax

**Glasses-free 3D for any DirectX 11/12 game on the Lenovo Legion 9i Gen 10's 3D display.**

![Windows 11](https://img.shields.io/badge/Windows-11-0078D4?logo=windows11&logoColor=white)
![Python 3.11+](https://img.shields.io/badge/Python-3.11%2B-3776AB?logo=python&logoColor=white)
![React 19](https://img.shields.io/badge/React-19-61DAFB?logo=react&logoColor=black)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)
![HLSL](https://img.shields.io/badge/HLSL-D3D11-5E5E5E)
![License: MIT](https://img.shields.io/badge/License-MIT-green)

<img src="docs/images/library.jpg" alt="Parallax library view" width="900">

</div>

The Legion 9i Gen 10 has a 16" lenticular panel with eye tracking. It shows a separate image to each eye, with
no glasses. Lenovo's 3D Studio only turns games 3D from a fixed list. **Parallax works with any DirectX 11/12
game you own:** it finds your games, sets up the 3D pipeline in one click and cleans up when you stop
playing. Its in-game panel lets you tune depth while you play.

It also contains a research track: a re-implementation of the panel's own *weaving* (the per-subpixel
interleaving of the two eye images) with a calibration method that needs no ruler or camera. The results so far
are [below](#research-our-own-weaver).

## Features

- **Finds your games.** Reads Steam, Epic, GOG, Xbox and Ubisoft libraries, plus any folders you add. For
  folders without a launcher, it picks the real game executable by inspecting PE imports and file heuristics.
  It detects DirectX version and anti-cheat, and flags games that can't work.
- **One-click 3D.** *Play in 3D* copies the 3D files into the game folder, starts the game, waits for it
  (including launcher hand-offs and restarts) and puts everything back when the game exits. Existing files
  are backed up first.
- **Always 3D mode.** Keeps the files installed for games that are started from their own launcher, with a
  helper that keeps the display in 3D outside Lenovo's Game Engine.
- **Per-game depth profiles.** They start from Lenovo's tuned preset for the game when one exists. Changes
  made in game are saved back to the profile.
- **In-game Parallax panel** (`Insert`). A ReShade add-on with depth and pop-out sliders, presets, a live
  depth preview and a 3D on/off switch. The full ReShade menu stays on `Shift`+`Insert`.
- **Safe by design.** Lenovo's installed files are only ever read and copied, never modified. ReShade comes
  from reshade.me and is checked against a pinned signing certificate. Profiles that would break the 3D
  pipeline are repaired automatically.

<div align="center">
<img src="docs/images/game.jpg" alt="Per-game page with the depth studio and hotkeys" width="900">
</div>

## How it works

```mermaid
flowchart LR
    P["Parallax launcher<br/>(Python + React UI)"] -- copies files, starts game --> G[Game]
    G --> R["ReShade<br/>(proxy dxgi.dll / d3d11.dll)"]
    R --> S["SuperDepth3D<br/>depth buffer to left/right views"]
    S --> B["Lenovo GameBridge add-on"]
    B --> W["BOE weaver<br/>eye-tracked interleaving"]
    W --> D[("Lenticular panel")]
    R -.-> X["Parallax panel add-on<br/>(Insert)"]
    P -. "Game Engine beacon window" .-> B
```

1. ReShade is loaded into the game as a proxy DLL. SuperDepth3D turns the game's depth buffer into a
   side-by-side stereo pair.
2. Lenovo's GameBridge add-on passes the pair to BOE's weaver. The weaver uses the eye tracker to decide which
   subpixels each eye sees through the lenses.
3. GameBridge only enables 3D when Lenovo's Game Engine is running. Parallax opens an invisible window with the
   same title (the only thing GameBridge checks), so Lenovo's own launcher isn't needed.
4. When the game exits, Parallax saves your in-game tweaks to the profile and removes its files. Game folders
   are left exactly as they were.

## Research: our own weaver

The stock pipeline leaks each eye's image faintly into the other eye ("ghosting"), and the leak flickers with
head movement. Lenovo's own 3D Media Player shows the same leak, so it is a property of the weaving, not a
Parallax bug. To control it, Parallax re-implements the weaver ([`addon/weaver`](addon/weaver)):

- **Exact reproduction.** BOE's refraction-corrected weaving shader was extracted from the 3D Studio SDK's
  compiled shader bundle and rewritten as readable HLSL ([`weave.hlsl`](addon/weaver/weave.hlsl)). A test
  harness runs both on identical inputs: the largest difference is 0.0095 on a 0–1 scale, with no output
  channel off by more than 3/255.
- **Calibration by eye, not by ruler.** The calibration test draws 9 groups of bars across the screen, each bar
  at a slightly different lens alignment. With one eye closed, you click the bar that looks blackest in each
  group. That measures the alignment error at 9 places in about 18 clicks.
- **A fitted model.** A CPU copy of the lens model is fitted to the clicks. In three sessions, including two
  at different viewing distances, the fit gave the same answer: the eye tracker underestimates viewing distance
  by about **6% (scale 1.056 / 1.072 / 1.064)**. With that correction the weave follows the head, and it
  showed less ghosting than the stock weaver in side-by-side tests.
- **Next.** A remaining alignment offset changes with head position. The plan is to calibrate at several
  head positions to model it, then move the weaver into the game add-on.

Full lab notes, including the SDK interface and the measurements: [`addon/weaver/NOTES.md`](addon/weaver/NOTES.md).

## Requirements

- A **Lenovo Legion 9i Gen 10 with the 3D display**, and **Lenovo 3D Studio** installed. Parallax uses the 3D
  files that come with it.
- Windows 11, [Python 3.11+](https://www.python.org/), [Node.js 20+](https://nodejs.org/) (to build the UI).
- Optional: Visual Studio 2022+ with *Desktop development with C++*, to rebuild the in-game panel or run the
  weaver tools. A prebuilt panel ships in `parallax/payload/`.

## Getting started

```powershell
git clone https://github.com/s44002/Parallax.git
cd Parallax
python -m venv .venv
.venv\Scripts\pip install -e .

# build the interface
cd ui
npm install
npm run build
cd ..

# run it
.venv\Scripts\python -m parallax
```

Optionally, build a small `Parallax.exe` with the app icon, for the taskbar and Start Menu. It starts the app
from `.venv`:

```powershell
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe `
  /win32icon:parallax\webui\assets\parallax.ico /win32manifest:tools\launcher\app.manifest `
  /out:Parallax.exe tools\launcher\Launcher.cs
```

### Using it

1. Open **Discover** and press **Scan this PC**, or use **Add a game** to add one by hand.
2. Open a game, set the starting **Depth** and **Pop-out**, and press **Play in 3D**.
3. In game:

| Key | Action |
| --- | --- |
| `Insert` | Parallax 3D panel |
| `Shift` + `Insert` | Full ReShade menu |
| `Ctrl` + `O` | Toggle 3D |
| `Ctrl` + `I` / `Ctrl` + `K` | Depth up / down |
| `Ctrl` + `U` / `Ctrl` + `J` | Pop-out up / down |

The `Ctrl` shortcuts are Lenovo's and are read from your Game Engine hotkey settings.

There is also a command line: `parallax-cli list`, `parallax-cli play <game-id>`, `install`, `remove`.

## Development

| Task | Command |
| --- | --- |
| Tests | `.venv\Scripts\python -m pytest` |
| UI with live reload (mock data in a browser) | `cd ui; npm run dev` |
| Desktop app against the dev server | `$env:PARALLAX_DEV_URL="http://localhost:5173"; .venv\Scripts\python -m parallax` |
| Rebuild the in-game panel | `.\addon\build.ps1` |
| Check `weave.hlsl` against BOE's shader | `.\addon\weaver\verify_boe.ps1` |
| Calibration and weaver test | `.\addon\weaver\build_test.ps1 -Run` |

```
parallax/          Python app: library, store scanners, injector, game runner, Game Engine beacon
  webui/           pywebview window and the JS API bridge (built UI goes to webui/dist)
  payload/         files Parallax adds to games (prebuilt in-game panel)
ui/                React 19 + Tailwind + Motion interface
addon/             in-game panel (ReShade add-on, C++) and its test host
  weaver/          own-weaver research: HLSL weaver, BOE comparison, calibration test, notes
tools/             launcher exe and icon generator
tests/             pytest suite
```

## Limitations

- Only DirectX 11 and 12 games. Vulkan, OpenGL and DirectX 9 are detected and flagged.
- Games with kernel anti-cheat (EasyAntiCheat, BattleEye and similar) usually block ReShade, and Parallax
  warns about them. Don't use injection in online games where it could get you banned.
- How good the 3D looks depends on the game's depth buffer. Some games need the depth settings adjusted in
  ReShade.
- Built for and tested on one machine, the Legion 9i Gen 10 (BOE 3D panel).

## Disclaimer

Parallax is an independent project. It is not affiliated with, endorsed by or supported by Lenovo or BOE.
Lenovo, Legion and 3D Studio are trademarks of their owners. Parallax does not include any Lenovo or BOE
files. It uses the copies already installed on your machine and never modifies them. Game artwork shown in
the app and in these screenshots is loaded from Steam and belongs to the respective publishers.

## License

[MIT](LICENSE) © 2026 Shreyas Santosh Chandavarkar.

Includes headers from [ReShade](https://github.com/crosire/reshade) (BSD 3-Clause) and
[Dear ImGui](https://github.com/ocornut/imgui) (MIT); see `addon/third_party`. At run time it uses
[SuperDepth3D](https://github.com/BlueSkyDefender/Depth3D) by BlueSkyDefender, from the copy that ships with
Lenovo 3D Studio.

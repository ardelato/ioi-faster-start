# ioi-faster-start

Cuts the start-up of Islands of Insight (with the Offline Restored Mod). On my PC it went from about 75 s to about 34 s, or about 26 s if you let it skip the start screen. Your times will vary with your hardware. Two small DLLs you drop next to the game's exe. Nothing else to install.

It only changes the running game's memory. No game files, settings or saves are touched, and deleting the two files puts everything back.

**Status: early.** It's been run on one PC. See [What's tested and what isn't](#whats-tested-and-what-isnt) before you rely on it.

## Results

These times are from my PC only, with Offline Restored Mod v1.6, measured from the game process starting to having control in the world. Yours will differ: expect the same pieces to be faster, not the same numbers.

| | My PC |
|---|---|
| CPU | Intel i9-12900KF |
| GPU | RTX 3060 |
| Memory | 64 GB |
| Disk | NVMe SSD |
| Resolution | 3440x1440 |

| | Time |
|---|---|
| Without it | about 75 s |
| With it | about 34 s |
| With it and `AutoEnter=1` | about 26 s |

Puzzle Finder isn't needed and makes no difference to these times.

## Install

1. Download the zip from [Releases](https://github.com/ardelato/ioi-faster-start/releases).
2. Copy `X3DAudio1_7.dll` and `ioi_faster_start.dll` into the folder that holds the game's exe:

   ```text
   Steam\steamapps\common\Islands of Insight\IslandsofInsight\Binaries\Win64
   ```

   That's the same folder as `IslandsofInsight-Win64-Shipping.exe` and the Offline Restored Mod's `dxgi.dll`. Nothing gets replaced; the game folder has no file with either name.
3. Start the game as usual.

After a start, `ioi_faster_start.log` in that folder lists what was applied.

Windows or your antivirus may warn about the files. They're unsigned DLLs that patch a running game, which is what those tools look for. The source is all here, and `build.sh` rebuilds them.

## Uninstall

Delete the two DLLs (and `ioi_faster_start.ini` / `.log` if they're there). That's all of it.

## Settings

Optional. Copy `ioi_faster_start.ini` next to the DLLs to switch pieces on or off (1 = on, 0 = off). Without the file, everything is on except `AutoEnter`.

| Key | Default | What it does |
|---|---|---|
| `SkipVRCheck` | 1 | Skips the game's search for a VR headset at start. It has no VR mode. |
| `PhysicsSetting` | 1 | Uses Unreal's region-based physics broadphase. |
| `SkipRebuild` | 1 | Skips a redundant rebuild of each puzzle while it loads. |
| `DungeonCache` | 1 | Keeps resolved enclave references, so they aren't searched by name for every puzzle. |
| `LoadingScreen` | 1 | Takes the second loading screen down once the start-up freezes are over. |
| `AutoEnter` | 0 | Goes straight into the offline world. Skips the photosensitivity warning and the start screen, so you can't reach its Options, Reset Progress or Exit while it's on. |

## What it changes, and why it helps

| Finding | Cost before (my PC) | Fix |
|---|---|---|
| The game looks for a VR headset three times at start. With SteamVR installed but not running, each try takes over 5 s to fail. | about 16 s | Answer "no headset" at once. |
| The first physics step after thousands of puzzles spawn freezes in PhysX's default broadphase. | about 6.5 s | Switch to the region-based broadphase, in memory. |
| Every spawned puzzle has its components built three times: at spawn, while its saved data loads, and again right after. | about 3 s | Drop the middle one. |
| Every puzzle looks up every enclave by name, because the game resolves a copy of each reference and throws the result away. | about 2 s | Write the result back. |
| After the map loads, the second loading screen is a fixed 15 s timer from the character's first moment in the world. It doesn't check that anything is ready. | about 12 s | Take it down once frames run smoothly. |
| The start screen fades in behind a photosensitivity warning for 9 s, then waits for a click. | about 8 s | Optional: run the screen's own Play Offline action after 1.5 s. |

How these were found, with the addresses, is in [docs/how-it-works.md](docs/how-it-works.md).

## What's tested and what isn't

Tested, on one PC:

- Starting from the same save with and without it gives byte-identical save files, the same puzzles (same counts for 78 of 80 puzzle types, and the same totals reported by the game) and the same enclave states. The one type that differed, Rosaries, keeps spawning as time passes, and the slower start simply has more time before quitting.
- It works with and without Puzzle Finder.
- On a different build of the game each patch notices the code isn't what it expects and skips itself.

Not tested:

- Long sessions, or solving puzzles and comparing saves afterwards.
- Flow Orb timing. Nothing here touches gameplay code, only loading, but that's reasoning and not a test.
- A slower PC. The world keeps streaming in for a few seconds after the loading screen goes, so expect more pop-in there.
- Running it without the Offline Restored Mod.

Things worth watching if you try it: Glide Rings, pillars and anything built from several pieces, and enclave or quest progress. If something looks off, set `SkipRebuild=0` first and please open an issue.

It's built for one exact game build (`IslandsofInsight-Win64-Shipping.exe`, 98,763,776 bytes, 2026-05-25).

## How it loads

The game asks Windows for `X3DAudio1_7.dll`, an old DirectX audio helper, at start. Windows looks in the game's folder first, so the one from this repo gets loaded. It passes the game's two audio calls on to the real DLL in the system folder and loads `ioi_faster_start.dll`, which does the work. This is the same trick the Offline Restored Mod's `dxgi.dll` uses.

## Build

Needs [zig](https://ziglang.org), which cross-compiles for Windows from any system.

```sh
./build.sh
```

With Python instead of a zig install: `pip install ziglang`, then `ZIG="python -m ziglang" ./build.sh`. The DLLs land in `dist/`.

`tools/` has the scripts used to measure a start: a launcher that clicks Play Offline and times the start from the game's log, a CPU and disk sampler, and a summarizer for profiler output.

## Thanks

- The Offline Restored Mod, for keeping the game playable.
- [IslandsOfInsight-Unpacked-Assets](https://github.com/RiccTheThicc/IslandsOfInsight-Unpacked-Assets), which made the Blueprint side readable.

## License

MIT

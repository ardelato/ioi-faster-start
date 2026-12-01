# How it works

Notes on how the slow spots were found and what each patch does. Addresses are RVAs in `IslandsofInsight-Win64-Shipping.exe` (98,763,776 bytes, 2026-05-25) and only hold for that build.

## Finding the time

There's no source code and no debug symbols, so this was done on the shipped exe.

1. **The game's log.** The shipping build still writes `Saved/Logs/IslandsofInsight.log` with timestamps and frame numbers. That gave the timeline: about 22 s of engine start, a 9 s start screen, then about 43 s from the Play Offline click to control.
2. **A CPU and disk sampler.** Twice a second, how busy each thread was and how much was read from disk. The 20 s of freezes after the map loads used about one of 24 cores and no disk, so faster hardware wasn't the answer.
3. **A sampling profiler with call stacks.** The Windows Performance Toolkit (`xperf -on PROC_THREAD+LOADER+PROFILE -stackwalk Profile`) records where the CPU is a thousand times a second. `tools/etw_stack_tree.py` turns its dump into call trees, with frames as module + offset.
4. **Naming the functions.** The exe's exception table gives every function's start and end. Disassembling a hot function and collecting the strings it refers to usually says what it is: a function that loads "USandboxZone::Init - failed to spawn..." is `USandboxZone::Init`. Unreal's open source fills in the rest.
5. **Blueprints.** The parts written in Blueprint, like the start screen, were read from the [unpacked assets](https://github.com/RiccTheThicc/IslandsOfInsight-Unpacked-Assets).

It's the kind of patching Cheat Engine does (blank out a call, or jump out to new code and back), but the spots were found with a profiler, not by scanning memory for values.

## Where the time went

After the Play Offline click, before any changes:

| Stretch | Time | What it is |
|---|---|---|
| Map load | about 8 s | Disk-bound, about 4 GB read. Left alone. |
| Freezes | about 20 s | One thread: puzzle spawning, the first physics step, a second set-up pass. |
| Behind the second loading screen | about 13 s | Frames run and the surroundings stream in while a fixed timer counts down. |

Three puzzle types take about half of the spawn time: Glide Rings (59 actors, 47 ms each), prerequisite wires (237, 9 ms each) and Rosaries.

## The patches

All are applied in memory by `ioi_faster_start.dll` when it loads, each only if the bytes at its target match.

### VR check (`SkipVRCheck`)

The OpenXR plugin is enabled although the game has no VR mode. Its create-instance function at `0x10e3810` is called three times during engine start. With SteamVR registered as the OpenXR runtime but not running, each call takes about 5.4 s to fail. The function's first bytes become `xor eax, eax; ret`.

Things that didn't work: the `-nohmd` launch flag (one fewer check, then a retry every frame at the menu), and switching off Virtual Desktop's OpenXR layer.

### Physics broadphase (`PhysicsSetting`)

On the first physics step after the puzzles spawn, the main thread waits about 6.5 s while a worker sits in PhysX's sweep-and-prune broadphase (`PhysX3_x64.dll`, around `0x16112d`). Unreal's multi-box-pruning broadphase doesn't have that cost. The DLL fills in `DefaultBroadphaseSettings` on the `PhysicsSettings` default object (offset `0x158`) from a call at the top of the engine's per-frame function (`0x870040`), at the start screen, before the main map sets its physics up.

The bounds used are X -160000..120000, Y -80000..150000, Z -250000..200000, with 16 subdivisions and an outer region around them. With these the log has no "outside of MBP bounds" warnings.

### Rebuild skip (`SkipRebuild`)

For each spawned puzzle, the function at `0x144d520` loads the puzzle's saved data and then calls the actor's virtual `RerunConstructionScripts` (`call [rax+0x528]` at `0x144d727`). Inside the data loading, a helper ends with the same call at `0x14a90b3`. So components are built at spawn, rebuilt during loading and rebuilt again after. The inner call becomes six no-ops.

### Enclave reference cache (`DungeonCache`)

The function at `0x1493050` runs for every puzzle. It walks a map of soft references to enclaves ("dungeons" in the code), copies each to a local and resolves the copy. The resolved pointer lands in the copy, which is then destroyed, so the next puzzle searches every enclave by name again. A stub at `0x14935cb` writes the copy's resolved pointer and tag back into the map entry before the copy goes away.

### Loading screen (`LoadingScreen`)

In offline play the character's update (`0x13736b0`) starts a timer on its first tick: 15.0 s, callback `RemoveFakeLoadingScreen` (`0x135d9c0`). On a fast PC the freezes end well inside those 15 s. The DLL changes the timer to 0.2 s and puts a check in front of the callback: it only goes ahead after six calls in a row arrive on time. While the game is still freezing the calls come late, the check says "not yet", and the game starts the timer again on the next tick.

A second path in the same function waits for the zones to report ready and then adds a flat 10.0 s. It isn't the one used offline.

### Auto-enter (`AutoEnter`, off by default)

The start screen is one widget, `WBP_ChooseGameType`. The photosensitivity warning is that widget fading in for about 9 s. From the per-frame call, the DLL looks through the engine's object list for an instance of that class and, 1.5 s after it first exists, calls the widget's own Play Offline handler through `ProcessEvent`. Calling it on the very first frame crashed the game after the map loaded, hence the wait.

## Checking it changes nothing else

From one copy of a save, two starts without the DLL and two with it, each 14 s in the world and a normal quit:

- The four save files were byte-identical.
- The game reported the same puzzles sent (1,952 world, 1,750 container) and the same enclave states (84 updated, 57 completed).
- 78 of 80 puzzle actor classes were constructed in identical numbers. Rosaries differed (92 without, 81 to 82 with), and their live count keeps rising over time in both cases, so the longer start has simply spawned more by the time it quits.

## Not done

- The remaining puzzle spawning (about 7 s) has no other single cheap cut. Spreading it over frames would be a rewrite, and quests and saves may assume every puzzle exists at start.
- A test on a slower PC.

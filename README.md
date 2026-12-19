# Ultimate Dream Battle

## Fork changelog

- Offline direct Exhibition with `--ufc3_debug_reset=true` supports temporary CPU control for a requested reset. The game returns the controllers when the request ends.

- CPU AI mods can supply right-stick input through the optional `ufc3_mod_right_stick_v1` callback. Existing v2 mods keep a neutral right stick.

- **F3** always shows the native frame rate and frame time in the debug panel. **F4 → Graphics → Show FPS** independently toggles a compact upper-right meter. It stays visible with the menu closed, defaults to off and saves to `ufc3.toml`.

- AI mods can request a rematch during offline direct CPU Exhibition. The next fight gets a fresh generation in the same game process.

- AI mods reuse each fighter’s validated memory range during a frame. Reading stamina still returns fresh values for both fighters.

- Offline direct recordings now include controller polls, per-update fighter input, transition results and scoring events. Animation events share the fight clock.

- Offline Practice now applies saved fighter proportions to both fighters. Exhibition-only cheats stay inactive in Practice.

- F4 Fighter proportions **−** and **+** buttons now adjust values by 0.01 per click.

- The native renderer now supports the optional [Fighter proportions plugin](https://github.com/fjdiazt/UFCU3AIStudio#fighter-proportions). Use F4 to adjust each fighter’s appearance in offline Exhibition and Create a Fighter. Reach and collisions stay unchanged.

- AI v2 plugins can optionally supply CPU buttons and forward or backward movement through `ufc3_mod_input_v1`. The game rechecks fighter ownership and match state before applying input.

- Controls v1 plugins can block opponent transitions for either defender on the ground and in the clinch during offline Exhibition.
- Offline [direct matches](#direct-launch) support opt-in fighter input history with `--ufc3_pad_trace=true`.
- Controls v1 plugins can pause the referee's ground inactivity timer during offline Exhibition without changing clinch breaks.
- Controls v1 plugins can now save settings in `ufc3.toml` and restore them before the first fight. Existing plugins need no changes.
- Controls v1 plugins can direct submission scoring and outcomes or hide the submission HUD independently during offline Exhibition. Older plugins keep their existing behavior.
- [Direct launch](#direct-launch) accepts `mode:practice` for an untimed gym session with the same fighters and controls. Exhibition remains the default.
- [Direct Exhibition](#direct-launch) now supports saved fighters, UFC and PRIDE weight classes, and independent CPU or gamepad control. No plugin required.

- Added [Plugins](#native-plugins) below Mods in Settings. Install trusted ZIPs and enable multiple native plugins together.
- Controls v1 plugins can hold submission time and protect either corner from losing points independently. Older plugins that request a full freeze still work.

- The native loader supports F4 controls v1 and AI v2. Rebuild older AI plugins for v2. CPU replies require a matching live frame. Direct startup verifies both fighter IDs and rejects SDK input scripts.
- Plugins can observe verified direct matches, answer CPU AI polls and clear generated CPU input for idle fighters. A change of corner ownership or match state invalidates the reply.
- The game accepts trusted local DLLs via repeated `--ufc3_mod_plugin=<absolute path.dll>`. Loading is off by default. An explicit load or [ABI](include/ufc3/mod_api.h) failure stops startup.

A native Windows PC port of a **2012 Xbox 360 MMA game**, made by static recompilation with the
[ReXGlue SDK](https://github.com/rexglue/rexglue-sdk). It runs the original game code natively. It is not an emulator.

**This download contains no game files.** You need your own legally obtained copy of the game
(USA Xbox 360 disc, title ID 5451087D) as a disc image (`.iso`). DLC is optional and also comes from your own copy.

`ufc3.exe` is the game's own code translated to native PC code, which is how a recompilation works.

> **v1.2.0 ALPHA (Ultimate Dream Battle).** This is an alpha release for testing, so things may break.
> Please report bugs on Discord or as a [GitHub issue](../../issues) (what you did, fighters, venue, mode,
> a screenshot and the `ufc3.log` from your game folder). The Ultimate Dream Battle mod pack is a separate
> download: supporters get it first, everyone else later. See the [release notes](../../releases/latest).
>
> **v1.2.1 (alpha fixes):** ring crowd also at the game's own ring arena, gloves come back after the VALE TUDO preset,
> LEGEND FIGHTS locked while its flow is redone. Crowd crackle and missing name calls are fixed in the updated mod pack.

## Direct launch

To record both fighters, use `--ufc3_pad_trace=true --ufc3_move_trace=true --log_level=info` with a fresh `--log_file` path. Tracing defaults to off. No AI plugin is required. During active play after the bell, `[fight-pad]` records the XInput packet, buttons, triggers and both sticks. P0 means no fighter assignment. `[director-pad]` records resolved controls, position and held-down slot for each fighter every match update. `[fight-gap]` and `[fight-pad-missing]` indicate missing samples. `[fight-stat]` records scoring events before adjustments. `[fight-transition]` gives the proposed and actual resolver inputs. Use paired positions to check the outcome. The active recording includes round and tick on motion events and lifts diagnostic line limits. Logs can grow quickly. Inputs between game polls cannot be recovered.

After initial profile setup, run one command from the game folder. The first starts Exhibition. The second starts Practice with the same fighters in the gym. Neither requires a plugin.

```powershell
.\ufc3.exe --ufc3_renderer=native "--ufc3_direct_fight=red:301,blue:1200,rules:pride,class:hw,pad:none"
.\ufc3.exe --ufc3_renderer=native "--ufc3_direct_fight=red:301,blue:1200,rules:pride,class:hw,pad:none,mode:practice"
```

- Omit `mode` or use `mode:exhibition` for a regular fight. `mode:practice` selects the UFC cage or PRIDE ring in the gym. Check `[direct] setup` for mode 3 (Exhibition) or mode 17 and stage 30 (Practice).
- Choose two distinct eligible fighter IDs. Blue is P1 and red is P2. The example uses the first saved fighter in blue. IDs `1200` through `1239` select saved slots 1 through 40 in the active profile. Empty or ineligible slots reject the request.
- UFC supports `hw`, `lhw`, `mw`, `ww`, `lw`, `fw` and `bw`. PRIDE supports `hw`, `mw`, `ww` and `lw`. Defaults are `rules:ufc,class:hw,pad:none`.
- `pad:none` gives both fighters CPU control. `pad:red` or `pad:blue` assigns gamepad 1 to that fighter. `pad:both` assigns gamepads 1 and 2 to red and blue respectively. Connect pads before launch. When an Exhibition title fight moves the champion to red, controls follow each fighter.
- Use direct start alone without Quick Fight or input scripts. The `[direct] bell` log records startup time, menu count, simulated input count and final red and blue IDs. Both counts should be zero.

## Native plugins

Use **Settings → Plugins → Install plugin ZIP…** below **Mods** on Windows x64. Enable only trusted plugins. They run with your Windows permissions. Check the plugins you want before starting the game. New and replaced packages start disabled. If a package changes, disable it and review the files before enabling it again.

Each ZIP contains a root `plugin.json`, its named root DLL and optional private files. Example for `cheats.dll`

```json
{"schema":1,"id":"studio.cheats","name":"F4 Cheats","version":"1.0.0","entry":"cheats.dll","apis":["controls-v1"]}
```

Use a stable lowercase ID of up to 64 ASCII letters or digits with single dots or hyphens between segments. Declare `controls-v1`, `ai-v2` or both. Limits are 512 entries, 128 MiB unpacked and 64 KiB for the manifest. The launcher installs into `plugins/<id>/` beside the game and starts approved entries in ID order. Mod Pack and simple mods stay independent. Removing a plugin deletes its folder.

For development, pass absolute local paths directly. No ZIP, manifest or installation required. Direct launch ignores launcher selections. These PowerShell examples load one DLL, then two in argument order.

```powershell
& .\ufc3.exe "--ufc3_mod_plugin=$first"
& .\ufc3.exe "--ufc3_mod_plugin=$first" "--ufc3_mod_plugin=$second"
```

Use at most one AI v2 provider. Studio AI requires its private session runner and overlay. Duplicate DLLs, conflicting AI providers and incompatible interfaces stop startup. Check the game log for `[plugin] rejected`.

## Features

- Runs natively at any resolution (render scale up to 4K-class and beyond)
- Native Direct3D 12 renderer: the game draws directly through Direct3D 12 instead of an emulated GPU
  (needs a Direct3D 12 feature level 12_0 graphics card). Optional AMD FSR 1 upscaling.
- **F4 in game:** quick settings and Quit
- Bloom off and depth-of-field blur off (optional)
- 60 fps cutscenes, walkouts and replays (optional)
- First-run prompts are saved properly (no repeat grappling/tutorial questions)
- Working DLC from your own packages
- **Mods folder:** files laid over the game without touching your game files
- Roster beyond the game's 600-fighter table (up to 1024), for roster mods
- Optional cheats: unlock everything, free unlock points (off by default)
- Optional per-fighter walkout music from your own audio files
- Alt-tab and focus switches are instant (no black screen from exclusive fullscreen)
- Blood stays where it lands on the mat at higher render scales
- Career mode opponents and referees render properly (no black or invisible fighters)
- Career mode playable start to finish: no crash at the end of the first fight or at the first main-card fight
- Created fighters: correct skin, portraits, magazine covers and walkout shirts, at any render scale
- Career mode: opponents' shorts logos and tattoos stay sharp at higher render scales

With the mod pack installed (separate download, see below), the same exe also turns on:

- **Blood and Guts:** bare-knuckle fights (right stick click, R3, on SELECT FIGHTER switches gloves and bare fists,
  both rule sets) with heavy blood that builds over the fight; gloved fights stay close to the original
  (amounts in the launcher's Settings > Gameplay)
- **Attire picker:** left stick click (L3) on SELECT FIGHTER cycles through more than two attires per fighter

Without the mod pack the game plays like the original: no Blood and Guts, no bare knuckle, no attire picker.

## Install

1. Download `UFC3-Recomp-<version>.zip` from [Releases](../../releases) and unzip anywhere, for example
   `C:\Games\UDB\` (not Program Files).
2. Run **UFC3 Launcher.exe**.
3. **Setup** tab: choose your game `.iso`. The launcher checks it and copies the game files into `assets\` (about 6.5 GB).
   Optionally point it at your DLC packages.
4. Pick your settings in the **Settings** tab, then press **Play**. The first Play builds the native renderer's
   shader cache from your own game files (only once).

The launcher checks for new releases and can update itself. Your saves, settings and mods are never touched by updates.

## Mod packs

Mod packs are zips with a `modpack.json` and a `mods\` folder. Install them from the launcher's **Mod Pack** tab;
uninstall removes exactly the files the pack added. Mod packs are separate downloads and are not part of this repository.

**Updating a mod pack:** the launcher doesn't download mod packs for you. When a new version comes out, download the new zip and
install it from the **Mod Pack** tab. The launcher removes the old version first, then installs the new one. Your saves and created
fighters are kept. Update the game (launcher) first if the pack's notes ask for a newer version.

## Controls

An Xbox controller is recommended. Press **F4** at any time for quick settings and Quit.
With the mod pack installed, on SELECT FIGHTER: click the right stick (**R3**) to switch between gloves and bare fists,
and the left stick (**L3**) for the next attire.

## Building from source

See [BUILDING.md](BUILDING.md).

## Credits and licences

This project is licensed under the GNU General Public License v3.0 ([LICENSE](LICENSE)). The native renderer comes
from the SmackDown vs. Raw 2010 recomp by nefariousjosiah (GPL-3.0), which builds on re:Blue's renderer core
(BSD 3-Clause), plume and XenosRecomp (MIT). These and the SDK's libraries keep their own licences: see
[CREDITS.md](CREDITS.md) and `licenses\`.

Not affiliated with or endorsed by the game's publisher, its developer or any sports league. All trademarks
belong to their owners. No game code, assets or DLC are distributed
in this repository. Please support official releases.

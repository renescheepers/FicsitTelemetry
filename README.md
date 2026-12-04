# FICSIT Telemetry

Available on the Satisfactory Mod Repository: **[ficsit.app/mod/FicsitTelemetry](https://ficsit.app/mod/FicsitTelemetry)** (installable via Satisfactory Mod Manager).

A pure C++ + Slate Satisfactory mod (SML `^3.12.1`) that adds a Factorio-style production statistics dashboard across Singleplayer, Listen Servers, and Linux Dedicated Servers.

## Features

- **Hotkey toggle (`F9` by default):** Press `F9` to open or close the telemetry window (`Esc` also closes it). Configurable in `Saved/Config/FicsitTelemetry.json` (auto-created on first launch).
- **Five category tabs:**
  - **Items:** Solid item production (manufacturers, miners, Somersloop amplification, hand-crafting, nuclear waste) vs consumption (manufacturers, solid fuel generators, and optional AWESOME Sink toggle).
  - **Fluids:** Liquid and gas production vs consumption in `m³/m` (water/oil extractors, resource well extractors, refineries, blenders, fluid fuel generators, supplemental water).
  - **Power:** Global power production, capacity, Alien Power Augmenter boost, battery discharge vs consumption, max consumption, and battery charge (MW / MWh).
  - **Buildings:** Built vs dismantled counts and rates.
  - **Kills:** Creatures killed.
- **Cascading time windows:** `10m`, `1h`, `10h`, `50h`, `250h`, `1000h`, and `All`, persisted directly into the `.sav` file via `IFGSaveInterface`.
- **Interactive multi-line graphs & item cards:** Side-by-side Production and Consumption graphs with hover crosshair + bucket tooltip, sortable 2-column item cards with relative bars, search filter, and click-to-isolate curves.
- **AWESOME Sink toggle:** Sunk items are tracked separately on the server (`AFGResourceSinkSubsystem::AddPoints_ThreadSafe`), so toggling **Include AWESOME Sink** recalculates historical Consumption across every time window.

## Multiplayer Architecture

- **Server-authoritative:** Only the host or Dedicated Server samples the factory (every 5 seconds on the game thread, committed to 1-minute cascading ring buffers) and persists history in the save file.
- **Pull-on-demand via RCO:** Remote clients perform zero tracking and generate **0 B/s** while the window is closed. Opening the window, switching tabs/time ranges, or clicking Refresh pulls a chunked snapshot from the server via `UFicsitTelemetryRCO` (with automatic 60-second refresh while open).
- **Requirements:** Install the mod on both the server (`Win64` or `LinuxServer`) and clients. Joining a server without the mod is allowed (`AcceptsAnyRemoteVersion: true`) and displays a notice in the window.

## Configuration

On first launch, the client writes `Saved/Config/FicsitTelemetry.json`:

```json
{
  "Hotkey": "F9",
  "RequireShift": false,
  "RequireCtrl": false,
  "RequireAlt": false,
  "IncludeSinkByDefault": true
}
```

Any valid Unreal Engine key name (for example `F9`, `F10`, `P`) works, optionally combined with `RequireShift`, `RequireCtrl`, or `RequireAlt`.

## Building on Windows (Win64 + LinuxServer)

Prerequisites on your Windows build PC:

1. [Satisfactory Modding Unreal Engine (CSS-UE5)](https://docs.ficsit.app/satisfactory-modding/latest/Development/BeginnersGuide/dependencies.html) + Visual Studio 2022 (C++ desktop workload).
2. UE5 Linux Cross-Compile Toolchain (for `LinuxServer` dedicated server builds).
3. Cloned [SatisfactoryModLoader](https://github.com/satisfactorymodding/SatisfactoryModLoader) starter project.

Build from PowerShell:

```powershell
.\scripts\build-windows.ps1 `
  -SmlProjectDir "C:\Dev\SatisfactoryModLoader" `
  -UnrealEngineDir "C:\Dev\UnrealEngine-CSS"
```

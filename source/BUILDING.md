# Building TuneMark

This folder holds the code written for TuneMark. The scene itself is Epic's free *Electric Dreams Environment* sample from Fab, which is not included here: its assets may only be shipped inside a finished build, not as source.

## What you need

- Unreal Engine 5.8 and Visual Studio 2022 with the C++ workload, the Windows SDK and the .NET Framework 4.8 SDK.
- The *Electric Dreams Environment* project created from Fab for engine 5.8 (about 56 GB).

## Putting the code in

1. Copy `Bench/` into the project's `Source/ElectricDreamsSample/` folder.
2. Copy `Config/DefaultDeviceProfiles.ini` into the project's `Config/` folder. It caps scenery textures at 2048 pixels in the package.
3. Make these changes to files of the sample project:

| File | Change |
|---|---|
| the `.uproject` and the two `*.Target.cs` files | rename to `TuneMark`, and the target classes to `TuneMarkTarget` / `TuneMarkEditorTarget` |
| `TuneMark.Target.cs` | `DefaultBuildSettings = BuildSettingsVersion.Latest;` and `IncludeOrderVersion = EngineIncludeOrderVersion.Latest;`, as in the editor target. The old settings cannot share build products with an installed engine, so packaging fails without this. |
| `ElectricDreamsSample.Build.cs` | add `LevelSequence`, `MovieScene`, `RenderCore`, `Slate`, `SlateCore` and `Reflex` to the private dependencies |
| the `.uproject` | enable the engine's `Reflex` plugin (`{"Name": "Reflex", "Enabled": true}` in `Plugins`). The code calls it for `-TCBenchReflex`. |
| NVIDIA plugin | download the *DLSS 4.5 Plugin for Unreal Engine 5.8* from developer.nvidia.com/rtx/dlss, copy its `DLSS`, `StreamlineCore`, `StreamlineReflex` and `StreamlineNGXCommon` folders into the project's `Plugins/NVIDIA/`, enable `DLSS`, `StreamlineCore` and `StreamlineReflex` in the `.uproject`, and add `DLSSBlueprint` to the private dependencies in `ElectricDreamsSample.Build.cs`. The plugin is under the NVIDIA RTX SDK licence and is not part of this repository. |
| `Audio/EDSMixManagerSubsystem.cpp` | call `Super::PostInitialize()` and `Super::OnWorldBeginPlay(InWorld)` at the top of the two overrides. Without them every start logs an engine ensure. |
| `Config/DefaultEngine.ini` | `GameDefaultMap=/Game/Levels/ElectricDreams_Env.ElectricDreams_Env` |
| `Config/DefaultGame.ini` | `ProjectName=TuneMark`, and a `[/Script/UnrealEd.ProjectPackagingSettings]` section: Shipping build, pak and IoStore, compressed, `+MapsToCook` for the level above, and `+DirectoriesToAlwaysCook` for `/Game/TuneBench`, `/Game/Custom/Sequences/ElectricDreams_Env` and `/Game/Megascans/3D_Assets/MossyForestBoulder` (the code loads them by name) |

4. Build the logo material: run `tools/decal_maps.ps1` next to the two pictures from `art/`, then
   `UnrealEditor-Cmd.exe TuneMark.uproject -run=pythonscript -script=tools/make_decal.py`.

## Packaging

```bat
RunUAT.bat BuildCookRun -project=<path>\TuneMark.uproject -noP4 -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -iostore -compressed -archive -archivedirectory=<output>
```

Then `tools/split_package.ps1 -Source <output>\Windows -OutDir <release folder> -Version <x.y>` cuts the package into release parts and writes `tunemark.json`.

## How a run works

See the comment at the top of `Bench/TuneBenchSubsystem.h`. In short: the route is loaded point by point behind a loading screen and kept loaded, the camera rests until frames are even, 45 seconds of the camera sequence are measured, and the camera then turns to the boulder with the logo before the picture fades.

Two things the code does that are easy to undo by accident:

- **Physics is switched off** for the run. Left on, the engine rebuilds the collision structure of the whole level some seconds after loading and copies it over in one frame, a stall of about five seconds in the packaged build.
- **`ray_tracing` reports what ran**, not what was asked for. Without hardware ray tracing the engine falls back to software lighting, which is a different workload.

## Testing aids

`tools/survey.ps1` runs the editor build in game mode and puts pictures of a stretch of the route on one sheet. `-TCBenchSeen` with `tools/actor_map.ps1` draws the level from above, coloured by how close the route passes each object. `tools/texture_stats.py` counts the project's textures by size.

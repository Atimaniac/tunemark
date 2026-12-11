# TuneMark

[Polski](README.pl.md)

A 45-second graphics benchmark that goes with [Tune Center](https://github.com/Atimaniac/tune-center). The camera flies along a fixed route through a dense jungle canyon, the frame times are measured, and the run ends with a score.

The scene is rendered with Unreal Engine 5.8 on DirectX 12, with Nanite geometry and Lumen lighting that uses hardware ray tracing.

## Download

The benchmark is about 7.8 GB. A GitHub release cannot hold a file that large, so it is split into five parts. Get all five from the [latest release](../../releases/latest), together with the `tunemark.json` manifest.

Put the parts back together and unpack them. Both commands are part of Windows:

```bat
copy /b TuneMark-1.3.tar.001+TuneMark-1.3.tar.002+TuneMark-1.3.tar.003+TuneMark-1.3.tar.004+TuneMark-1.3.tar.005 TuneMark-1.3.tar
mkdir TuneMark
tar -xf TuneMark-1.3.tar -C TuneMark
```

You need about 16 GB free while unpacking and 8 GB afterwards. The manifest lists the size and the SHA-256 of every part and of the joined archive, if you want to check the download.

## Running

Start `TuneMark.exe`. A run takes about 80 seconds:

1. a loading screen while the route is brought into memory,
2. 45 seconds of measuring, with the live numbers along the bottom edge,
3. the closing view with the final score, then the picture fades and the program closes.

The first run after installing, and after a graphics driver update, is slower: the driver compiles shaders during it. Run the benchmark twice and take the second result.

## Result

The result is written as JSON. By default it goes to `%LOCALAPPDATA%\TuneMark\Saved\TuneMark.json`.

| Field | Meaning |
|---|---|
| `score` | (0.75 × average FPS + 0.25 × 1% low FPS) × 100 |
| `fps_avg` | average frame rate over the measured 45 seconds |
| `fps_low_1`, `fps_low_01` | frame rate of the slowest 1% and 0.1% of frames |
| `frame_ms_best`, `frame_ms_worst` | shortest and longest frame |
| `stalls_at_s_ms` | every frame longer than 0.25 s, with the second of the run it fell in |
| `width`, `height`, `scale`, `quality` | the settings the run used |
| `ray_tracing` | whether the lighting really used hardware ray tracing in this run |
| `ray_tracing_supported` | whether hardware ray tracing is available on this machine |
| `reflex` | NVIDIA Reflex in this run: `off`, `markers`, `on` or `boost` (what really ran, not what was asked for) |
| `reflex_available` | whether NVIDIA Reflex is available on this machine |
| `dlss`, `dlss_supported` | whether NVIDIA DLSS ran in this run, and whether this machine has it |
| `gpu` | name of the graphics card |
| `benchmark` | version of TuneMark that produced the result |

The slowest 1% counts for a quarter of the score, so a run that stutters scores below a smooth one with the same average.

## Ray tracing

By default the lighting uses hardware ray tracing. On a card or a driver without it, TuneMark falls back to software lighting on its own and marks the result with `ray_tracing: false`. `-TCBenchRT=0` asks for software lighting on any card.

The two are different workloads and their scores must not be compared. Software lighting is not the lighter one: on a GeForce RTX 5070 it scores about 2650 points against about 3650 with ray tracing.

## NVIDIA libraries

The package contains NVIDIA DLSS and Streamline libraries (© NVIDIA Corporation), distributed under the NVIDIA RTX SDK licence. They are used only when a run asks for DLSS or Reflex.

## Options

| Argument | Effect | Default |
|---|---|---|
| `-TuneCenterResult=<file>` | where the result is written | see above |
| `-TCBenchRT=<0\|1>` | hardware ray tracing for lighting | 1 |
| `-TCBenchReflex=<0\|1\|2>` | NVIDIA Reflex: 0 sends only the latency markers, 1 turns the low latency mode on, 2 adds boost | not set: no Reflex, no markers |
| `-TCBenchDLSS=<0\|1>` | NVIDIA DLSS in place of the engine's own anti-aliasing and upscaling; the rendering resolution is still `-TCBenchScale` (100 is DLAA, 67 the Quality mode, 50 Performance) | 0 |
| `-TCBenchQuality=<0..4>` | quality level, 3 is Epic | 3 |
| `-TCBenchScale=<percent>` | rendering resolution as a percentage of the window | 100 |
| `-ResX=<n> -ResY=<n>` | resolution | desktop resolution |
| `-windowed` | run in a window | fullscreen |

Scores are comparable only between runs with the same settings.

## Source

The code written for TuneMark is in [`source/`](source/), with the steps to build it in [`source/BUILDING.md`](source/BUILDING.md). The scene it runs in is not part of this repository.

## Notes

- Developed and measured on a GeForce RTX 5070 with 12 GB. Running without ray tracing was tested only by switching it off in the engine, not on a card that lacks it.
- The package is a finished build. It contains no editable project and no source assets.

## Notices

TuneMark uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere. Unreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. All rights reserved.

The scene is built from assets licensed through Fab under the Fab Standard License. They are part of this benchmark and may not be taken out of it or redistributed on their own.

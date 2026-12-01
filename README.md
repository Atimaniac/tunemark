# Tune Center Benchmark

[Polski](README.pl.md)

A 45-second graphics benchmark that goes with [Tune Center](https://github.com/Atimaniac/tune-center). The camera flies along a fixed route through a dense jungle canyon, the frame times are measured, and the run ends with a score.

The scene is rendered with Unreal Engine 5.8 on DirectX 12, with Nanite geometry and Lumen lighting that uses hardware ray tracing.

## Download

The benchmark is about 7.7 GB. A GitHub release cannot hold a file that large, so it is split into four parts. Get all four from the [latest release](../../releases/latest), together with the `.json` manifest.

Put the parts back together and unpack them. Both commands are part of Windows:

```bat
copy /b TuneCenterBenchmark-1.0.tar.001+TuneCenterBenchmark-1.0.tar.002+TuneCenterBenchmark-1.0.tar.003+TuneCenterBenchmark-1.0.tar.004 TuneCenterBenchmark-1.0.tar
mkdir TuneCenterBenchmark
tar -xf TuneCenterBenchmark-1.0.tar -C TuneCenterBenchmark
```

You need about 16 GB free while unpacking and 8 GB afterwards. The manifest lists the size and the SHA-256 of every part and of the joined archive, if you want to check the download.

## Running

Start `ElectricDreamsSample.exe`. A run takes about 80 seconds:

1. a loading screen while the route is brought into memory,
2. 45 seconds of measuring, with the live numbers along the bottom edge,
3. the closing view with the final score, then the picture fades and the program closes.

The first run after installing, and after a graphics driver update, is slower: the driver compiles shaders during it. Run the benchmark twice and take the second result.

## Result

The result is written as JSON. By default it goes to `%LOCALAPPDATA%\ElectricDreamsSample\Saved\TuneBench.json`.

| Field | Meaning |
|---|---|
| `score` | (0.75 × average FPS + 0.25 × 1% low FPS) × 100 |
| `fps_avg` | average frame rate over the measured 45 seconds |
| `fps_low_1`, `fps_low_01` | frame rate of the slowest 1% and 0.1% of frames |
| `frame_ms_best`, `frame_ms_worst` | shortest and longest frame |
| `stalls_at_s_ms` | every frame longer than 0.25 s, with the second of the run it fell in |
| `width`, `height`, `scale`, `quality`, `ray_tracing` | the settings the run used |
| `gpu` | name of the graphics card |

The slowest 1% counts for a quarter of the score, so a run that stutters scores below a smooth one with the same average.

## Options

| Argument | Effect | Default |
|---|---|---|
| `-TCBenchOut=<file>` | where the result is written | see above |
| `-TCBenchRT=<0\|1>` | hardware ray tracing for lighting | 1 |
| `-TCBenchQuality=<0..4>` | quality level, 3 is Epic | 3 |
| `-TCBenchScale=<percent>` | rendering resolution as a percentage of the window | 100 |
| `-ResX=<n> -ResY=<n>` | resolution | desktop resolution |
| `-windowed` | run in a window | fullscreen |

Scores are comparable only between runs with the same settings.

## Notes

- Developed and measured on a GeForce RTX 5070 with 12 GB. It has not been tested on cards without hardware ray tracing.
- The package is a finished build. It contains no editable project and no source assets.

## Notices

Tune Center Benchmark uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere. Unreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. All rights reserved.

The scene is built from assets licensed through Fab under the Fab Standard License. They are part of this benchmark and may not be taken out of it or redistributed on their own.

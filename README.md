# Mercator

Mercator rebuilds Europa Universalis IV's map, interface and rules on the open-source Project Alice engine, reading the art and data from your own EU4 installation. It is an unofficial fan project, not affiliated with Paradox Interactive, and ships no game files. Project page: https://pickledonion467.github.io/mercator/

## Building

Mercator needs its EU4 SDK beside the source, checked out at the pinned tag:

    git clone https://github.com/PickledOnion467/mercator-eu4-sdk
    git -C mercator-eu4-sdk checkout pinned-cfcdf6b
    cmake -S mercator -B build -G "Visual Studio 18 2026" -A x64 -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DMERCATOR_EU4_SDK=<path to mercator-eu4-sdk>
    cmake --build build --config Release --target Alice

The result is `build/Release/Mercator.exe`. Run it with `Mercator.exe --eu4-map-ui <folder holding assets/> <EU4 folder>`. Windows builds are on the [releases page](https://github.com/PickledOnion467/mercator/releases).

This repository is the independent Project Mercator engine fork. See the [recovery handover](docs/CLAUDE_HANDOVER.md), [build instructions](docs/BUILD_INSTRUCTIONS.md), and [isolation report](docs/ISOLATION_REPORT.md) for its local baseline.

The EU4 preview is documented in the [graphics audit](docs/GRAPHICS_PIPELINE_AUDIT.md), [installed asset inventory](docs/EU4_GRAPHICAL_ASSET_INVENTORY.md), and [live water validation](docs/WATER_ANIMATION_VALIDATION.md). See [map parity](docs/MAP_PARITY.md) for visual evidence and [border rendering](docs/BORDER_RENDERING.md) for the current contour and material checks. [Camera and projection](docs/CAMERA_AND_PROJECTION.md) describes the default perspective mode, controls and native comparison. [Country label rendering](docs/COUNTRY_LABEL_RENDERING.md) describes typography and placement. The supported city, port, fort and ground-decoration inputs are documented in [model compatibility](docs/MODEL_COMPATIBILITY.md) and [graphical mod compatibility](docs/GRAPHICAL_MOD_COMPATIBILITY.md). See [static map modes](docs/MAP_MODE_SUPPORT.md) for source palettes and scenario diagnostics.

The in-engine 1444 country-selection preview uses local EU4 sprites, flags and bitmap date text. See the [interface resource inventory](docs/EU4_INTERFACE_INVENTORY.md) and [UI engine audit](docs/UI_ENGINE_AUDIT.md) for the command, controls and compatibility status.

The text below records the upstream Project Alice project and its attribution.

Project Alice is a continuation / rewrite of the Open V2 codebase (an open source "retro clone" of Victoria 2).

Join us on [discord](https://discord.gg/QUJExr4mRn) or visit our [documentation pages](https://schombert.github.io/Project-Alice/)

## How to install and play
- [Download the latest release here](https://github.com/schombert/Project-Alice/releases)
- Extract the archive and move the executable files and the assets folder into your main Victoria 2 directory. In other words, **Alice.exe should end up in the same folder as v2game.exe**.
- IF YOU INSTALLED A PREVIOUS DEMO OR RELEASE: I suggest that you delete it and the old assets folder before copying over the new one, as an extra precaution.
- Start the game by running launch_alice.exe.
- Mods may or may not run with more or less problems (see the October update and the compatibility patches channel in the discord for more information about particular mods).
- Read up the [User and multiplayer guide](https://github.com/schombert/Project-Alice/blob/main/docs/user_guide.md) for further information and troubleshooting

## Contributing
- Please, [visit this page](https://schombert.github.io/Project-Alice/md_contributing.html) ([简中](https://github.com/schombert/Project-Alice/blob/main/docs/zh-cn/contributing.md), [Español](https://github.com/schombert/Project-Alice/blob/main/docs/es-es/contributing.md), [Deutsch](https://github.com/schombert/Project-Alice/blob/main/docs/de-de/contributing.md), [Português](https://github.com/schombert/Project-Alice/blob/main/docs/pt/contributing.md))

## Updates

- [2024 04](docs/Devlogs/2024-04/log_en.md), [简中](docs/Devlogs/2024-04/log_cn.md)
- [2024 02](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2024-02/log_en.md), [简中](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2024-02/log_cn.md)
- [January 2024 update](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2024-01/log_en.md) ([简中](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2024-01/log_cn.md), [Español](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2024-01/log_es.md), [Português](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2024-01/log_pt.md))
- [December 2023 update](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-12/log_en.md) ([简中](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-12/log_cn.md), [Español](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-12/log_es.md), [Português](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-12/log_pt.md))
- [November 2023 update](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-11/log_en.md) ([简中](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/november/log_cn.md), [Español](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-11/log_es.md), [Português](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-11/log_pt.md))
- [October 2023 update](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-10/log_en.md) ([简中](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-10/log_cn.md), [Español](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-10/log_es.md), [Português](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-10/log_pt.md))
- [September 2023 update](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-09/log_en.md) ([简中](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-09/log_cn.md), [Español](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-09/log_es.md), [Português](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-09/log_pt.md))
- [August 2023 update](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-08/log_en.md) ([简中](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-08/log_cn.md), [Español](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-08/log_es.md), [Português](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-08/log_pt.md))
- [July 2023 update](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-07/log_en.md) ([简中](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-07/log_cn.md), [Español](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-07/log_es.md), [Português](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-07/log_pt.md))
- [June 2023 update](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-06/log_en.md) ([简体](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-06/log_cn.md), [Español](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-06/log_es.md), [Português](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-06/log_pt.md))
- [May 2023 update](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-05/log_en.md) ([简中](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-05/log_cn.md), [Español](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-05/log_es.md), [Português](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-05/log_pt.md))
- [April 2023 update](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-04/log_en.md) ([简中](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-04/log_cn.md), [Español](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-04/log_es.md), [Português](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-04/log_pt.md))
- [March 2023 update](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-03/log_en.md) ([简中](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-03/log_cn.md), [Español](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-03/log_es.md), [Português](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/2023-03/log_pt.md))

## About Project Alice (translated)

- [简中介绍](./docs/zh-cn/about.md)
- [Versión en español](./docs/es-es/about.md)
- [Deutsche Version](./docs/de-de/about.md)
- [Versão em português](./docs/pt/about.md)

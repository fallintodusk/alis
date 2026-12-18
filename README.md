# ALIS

World Reborn

<p align="center">
  <kbd>
    <a href="https://www.youtube.com/watch?v=eIJHYsPgNnM" title="Watch the ALIS trailer on YouTube"><picture>
      <source srcset="https://fall.is/assets/media/alis-trailer-loop.avif" type="image/avif">
      <img src="https://img.youtube.com/vi/eIJHYsPgNnM/maxresdefault.jpg" alt="ALIS - World Reborn trailer - watch on YouTube" width="384">
    </picture></a>
    <br><br><b>World Reborn</b> - trailer<br><br>
  </kbd>
  <kbd>
    <a href="https://youtu.be/zZOI2uBskSA" title="Watch the ALIS world generation video on YouTube"><picture>
      <source srcset="https://fall.is/assets/media/alis-worldgen-loop.avif" type="image/avif">
      <img src="https://img.youtube.com/vi/zZOI2uBskSA/maxresdefault.jpg" alt="Build the Game - watch on YouTube" width="384">
    </picture></a>
    <br><br><b>Build the Game</b> - world generation<br><br>
  </kbd>
</p>

ALIS is an open-source survival game prototype that recreates real places
in Unreal Engine.

## Contents

- [Quick Start](#quick-start)
- [Repository](#repository)
- [World Reconstruction](#world-reconstruction)
- [Project and community](#project-and-community)

## Quick Start

Choose the [player or developer guide](docs/quickstart/README.md).
Download the Windows build and matching developer files from the
[latest release](https://github.com/fallintodusk/alis/releases/latest).

## Repository

| Area | Owner |
|---|---|
| Game composition | [Source](Source/README.md) |
| Runtime and editor components | [Plugins](Plugins/README.md) |
| Technical documentation | [Docs](docs/README.md) |
| Development automation | [Scripts](scripts/README.md) |
| Standalone development tools | [Tools](tools/README.md) |

Clone the [ALIS repository](https://github.com/fallintodusk/alis.git) from GitHub.

## World Reconstruction

ALIS reconstructs real places at roughly 1:1 horizontal scale. It combines
OpenStreetMap roads, buildings and waterways with surface elevations from
Copernicus DEM GLO-30. A deterministic compiler turns dated snapshots into
georeferenced cells. Unreal Engine streams the resulting world as you move.

The [source records](Plugins/World/ProjectWorldData/README.md#trace-a-mapped-feature)
let you trace a building to its mapped outline and see which dimensions
the compiler inferred.

Explore [geographic sources and reconstruction limits](Plugins/World/ProjectWorldData/README.md#geographic-data-sources)
or follow the [world generation guide](docs/quickstart/developer/world-generation.md).

Map data &copy; [OpenStreetMap contributors](https://www.openstreetmap.org/copyright)
([ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/)).

## Project and community

[Vision](VISION.md) | [Community pact](ALIS_PACT.md) | [License](LICENSE) |
[Report a vulnerability privately](SECURITY.md)

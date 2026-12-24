# <a name="alis"></a>ALIS &mdash; World&nbsp;Reborn

ALIS is an open-source survival game prototype that recreates real places
in Unreal Engine.

<p align="center">
  <br>
  <strong>
    <a href="#quick-start">&#x25B6;&#xFE0E;&nbsp;Quick&nbsp;Start</a>&nbsp;&nbsp;|&nbsp;
    <a href="#world-reconstruction">&#x25CE;&nbsp;World&nbsp;Reconstruction</a>&nbsp;&nbsp;|&nbsp;
    <a href="#repository">&#x25C8;&nbsp;Repository</a>&nbsp;&nbsp;|&nbsp;
    <a href="#project">&#x25C6;&nbsp;Project</a>&nbsp;&nbsp;|&nbsp;
    <a href="#community">&#x1F499;&nbsp;Community</a>
  </strong>
  <br><br>
</p>

<p align="center">
  <kbd>
    <a href="https://www.youtube.com/watch?v=eIJHYsPgNnM" title="Watch the ALIS trailer on YouTube"><picture>
      <source srcset="https://fall.is/assets/media/alis-trailer-loop.avif" type="image/avif">
      <img src="https://img.youtube.com/vi/eIJHYsPgNnM/maxresdefault.jpg" alt="ALIS - World Reborn trailer - watch on YouTube" width="256">
    </picture></a>
    <br><br><b>World Reborn</b> - trailer<br><br>
  </kbd>
  <kbd>
    <a href="https://youtu.be/zZOI2uBskSA" title="Watch the ALIS world generation video on YouTube"><picture>
      <source srcset="https://fall.is/assets/media/alis-worldgen-loop.avif" type="image/avif">
      <img src="https://img.youtube.com/vi/zZOI2uBskSA/maxresdefault.jpg" alt="Build the Game - watch on YouTube" width="256">
    </picture></a>
    <br><br><b>Build the Game</b> - world generation<br><br>
  </kbd>
  <kbd>
    <a href="https://fall.is/assets/media/alis-daylight-loop.mp4" title="Watch the silent ALIS 3.0.0 preview"><picture>
      <source srcset="https://fall.is/assets/media/alis-daylight-loop.avif" type="image/avif">
      <img src="https://lh3.googleusercontent.com/d/1n-1t0c-7aCatAIDT-NDTKNpv5fYbd23d" alt="The World Breathes - real-world sunlight and shadows in ALIS 3.0.0" width="256">
    </picture></a>
    <br><br><b>The World Breathes</b> - daylight<br><br>
  </kbd>
  <br><br>
</p>

## <a name="quick-start"></a>&#x25B6;&#xFE0E; Quick Start

| <h3>:video_game: Play ALIS</h3> | <h3>:hammer_and_wrench: Develop ALIS</h3> |
|:---:|:---:|
| Play on Windows without installing Unreal&nbsp;Engine. | Use the exact release tag and matching developer&nbsp;files. |
| [**Player guide**](docs/quickstart/player/README.md) | [**Developer guide**](docs/quickstart/developer/README.md) |

<br>

## <a name="world-reconstruction"></a>&#x25CE; World Reconstruction

ALIS recreates real places at roughly **1:1 horizontal scale**,
bringing real-world geography into a playable world.

| Component | How it works |
|---|---|
| **Geography** | [OpenStreetMap](Plugins/World/ProjectWorldData/README.md#geographic-data-sources) provides roads, buildings and waterways.<br>Map data &copy; [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) ([ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/)). |
| **Elevation** | [Copernicus DEM GLO-30](tools/World/SourceIngestion/elevation_sources.md#copernicus-glo-30) provides surface elevations. |
| **Generation** | The [world compiler](tools/World/CanonicalCompilation/README.md#flow) transforms geographic data into world cells. [World generation guide](docs/quickstart/developer/world-generation.md) |
| **Traceability** | [Source records](Plugins/World/ProjectWorldData/README.md#trace-a-mapped-feature) distinguish mapped dimensions from inferred ones. |

<br>

## <a name="repository"></a>&#x25C8; Repository

| Directory | Responsibility |
|---|---|
| [Plugins](Plugins/README.md) | World generation, gameplay systems, character behavior, UI and editor tools |
| [Tools](tools/README.md) | Map data processing, world compilation, Rust build service and launcher integration docs |
| [Source](Source/README.md) | Game startup, plugin integration and Unreal build targets |
| [Config](Config/) | Unreal Engine settings, input mappings, gameplay tags and device profiles |
| [Scripts](scripts/README.md) | Build automation, validation, automated tests and release packaging |
| [Docs](docs/README.md) | Architecture, developer guides, testing strategy and release procedures |

<br>

## <a name="project-and-community"></a><a name="project"></a>&#x25C6; Project

| Resource | What it covers |
|---|---|
| [Vision](VISION.md) | How ALIS connects survival gameplay, real places and practical skills |
| [Licensing](LICENSE) | Which licenses apply to each component and how to check third-party terms |
| [Branding](TRADEMARKS.md) | When you can use the ALIS name and logo in forks, videos and other projects |
| [Security](SECURITY.md) | Which versions receive fixes and how to report a vulnerability privately |

<br>

## <a name="community"></a>&#x1F499; Community

| Resource | How to participate |
|---|---|
| [Discussions](https://github.com/fallintodusk/alis/discussions) | Ask for help, share ideas or discuss a proposed change |
| [Issues](https://github.com/fallintodusk/alis/issues/new/choose) | Report a reproducible gameplay, build or tooling problem |
| [Contributing](CONTRIBUTING.md) | Prepare, test and submit a pull request |
| [Community pact](ALIS_PACT.md) | Read the project's commitments to players, contributors and server hosts |

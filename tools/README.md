# Public Tools

This directory contains the world data toolchain, the build service and
documentation for integrating the standalone launcher.

- [World tools](World/README.md) - bootstrap, source ingestion, canonical
  compilation, validation, and Unreal realization routes.
- [Build Service](BuildService/README.md) - Rust workspace for build ordering,
  Unreal builds, artifact packaging and publication.
- [Launcher](Launcher/README.md) - game integration documentation. The launcher
  executable and its build workspace live outside this repository.

For project compilation and testing, use the [build router](../docs/build/README.md)
and [testing router](../docs/testing/README.md).

# Build State and CDN Manifest

Build state and the CDN manifest have different owners.

| Data | Owner | Purpose |
|---|---|---|
| Build ID, pins, dirty units, prior local builds | `crates/state` local state | Incremental build decisions |
| Engine identity, plugin versions, dependencies, artifact URLs/hashes/sizes | `crates/manifest` manifest | Runtime delivery metadata |

The build ID is not part of the CDN manifest schema. The manifest crate embeds
and validates the schema shape used by this repository; the sibling CDN owns
the remote service contract.

## Generating entries for separate plugin delivery

BuildService takes versions, sizes and hashes from packaged artifacts. Its
generator currently guesses the module name, writes a fixed platform and CDN
address, and emits an empty dependency list. When qualifying separate plugin
delivery, investigate deriving modules and dependencies from the plugin descriptor,
the platform from the build target, and download URLs from delivery configuration.
Check how incremental builds preserve other plugins and how an intentional
retirement removes an entry from the next release. [Manifest generator](../src/main.rs)

Current manifest signing limitations are stated in
[Build Service publishing](signing_and_publishing.md).

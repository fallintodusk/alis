# ProjectTime structure

## Purpose and boundaries

ProjectTime supplies an offline environmental calendar for one standalone Game
or PIE world. It does not retime gameplay, physics, animation, vitals or logs,
and does not implement network time or weather.

The public read-only boundary is
[ProjectTimeView](../../../../Foundation/ProjectCore/Source/ProjectCore/Public/Interfaces/ProjectTimeView.h).
The provider owns UTC; consumers receive an explicit world identity and change
notifications. A notification requests a fresh read rather than carrying a stale
timestamp. There is no global clock registry. Relationships are drawn in
[the main view](diagrams/main.md).

## Composition

| Part | Responsibility |
|---|---|
| `ProjectTimeClock` | Deterministic Live/Demo model with supplied UTC and monotonic samples |
| `ProjectTimeZone` | Native PC UTC sampling, city-zone validation and civil formatting |
| `ProjectTimeWorldContextComponent` | Serialized zone and generating profile identity on an existing owner |
| `ProjectTimeSubsystem` | World admission, context integrity, commands, permission revocation and notifications |
| `ProjectTimeDemoUI` | Local-player daylight readout, F6 controls and shared preview ViewModel |

## Calendar and permission invariants

Live reads the PC's current UTC, independently of the PC's configured timezone.
City civil time is presentation, using UE Core's initialized native timezone
formatter. Solar consumers must not apply the city offset a second time.
Unsupported zone identifiers fail closed; no online service or custom timezone
database substitutes for missing native support.

Scrubbing enters paused Demo. Rate changes reanchor the current instant and use
monotonic elapsed time. The clock owns the preview rate limit. The speed slider
reserves more travel for slower changes and labels the full-day time at its maximum.
Reset returns to fresh PC UTC. These overrides are
session-only and do not migrate across worlds. Invalid inputs refuse before
changing the clock. Display refresh never issues a command.

Commands require a valid same-world serialized context and the authoritative
GameMode's `IProjectTimeControlPolicy`. Permission defaults to denial below UI.
The single-player implementation consumes configured experience permission and
the loading service's confirmed named-experience/arrived-world pair. A URL flag, matching map name
or stale experience name cannot grant it. A permission observer runs only during
Demo, including paused Demo; revocation restores Live and notifies consumers.

The subsystem admits Game/PIE standalone worlds only. Editor, preview and
networked worlds do not acquire an active clock. Unbind, world end-play and
deinitialization clear observers, context and mutable session state.

## UI lifecycle

The optional client module stages its own JSON through UFS. ProjectUI owns layering
and input restoration. The admitted demo player sees the city-local clock, the
clock mode and speed, and the map coordinates used to calculate the Sun position.
F6 expands the readout into time offset and speed controls with an action to sync
back to the PC clock. Both views use the same JSON layout and a ViewModel owned by
the local-player subsystem for the current admitted world.
The World composition owner passes the coordinates
from the existing GeoReferencing actor after the native solar binding succeeds.
The coordinates are session-only and clear with the world binding.
The clock advances independently of gameplay. Closing the panel preserves the
offset, multiplier, and current Demo mode. Sync clears the offset and restores
Live. Revocation and travel remove the readout and discard its world-scoped
preview state. Teardown removes this module's input bindings and ticker.

## Verification boundaries

`Project.Time.Clock.*`, `Project.Time.CivilZone.OfflineRules`,
`Project.Time.Controls.ModePolicy` and `Project.Time.DemoUI.Controls.Session`
cover the model, native zones, isolation, permission and widget command path.
World owns serialized context projection and real runtime composition tests.
Cooked UI input/focus, visual day/night and rendering cost require native player
evidence; headless clock tests cannot certify them.

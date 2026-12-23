# Reconstruct City17 in a generated real-world region

**Backlog.** Recreate the playable City17 experience on real geography with
fully procedural buildings, interiors and street assets. Define gameplay in
JSON relative to the places and objects the generator creates. The region
and first playable route are still open.

Use the existing map as the reference for what players can do. Keep it
playable under the [City17 support and retirement policy](../../../Plugins/World/City17/docs/architecture/structure.md#invariants).
All new scenery and scenario work belongs in the generated territory.

## Contents

[Placement](#what-needs-to-change) | [Reconstruction](#reconstruction-plan) | [Apartment checks](#apartment-playtest-checks) | [Replacement criteria](#proof-before-replacing-the-old-experience)

## What needs to change

For example, a player should be able to enter a shop and find supplies on a
shelf in the storeroom. If the shop moves or rotates during regeneration,
the supplies should follow the shelf. If the player already took them,
regenerating the shop must leave them taken.

The [gameplay placement schema](../../../Plugins/World/ProjectWorld/Data/Schemas/project_world_gameplay_placement.schema.json)
and [Kazan example](../../../Plugins/World/ProjectWorldData/Data/GameplayPlacement/kazan_territory_v1.json)
give each object an ID, a definition and map coordinates. The separate
[authored overlay example](../../../Plugins/World/ProjectWorldData/Data/Authored/kazan_territory_survival_v1.json)
can anchor a package to a geographic feature. Neither describes a shelf
inside a generated room. Extend placement to resolve those relationships
from the generated layout while keeping each gameplay object's identity
stable across layout changes.

## Reconstruction plan

- [ ] Walk the existing City17 scenario. Record the landmarks, routes,
  encounters, interactions and outcomes to preserve. Choose a real region
  whose terrain, streets and building sites support those relationships.
  Bind each required location to a site in the [generated territory](../../../Plugins/World/ProjectWorld/docs/territory_contract.md#stable-identity).
  Keep the scenario separate from the underlying geography.
- [ ] Generate the apartment block, shop, school and garages from reusable
  designs fitted to the selected sites. Build on the
  [Building Assembly prototype](../../../Plugins/World/ProjectBuildingAssembly/README.md) and
  [World's building ownership rules](../../../Plugins/World/ProjectWorld/docs/territory_contract.md#building-geometry-authority-split).
  Give rooms and openings stable identities that interior furnishing and
  gameplay can both use.
- [ ] Recreate the distinctive details with reusable rules. Fit downspouts
  to facades, run fences along the apartment grounds, follow roads with
  curbs and surfaces, vary pallet stacks in the shop, and place bins and
  playground equipment where the site allows. Keep entrances and paths
  clear. Use City17's `Spline_BP`, `Spline_BP2`, `Spline_BP3` and
  `WoodenPalette_BP2` as visual references.
- [ ] Place parked and abandoned vehicles procedurally along streets and in
  parking areas. Keep required routes clear. Reuse bodies, wheels and license
  plates, and vary paint, wear and damage by stable vehicle ID so unchanged
  sites look the same after regeneration. City Sample is an optional design
  reference. Profile the scene before replacing assets for performance.
- [ ] Describe NPC locations, loot, interactions and quest targets relative
  to generated buildings, rooms and fixtures. Keep territory bindings in
  [ProjectWorldData](../../../Plugins/World/ProjectWorldData/README.md#ownership).
  Reference [object definitions](../../../Plugins/Resources/ProjectObject/README.md#purpose)
  and [dialogue data](../../../Plugins/Features/ProjectDialogue/README.md#architecture)
  by ID. Keep mutable inventory and progress in [runtime state](../../../Plugins/World/ProjectWorld/docs/territory_contract.md#staged-authority-and-persistence).

## Apartment playtest checks

Use the [June Shipping observations, A-C and E-G](https://github.com/fallintodusk/alis/blob/e39c14fa5dfd0ff12bd115f48ffce1645920f3fd/todo/02_backlog/gameplay/30.06.26_playtest_report.md)
as reproduction cases. Record the current package, location, input and
result for each. Check the existing supported route first. Keep any repair
there limited to confirmed blockers. Reuse the same checks against the
equivalent generated rooms and fixtures even when their coordinates change.

- [ ] **P0 - floors and landings.** Start at the first entrance from spawn.
  Walk against the wall by the window on the first turn and along the
  fourth-floor corridor where a fall to the basement was reported. Repeat
  at entrance three's second-floor door and the upper concrete flight.
  Compare the entrance with the bicycle. Verify continuous floor support
  under the player, including after streaming. Record any actual fall
  separately from a momentary view through a wall.
- [ ] **P1 - doors and walls.** Open the light wooden door in the narrow
  vestibule and pass through from both sides without closing and reopening
  it. Check the door leaf, frame and capsule clearance. Inspect the joint
  beside the upper electrical panel from a fixed external view. Track a
  visible gap in the assembly here only if the geometry itself is open.
- [ ] **P1 - menu.** In the existing packaged apartment, use Escape to
  pause and resume. Reopen the menu and choose [Main Menu](../../../Plugins/UI/ProjectMenuGame/Source/ProjectMenuGame/Private/Widgets/W_GameMenu.cpp#L62-L82).
  Verify input, focus and return travel. The [shared menu](../../../Plugins/UI/ProjectMenuGame/Source/ProjectMenuGame/Private/ProjectGameMenuService.cpp#L22-L59)
  has pause and resume evidence on other routes.

### Interior lighting checks

The May 2026 apartment reports describe two symptoms. Check each separately
in the current packaged apartment and its generated equivalent. Capture
consecutive frames from a fixed camera with matching graphics settings.

- [ ] **Surface grain.** With the room still, check that lighting on plaster
  walls, wooden doors and cabinet panels settles without persistent flicker
  or visible grain.
- [ ] **Shadow trails.** Swing a door and walk a character through the light.
  Check that each shadow follows the caster. If a ghost remains at the old
  position, record how many frames it persists.

If either symptom returns, isolate geometry, materials and direct lighting
before varying Lumen, virtual shadow maps or post-processing one at a time.
Check other generated interiors before changing shared renderer settings.
Use the [packaged lighting checks](../../../docs/ue_engine/raytracing.md)
to verify outdoor appearance and preserve the packaged performance budget.

### Decisions for the generated scenario

- **Sniper encounter.** Check where the original route provides treatment
  near the [sniper zone](../../../Plugins/Resources/ProjectObject/Content/Environment/Hazard/SniperZone.json#L13-L23).
  If the encounter is retained, use a Bandage instead of the temporary
  Medkit on the generated route. Anchor the pickup to a reachable fixture
  near cover in gameplay JSON. Walk the route, stop the bleeding and verify
  the pickup stays taken after streaming, regeneration and reload.
- **Supplies.** The report of more cigarettes than food or water is a
  reason to measure what players can reach before each objective. Separate
  [placed inventory](../../../Plugins/Resources/ProjectObject/Content/Human/DeadJunky/Loot_DeadJunky.json#L14-L18)
  from [random supplies](../../../Plugins/Resources/ProjectObject/Data/LootProfiles/Scavenge/Scavenge_SmallConsumables.json).
  Check multiple seeds, pickup locations, quantities and time to first
  food and water. The [first exchange](../../../Plugins/Resources/ProjectObject/Content/Human/GrandPa/DLG_GrandPa_Cigarettes.json#L11-L44)
  consumes three cigarettes and a [separate key exchange](../../../Plugins/Resources/ProjectObject/Content/Human/GrandPa/DLG_GrandPa_FamilyApartment.json#L11-L35)
  consumes twenty. If retained, play through both, including prior
  consumption. Adjust placement or optional drops only if the route
  frustrates survival or progression. A global spawn reduction could
  make the key unobtainable.
- **Bathroom fixture.** Inspect the small door in entrance two after
  unlocking the apartment. Identify what it leads to before preserving
  it. If it provides access or storage, make its purpose clear and test
  the interaction. If purely decorative, omit it or make it read as a
  fixed panel without an interaction prompt. No new puzzle is required.

## Proof before replacing the old experience

- [ ] Prove one playable route first, for example apartment to shop to
  storeroom. Walk it, interact with the supplies, stream the area out and
  back in, then save and reload. Verify access, collision and item state.
- [ ] Regenerate unchanged inputs, then move or rotate the shop. Check that
  each binding resolves once, follows the intended fixture and preserves
  saved progress. Remove or duplicate the target shelf and verify the
  system identifies the missing or ambiguous target and keeps the last
  working layout and saved state intact.
- [ ] Repeat for the retained City17 scenarios and compare gameplay outcomes
  with the original walkthrough. Apply the [World verification layers](../../../docs/testing/world_pipeline_layers.md)
  and satisfy the City17 retirement policy before removing the legacy map.

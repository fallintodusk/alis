# Investigate combat integration and damage ownership

**Backlog.** Establish which system applies damage and decides death before
adding combat initialization or tuning the time a player has to react.

The [June Shipping report, D](https://github.com/fallintodusk/alis/blob/e39c14fa5dfd0ff12bd115f48ffce1645920f3fd/todo/02_backlog/gameplay/30.06.26_playtest_report.md)
describes repeated deaths after what sounded like one shot. The encounter,
starting condition, attacker and number of damage events were not recorded.

## Existing paths

- [ProjectCombat](../../../Plugins/Features/ProjectCombat/README.md)
  registers a feature. Its [initializer](../../../Plugins/Features/ProjectCombat/Source/ProjectCombat/Private/ProjectCombat.cpp#L10-L32)
  does not attach the [component that owns a health value](../../../Plugins/Features/ProjectCombat/Source/ProjectCombat/Private/Components/ProjectCombatComponent.cpp#L34-L63).
  Its [component tests](../../../Plugins/Features/ProjectCombat/Source/ProjectCombatTests/Private/Unit/ProjectCombatComponentTests.cpp#L65-L125)
  cannot establish which system damaged a possessed Hero.
- [SniperZone](../../../Plugins/Resources/ProjectObject/Content/Environment/Hazard/SniperZone.json#L13-L23)
  configures shot audio, -50 condition and bleeding on entry, then -50
  condition every three seconds. [EnvironmentEffect](../../../Plugins/Gameplay/ProjectObjectCapabilities/Source/ProjectObjectCapabilities/Private/Environmental/EnvironmentEffectComponent.cpp#L97-L134)
  starts the timer and [uses the attribute effect service](../../../Plugins/Gameplay/ProjectObjectCapabilities/Source/ProjectObjectCapabilities/Private/Environmental/EnvironmentEffectComponent.cpp#L189-L222).
  This is a plausible alternative to weapon damage. The source of the
  reported death remains unknown.

## Investigation and acceptance

- [ ] Trace feature startup, pawn possession, controller, ability system,
  [vitals](../../../Plugins/Gameplay/ProjectVitals/README.md) and death handling.
  Identify the authoritative state, who updates it and which consumers
  need combat behavior. Avoid creating a second health pool.
- [ ] Reproduce in Shipping. Record starting condition, source, effect
  times, health changes, warning cues, available response and cause of
  death. Compare full and injured starts, a single entry followed by an
  immediate exit, remaining inside through the next tick, and re-entry.
  Test a weapon hit separately if the encounter actually uses one.
- [ ] Fix duplicate or unintended damage at its owner if reproduced.
  Decide the desired warning and recovery window per encounter only after
  verifying the mechanics. Do not assume every first hit must be survivable.
- [ ] Define the smallest supported combat integration from demonstrated
  consumers. If needed, verify initialization once per pawn and cleanup
  on replacement. Cover the actual damage path with focused automation,
  then repeat the same packaged encounter and record the result.

# Verify remaining World dependencies before removing unused declarations

Status: Backlog. Check the full project and cooked assets before removal.

## Region manifest

[UProjectWorldManifest](../../../Plugins/World/ProjectWorld/Source/ProjectWorld/Public/ProjectWorldManifest.h)
and its [region types](../../../Plugins/World/ProjectWorld/Source/ProjectWorld/Public/ProjectManifestTypes.h)
still exist. The [loading interface comment](../../../Plugins/Foundation/ProjectCore/Source/ProjectCore/Public/Services/ILoadingService.h#L75)
mentions this asset, but [FLoadRequest](../../../Plugins/Foundation/ProjectCore/Source/ProjectCore/Public/Types/ProjectLoadRequest.h)
selects a map by asset ID or soft path. No active C++ caller was found.
Keep the [generated territory manifests](../../../Plugins/World/ProjectWorld/docs/territory_contract.md#manifest-authority-location)
independent of this check.

- Check loading and primary asset discovery, reflected type use in Blueprints,
  serialized packages, config and dynamically resolved names. If unused,
  remove the class, exclusive types and stale references together. Build the
  Editor and verify loading, travel and packaged World startup.

## Water collision profile

The full checkout defines `WaterBodyCollision` in `Config/DefaultEngine.ini`.
An absent direct Water entry in `Alis.uproject` cannot establish that the
profile is unused.

- Check effective plugin activation, engine defaults, component profiles,
  queries and map references. Only remove the profile if independently
  unused. Verify Editor startup, cook, packaged map load and water collision
  behavior with no missing-profile warnings. Record any required consumer.

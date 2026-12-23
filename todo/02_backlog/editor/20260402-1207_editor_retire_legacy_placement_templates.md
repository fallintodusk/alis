# Retire legacy placement templates

**Backlog.** Use the existing ObjectDefinition browser for placing interactive
objects. Remove the redundant class shortcuts once their uses are accounted for.

## What remains

- The [placement panel](../../../Plugins/Editor/ProjectPlacementEditor/Source/ProjectPlacementEditor/Private/SProjectAssetPicker.cpp#L34-L52)
  still shows a [template bar](../../../Plugins/Editor/ProjectPlacementEditor/Source/ProjectPlacementEditor/Private/Widgets/SProjectTemplateBar.cpp#L82-L111).
  Dragging Interactable, Hinged Openable or Sliding Openable passes an actor
  class directly to the viewport without selecting a definition.
- The [object browser](../../../Plugins/Editor/ProjectPlacementEditor/Source/ProjectPlacementEditor/Private/Widgets/SProjectObjectBrowser.cpp#L73-L91)
  already supports dragging definitions. The [actor factory](../../../Plugins/Editor/ProjectPlacementEditor/Source/ProjectPlacementEditor/Private/ProjectObjectActorFactory.cpp#L13-L56)
  calls the shared spawn utility. Keep `AInteractableActor` as the
  [default definition host](../../../Plugins/Resources/ProjectObject/Source/ProjectObject/Private/Spawning/ObjectSpawnUtility.cpp#L446-L466)
  even if its toolbar entry goes away.
- The December City17 checks covered definition-backed placements and
  interactions. Whether any saved assets still reference the template
  classes remains unverified.

## Retirement and verification

- [ ] In the full checkout, check class references in code, configuration,
  definitions, Blueprints, maps and World Partition external actors. Include
  subclasses of `AOpenableActor`. Record any remaining consumers and verify
  replacements before removing their classes. Preserve the
  [City17 support policy](../../../Plugins/World/City17/docs/architecture/structure.md#invariants).
- [ ] Retire redundant tiles and their unused handlers. Reuse the browser
  for any needed shortcuts. Keep one definition registry. Update the
  [placement instructions](../../../Plugins/Editor/ProjectPlacementEditor/README.md#templates-section)
  and [object documentation](../../../Plugins/Resources/ProjectObject/README.md#L20-L26).
- [ ] Drag a [lockable hinged door](../../../Plugins/Resources/ProjectObject/Content/HumanMade/Building/Fenestration/Door/Scenario/Door_GrandPa.json#L18-L26)
  and a [sliding drawer](../../../Plugins/Resources/ProjectObject/Content/HumanMade/Furniture/Table/Dining/Occasional/BedsideTable/BedsideTable.json#L24-L35)
  into a test level. Verify undo/redo, save/reload, definition ID, transform,
  lock behavior and movement. Confirm buildings that require a fitted site
  still refuse direct placement.
- [ ] Remove unused [module](../../../Plugins/Editor/ProjectPlacementEditor/Source/ProjectPlacementEditor/ProjectPlacementEditor.Build.cs#L37)
  and [plugin](../../../Plugins/Editor/ProjectPlacementEditor/ProjectPlacementEditor.uplugin#L25)
  dependencies. Retire `ProjectOpenableTemplates` only when no consumers
  remain. Removing its [project entry](../../../Alis.uproject#L157-L160)
  also requires updating the [public mirror script](../../../scripts/git/mirror/prepare_public_source.py#L62-L69)
  and [projection test](../../../scripts/git/mirror/tests/test_public_source_projection.py#L195-L204),
  which currently expect that entry.
- [ ] Build the editor, rerun placement and interaction checks, verify the
  public projection and cook the affected maps. Load them in a packaged
  build and check for missing classes or broken interactions.

"""Full editor smoke with -DisablePlugins=ProjectDefinitionGenerator,ProjectIntegrationTests."""

import unreal


def run():
    assert not unreal.find_object(None, "/Script/ProjectDefinitionGenerator")
    ui = unreal.get_editor_subsystem(unreal.EditorUtilitySubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    tab = "ProjectAssetPicker"
    actor = None
    try:
        ui.spawn_registered_tab_by_id(tab)
        assert ui.does_tab_exist(tab), "Placement browser did not open"
        asset = unreal.load_asset("/ProjectObject/HumanMade/Clothes/Head/Cap.Cap")
        assert asset, "The accepted Cap package did not load"
        actor = actors.spawn_actor_from_object(asset, unreal.Vector(), transient=True)
        assert actor and any(
            component.static_mesh for component in actor.get_components_by_class(unreal.StaticMeshComponent)
        ), "The placement factory did not realize the cap mesh"
    finally:
        if actor:
            actors.destroy_actor(actor)
        if ui.does_tab_exist(tab):
            assert ui.close_tab_by_id(tab)
    unreal.log("Placement browser and actor factory verified with generator disabled")


run()

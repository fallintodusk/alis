"""Use the possessed pawn's capsule to cross the same doorway before and after interaction."""
import unreal as ue


def doorway(leaves, player):
    centers = [ue.SystemLibrary.get_component_bounds(mesh)[0] for mesh in leaves]
    center = sum(centers, ue.Vector()) / len(centers)
    mesh = leaves[0]
    low, high = mesh.get_local_bounds()
    normal = mesh.get_forward_vector() if high.x-low.x < high.y-low.y else mesh.get_right_vector()
    capsule = player.capsule_component
    half_height = capsule.get_scaled_capsule_half_height()
    origin, extent, _ = ue.SystemLibrary.get_component_bounds(mesh)
    center.z = origin.z - extent.z + half_height + 3
    reach = capsule.get_scaled_capsule_radius() + 55
    return center + normal*reach, center - normal*reach


def measurement(player, path):
    saved = player.get_actor_location()
    try:
        player.set_actor_location(path[0], False, True)
        hit = player.set_actor_location(path[1], True, True)
        remaining = (player.get_actor_location() - path[1]).length()
        return {"crossed": remaining < 2, "shortfall_cm": remaining,
                "hit": hit.export_text() if hasattr(hit, "export_text") else str(hit)}
    finally:
        player.set_actor_location(saved, False, True)


def cross(player, path):
    return measurement(player, path)["crossed"]

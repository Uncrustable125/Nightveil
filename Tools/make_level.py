"""Builds the L_Rooftops blockout: a guarded street at dusk with climbable rooftops. Run inside the editor.

Re-running replaces the map, so once you start editing it by hand, do not run this script again.
"""
import unreal

MAP = "/Game/Nightveil/Maps/L_Rooftops"
MATERIALS = "/Game/Nightveil/Materials/"
GRID = "/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray"

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
V, R = unreal.Vector, unreal.Rotator


def mat(name):
    return unreal.load_asset(MATERIALS + name)


def spawn(cls, label, at, rot=(0, 0, 0), folder="Level"):
    """rot is (pitch, yaw, roll)."""
    actor = actors.spawn_actor_from_class(cls, V(*at), R(pitch=rot[0], yaw=rot[1], roll=rot[2]))
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    return actor


def block(label, low, high, material, folder="Blockout", mesh="Cube", solid=True):
    """Box between two corners (cm)."""
    size = [h - l for l, h in zip(low, high)]
    center = [(l + h) * 0.5 for l, h in zip(low, high)]
    actor = spawn(unreal.StaticMeshActor, label, center, folder=folder)
    part = actor.static_mesh_component
    part.set_static_mesh(unreal.load_asset(f"/Engine/BasicShapes/{mesh}"))
    part.set_material(0, material)
    actor.set_actor_scale3d(V(*(s / 100.0 for s in size)))
    if not solid:
        part.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    return actor


def building(name, x0, x1, y0, y1, height, wall, street_side):
    """street_side is the Y of the wall that faces the street."""
    block(f"{name}_Walls", (x0, y0, 0), (x1, y1, height - 30), wall, "Buildings")
    block(f"{name}_Roof", (x0 - 25, y0 - 25, height - 30), (x1 + 25, y1 + 25, height), mat("M_Roof"), "Buildings")
    out = 1 if street_side > (y0 + y1) / 2 else -1
    x = x0 + 200
    row = 0
    while x < x1 - 150:
        for z in range(190, int(height) - 170, 230):
            lit = (row + z) % 3 != 0
            block(f"{name}_Window", (x, min(street_side, street_side + out * 4), z), (x + 70, max(street_side, street_side + out * 4), z + 110),
                  mat("M_Window") if lit else mat("M_Roof"), "Buildings/Windows", solid=False)
            row += 1
        x += 260


def lamp(x, y):
    block("Lamp_Post", (x - 6, y - 6, 0), (x + 6, y + 6, 330), mat("M_Roof"), "Lamps", "Cylinder")
    block("Lamp_Globe", (x - 16, y - 16, 325), (x + 16, y + 16, 357), mat("M_Lamp"), "Lamps", "Sphere", solid=False)
    light = spawn(unreal.PointLight, "Lamp_Light", (x, y, 300), folder="Lamps").point_light_component
    light.set_mobility(unreal.ComponentMobility.MOVABLE)
    light.set_intensity_units(unreal.LightUnits.CANDELAS) if hasattr(light, "set_intensity_units") else None
    light.set_intensity(75.0)
    light.set_light_color(unreal.LinearColor(1.0, 0.62, 0.28))
    light.set_attenuation_radius(1100.0)


def guard(label, at, yaw, patrol=()):
    actor = spawn(unreal.NightveilGuard, label, (at[0], at[1], at[2] + 95), (0, yaw, 0), "Guards")
    inverse = actor.get_actor_transform().inverse()
    actor.set_editor_property("patrol_points", [inverse.transform_location(V(p[0], p[1], p[2] + 95)) for p in patrol])


def empty_map(path):
    """Opens the map with nothing in it, creating it if needed."""
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        if not levels.load_level(path):
            raise RuntimeError("Could not open " + path)
        for actor in actors.get_all_level_actors():
            if not isinstance(actor, unreal.WorldSettings):
                actors.destroy_actor(actor)
    elif not levels.new_level(path):
        raise RuntimeError("Could not create " + path)


def atmosphere():
    """Moonlit dusk: light, sky, fog and exposure."""
    sun = spawn(unreal.DirectionalLight, "Moonlight", (0, 0, 2000), (-32, -125, 0), "Lighting").light_component
    sun.set_mobility(unreal.ComponentMobility.MOVABLE)
    sun.set_intensity(1.1)
    sun.set_light_color(unreal.LinearColor(0.55, 0.68, 1.0))
    sun.set_editor_property("atmosphere_sun_light", True)
    spawn(unreal.SkyAtmosphere, "Sky", (0, 0, 0), folder="Lighting")
    sky = spawn(unreal.SkyLight, "SkyLight", (0, 0, 1500), folder="Lighting").light_component
    sky.set_mobility(unreal.ComponentMobility.MOVABLE)
    sky.set_editor_property("real_time_capture", True)
    sky.set_intensity(2.0)
    fog = spawn(unreal.ExponentialHeightFog, "Fog", (0, 0, 0), folder="Lighting").component
    fog.set_fog_density(0.03)
    look = spawn(unreal.PostProcessVolume, "Look", (0, 0, 0), folder="Lighting")
    look.set_editor_property("unbound", True)
    settings = look.get_editor_property("settings")
    for key, value in (("auto_exposure_min_brightness", 0.0), ("auto_exposure_max_brightness", 2.0), ("auto_exposure_bias", 0.6),
                       ("bloom_intensity", 0.7), ("motion_blur_amount", 0.25)):
        settings.set_editor_property("override_" + key, True)
        settings.set_editor_property(key, value)
    look.set_editor_property("settings", settings)


def navigation(low, high):
    """Area people can walk in."""
    center = [(a + b) / 2 for a, b in zip(low, high)]
    nav = spawn(unreal.NavMeshBoundsVolume, "NavBounds", center, folder="Gameplay")
    extent = nav.get_actor_bounds(False)[1]
    if extent.x < 1:
        raise RuntimeError("Nav volume has no brush")
    nav.set_actor_scale3d(V(*((b - a) / 2 / e for a, b, e in zip(low, high, (extent.x, extent.y, extent.z)))))


def main():
    empty_map(MAP)

    stone, brick, wood, grid = mat("M_Stone"), mat("M_Brick"), mat("M_Wood"), unreal.load_asset(GRID)

    # Ground and the walls around the district.
    block("Street", (-1500, -2500, -20), (6500, 2500, 0), grid)
    for name, low, high in (("North", (-1500, 1800, 0), (6500, 1900, 950)), ("South", (-1500, -1900, 0), (6500, -1800, 950)),
                            ("West", (-900, -1800, 0), (-800, 1800, 950)), ("East", (5700, -1800, 0), (5800, 1800, 950))):
        block(f"Boundary_{name}", low, high, stone, "Boundary")

    # Buildings on both sides of a 10 m street.
    building("Tavern", 0, 1400, 500, 1500, 430, brick, 500)
    building("Watchhouse", 1700, 3000, 500, 1500, 640, stone, 500)
    building("Distillery", 3400, 4900, 500, 1500, 520, brick, 500)
    building("Apothecary", -200, 1000, -1500, -500, 560, stone, -500)
    building("Warehouse", 1300, 2700, -1500, -500, 460, brick, -500)
    building("Manor", 3000, 4700, -1500, -500, 720, stone, -500)

    # A climb from the street to the tavern roof: crate, taller crate, awning, roof.
    block("Crate_Low", (250, 330, 0), (350, 430, 100), wood, "Props")
    block("Crate_Tall", (370, 320, 0), (490, 440, 190), wood, "Props")
    block("Awning", (520, 360, 300), (900, 500, 320), wood, "Props")
    # Cover along the street.
    for i, (x, y, h) in enumerate(((800, -250, 110), (920, -260, 70), (1500, 150, 110), (1500, 275, 110), (2050, -330, 110), (3600, 200, 110), (3720, 210, 160), (4300, -250, 110))):
        block(f"Crate_{i}", (x, y, 0), (x + 110, y + 110, h), wood, "Props")
    # Balcony, plank between roofs, chimneys.
    block("Balcony", (1900, 340, 290), (2600, 500, 310), wood, "Props")
    block("Plank", (2950, 850, 505), (3480, 930, 520), wood, "Props")
    for i, (x, y, z) in enumerate(((1100, 1100, 430), (2300, 1200, 640), (4300, 1000, 520), (500, -1100, 560), (2000, -1000, 460), (3900, -1100, 720))):
        block(f"Chimney_{i}", (x, y, z), (x + 130, y + 90, z + 190), brick, "Props")

    # Gatehouse: slide under the middle, or use the open side door on the north side.
    block("Gate_South", (2950, -500, 0), (3010, -90, 430), stone, "Gate")
    block("Gate_Over_Slide", (2950, -90, 120), (3010, 90, 430), stone, "Gate")
    block("Gate_Centre", (2950, 90, 0), (3010, 280, 430), stone, "Gate")
    block("Gate_Over_Door", (2950, 280, 260), (3010, 500, 430), stone, "Gate")

    for x, y in ((450, -420), (1250, 420), (2250, -420), (3200, 420), (4100, -420), (5100, 300)):
        lamp(x, y)

    atmosphere()
    navigation((-1100, -1900, -200), (5900, 1900, 1000))

    spawn(unreal.PlayerStart, "PlayerStart", (-450, 0, 100), folder="Gameplay")
    guard("Guard_Street", (1150, 0, 0), 0, ((2400, 0, 0), (1150, 0, 0)))
    guard("Guard_Watch", (2650, -300, 0), 0)
    guard("Guard_Plaza", (3500, -150, 0), 0, ((4700, -100, 0), (4700, 250, 0), (3300, 0, 0)))
    guard("Guard_Roof", (1900, 800, 640), 0, ((2700, 800, 640), (1900, 700, 640)))
    guard("Guard_Manor", (4800, -700, 0), 180)

    levels.save_current_level()
    unreal.log("NIGHTVEIL level saved with %d actors" % len(actors.get_all_level_actors()))


if __name__ == "__main__":
    main()

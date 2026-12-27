"""Builds L_HighTide, the Hask Manor mission. Run inside the editor (build_content.ps1 -Parts mission).

Re-running replaces the map, so once you start editing it by hand, do not run this script again.

Layout, west to east (+X), all in cm:
  docks -3600..-2200 | street -2200..2400 | manor grounds 2440..6000 (manor 3400..5600)
Four ways in: front gate with an invitation, rooftops to the balcony, storm tunnel to the cellar, garden door on the south wall.
"""
import unreal
import make_level
from make_level import V, actors, block, building, lamp, levels, mat, spawn

MAP = "/Game/Nightveil/Maps/L_HighTide"
MESHES = "/Game/Nightveil/Meshes/"
UPPER = 420  # First floor of the manor.
LOWER = -380  # Cellar and storm tunnel.
SEE_THROUGH = ("SM_Railing", "SM_Bars", "SM_CellDoor")  # Guards see past these, and so does the player.


# --- Building blocks -------------------------------------------------------------------------------

def pieces(u0, u1, v0, v1, holes):
    """Splits a rectangle with rectangular holes into solid rectangles."""
    cuts = sorted({u0, u1} | {min(max(u, u0), u1) for h in holes for u in h[:2]})
    for a, b in zip(cuts, cuts[1:]):
        spans = sorted((max(h[2], v0), min(h[3], v1)) for h in holes if h[0] <= a and h[1] >= b)
        low = v0
        for s, e in spans:
            if s > low:
                yield a, b, low, s
            low = max(low, e)
        if low < v1:
            yield a, b, low, v1


def slab(label, x0, x1, y0, y1, z0, z1, material, holes=(), folder="Level"):
    """Floor, ceiling or roof. holes: (x0, x1, y0, y1)."""
    for a, b, c, d in pieces(x0, x1, y0, y1, holes):
        block(label, (a, c, z0), (b, d, z1), mat(material), folder)


def wall_x(label, y, x0, x1, z0, z1, material, openings=(), thick=20, folder="Level"):
    """Wall running along X, centred on y. openings: (x0, x1, z0, z1)."""
    for a, b, c, d in pieces(x0, x1, z0, z1, openings):
        block(label, (a, y - thick / 2, c), (b, y + thick / 2, d), mat(material), folder)


def wall_y(label, x, y0, y1, z0, z1, material, openings=(), thick=20, folder="Level"):
    """Wall running along Y, centred on x. openings: (y0, y1, z0, z1)."""
    for a, b, c, d in pieces(y0, y1, z0, z1, openings):
        block(label, (x - thick / 2, a, c), (x + thick / 2, b, d), mat(material), folder)


def panes(along, at, openings, folder="Level"):
    """Glowing window glass and a frame in wall openings."""
    for a, b, c, d in openings:
        for lo, hi, zl, zh, m, t in ((a, b, c, d, "M_Window", 2), (a, b, (c + d) / 2 - 3, (c + d) / 2 + 3, "M_Wood", 4), ((a + b) / 2 - 3, (a + b) / 2 + 3, c, d, "M_Wood", 4)):
            low, high = ((lo, at - t, zl), (hi, at + t, zh)) if along == "x" else ((at - t, lo, zl), (at + t, hi, zh))
            block("Window", low, high, mat(m), folder + "/Windows")


def prop(name, at, yaw=0, scale=1.0, folder="Props", label=None):
    actor = spawn(unreal.StaticMeshActor, label or name[3:], at, (0, yaw, 0), folder)
    part = actor.static_mesh_component
    part.set_static_mesh(unreal.load_asset(MESHES + name))
    if name in ("SM_Lantern", "SM_Candle"):
        part.set_cast_shadow(False)
    if name in SEE_THROUGH:
        part.set_collision_profile_name("BlockAll")  # Otherwise the mesh's own settings win when the level loads.
        part.set_collision_response_to_channel(unreal.CollisionChannel.ECC_VISIBILITY, unreal.CollisionResponseType.ECR_IGNORE)
    if scale != 1.0:
        actor.set_actor_scale3d(V(*(scale if isinstance(scale, tuple) else (scale,) * 3)))
    return actor


def light(at, power=14.0, radius=750.0, color=(1.0, 0.62, 0.28), shadows=True, folder="Lamps"):
    part = spawn(unreal.PointLight, "Light", at, folder=folder).point_light_component
    part.set_mobility(unreal.ComponentMobility.MOVABLE)
    part.set_intensity_units(unreal.LightUnits.CANDELAS)
    part.set_intensity(power)
    part.set_light_color(unreal.LinearColor(*color))
    part.set_attenuation_radius(radius)
    part.set_cast_shadows(shadows)
    return part


def ceiling_lantern(x, y, ceiling, power=14.0, radius=750.0):
    block("Chain", (x - 1.5, y - 1.5, ceiling - 70), (x + 1.5, y + 1.5, ceiling), mat("M_Iron"), "Lamps", solid=False).static_mesh_component.set_cast_shadow(False)
    prop("SM_Lantern", (x, y, ceiling - 110), folder="Lamps")
    light((x, y, ceiling - 125), power * 2.6, radius)
    light((x, y, ceiling - 170), power * 0.7, radius * 0.75, (1.0, 0.74, 0.48), shadows=False)


def railing(x0, y0, x1, y1, z):
    """Straight railing between two points along X or Y."""
    length = abs(x1 - x0) + abs(y1 - y0)
    yaw = 0 if x1 > x0 else 180 if x1 < x0 else 90 if y1 > y0 else -90
    count = max(1, round(length / 100))
    for i in range(count):
        t = i / count
        prop("SM_Railing", (x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, z), yaw, (length / count / 100, 1, 1), "Railings")


def stairs(x_top, x_bottom, y0, y1, z_top, z_bottom, steps, material):
    """Solid steps along X."""
    run = (x_bottom - x_top) / steps
    rise = (z_top - z_bottom) / steps
    for i in range(steps):
        a, b = x_top + run * i, x_top + run * (i + 1)
        block("Step", (min(a, b), y0, z_bottom), (max(a, b), y1, z_top - rise * i), mat(material), "Stairs")


def put(actor, **properties):
    for key, value in properties.items():
        actor.set_editor_property(key, value)
    return actor


def usable(mesh, at, prompt, effects=(), yaw=0, scale=1.0, **more):
    actor = spawn(unreal.NightveilUsable, prompt, at, (0, yaw, 0), "Interactive")
    put(actor, prompt=prompt, effects=list(effects), **more)
    actor.get_editor_property("mesh").set_static_mesh(unreal.load_asset(MESHES + mesh))
    actor.set_actor_scale3d(V(scale, scale, scale))
    return actor


def note(note_id, at, yaw=0, title="Read"):
    usable("SM_Note", at, title, yaw=yaw, scale=1.2, note_id=note_id, disappears=False)


def coins(at, amount, purse=False):
    usable("SM_Purse" if purse else "SM_Coins", at, "Take coins", ["+coins:%d" % amount], yaw=amount * 7, scale=1.2)


def door(at, yaw, mesh="SM_Door", label="Door", **more):
    """Opening is 120 wide: the door runs from its hinge along yaw."""
    actor = spawn(unreal.NightveilDoor, label, at, (0, yaw, 0), "Interactive")
    put(actor, **more)
    part = actor.get_editor_property("mesh")
    part.set_static_mesh(unreal.load_asset(MESHES + mesh))
    if mesh in SEE_THROUGH:
        part.set_collision_profile_name("BlockAll")  # Otherwise the mesh's own settings win when the level loads.
        part.set_collision_response_to_channel(unreal.CollisionChannel.ECC_VISIBILITY, unreal.CollisionResponseType.ECR_IGNORE)
    actor.set_actor_scale3d(V(1.2 if mesh == "SM_Door" else 1.0, 1, 1))
    return actor


def zone(label, low, high, yaw=0, **properties):
    center = [(a + b) / 2 for a, b in zip(low, high)]
    actor = spawn(unreal.NightveilZone, label, center, (0, yaw, 0), "Zones")
    size = [(b - a) / 100 for a, b in zip(low, high)]
    if abs(yaw) == 90:
        size[0], size[1] = size[1], size[0]
    actor.set_actor_scale3d(V(*size))
    return put(actor, **properties)


def checkpoint(label, x, y, floor, yaw, effects=()):
    zone("Checkpoint_" + label, (x - 150, y - 150, floor + 2), (x + 150, y + 150, floor + 202), yaw, checkpoint=True, enter_effects=list(effects))


def person(cls, label, at, yaw, patrol=(), **properties):
    """patrol: points as (x, y, floor) or (x, y, floor, action)."""
    actor = spawn(cls, label, (at[0], at[1], at[2] + 95), (0, yaw, 0), "People")
    inverse = actor.get_actor_transform().inverse()
    put(actor, patrol_points=[inverse.transform_location(V(p[0], p[1], p[2] + 95)) for p in patrol],
        patrol_actions=[p[3] if len(p) > 3 else "None" for p in patrol], **properties)
    return actor


def guard(label, at, yaw, patrol=(), **properties):
    return person(unreal.NightveilGuard, label, at, yaw, patrol, **properties)


def civilian(label, at, yaw, patrol=(), **properties):
    return person(unreal.NightveilCivilian, label, at, yaw, patrol, **properties)


def overheard(scene, at, cast, radius=1000.0):
    put(spawn(unreal.NightveilOverheard, "Scene_" + scene, at, folder="Story"), scene=scene, cast=cast, radius=radius)


def house(name, x0, x1, y0, y1, height, outside, inside, openings, floor="M_Planks", roof_holes=()):
    """A building you can walk into. openings: {"S": [...], "N": ..., "W": ..., "E": ...}; entries above z 60 get glass unless marked open."""
    folder = "Buildings/" + name
    for side in "SNWE":
        holes = [o[:4] for o in openings.get(side, ())]
        glass = [o[:4] for o in openings.get(side, ()) if o[2] > 60 and len(o) == 4]
        if side in "SN":
            y, inward = (y0 + 10, 1) if side == "S" else (y1 - 10, -1)
            wall_x(name, y, x0, x1, 0, height, outside, holes, folder=folder)
            wall_x(name + "_Lining", y + inward * 12, x0 + 20, x1 - 20, 0, height, inside, holes, 4, folder)
            panes("x", y, glass, folder)
        else:
            x, inward = (x0 + 10, 1) if side == "W" else (x1 - 10, -1)
            wall_y(name, x, y0 + 20, y1 - 20, 0, height, outside, holes, folder=folder)
            wall_y(name + "_Lining", x + inward * 12, y0 + 24, y1 - 24, 0, height, inside, holes, 4, folder)
            panes("y", x, glass, folder)
    slab(name + "_Floor", x0 + 20, x1 - 20, y0 + 20, y1 - 20, 0, 2, floor, folder=folder)
    slab(name + "_Roof", x0 - 25, x1 + 25, y0 - 25, y1 + 25, height, height + 20, "M_Roof", roof_holes, folder)
    for x in range(int(x0) + 150, int(x1) - 60, 260):
        block(name + "_Beam", (x, y0 + 24, height - 22), (x + 18, y1 - 24, height), mat("M_Timber"), folder, solid=False)


# --- Places ----------------------------------------------------------------------------------------

def ground():
    tunnel = (-2800, -2230, -1650, -1350)
    slab("Ground_Street", -3600, 2420, -1900, 1900, -20, 0, "M_Cobble", [tunnel], "Ground")
    slab("Ground_Garden", 2420, 6200, -1900, 1900, -20, 0, "M_Grass", [(3960, 4460, -850, -720)], "Ground")
    slab("Ground_Path", 2440, 3400, -150, 150, 0, 1, "M_Stone", folder="Ground")
    slab("Ground_SidePath", 4480, 5240, -1690, -1000, 0, 1, "M_Stone", [(4640, 5080, -1690, -1150)], "Ground")
    block("Quay", (-3640, -1900, -400), (-3600, 1900, 0), mat("M_Stone"), "Ground")
    block("Sea", (-12000, -9000, -130), (-3640, 9000, -70), mat("M_Water"), "Ground")
    for y in (-1910, 1910):
        wall_x("Boundary", y, -3640, 6200, 0, 900, "M_Brick", folder="Boundary")
    wall_y("Boundary", 6210, -1900, 1900, 0, 900, "M_Brick", folder="Boundary")
    for low, high in (((-4900, -1900, -70), (-4880, 1900, 2500)), ((-4880, -1920, -70), (-3640, -1900, 2500)), ((-4880, 1900, -70), (-3640, 1920, 2500))):
        edge = block("Invisible_Edge", low, high, mat("M_Stone"), "Boundary")
        edge.set_actor_hidden_in_game(True)
        edge.static_mesh_component.set_editor_property("hidden_in_game", True)
    # City skyline beyond the walls, and ships out at sea.
    for i, (x, y, w, h) in enumerate(((-2500, 2600, 900, 1500), (-1200, 2900, 700, 2100), (100, 2500, 1100, 1300), (1500, 2800, 800, 1900), (3200, 2700, 1200, 1400),
                                      (5200, 2900, 900, 2300), (-2000, -2700, 1000, 1700), (-500, -2900, 800, 2300), (900, -2600, 900, 1400), (2600, -2800, 1000, 1900),
                                      (4600, -2700, 1100, 1500), (7000, -1200, 900, 2000), (7200, 600, 1000, 1600))):
        block("Skyline", (x - w / 2, y - 250, 0), (x + w / 2, y + 250, h), mat("M_Brick" if i % 2 else "M_Stone"), "Skyline")
        block("Skyline_Spire", (x - 60, y - 60, h), (x + 60, y + 60, h + 500), mat("M_Roof"), "Skyline", "Cone", solid=False)
        for k in range(4):
            z = 700 + (k * 190 + i * 70) % int(h - 800)
            edge_y = y - 254 if y > 0 else y + 250
            block("Skyline_Window", (x - w * 0.4 + k * w * 0.2, edge_y, z), (x - w * 0.4 + k * w * 0.2 + 60, edge_y + 4, z + 100), mat("M_Window"), "Skyline", solid=False)


def docks():
    prop("SM_Boat", (-3760, 0, -82), 0, 1.15)
    block("Jetty", (-3700, -300, -20), (-3600, 300, 0), mat("M_Planks"), "Docks")
    building("Boathouse", -3400, -2450, 900, 1700, 400, mat("M_Brick"), 900)
    for x, y, z, yaw in ((-2950, -500, 0, 12), (-2840, -500, 0, 0), (-2890, -490, 100, 30), (-2500, 560, 0, 8), (-3400, 700, 0, 40), (-2380, -1000, 0, 0), (-3350, -1500, 0, 15)):
        prop("SM_Crate", (x, y, z), yaw)
    for x, y in ((-3050, -420), (-2390, 480), (-2310, 560), (-3470, 620), (-3000, -1750), (-2920, -1780)):
        prop("SM_Barrel", (x, y, 0))
    for x, y in ((-3500, -380), (-2900, 330), (-2350, -320), (-2900, -1250)):
        lamp(x, y)
    note("wanted", (-2890, -490, 201), 100, "Read the watch notice")
    note("tide", (-3400, 700, 101), 60, "Read the torn page")
    coins((-2500, 560, 101), 15)
    usable("SM_Bolts", (-2380, -1000, 101), "Take bolts", ["+bolts:4"])
    put(spawn(unreal.PlayerStart, "PlayerStart", (-3450, -60, 100), (0, 14, 0), "Gameplay"))
    civilian("Mara", (-3140, 40, 0), 190, display_name="Mara", dialogue_id="mara", voice_id="mara", story_role="mara", friendly=True, outfit="M_OutfitMara", hat="SM_FlatCap")
    zone("Boat", (-3880, -320, -120), (-3380, 320, 260), deliver_role="hask", deliver_fact="hask_delivered")


def tunnel():
    folder = "Tunnel"
    stairs(-2800, -2230, -1650, -1350, 0, LOWER, 19, "M_Stone")
    slab("Tunnel_Floor", -2820, 4920, -1670, -1330, LOWER - 20, LOWER, "M_Cobble", folder=folder)
    slab("Tunnel_Roof", -2230, 4920, -1670, -1330, -130, -20, "M_Stone", folder=folder)
    wall_x("Tunnel_Wall", -1660, -2820, 4920, LOWER, -20, "M_Stone", folder=folder)
    wall_x("Tunnel_Wall", -1340, -2820, 4920, LOWER, -20, "M_Stone", [(4600, 4900, LOWER, -130)], folder=folder)
    wall_y("Tunnel_End", 4910, -1650, -890, LOWER, -20, "M_Stone", folder=folder)
    wall_y("Tunnel_Side", 4590, -1330, -890, LOWER, -20, "M_Stone", folder=folder)
    slab("Passage_Floor", 4580, 4920, -1330, -880, LOWER - 20, LOWER, "M_Cobble", folder=folder)
    slab("Passage_Roof", 4580, 4920, -1330, -900, -130, -20, "M_Stone", folder=folder)
    # Bricked up long ago; the smugglers left a hole you have to duck through.
    wall_y("Tunnel_Blocked", 820, -1650, -1350, LOWER, -130, "M_Brick", [(-1570, -1430, LOWER, LOWER + 125)], 40, folder)
    for x in range(-1900, 4600, 650):
        for y in (-1650, -1350):
            block("Tunnel_Rib", (x, min(y, y + (15 if y < -1500 else -15)), LOWER), (x + 30, max(y, y + (15 if y < -1500 else -15)), -130), mat("M_Brick"), folder)
    for x in (-1700, -300, 1300, 2700, 4100):
        prop("SM_Lantern", (x, -1640, LOWER + 130), folder="Lamps")
        light((x, -1590, LOWER + 170), 16.0, 900.0, (0.9, 0.75, 0.35))
    light((4750, -1120, LOWER + 180), 12.0, 600.0)
    light((500, -1500, LOWER + 190), 6.0, 450.0, shadows=False)
    for x, y in ((-900, -1400), (-820, -1410), (2100, -1600), (3300, -1400)):
        prop("SM_Barrel", (x, y, LOWER))
    prop("SM_Crate", (1500, -1410, LOWER), 5)
    coins((1500, -1410, LOWER + 101), 20, True)
    usable("SM_ElixirMana", (2100, -1600, LOWER + 100), "Take mana elixir", ["+mana_elixirs:1"])
    railing(-2800, -1345, -2230, -1345, 0)
    prop("SM_Crate", (-2880, -1300, 0), 20)
    note("sewer", (-2880, -1300, 101), 0, "Read the smuggler's map")
    guard("Guard_Tunnel", (2600, -1500, LOWER), 180, ((1900, -1500, LOWER), (3700, -1500, LOWER)), display_name="Smuggler", outfit="M_OutfitSmuggler", hat="SM_FlatCap", carried_items=["+coins:20"], carried_label="20 coins")


def street():
    for x, y in ((-1700, 330), (-900, -330), (-100, 330), (700, -330), (1500, 330), (2150, -330)):
        lamp(x, y)
    for x, y, z, yaw in ((-700, -330, 0, 5), (-590, -335, 0, 0), (-650, -330, 100, 15), (300, 320, 0, 0), (1150, -320, 0, 10), (1800, 310, 0, 5), (-1950, -310, 0, 0),
                         # Climb to the tavern roof from the alley, and to the apothecary and warehouse roofs.
                         (-705, 700, 0, 0), (-705, 810, 0, 0), (-705, 810, 100, 0), (-705, 920, 0, 0), (-705, 920, 100, 0), (-705, 920, 200, 0),
                         (-905, -900, 0, 0), (-905, -1010, 0, 0), (-905, -1010, 100, 0), (-905, -1120, 0, 0), (-905, -1120, 100, 0), (-905, -1120, 200, 0),
                         (1060, -900, 0, 0), (1000, -1300, 0, 20)):
        prop("SM_Crate", (x, y, z), yaw)
    for x, y in ((-480, -320), (390, 330), (1260, -340), (-1250, 345), (2000, 345)):
        prop("SM_Barrel", (x, y, 0))
    # Market stall for cover in the middle of the street.
    for x in (500, 780):
        for y in (-20, 120):
            block("Stall_Post", (x - 4, y - 4, 0), (x + 4, y + 4, 230), mat("M_Wood"), "Props")
    block("Stall_Counter", (500, -20, 0), (780, 30, 95), mat("M_Planks"), "Props")
    block("Stall_Awning", (480, -50, 230), (800, 150, 238), mat("M_Ruby"), "Props")
    coins((640, 5, 96), 10)
    block("Roof_Plank", (-790, 1100, 440), (-490, 1180, 452), mat("M_Timber"), "Props")
    block("Roof_Plank", (-990, -800, 450), (-690, -720, 462), mat("M_Timber"), "Props")
    building("Distillery", 1300, 2300, 400, 1500, 700, mat("M_Brick"), 400)
    building("Townhouse", 1100, 2300, -1500, -400, 620, mat("M_Stone"), -400)
    for x, y, z in ((1500, 1200, 700), (2000, 700, 700), (1400, -1200, 620), (2000, -700, 620), (-1800, 1300, 450), (-1300, -1300, 420), (-400, -1300, 520)):
        block("Chimney", (x, y, z), (x + 110, y + 80, z + 170), mat("M_Brick"), "Props")
    note("roof", (1700, -900, 622), 0, "Read the roofer's bill")
    usable("SM_Bolts", (1800, -950, 621), "Take bolts", ["+bolts:4"])
    usable("SM_ElixirMana", (2080, 900, 701), "Take mana elixir", ["+mana_elixirs:1"])

    a = guard("Guard_Gossip_A", (-150, -230, 0), 90, voice_id="guard_a")
    b = guard("Guard_Gossip_B", (-150, -90, 0), -90, voice_id="guard_b")
    overheard("gossip_street", (-150, -160, 100), [a, b], 1100.0)
    guard("Guard_Street_West", (-900, 100, 0), 0, ((-600, 100, 0), (-1150, 150, 0)))  # Stays out of sight of the docks, where the player reads the intro.
    guard("Guard_Street_East", (900, 100, 0), 0, ((1600, 50, 0), (300, 200, 0)))
    guard("Guard_Rooftop", (1900, -600, 620), 180, ((1300, -600, 620), (2200, -1000, 620)), carried_items=["+bolts:3"], carried_label="3 bolts")
    checkpoint("Street", -1440, 200, 0, 0)


def tavern():
    house("Tavern", -2000, -800, 400, 1500, 430, "M_Brick", "M_Plaster", {
        "S": [(-1500, -1380, 0, 212), (-1850, -1700, 110, 260), (-1150, -1000, 110, 260)], "N": [(-1100, -980, 0, 212)], "W": [(800, 950, 120, 260)]})
    door((-1500, 410, 2), 0, label="Tavern_Door")
    door((-1100, 1490, 2), 0, label="Tavern_Back_Door")
    block("Bar", (-1780, 650, 0), (-1725, 1250, 105), mat("M_Timber"), "Tavern")
    for y in (750, 1000, 1150):
        prop("SM_Bottles", (-1752, y, 105), 90)
    for y in (700, 900, 1100):
        block("Shelf", (-1978, y, 150), (-1945, y + 150, 155), mat("M_Wood"), "Tavern")
        prop("SM_Bottles", (-1960, y + 75, 155), 90)
    for x, y in ((-1100, 1200), (-1150, 650), (-1450, 1250)):
        prop("SM_Table", (x, y, 2))
        prop("SM_Chair", (x - 45, y - 75, 2), 90)
        prop("SM_Chair", (x + 45, y + 75, 2), -90)
        prop("SM_Candle", (x + 20, y, 80))
    ceiling_lantern(-1500, 750, 430, 18)
    ceiling_lantern(-1150, 1000, 430, 14)
    coins((-1480, 1250, 80), 10)
    civilian("Odd", (-1860, 950, 0), 0, display_name="Odd", dialogue_id="odd", voice_id="odd", friendly=True, broad_build=True, outfit="M_OutfitOdd", hat="")
    civilian("Lord_Pell", (-1000, 1180, 0), 150, display_name="Lord Pell", dialogue_id="pell", voice_id="pell", broad_build=True, outfit="M_OutfitPell", hat="SM_TopHat",
             carried_items=["item_invitation", "knows_invitation", "+coins:20"], carried_label="Lord Pell's invitation")
    civilian("Patron_1", (-1290, 640, 0), 0, voice_id="guest", broad_build=True, outfit="M_OutfitTobias", hat="SM_FlatCap")
    civilian("Patron_2", (-1010, 660, 0), 180, voice_id="lady", outfit="M_OutfitSmuggler")
    zone("Tavern_Public", (-1990, 410, -10), (-810, 1490, 420), public=True)


def apothecary():
    house("Apothecary", -2000, -1000, -1500, -400, 400, "M_Stone", "M_Plaster", {
        "N": [(-1560, -1440, 0, 212), (-1900, -1750, 110, 260), (-1250, -1100, 110, 260)]})
    door((-1560, -410, 2), 0, label="Apothecary_Door")
    block("Counter", (-1750, -1080, 0), (-1250, -1030, 95), mat("M_Timber"), "Apothecary")
    prop("SM_Bottles", (-1650, -1055, 95))
    prop("SM_Candle", (-1300, -1055, 95))
    for x in (-1850, -1650, -1350, -1150):
        for z in (120, 170, 220):
            block("Shelf", (x - 70, -1478, z), (x + 70, -1446, z + 4), mat("M_Wood"), "Apothecary")
            prop("SM_Bottles", (x, -1462, z + 4))
    prop("SM_Bookcase", (-1955, -800, 2), -90)
    prop("SM_SideTable", (-1100, -650, 2))
    usable("SM_ElixirHealth", (-1100, -650, 80), "Take health elixir", ["+health_elixirs:1"])
    ceiling_lantern(-1500, -750, 400, 12)
    light((-1500, -1250, 220), 8.0, 500.0, (0.45, 0.9, 0.6))
    civilian("Mother_Quill", (-1500, -1150, 0), 90, display_name="Mother Quill", dialogue_id="quill", voice_id="quill", friendly=True, outfit="M_OutfitQuill", hat="SM_Bonnet")
    zone("Apothecary_Public", (-1990, -1490, -10), (-1010, -410, 390), public=True)


def warehouse():
    house("Warehouse", -700, 900, -1500, -400, 500, "M_Brick", "M_Brick", {
        "N": [(40, 160, 0, 212), (-500, -350, 260, 380), (500, 650, 260, 380)]}, "M_Planks", [(-50, 200, -1050, -850)])
    door((40, -410, 2), 0, label="Warehouse_Door")
    for x, y, z in ((20, -960, 0), (130, -960, 0), (75, -960, 100), (-500, -1350, 0), (-390, -1350, 0), (-500, -1350, 100), (-500, -700, 0), (-500, -590, 0), (-390, -700, 0),
                    (700, -600, 0), (700, -600, 100), (590, -600, 0), (350, -1250, 0)):
        prop("SM_Crate", (x, y, z), (x + y) % 9)
    for x, y in ((-200, -1400), (-130, -1420), (780, -1150), (790, -1060)):
        prop("SM_Barrel", (x, y, 0))
    prop("SM_Table", (600, -1380, 2))
    prop("SM_Candle", (660, -1400, 80))
    usable("SM_Lens", (560, -1380, 80), "Take Mother Quill's lens", ["item_lens"])
    usable("SM_Tidestone", (620, -1370, 80), "Take the tidestone", ["+tidestones:1", "knows_tidestones"], scale=1.3)
    light((620, -1340, 130), 3.0, 350.0, (0.2, 0.9, 1.0))
    coins((-500, -590, 101), 25, True)
    usable("SM_AmmoBox", (-500, -1350, 201), "Take bullets", ["+bullets:3"])
    ceiling_lantern(400, -1000, 480, 16, 900)
    ceiling_lantern(-400, -1000, 480, 10, 800)
    a = guard("Smuggler_1", (480, -1130, 0), 0, voice_id="guard_b", display_name="Smuggler", outfit="M_OutfitSmuggler", hat="SM_FlatCap")
    b = guard("Smuggler_2", (620, -1130, 0), 180, voice_id="guard_a", display_name="Smuggler", outfit="M_OutfitSmuggler", hat="", carried_items=["+bullets:2"], carried_label="2 bullets")
    guard("Smuggler_3", (-250, -800, 0), 180, ((-250, -1250, 0), (-250, -550, 0), (350, -550, 0)), display_name="Smuggler", outfit="M_OutfitSmuggler", hat="SM_FlatCap")
    overheard("gossip_smugglers", (550, -1130, 150), [a, b], 900.0)


def watchhouse():
    house("Watchhouse", -500, 1000, 400, 1500, 420, "M_Stone", "M_Plaster", {
        "S": [(-300, -180, 0, 212), (0, 150, 120, 260), (600, 750, 180, 280)], "N": [(150, 290, 95, 310, "open")]})
    door((-300, 410, 2), 0, label="Watchhouse_Door")
    wall_y("Watchhouse_Partition", 450, 420, 1480, 0, 420, "M_Stone", [(850, 970, 0, 212)], folder="Buildings/Watchhouse")
    door((450, 850, 2), 90, label="Cells_Door")
    # Two cells; Tobias is in the far one.
    for y in (1090, 720):
        for x in (700, 840):
            prop("SM_Bars", (x, y, 2), 0, (1.4, 1, 1.6), "Cells")
    for y0, y1 in ((1090, 1220), (1320, 1480), (420, 560), (660, 720)):
        prop("SM_Bars", (700, y0, 2), 90, ((y1 - y0) / 100, 1, 1.6), "Cells")
    for y0 in (1220, 560):
        block("Cell_Lintel", (696, y0, 214), (704, y0 + 100, 420), mat("M_Iron"), "Cells")
    door((700, 1220, 2), 90, "SM_CellDoor", "Tobias_Cell", requires_fact="key_cell", locked_prompt="Locked. Sergeant Holt has the key", open_effects=["tobias_freed"], people_can_open=False)
    door((700, 560, 2), 90, "SM_CellDoor", "Empty_Cell", people_can_open=False)
    for y in (1420, 480):
        block("Bunk", (760, y - 30, 40), (960, y + 30, 48), mat("M_Planks"), "Cells")
    coins((900, 480, 49), 12)
    civilian("Tobias", (775, 1150, 0), 180, display_name="Tobias", dialogue_id="tobias", voice_id="tobias", friendly=True, broad_build=True, outfit="M_OutfitTobias", hat="")

    prop("SM_Desk", (200, 700, 2), 180)
    prop("SM_Chair", (200, 780, 2), -90)
    prop("SM_Candle", (260, 700, 80))
    prop("SM_Bookcase", (-200, 1460, 2), 180)
    prop("SM_Table", (-380, 1150, 2), 90)
    usable("SM_Tidestone", (-380, 1150, 80), "Take the tidestone", ["+tidestones:1", "knows_tidestones"], scale=1.3)
    light((-380, 1150, 125), 3.0, 350.0, (0.2, 0.9, 1.0))
    usable("SM_AmmoBox", (-380, 1200, 80), "Take bullets", ["+bullets:4"])
    usable("SM_Bolts", (150, 690, 80), "Take bolts", ["+bolts:3"])
    prop("SM_Crate", (220, 1560, 0))
    ceiling_lantern(0, 900, 420, 16)
    ceiling_lantern(580, 1000, 420, 9, 650)
    guard("Sergeant_Holt", (50, 950, 0), 180, ((-240, 250, 0), (-240, 700, 0), (100, 1100, 0)), patrol_wait=6.0, story_role="holt", broad_build=True, outfit="M_OutfitSergeant", hat="SM_TallCap",
          carried_items=["key_cell", "key_side", "+coins:15"], carried_label="cell key and garden door key")
    guard("Guard_Cells", (580, 650, 0), 90, ((580, 1350, 0), (580, 600, 0)))


def grounds():
    wall = lambda f, *a, **k: f("Compound_Wall", *a, thick=40, folder="Grounds", **k)
    wall(wall_y, 2420, -1720, 1720, 0, 450, "M_Stone", openings=[(-130, 130, 0, 330)])
    wall(wall_x, 1700, 2440, 6000, 0, 450, "M_Stone")
    wall(wall_x, -1700, 2440, 6000, 0, 450, "M_Stone", openings=[(4500, 4620, 0, 210)])
    wall(wall_y, 6000, -1720, 1720, 0, 450, "M_Stone")
    door((4500, -1700, 0), 0, label="Garden_Door", requires_fact="key_side", locked_prompt="Locked. Sergeant Holt has the key", people_can_open=False)
    for y in (-190, 190):
        block("Gate_Pillar", (2370, y - 45, 0), (2470, y + 45, 480), mat("M_Stone"), "Grounds")
        prop("SM_Lantern", (2420, y, 480), 0, 2.0, "Lamps")
        light((2360, y * 1.3, 430), 40.0, 1000.0)
    for x, y, yaw in ((2750, -420, 0), (3050, -420, 0), (2750, 420, 0), (3050, 420, 0), (2700, 900, 90), (3100, 1100, 90), (2700, -900, 90), (3100, -1100, 90),
                      (3900, -1250, 0), (4250, -1450, 0), (5500, -1300, 0), (3900, 1300, 0), (4700, 1300, 0), (5300, 1400, 0)):
        low, high = ((x - 130, y - 30), (x + 130, y + 30)) if yaw == 0 else ((x - 30, y - 130), (x + 30, y + 130))
        block("Hedge", (low[0], low[1], 0), (high[0], high[1], 115), mat("M_Grass"), "Grounds")
    for y in (-650, 650):
        prop("SM_Statue", (2900, y, 0), 90 if y < 0 else -90, 1.2)
        light((2820, y * 0.85, 60), 10.0, 500.0)
    for x, y in ((4700, -1250), (3700, 1350), (5400, 1250), (5750, -600), (2650, -190), (2650, 190), (3100, -760), (3100, 760)):
        lamp(x, y)
    for y in (-150, 150):
        prop("SM_Lantern", (3385, y, 235), folder="Lamps")
        light((3350, y, 255), 22.0, 700.0)
    prop("SM_Barrel", (5300, -1060, 0))
    prop("SM_Crate", (5400, -1060, 0))
    coins((5400, -1060, 101), 15)

    civilian("Steward", (2330, 190, 0), 200, display_name="the steward", dialogue_id="steward", voice_id="steward", broad_build=True, outfit="M_OutfitSteward", hat="")
    guard("Guard_Gate_1", (2330, -250, 0), 180)
    guard("Guard_Gate_2", (2560, 260, 0), 180)
    guard("Guard_Garden_Front", (2950, 250, 0), 0, ((2950, 1300, 0), (3200, 0, 0), (2950, -1300, 0)))
    guard("Guard_Garden_Back", (5800, 0, 0), 90, ((5800, 1300, 0), (4200, 1200, 0), (5800, 1300, 0), (5800, -800, 0)))
    guard("Guard_Garden_South", (4900, -1150, 0), 180, ((3700, -1150, 0), (5500, -1150, 0)))
    checkpoint("Gate", 2100, 0, 0, 0)
    checkpoint("Garden", 4560, -1500, 0, 90)
    zone("Gate_Public", (1750, -400, -10), (2430, 400, 400), public=True)
    zone("Garden_Guests", (2430, -1690, -10), (3400, 1690, 400), guests_only=True)


def manor():
    F = "Manor"
    win = lambda spans, z: [(a, b, z + 110, z + 290) for a, b in spans]
    front = win([(-800, -650), (-400, -280), (280, 400), (650, 800)], 0) + win([(-800, -650), (-380, -260), (260, 380), (650, 800)], UPPER)
    side = win([(3700, 3850), (4100, 4250), (4700, 4850), (5300, 5450)], 0) + win([(3700, 3850), (4100, 4250), (4700, 4850), (5200, 5350)], UPPER)
    back = win([(-800, -650), (650, 800)], 0) + win([(-800, -650), (-100, 100), (650, 800)], UPPER)
    wall_y("Manor_Front", 3415, -1000, 1000, 0, 840, "M_Stone", front + [(-100, 100, 0, 212), (-60, 60, UPPER, UPPER + 212)], 30, F)
    wall_y("Manor_Back", 5585, -1000, 1000, 0, 840, "M_Stone", back, 30, F)
    wall_x("Manor_North", 985, 3430, 5570, 0, 840, "M_Stone", side, 30, F)
    wall_x("Manor_South", -985, 3430, 5570, 0, 840, "M_Stone", side + [(5100, 5220, 0, 212)], 30, F)
    panes("y", 3415, front, F)
    panes("y", 5585, back, F)
    panes("x", 985, side, F)
    panes("x", -985, side, F)

    # Wallpaper over the outer walls, one lining per room and floor.
    rooms = (("M_WallRed", 3432, 4490, 510, 968, 0), ("M_WallGreen", 4510, 5568, 210, 968, 0), ("M_Plaster", 3432, 4490, -968, -510, 0), ("M_Plaster", 4510, 5568, -968, -210, 0),
             ("M_WallRed", 3432, 4490, 510, 968, UPPER), ("M_WallGreen", 4510, 5568, 510, 968, UPPER), ("M_WallGreen", 3432, 4490, -968, -510, UPPER), ("M_WallRed", 4510, 5568, -968, -510, UPPER))
    for paper, x0, x1, y0, y1, z in rooms:
        top = z + (400 if z == 0 else 400)
        outer = [(968, side)] if y1 > 900 else [(-968, side + [(5100, 5220, 0, 212)])]
        for y, holes in outer:
            wall_x("Lining", y, x0, x1, z, top, paper, holes, 4, F)
        if x0 < 3500:
            wall_y("Lining", 3432, y0, y1, z, top, paper, front, 4, F)
        else:
            wall_y("Lining", 5568, y0, y1, z, top, paper, back, 4, F)

    # Inner walls.
    wall_x("Hall_North", 500, 3430, 4510, 0, 820, "M_WallRed", [(3900, 4020, 0, 212), (3900, 4020, UPPER, UPPER + 212)], folder=F)
    wall_x("Hall_South", -500, 3430, 4510, 0, 820, "M_WallRed", [(3480, 3600, 0, 212), (3900, 4020, UPPER, UPPER + 212)], folder=F)
    for s in (1, -1):
        wall_x("Corridor", 500 * s, 4510, 5570, UPPER, 820, "M_WallRed", [(4900, 5020, UPPER, UPPER + 212)], folder=F)
        wall_x("Stair_Wall", 200 * s, 4500, 5570, 0, 400, "M_WallRed", folder=F)
        wall_y("Upper_Divide", 4500, min(500 * s, 970 * s), max(500 * s, 970 * s), UPPER, 820, "M_WallGreen", folder=F)
    wall_y("Hall_East", 4500, -970, 970, 0, 400, "M_WallRed", [(-210, 210, 0, 400), (300, 420, 0, 212), (-420, -300, 0, 212), (700, 820, 0, 212), (-680, -560, 0, 212)], folder=F)

    stair_hole = (3960, 4460, -850, -720)
    slab("Hall_Floor", 3400, 4500, -500, 500, 0, 2, "M_Marble", folder=F)
    slab("Floor", 3430, 5570, 500, 970, 0, 2, "M_Carpet", folder=F)
    slab("Floor", 4500, 5570, 200, 500, 0, 2, "M_Carpet", folder=F)
    slab("Floor", 3430, 4500, -970, -500, 0, 2, "M_Cobble", [stair_hole], F)
    slab("Floor", 4500, 5570, -970, -200, 0, 2, "M_Planks", folder=F)
    slab("Upper_Floor", 3430, 5570, -970, 970, 400, UPPER, "M_Planks", [(3600, 4500, -350, 350), (4500, 5130, -190, 190)], F)
    slab("Runner", 3440, 3590, -480, 480, UPPER, UPPER + 1, "M_Carpet", folder=F)
    for s in (1, -1):
        slab("Runner", 4510, 5560, min(220 * s, 480 * s), max(220 * s, 480 * s), UPPER, UPPER + 1, "M_Carpet", folder=F)
    slab("Manor_Roof", 3375, 5625, -1025, 1025, 820, 840, "M_Roof", [(4700, 4900, -440, -260)], F)
    for x in (3600, 4400, 5200):
        for y in (-800, 800):
            block("Manor_Chimney", (x, y - 50, 840), (x + 120, y + 50, 1060), mat("M_Brick"), F)
    stairs(5130, 4500, -190, 190, UPPER, 0, 21, "M_Marble")
    slab("Balcony", 3200, 3400, -300, 300, 400, UPPER, "M_Stone", folder=F)
    railing(3205, -100, 3205, 300, UPPER)  # The near end has fallen away: the way in from the townhouse roof.
    railing(3205, -295, 3400, -295, UPPER)
    railing(3205, 295, 3400, 295, UPPER)
    for y in (-260, 260):
        block("Balcony_Pillar", (3215, y - 22, 0), (3259, y + 22, 400), mat("M_Linen"), F, "Cylinder")
    railing(3600, -350, 3600, 350, UPPER)
    for s in (1, -1):
        railing(3600, 350 * s, 4500, 350 * s, UPPER)
        railing(4500, 200 * s, 5130, 200 * s, UPPER)
        railing(4500, 200 * s, 4500, 350 * s, UPPER)

    # Doors.
    door((3415, -100, 2), 90, label="Front_Door_L").set_actor_scale3d(V(1, 1, 1))
    put(door((3415, 100, 2), -90, label="Front_Door_R"), open_angle=-95.0).set_actor_scale3d(V(1, 1, 1))
    door((3415, -60, UPPER), 90, label="Balcony_Door")
    door((5100, -985, 2), 0, label="Service_Door")
    for label, x, y, yaw, z in (("Drawing_Room_Door", 3900, 500, 0, 2), ("Kitchen_Door", 3480, -500, 0, 2), ("Library_Door", 4500, 300, 90, 2), ("Service_Hall_Door", 4500, -420, 90, 2),
                                ("Drawing_Library_Door", 4500, 700, 90, 2), ("Kitchen_Service_Door", 4500, -680, 90, 2), ("Trophy_Door", 3900, 500, 0, UPPER), ("Guest_Room_Door", 3900, -500, 0, UPPER),
                                ("Study_Door", 4900, 500, 0, UPPER), ("Bedroom_Door", 4900, -500, 0, UPPER)):
        door((x, y, z), yaw, label=label)

    # Cellar.
    slab("Cellar_Floor", 3880, 5020, -920, 20, LOWER - 20, LOWER, "M_Cobble", folder="Cellar")
    slab("Cellar_Ceiling", 3880, 5020, -900, 0, -24, -20, "M_Planks", [(3960, 4460, -850, -720)], "Cellar")
    wall_x("Cellar_Wall", 10, 3880, 5020, LOWER, -20, "M_Stone", folder="Cellar")
    wall_x("Cellar_Wall", -910, 3880, 5020, LOWER, -20, "M_Stone", [(4600, 4900, LOWER, -130)], folder="Cellar")
    wall_y("Cellar_Wall", 3890, -900, 0, LOWER, -20, "M_Stone", folder="Cellar")
    wall_y("Cellar_Wall", 5010, -900, 0, LOWER, -20, "M_Stone", folder="Cellar")
    stairs(3960, 4460, -850, -720, 0, LOWER, 19, "M_Stone")
    railing(3960, -712, 4460, -712, 2)
    for x in range(4000, 4950, 95):
        prop("SM_Barrel", (x, -50, LOWER), x)
    for x in (4100, 4400, 4700):
        prop("SM_Bookcase", (x, -420, LOWER), 180, (1, 1, 0.8), "Cellar")
        prop("SM_Bottles", (x, -400, LOWER + 176), folder="Cellar")
    ceiling_lantern(4300, -550, -20, 8, 800)
    ceiling_lantern(4750, -250, -20, 6, 700)
    coins((4950, -300, LOWER + 1), 25, True)
    usable("SM_ElixirHealth", (4096, -50, LOWER + 101), "Take health elixir", ["+health_elixirs:1"])


def manor_inside():
    # Great hall: the chandelier hangs over the spot where Hask gives his toast.
    chandelier = spawn(unreal.NightveilChandelier, "Chandelier", (4050, 0, 560), folder="Story")
    chandelier.get_editor_property("mesh").set_static_mesh(unreal.load_asset(MESHES + "SM_Chandelier"))
    put(chandelier, floor_height=4.0)
    block("Chandelier_Chain", (4046, -4, 700), (4054, 4, 820), mat("M_Iron"), "Manor", solid=False)
    light((4050, 0, 500), 110.0, 1400.0, (1.0, 0.7, 0.38))
    light((4050, 0, 250), 18.0, 800.0, (1.0, 0.74, 0.48), shadows=False)
    usable("SM_Winch", (3555, 180, UPPER), "Release the chandelier winch", ["chandelier_dropped"], yaw=180, sound="SFX_Clash", disappears=False)
    for x in (3700, 3850):
        prop("SM_Table", (x - 20 if x == 3700 else x + 10, -440, 2))
    prop("SM_Bottles", (3680, -440, 80))
    prop("SM_Candle", (3800, -440, 80))
    for x, y in ((3480, -440), (3480, 440), (4440, 440), (4440, -440)):
        prop("SM_Statue", (x, y, 2), -90 if y > 0 else 90, 0.9) if x > 4000 else prop("SM_SideTable", (x if y > 0 else 3680, y, 2)) if y > 0 else None
    lady = civilian("Lady_Ashgrove", (3760, -330, 0), 70, display_name="Lady Ashgrove", dialogue_id="lady", voice_id="lady", outfit="M_OutfitLady", hat="SM_Bonnet")
    civilian("Guest_1", (3800, 340, 0), -60, display_name="a guest", dialogue_id="guest", voice_id="guest", broad_build=True, outfit="M_OutfitGuest", hat="SM_TopHat")
    civilian("Guest_2", (3690, 260, 0), 30, voice_id="lady", outfit="M_OutfitPell")
    civilian("Guest_3", (4330, 350, 0), -120, voice_id="guest", broad_build=True, outfit="M_OutfitGuest", hat="", carried_items=["+coins:25"], carried_label="25 coins")
    a = guard("Guard_Hall_A", (4400, -420, 0), 90, voice_id="guard_b")
    b = guard("Guard_Hall_B", (4400, -260, 0), -90, voice_id="guard_a")
    overheard("gossip_hall", (4400, -340, 100), [a, b], 900.0)

    # Drawing room: the decanter.
    prop("SM_Table", (3800, 900, 2))
    usable("SM_Decanter", (3800, 890, 80), "Poison the wine", ["wine_poisoned"], requires_fact="item_poison", locked_prompt="Hask's private decanter. If only you had poison", sound="SFX_Drink", disappears=False)
    prop("SM_Candle", (3740, 910, 80))
    prop("SM_Chair", (4100, 800, 2), 200)
    prop("SM_Chair", (3600, 720, 2), 20)
    prop("SM_Bookcase", (4300, 950, 2), 180)
    prop("SM_Statue", (3500, 900, 2), -60, 0.9)
    ceiling_lantern(3950, 740, 400, 16)
    coins((3860, 910, 80), 15)

    # Library: Captain Wren.
    for x in (4700, 4900, 5100, 5300):
        prop("SM_Bookcase", (x, 235, 2), 0)
    for x in (4650, 5050, 5500):
        prop("SM_Bookcase", (x, 945, 2), 180)
    prop("SM_Desk", (5000, 600, 2))
    note("winch", (4980, 600, 81), 170, "Read the carpenter's letter")
    prop("SM_Candle", (5060, 610, 80))
    prop("SM_Chair", (5000, 680, 2), -90)
    ceiling_lantern(4750, 600, 400, 12)
    ceiling_lantern(5300, 600, 400, 14)
    civilian("Captain_Wren", (5260, 720, 0), 200, display_name="Captain Wren", dialogue_id="wren", voice_id="wren", story_role="wren", friendly=True, outfit="M_OutfitWren", hat="SM_TallCap")

    # Kitchen and service rooms.
    prop("SM_Table", (3700, -930, 2))
    prop("SM_Bottles", (3660, -930, 80))
    prop("SM_Table", (4250, -590, 2))
    note("schedule", (4230, -590, 81), 10, "Read the orders to the household")
    prop("SM_Barrel", (3480, -900, 2))
    prop("SM_Barrel", (3480, -820, 2))
    ceiling_lantern(3750, -700, 400, 14)
    prop("SM_Bookcase", (5540, -500, 2), 90)
    prop("SM_Crate", (4700, -260, 2), 4)
    prop("SM_Crate", (4810, -260, 2), 0)
    usable("SM_AmmoBox", (4700, -260, 103), "Take bullets", ["+bullets:2"])
    ceiling_lantern(5000, -600, 400, 12)
    civilian("Cook", (3800, -860, 0), -90, voice_id="lady", outfit="M_OutfitServant")
    guard("Guard_Service", (5350, -700, 0), 180, ((5350, -350, 0), (4700, -600, 0), (5160, -850, 0)))

    # Gallery and upstairs corridors.
    for y in (-420, 420):
        prop("SM_SideTable", (5510, y * 1.06, UPPER))
        prop("SM_Candle", (5510, y * 1.06, UPPER + 78))
        light((4250, y, UPPER + 150), 14.0, 600.0, shadows=False)
        ceiling_lantern(5250, y * 0.85, 820, 10, 700)
    coins((5490, 435, UPPER + 79), 10)
    guard("Guard_Upstairs", (4650, 350, UPPER), 0, ((5400, 350, UPPER), (5400, -350, UPPER), (4650, -350, UPPER), (5400, -350, UPPER), (5400, 350, UPPER), (4650, 350, UPPER)))
    guard("Guard_Gallery", (3520, -380, UPPER), 0, ((3520, 420, UPPER), (4300, 420, UPPER), (3520, 420, UPPER), (3520, -400, UPPER), (4300, -420, UPPER)), patrol_wait=4.0)

    # Study: desk, safe with the ledger.
    prop("SM_Desk", (5250, 820, UPPER))
    prop("SM_Chair", (5250, 890, UPPER), -90)
    prop("SM_Candle", (5320, 820, UPPER + 80))
    prop("SM_Book", (5220, 815, UPPER + 80), 15)
    usable("SM_Safe", (5490, 925, UPPER), "Open the safe and take the ledger", ["has_ledger", "+coins:60"], requires_fact="safe_code", locked_prompt="Locked safe. You need the code", disappears=False)
    for x in (4650, 4830):
        prop("SM_Bookcase", (x, 945, UPPER), 180)
    ceiling_lantern(5050, 740, 820, 14)
    usable("SM_ElixirMana", (5180, 830, UPPER + 80), "Take mana elixir", ["+mana_elixirs:1"])

    # Bedroom: diary with the safe code, and a tidestone.
    prop("SM_Bed", (5440, -780, UPPER), 180)
    prop("SM_SideTable", (5500, -640, UPPER))
    note("safe", (5490, -655, UPPER + 79), -80, "Read Hask's diary")
    usable("SM_Tidestone", (5515, -620, UPPER + 78), "Take the tidestone", ["+tidestones:1", "knows_tidestones"], scale=1.3)
    light((5480, -620, UPPER + 130), 3.0, 350.0, (0.2, 0.9, 1.0))
    prop("SM_Bookcase", (4700, -945, UPPER), 0)
    ceiling_lantern(5000, -740, 820, 10)
    coins((5000, -930, UPPER + 1), 20, True)

    # Trophy room and guest room.
    for x in (3650, 3850, 4050, 4250):
        prop("SM_Statue", (x, 890, UPPER), -90, 0.95)
    ceiling_lantern(3950, 720, 820, 9)
    coins((4440, 900, UPPER + 1), 30, True)
    usable("SM_ElixirHealth", (3470, 900, UPPER + 1), "Take health elixir", ["+health_elixirs:1"])
    prop("SM_Bed", (4340, -800, UPPER), 180)
    prop("SM_SideTable", (4440, -660, UPPER))
    coins((4440, -660, UPPER + 78), 15)
    ceiling_lantern(3900, -740, 820, 7)

    # The Magistrate: study, toast under the chandelier, wine alone, and round again.
    hask = civilian("Magistrate_Hask", (5150, 700, UPPER), 180, ((4050, 0, 0, "toast"), (3800, 780, 0, "wine"), (5150, 700, UPPER, "study")), patrol_wait=9.0, display_name="Magistrate Hask",
                    voice_id="hask", story_role="hask", knows_player=True, broad_build=True, outfit="M_OutfitHask", hat="", max_health=120.0)
    hask.set_editor_property("arrest_exit", hask.get_actor_transform().inverse().transform_location(V(2000, 0, 95)))

    inside = ["in_manor"]
    checkpoint("Cellar", 4750, -650, LOWER, 135, inside)
    checkpoint("Gallery", 3515, -180, UPPER, 0, inside)
    checkpoint("Service", 5160, -800, 0, 90, inside)
    zone("Hall_Guests", (3400, -500, -10), (4500, 500, 390), guests_only=True, enter_effects=inside)
    zone("Drawing_Room_Guests", (3430, 500, -10), (4500, 970, 390), guests_only=True, enter_effects=inside)
    zone("Library_Guests", (4500, 200, -10), (5570, 970, 390), guests_only=True, enter_effects=inside)
    zone("Upstairs", (3430, -970, UPPER - 10), (5570, 970, 820), enter_effects=inside)


def main():
    make_level.empty_map(MAP)
    for build in (ground, docks, tunnel, street, tavern, apothecary, warehouse, watchhouse, grounds, manor, manor_inside):
        build()
    spawn(unreal.NightveilMissionDirector, "Mission", (0, 0, 0), folder="Story")
    make_level.atmosphere()
    make_level.navigation((-3900, -1900, LOWER - 60), (6050, 1900, 1000))
    levels.save_current_level()
    unreal.log("NIGHTVEIL mission level saved with %d actors" % len(actors.get_all_level_actors()))


if __name__ == "__main__":
    main()

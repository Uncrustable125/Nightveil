"""Hats, furniture and things to take and use. Run inside the editor after make_looks.py (see build_content.ps1)."""
import math
import unreal
from make_assets import EAL, MATERIALS, MeshBuilder as M

SLOTS = ("Steel", "Brass", "Leather", "Wood", "Gold", "Iron", "Felt", "Ruby", "Paper", "Glass", "Wine", "Lamp", "Tidestone",
         "ElixirRed", "ElixirBlue", "Straw", "Linen", "Timber", "Planks", "Carpet")


def save(mesh, name, collision=None):
    """collision: None, "box" or "exact"."""
    used = [s for s in SLOTS if any(f[0] == s for f in mesh.faces)]
    unknown = {f[0] for f in mesh.faces} - set(used)
    if unknown:
        raise RuntimeError("%s uses unknown materials %s" % (name, unknown))
    mesh.save(name, {s: unreal.load_asset("%s/M_%s" % (MATERIALS, s)) for s in used})
    asset = unreal.load_asset("/Game/Nightveil/Meshes/" + name)
    tools = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    tools.remove_collisions(asset)
    if collision == "box":
        tools.add_simple_collisions(asset, unreal.ScriptCollisionShapeType.BOX)
    elif collision == "exact":
        asset.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    EAL.save_loaded_asset(asset, False)


def circle(count, radius, z, center=(0, 0), squash=1.0):
    return [(center[0] + math.cos(t) * radius, center[1] + math.sin(t) * radius * squash, z) for t in (2 * math.pi * i / count for i in range(count))]


def ball(m, slot, center, radius, squash=1.0, rings=6, sides=10):
    out = []
    for i in range(rings + 1):
        a = math.pi * max(0.04, min(0.96, i / rings))
        out.append(circle(sides, math.sin(a) * radius, center[2] - math.cos(a) * radius * squash, center))
    m.loft(slot, out)


def pistol_and_hats():
    m = M()  # Origin at the grip, barrel +X, up +Z.
    m.box("Wood", (-0.5, 0, -2), (3.4, 2.6, 9))
    m.box("Wood", (7, 0, 4), (17, 2.8, 3.2))
    m.tube("Steel", (0, 0, 6), (23, 0, 6), 1.5, 1.35)
    m.tube("Brass", (21, 0, 6), (23.6, 0, 6), 1.9, 1.9)
    m.box("Brass", (2, 0, 6), (6, 3.6, 3))
    m.tube("Steel", (-1, 0, 7), (-4, 0, 10), 0.7, 0.5, sides=6)
    m.box("Brass", (4.5, 0, 0), (0.6, 0.8, 4))
    save(m, "SM_Pistol")

    # Hats: origin near the top of the skull, +Y forward, +Z up.
    m = M()
    m.tube("Felt", (0, -1, -4), (0, -1, 3), 11, 11.5, sides=16)
    m.tube("Brass", (0, -1, -3), (0, -1, -1.5), 11.6, 11.6, sides=16)
    m.box("Leather", (0, 11, -4), (15, 9, 0.8))
    save(m, "SM_GuardCap")
    m = M()
    m.tube("Felt", (0, -1, -4), (0, -1, 17), 10.8, 11.8, sides=16)
    m.tube("Gold", (0, -1, -3), (0, -1, 0), 11.6, 11.7, sides=16)
    m.box("Gold", (0, 10.8, 8), (5, 1, 7))
    m.box("Leather", (0, 11, -4), (15, 9, 0.8))
    save(m, "SM_TallCap")
    m = M()
    m.tube("Felt", (0, -1, -4), (0, -1, -3), 18, 18, sides=20)
    m.tube("Felt", (0, -1, -4), (0, -1, 15), 10.8, 11.6, sides=20)
    m.tube("Ruby", (0, -1, -3), (0, -1, 0.5), 11.4, 11.4, sides=20)
    save(m, "SM_TopHat")
    m = M()
    m.tube("Straw", (0, -2, -2), (0, -2, -1), 20, 19, sides=20)
    ball(m, "Straw", (0, -2, -1), 11, 0.8)
    for x in (-6, 0, 6):
        ball(m, "Ruby", (x, 9 - abs(x) * 0.3, 1), 3.2)
    save(m, "SM_Bonnet")
    m = M()
    ball(m, "Leather", (0, -3, -2), 11.6, 0.75)
    m.tube("Leather", (0, -2, -5), (0, -2, -2), 11.4, 11.6, sides=14)
    save(m, "SM_FlatCap")


def building_parts():
    m = M()  # Chandelier: origin at the bottom, 3.4 m wide.
    for radius, z in ((170, 30), (100, 75)):
        ring = circle(24, radius, z)
        for a, b in zip(ring, ring[1:] + ring[:1]):
            m.tube("Gold", a, b, 5, sides=6)
        for x, y, _ in circle(8, radius, z):
            m.tube("Gold", (x, y, z), (0, 0, 130), 2.2, sides=5)
            m.tube("Linen", (x, y, z), (x, y, z + 22), 3, sides=6)
            ball(m, "Lamp", (x, y, z + 28), 5, 1.5, 4, 6)
            m.tube("Glass", (x, y, z - 4), (x, y, z - 24), 3, 0.3, sides=5)
    ball(m, "Gold", (0, 0, 20), 18)
    m.tube("Gold", (0, 0, 20), (0, 0, 150), 6, 4)
    save(m, "SM_Chandelier", "exact")

    m = M()  # Door: hinge at the origin, 100 x 6 x 210 along +X.
    m.box("Timber", (50, 0, 105), (100, 5, 210))
    for z in (30, 105, 180):
        m.box("Iron", (48, 0, z), (92, 6.4, 5))
    for y in (-5, 5):
        ball(m, "Brass", (90, y, 100), 3.2)
    save(m, "SM_Door", "box")
    for name, height, lock in (("SM_CellDoor", 210, True), ("SM_Bars", 260, False)):
        m = M()  # 100 wide along +X.
        for i in range(9):
            m.tube("Iron", (5 + i * 11.2, 0, 0), (5 + i * 11.2, 0, height), 1.8, sides=6)
        for z in (4, 100, height - 4):
            m.box("Iron", (50, 0, z), (100, 4, 7))
        if lock:
            m.box("Iron", (90, 0, 100), (14, 7, 16))
        save(m, name, "box")
    m = M()  # Railing: 100 long along +X, 95 high.
    m.box("Timber", (50, 0, 92), (100, 9, 6))
    m.box("Timber", (50, 0, 6), (100, 7, 6))
    for i in range(6):
        m.tube("Timber", (8 + i * 17, 0, 6), (8 + i * 17, 0, 92), 2.6, 2.2, sides=6)
    save(m, "SM_Railing", "box")

    m = M()  # Lantern: origin at the bottom.
    m.box("Iron", (0, 0, 1), (20, 20, 2))
    m.box("Lamp", (0, 0, 15), (13, 13, 25))
    for x in (-9, 9):
        for y in (-9, 9):
            m.box("Iron", (x, y, 15), (2, 2, 28))
    square = lambda s, z: [(-s, -s, z), (s, -s, z), (s, s, z), (-s, s, z)]
    m.loft("Iron", [square(13, 29), square(2, 40)])
    save(m, "SM_Lantern")
    m = M()
    m.tube("Brass", (0, 0, 0), (0, 0, 2), 6, 6)
    m.tube("Brass", (0, 0, 2), (0, 0, 18), 1.4, 2)
    m.tube("Linen", (0, 0, 18), (0, 0, 32), 2, 1.8)
    ball(m, "Lamp", (0, 0, 35), 2, 1.8, 4, 6)
    save(m, "SM_Candle")


def furniture():
    m = M()  # Rowing boat, bow +Y.
    rib = lambda y, w, low: [(-w, y, 60), (-w * 0.6, y, low), (w * 0.6, y, low), (w, y, 60)]
    ribs = [rib(-190, 50, 20), rib(-90, 72, 4), rib(60, 74, 2), rib(170, 46, 10), rib(230, 5, 40)]
    for a, b in zip(ribs, ribs[1:]):
        for i in range(3):
            m.poly("Timber", [a[i], b[i], b[i + 1], a[i + 1]])
            m.poly("Planks", [a[i + 1], b[i + 1], b[i], a[i]])
    m.poly("Timber", ribs[0])
    m.poly("Planks", list(reversed(ribs[0])))
    for y in (-120, 0, 110):
        m.box("Planks", (0, y, 36), (116, 26, 4))
    for side in (-1, 1):
        m.tube("Wood", (side * 20, -40, 44), (side * 150, 60, 66), 2.4)
        m.box("Wood", (side * 150, 60, 66), (30, 14, 3))
    save(m, "SM_Boat", "exact")

    m = M()
    m.loft("Planks", [circle(14, r, z) for z, r in ((0, 30), (25, 37), (50, 39), (75, 37), (100, 30))])
    for z in (14, 86):
        m.tube("Iron", (0, 0, z - 3), (0, 0, z + 3), 35.5, sides=14)
    save(m, "SM_Barrel", "box")
    m = M()  # 100 cm cube.
    m.box("Planks", (0, 0, 50), (94, 94, 94))
    for x in (-46, 46):
        for y in (-46, 46):
            m.box("Wood", (x, y, 50), (8, 8, 100))
    for z in (4, 96):
        for s in (-46, 46):
            m.box("Wood", (s, 0, z), (8, 94, 8))
            m.box("Wood", (0, s, z), (94, 8, 8))
    save(m, "SM_Crate", "box")

    for name, w, d, top in (("SM_Table", 170, 80, "Planks"), ("SM_SideTable", 70, 70, "Wood")):
        m = M()  # Top at 78 cm.
        m.box(top, (0, 0, 75), (w, d, 6))
        for x in (-1, 1):
            for y in (-1, 1):
                corner = (x * (w / 2 - 8), y * (d / 2 - 8))
                m.tube("Wood", corner + (0,), corner + (72,), 3, 4.5, sides=8)
        save(m, name, "box")
    m = M()  # Chair facing +X.
    m.box("Wood", (0, 0, 45), (44, 44, 5))
    m.box("Ruby", (2, 0, 49), (38, 38, 4))
    for x in (-19, 19):
        for y in (-19, 19):
            m.box("Wood", (x, y, 22), (4, 4, 44))
    m.box("Wood", (-20, 0, 78), (4, 44, 62))
    save(m, "SM_Chair", "box")
    m = M()  # Desk, top at 79 cm, drawers on +Y.
    m.box("Wood", (0, 0, 76), (180, 85, 6))
    m.box("Carpet", (0, 4, 79.3), (110, 55, 0.8))
    for x in (-65, 65):
        m.box("Wood", (x, 0, 37), (44, 78, 73))
        for z in (18, 42, 64):
            ball(m, "Brass", (x, 40, z), 2)
    save(m, "SM_Desk", "box")
    m = M()  # Four-poster bed, head at -X.
    m.box("Wood", (0, 0, 25), (210, 160, 30))
    m.box("Linen", (5, 0, 48), (190, 150, 18))
    m.box("Ruby", (30, 0, 58), (140, 154, 5))
    m.box("Linen", (-75, 0, 62), (40, 120, 12))
    m.box("Wood", (-104, 0, 75), (8, 160, 110))
    for x in (-100, 100):
        for y in (-76, 76):
            m.tube("Wood", (x, y, 0), (x, y, 220), 5, 4, sides=8)
    m.box("Ruby", (0, 0, 222), (212, 164, 8))
    save(m, "SM_Bed", "exact")
    m = M()  # Bookcase 160 wide, 220 high, front +Y.
    m.box("Wood", (0, -16, 110), (160, 3, 220))
    for x in (-79, 79):
        m.box("Wood", (x, 0, 110), (4, 34, 220))
    books = ("Ruby", "Leather", "Linen", "Felt", "Straw")
    k = 0
    for z in (4, 48, 92, 136, 180, 218):
        m.box("Wood", (0, 0, z), (156, 34, 4))
        x = -74.0
        while z < 200 and x < 70:
            w, h = 4 + (k * 7) % 5, 24 + (k * 5) % 10
            m.box(books[(k * 3 + k // 5) % 5], (x + w / 2, -2, z + 2 + h / 2), (w - 0.4, 22, h))
            x += w + (9 if k % 11 == 10 else 0)
            k += 1
    save(m, "SM_Bookcase", "box")
    m = M()  # Safe, door towards -Y.
    m.box("Iron", (0, 0, 40), (70, 60, 80))
    m.box("Steel", (0, -31, 40), (58, 3, 68))
    m.tube("Brass", (0, -32, 45), (0, -37, 45), 8, 7, sides=14)
    m.box("Brass", (20, -34, 45), (3, 4, 18))
    save(m, "SM_Safe", "box")
    m = M()  # Winch with lever.
    for y in (-24, 24):
        m.box("Timber", (0, y, 45), (30, 6, 90))
    m.tube("Wood", (0, -22, 65), (0, 22, 65), 14, 14)
    for y in range(-16, 18, 4):
        m.tube("Iron", (0, y - 1.5, 65), (0, y + 1.5, 65), 15.4, 15.4)
    m.tube("Iron", (0, 27, 65), (26, 27, 100), 2.4)
    ball(m, "Ruby", (26, 27, 102), 5)
    save(m, "SM_Winch", "box")
    m = M()
    m.box("Linen", (0, 0, 30), (60, 60, 60))
    m.box("Linen", (0, 0, 64), (70, 70, 8))
    m.tube("Linen", (0, 0, 68), (0, 0, 150), 24, 16)
    m.tube("Linen", (0, 0, 150), (0, 0, 190), 22, 15)
    ball(m, "Linen", (0, 0, 206), 12, 1.2)
    m.tube("Linen", (0, 18, 180), (30, 30, 220), 6, 4)
    save(m, "SM_Statue", "box")


def small_things():
    m = M()  # Decanter with two glasses.
    m.tube("Glass", (0, 0, 0), (0, 0, 12), 8, 9, sides=12)
    m.tube("Wine", (0, 0, 12), (0, 0, 16), 9, 5, sides=12)
    m.tube("Glass", (0, 0, 16), (0, 0, 26), 3, 3.4, sides=12)
    ball(m, "Glass", (0, 0, 29), 3.5)
    m.tube("Gold", (0, 0, 17), (0, 0, 18), 4, 4, sides=12)
    for x in (18, 27):
        m.tube("Glass", (x, 5, 0), (x, 5, 7), 0.8, 0.8, sides=6)
        m.tube("Wine", (x, 5, 7), (x, 5, 14), 1.5, 4, sides=8)
    save(m, "SM_Decanter")
    for name, liquid in (("SM_ElixirHealth", "ElixirRed"), ("SM_ElixirMana", "ElixirBlue"), ("SM_Poison", "Glass")):
        m = M()
        ball(m, liquid, (0, 0, 6), 6)
        m.tube("Glass", (0, 0, 10), (0, 0, 17), 2, 2.4, sides=8)
        m.tube("Wood", (0, 0, 17), (0, 0, 20), 1.8, 1.6, sides=8)
        save(m, name)
    m = M()
    for x, y, n in ((0, 0, 5), (6, 3, 3), (-4, 6, 4), (3, -6, 2)):
        for k in range(n):
            m.tube("Gold", (x + k * 0.4, y, k), (x + k * 0.4, y, k + 0.85), 3, 3, sides=10)
    save(m, "SM_Coins")
    m = M()
    ball(m, "Leather", (0, 0, 9), 10, 0.95)
    m.tube("Leather", (0, 0, 16), (0, 0, 22), 4, 7)
    m.tube("Gold", (0, 0, 16.5), (0, 0, 18), 4.6, 4.6)
    save(m, "SM_Purse")
    m = M()
    for y in (-4, -1.5, 1, 3.5):
        m.tube("Wood", (-14, y, 1.5), (12, y, 1.5), 0.6, sides=6)
        m.tube("Steel", (12, y, 1.5), (17, y, 1.5), 1.1, 0.1, sides=6)
    m.box("Leather", (-2, 0, 1.6), (4, 11, 3.6))
    save(m, "SM_Bolts")
    m = M()
    m.box("Wood", (0, 0, 4), (20, 13, 8))
    m.box("Brass", (0, 0, 8.6), (20.6, 13.6, 1.2))
    save(m, "SM_AmmoBox")
    m = M()
    m.loft("Tidestone", [circle(6, r, z) for z, r in ((0, 4), (6, 9), (16, 7), (26, 1.5))])
    save(m, "SM_Tidestone")
    m = M()
    m.tube("Gold", (0, -1.5, 24), (0, 1.5, 24), 10, 10, sides=18)
    m.tube("Glass", (0, -2, 24), (0, 2, 24), 8.3, 8.3, sides=18)
    m.tube("Wood", (0, 0, 0), (0, 0, 14), 2, 1.6)
    save(m, "SM_Lens")
    m = M()
    m.box("Paper", (0, 0, 0.3), (21, 29, 0.6))
    for i in range(7):
        m.box("Felt", (0, -10 + i * 3.2, 0.65), (15 - (i * 5) % 6, 0.6, 0.12))
    save(m, "SM_Note")
    m = M()
    m.box("Leather", (0, 0, 3), (20, 27, 6))
    m.box("Paper", (1, 0, 3), (19.5, 25.5, 4.6))
    m.box("Gold", (0, 0, 6.2), (10, 12, 0.3))
    save(m, "SM_Book")
    m = M()
    for i in range(6):
        x, y, slot = -30 + i * 12, (i * 5) % 7, "Glass" if i % 3 else "Wine"
        m.tube(slot, (x, y, 0), (x, y, 16), 3.6, 3.6, sides=8)
        m.tube(slot, (x, y, 16), (x, y, 25), 3.2, 1.2, sides=8)
    save(m, "SM_Bottles")


def main():
    pistol_and_hats()
    building_parts()
    furniture()
    small_things()


if __name__ == "__main__":
    main()

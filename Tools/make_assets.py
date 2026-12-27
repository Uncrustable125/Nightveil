"""Creates Nightveil's materials and simple weapon meshes. Run inside the editor (see build_content.ps1)."""
import math
import unreal

MATERIALS = "/Game/Nightveil/Materials"
MESHES = "/Game/Nightveil/Meshes"
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
PROP = unreal.MaterialProperty


def fresh(name, path, cls, factory):
    full = f"{path}/{name}"
    if EAL.does_asset_exist(full):
        return unreal.load_asset(full), False
    return TOOLS.create_asset(name, path, cls, factory), True


def constant(mat, value, prop, x=-400, y=0):
    if isinstance(value, tuple):
        node = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, x, y)
        node.set_editor_property("constant", unreal.LinearColor(*value, 1.0))
    else:
        node = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, x, y)
        node.set_editor_property("r", value)
    MEL.connect_material_property(node, "", prop)
    return node


def surface(name, color, roughness, metallic=0.0, emissive=None, skeletal=False):
    mat, new = fresh(name, MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    if not new:
        MEL.delete_all_material_expressions(mat)
    constant(mat, color, PROP.MP_BASE_COLOR, y=0)
    constant(mat, roughness, PROP.MP_ROUGHNESS, y=200)
    constant(mat, metallic, PROP.MP_METALLIC, y=300)
    if emissive:
        constant(mat, emissive, PROP.MP_EMISSIVE_COLOR, y=400)
    if skeletal:
        MEL.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat, False)
    return mat


def glow(name, color, strength, through_walls):
    """Translucent rim glow. through_walls ignores depth: that is all dark vision needs."""
    mat, new = fresh(name, MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    if not new:
        MEL.delete_all_material_expressions(mat)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", not through_walls)
    mat.set_editor_property("disable_depth_test", through_walls)
    constant(mat, tuple(c * strength for c in color), PROP.MP_EMISSIVE_COLOR)
    rim = MEL.create_material_expression(mat, unreal.MaterialExpressionFresnel, -700, 250)
    rim.set_editor_property("exponent", 1.6)
    rim.set_editor_property("base_reflect_fraction", 0.35)
    MEL.connect_material_property(rim, "", PROP.MP_OPACITY)
    MEL.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat, False)
    return mat


class MeshBuilder:
    """Collects flat-shaded polygons by material, then writes one static mesh."""

    def __init__(self):
        self.faces = []

    def poly(self, material, points):
        self.faces.append((material, points))

    def loft(self, material, rings):
        """Skins consecutive rings of points (same count, counter-clockwise seen from the far end) and caps both ends."""
        n = len(rings[0])
        for a, b in zip(rings, rings[1:]):
            for i in range(n):
                j = (i + 1) % n
                self.poly(material, [a[i], a[j], b[j], b[i]])
        self.poly(material, list(reversed(rings[0])))
        self.poly(material, rings[-1])

    def box(self, material, center, size):
        x, y, z = (s * 0.5 for s in size)
        ring = lambda h: [(center[0] + a, center[1] + b, center[2] + h) for a, b in ((-x, -y), (x, -y), (x, y), (-x, y))]
        self.loft(material, [ring(-z), ring(z)])

    def tube(self, material, start, end, radius, end_radius=None, sides=10):
        axis = [e - s for s, e in zip(start, end)]
        size = math.sqrt(sum(a * a for a in axis))
        d = [a / size for a in axis]
        ref = (0, 0, 1) if abs(d[2]) < 0.9 else (1, 0, 0)
        cross = lambda a, b: (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
        u = cross(ref, d)
        m = math.sqrt(sum(c * c for c in u))
        u = tuple(c / m for c in u)
        v = cross(d, u)

        def ring(c, r):
            return [tuple(c[k] + r * (math.cos(t) * u[k] + math.sin(t) * v[k]) for k in range(3))
                    for t in (2 * math.pi * i / sides for i in range(sides))]
        self.loft(material, [ring(start, radius), ring(end, radius if end_radius is None else end_radius)])

    def save(self, name, materials):
        mesh, _ = fresh(name, MESHES, unreal.StaticMesh, None)
        mesh.set_editor_property("static_materials", [
            unreal.StaticMaterial(material_interface=m, material_slot_name=slot) for slot, m in materials.items()])
        desc = unreal.StaticMesh.create_static_mesh_description(mesh)
        groups = {}
        for slot in materials:
            groups[slot] = desc.create_polygon_group()
            desc.set_polygon_group_material_slot_name(groups[slot], slot)
        for slot, points in self.faces:
            corners = []
            # Unreal is left-handed: reverse to keep faces pointing outwards.
            for i, p in enumerate(reversed(points)):
                vertex = desc.create_vertex()
                desc.set_vertex_position(vertex, unreal.Vector(*p))
                instance = desc.create_vertex_instance(vertex)
                desc.set_vertex_instance_uv(instance, unreal.Vector2D(i % 2, i // 2), 0)
                corners.append(instance)
            for i in range(1, len(corners) - 1):
                desc.create_triangle(groups[slot], [corners[0], corners[i], corners[i + 1]])
        mesh.build_from_static_mesh_descriptions([desc], False)
        EAL.save_loaded_asset(mesh, False)
        box = mesh.get_bounding_box()
        unreal.log("NIGHTVEIL mesh %s: %d faces, min %s max %s" % (name, len(self.faces), box.min, box.max))


def sword(name, reach, width, guard, materials):
    """Origin at the grip, blade up +Z, cutting edge +X."""
    m = MeshBuilder()
    m.tube("Grip", (0, 0, -7), (0, 0, 6), 1.5, 1.35)
    m.tube("Trim", (0, 0, -9), (0, 0, -7), 1.2, 1.9)
    m.box("Trim", (0, 0, 6.8), (guard, 3.2, 1.6))
    # Diamond cross-section, clipped to a point that leans towards the edge.
    ring = lambda z, w, t, lean=0.0: [(-w * 0.45 + lean, 0, z), (lean * 1.0, -t, z), (w * 0.55 + lean, 0, z), (lean * 1.0, t, z)]
    m.loft("Steel", [ring(7.6, width, 0.45), ring(reach * 0.8, width * 0.82, 0.35), ring(reach, 0.3, 0.05, width * 0.35)])
    m.save(name, materials)


def main():
    steel = surface("M_Steel", (0.62, 0.64, 0.68), 0.38, 0.45)
    brass = surface("M_Brass", (0.55, 0.36, 0.14), 0.4, 0.5)
    leather = surface("M_Leather", (0.055, 0.032, 0.02), 0.7)
    wood = surface("M_Wood", (0.16, 0.08, 0.04), 0.65)
    surface("M_Coat", (0.085, 0.09, 0.11), 0.7, skeletal=True)
    surface("M_Lamp", (1.0, 0.6, 0.25), 0.5, emissive=(18.0, 8.5, 2.6))
    surface("M_Window", (0.5, 0.3, 0.1), 0.3, emissive=(2.6, 1.25, 0.4))
    glow("M_DarkVision", (1.0, 0.22, 0.015), 1.6, True)
    marker = glow("M_Blink", (0.15, 0.45, 1.0), 6.0, False)

    metal = {"Steel": steel, "Trim": brass, "Grip": leather}
    sword("SM_Blade", 52, 3.4, 5.5, metal)
    sword("SM_GuardSword", 78, 3.8, 13, metal)

    bow = MeshBuilder()  # Origin at the grip, barrel +X, up +Z.
    bow.box("Wood", (0, 0, -1), (3.0, 2.6, 9))
    bow.box("Wood", (9, 0, 4.6), (27, 3.2, 3.0))
    bow.box("Trim", (9, 0, 6.4), (25, 1.0, 0.7))
    bow.box("Trim", (21, 0, 4.6), (2.2, 5.0, 3.8))
    for side in (-1, 1):
        bow.tube("Steel", (21, side * 1.5, 4.8), (18, side * 9, 4.8), 0.9, 0.7)
        bow.tube("Steel", (18, side * 9, 4.8), (12.5, side * 14, 4.8), 0.7, 0.45)
        bow.tube("Trim", (12.5, side * 14, 4.8), (2, 0, 7.0), 0.14, sides=5)
    bow.tube("Steel", (3, 0, 7.4), (24, 0, 7.4), 0.35, sides=6)
    bow.save("SM_Crossbow", {"Wood": wood, "Trim": brass, "Steel": steel})

    bolt = MeshBuilder()
    bolt.tube("Wood", (-16, 0, 0), (12, 0, 0), 0.45, sides=6)
    bolt.tube("Steel", (12, 0, 0), (17, 0, 0), 1.0, 0.05, sides=6)
    bolt.box("Trim", (-13, 0, 0), (5, 3.4, 0.2))
    bolt.box("Trim", (-13, 0, 0), (5, 0.2, 3.4))
    bolt.save("SM_Bolt", {"Wood": wood, "Trim": brass, "Steel": steel})

    ring = MeshBuilder()  # Blink destination: a flat ring with rising shards.
    sides = 24
    for i in range(sides):
        a, b = (2 * math.pi * k / sides for k in (i, i + 1))
        p = lambda t, r, z: (math.cos(t) * r, math.sin(t) * r, z)
        ring.poly("Glow", [p(a, 30, 1), p(a, 38, 1), p(b, 38, 1), p(b, 30, 1)])
    for i in range(6):
        t = 2 * math.pi * i / 6
        ring.tube("Glow", (math.cos(t) * 34, math.sin(t) * 34, 2), (math.cos(t) * 24, math.sin(t) * 24, 60), 1.6, 0.1, sides=4)
    ring.save("SM_BlinkMarker", {"Glow": marker})


if __name__ == "__main__":
    main()

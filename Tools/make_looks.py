"""Surface materials and outfits for the mission. Run inside the editor (see build_content.ps1).

Surfaces are small HLSL patterns driven by world position, so any block can use them without UVs.
Outfits paint one mannequin by body height: boots, trousers, belt, coat, skin, hair.
"""
import unreal
from make_assets import EAL, MEL, MATERIALS, PROP, constant, fresh, surface

# Each pattern returns height 0..1 at p (cm) and sets `shade`, which gives every brick or board its own tone.
HELPERS = """
struct Pattern {
    float hash(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
    float noise(float2 p) {
        float2 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f);
        return lerp(lerp(hash(i), hash(i + float2(1, 0)), f.x), lerp(hash(i + float2(0, 1)), hash(i + 1), f.x), f.y);
    }
    float edge(float2 f, float2 size, float gap) { float2 d = min(f, 1 - f) * size; return smoothstep(gap * 0.4, gap * 1.6, min(d.x, d.y)); }
    float height(float2 p, out float shade) {
        shade = 1;
        @PATTERN@
    }
};
Pattern pat;
float3 n = abs(N);
float2 p = n.z > 0.6 ? W.xy : (n.x > n.y ? W.yz : W.xz);
float3 T = n.z > 0.6 ? float3(1,0,0) : (n.x > n.y ? float3(0,1,0) : float3(1,0,0));
float3 B = n.z > 0.6 ? float3(0,1,0) : float3(0,0,1);
float shade, other;
float h = pat.height(p, shade);
float grime = lerp(0.72, 1.12, pat.noise(p * 0.011) * 0.6 + pat.noise(p * 0.05) * 0.4);
"""
COLOR = HELPERS + "return lerp(Gap, Base, h) * shade * grime;"
NORMAL = HELPERS + """
float e = 0.35;
float2 g = float2(pat.height(p + float2(e, 0), other) - h, pat.height(p + float2(0, e), other) - h) / e;
float fade = saturate(1.5 - length(fwidth(p)) * 0.9);
return normalize(N - (T * g.x + B * g.y) * Depth * fade);
"""


def brick(width, height, darkest, gap):
    return f"""
        float2 size = float2({width}, {height}); float2 c = p / size; c.x += 0.5 * fmod(abs(floor(c.y)), 2);
        shade = lerp({darkest}, 1.2, hash(floor(c))); return edge(frac(c), size, {gap}) * lerp(0.85, 1, noise(p * 0.5));"""


def boards(width, along_y):
    q = "p.xy" if along_y else "p.yx"
    return f"""
        float2 q = {q}; float2 size = float2({width}, 260); float2 c = q / size; c.y += hash(float2(floor(c.x), 3));
        shade = lerp(0.7, 1.15, hash(floor(c))) * lerp(0.8, 1.1, noise(float2(q.x * 0.9, q.y * 0.03)));
        return edge(frac(c), size, 1.0);"""


COBBLE = """
        float2 c = p / 17; float2 i = floor(c), f = frac(c); float a = 9, b = 9; float2 id = 0;
        for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
            float2 o = float2(x, y); float2 q = o + 0.25 + 0.5 * float2(hash(i + o), hash(i + o + 57)) - f; float d = length(q);
            if (d < a) { b = a; a = d; id = i + o; } else if (d < b) { b = d; } }
        shade = lerp(0.65, 1.2, hash(id)); return smoothstep(0.03, 0.3, b - a);"""
WALLPAPER = """
        float s = step(0.5, frac(p.x / 40)); float2 q = float2(frac(p.x / 20) - 0.5, frac(p.y / 40 + 0.5 * s) - 0.5);
        float leaf = smoothstep(0.30, 0.26, length(q * float2(1.0, 1.4)) + 0.06 * sin(atan2(q.y, q.x) * 6));
        shade = 1 + 0.12 * s; return leaf * 0.45 + 0.2 * s;"""
CHECKER = """
        float2 c = p / 60; float k = fmod(abs(floor(c.x) + floor(c.y)), 2);
        shade = 1 + 0.2 * noise(p * 0.07 + 5 * noise(p * 0.02)); return k * edge(frac(c), 60, 0.4);"""
CARPET = """
        float2 q = abs(frac(p / 90) - 0.5); float d = q.x + q.y;
        shade = lerp(0.85, 1.1, noise(p * 2)); return step(frac(d * 4), 0.35);"""
PLASTER = "shade = lerp(0.85, 1.1, noise(p * 0.2)); return lerp(0.5, 1, noise(p * 0.12) * 0.6 + noise(p * 0.9) * 0.4);"
LEAVES = "shade = lerp(0.5, 1.4, noise(p * 0.35)); return noise(p * 0.22) * 0.5 + noise(p * 0.8) * 0.5;"
SLATES = """
        float2 size = float2(26, 34); float2 c = p / size; c.x += 0.5 * fmod(abs(floor(c.y)), 2);
        shade = lerp(0.7, 1.2, hash(floor(c))); return edge(frac(c), size, 1.2) * lerp(1, 0.5, frac(c.y));"""

FLOAT3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3


def custom(mat, code, names, sources, y):
    node = MEL.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, y)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", FLOAT3)
    pins = []
    for name in names:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    node.set_editor_property("inputs", pins)
    for name, source in zip(names, sources):
        if not MEL.connect_material_expressions(source, "", node, name):
            raise RuntimeError("Could not connect " + name)
    return node


def value(mat, v, y):
    if isinstance(v, tuple):
        node = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -700, y)
        node.set_editor_property("constant", unreal.LinearColor(*v, 1.0))
    else:
        node = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -700, y)
        node.set_editor_property("r", v)
    return node


def begin(name):
    mat, new = fresh(name, MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    if not new:
        MEL.delete_all_material_expressions(mat)
    return mat


def finish(mat):
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat, False)


def patterned(name, pattern, base, gap, depth, roughness):
    mat = begin(name)
    mat.set_editor_property("tangent_space_normal", False)
    where = MEL.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -900, 0)
    normal = MEL.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -900, 150)
    code = lambda text: text.replace("@PATTERN@", pattern)
    color = custom(mat, code(COLOR), ["W", "N", "Base", "Gap"], [where, normal, value(mat, base, 300), value(mat, gap, 400)], 0)
    bump = custom(mat, code(NORMAL), ["W", "N", "Depth"], [where, normal, value(mat, depth, 500)], 300)
    MEL.connect_material_property(color, "", PROP.MP_BASE_COLOR)
    MEL.connect_material_property(bump, "", PROP.MP_NORMAL)
    constant(mat, roughness, PROP.MP_ROUGHNESS, y=700)
    finish(mat)


OUTFIT = """
float side = abs(P.x);
float3 c = Coat;
if (P.z < 92) c = Legs;
if (P.z < 42) c = Boots;
if (abs(P.z - 100) < 2.6 && side < 24) c = Trim;
if (P.z > 102 && P.z < 144 && side < 22 && P.y > 4 && abs(side - 2.2) < 0.7) c = Trim;
if (P.z > 138 && side < 9 && P.y > 2) c = Shirt;
if (P.z > 80 && P.z < 152 && side > WRIST) c = Skin;
if (P.z > NECK && side < 10.5) {
    c = Skin;
    if (P.y < 4 || P.z > HAIRLINE) c = Hair;
    if (P.y > 8 && abs(side - 3.1) < 1.15 && abs(P.z - EYES) < 0.75) c = float3(0.01, 0.01, 0.012);
}
return c;
"""


def outfit(name, coat, legs, trim, skin=(0.42, 0.24, 0.16), hair=(0.05, 0.03, 0.02), shirt=(0.5, 0.47, 0.4), broad=False):
    """broad matches the larger mannequin (bBroadBuild)."""
    mat = begin(name)
    MEL.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)
    rest = MEL.create_material_expression(mat, unreal.MaterialExpressionPreSkinnedPosition, -900, 0)
    carry = MEL.create_material_expression(mat, unreal.MaterialExpressionVertexInterpolator, -700, 0)
    if not MEL.connect_material_expressions(rest, "", carry, ""):
        raise RuntimeError("Could not connect the outfit position")
    parts = {"Coat": coat, "Legs": legs, "Boots": (0.025, 0.018, 0.014), "Trim": trim, "Skin": skin, "Hair": hair, "Shirt": shirt}
    code = OUTFIT
    for key, number in zip(("WRIST", "NECK", "HAIRLINE", "EYES"), (52.0, 153.0, 174.0, 168.0) if broad else (47.0, 150.0, 168.0, 162.0)):
        code = code.replace(key, str(number))
    node = custom(mat, code, ["P"] + list(parts), [carry] + [value(mat, v, 100 * i) for i, v in enumerate(parts.values())], 0)
    MEL.connect_material_property(node, "", PROP.MP_BASE_COLOR)
    constant(mat, 0.75, PROP.MP_ROUGHNESS, y=800)
    finish(mat)


def main():
    patterned("M_Brick", brick(24, 8, 0.6, 0.9), (0.19, 0.085, 0.055), (0.07, 0.065, 0.06), 1.6, 0.9)
    patterned("M_Stone", brick(62, 31, 0.8, 1.2), (0.22, 0.21, 0.195), (0.07, 0.068, 0.065), 1.8, 0.85)
    patterned("M_Cobble", COBBLE, (0.13, 0.13, 0.135), (0.03, 0.028, 0.025), 4.0, 0.5)
    patterned("M_Planks", boards(22, False), (0.17, 0.095, 0.05), (0.02, 0.012, 0.008), 0.8, 0.6)
    patterned("M_Timber", boards(18, True), (0.13, 0.075, 0.042), (0.015, 0.01, 0.007), 0.8, 0.7)
    patterned("M_Roof", SLATES, (0.06, 0.075, 0.09), (0.012, 0.014, 0.016), 2.0, 0.55)
    patterned("M_Plaster", PLASTER, (0.34, 0.30, 0.235), (0.27, 0.235, 0.18), 0.6, 0.9)
    patterned("M_WallGreen", WALLPAPER, (0.10, 0.19, 0.13), (0.035, 0.085, 0.06), 0.0, 0.7)
    patterned("M_WallRed", WALLPAPER, (0.28, 0.085, 0.06), (0.14, 0.03, 0.028), 0.0, 0.7)
    patterned("M_Marble", CHECKER, (0.50, 0.47, 0.42), (0.035, 0.035, 0.04), 0.1, 0.22)
    patterned("M_Carpet", CARPET, (0.32, 0.17, 0.05), (0.16, 0.018, 0.02), 0.2, 0.95)
    patterned("M_Grass", LEAVES, (0.06, 0.10, 0.03), (0.015, 0.03, 0.01), 2.5, 0.95)

    surface("M_Water", (0.006, 0.012, 0.016), 0.08)
    surface("M_Cloth", (0.20, 0.17, 0.13), 0.9, skeletal=True)
    surface("M_Paper", (0.62, 0.54, 0.38), 0.9)
    surface("M_Glass", (0.05, 0.16, 0.08), 0.08)
    surface("M_Wine", (0.18, 0.008, 0.02), 0.06)
    surface("M_ElixirRed", (0.4, 0.02, 0.02), 0.1, emissive=(0.8, 0.04, 0.03))
    surface("M_ElixirBlue", (0.02, 0.08, 0.4), 0.1, emissive=(0.04, 0.2, 1.1))
    surface("M_Tidestone", (0.05, 0.3, 0.35), 0.2, emissive=(0.3, 3.2, 3.8))
    surface("M_Gold", (0.83, 0.55, 0.16), 0.3, 0.7)
    surface("M_Iron", (0.07, 0.075, 0.08), 0.5, 0.4)
    surface("M_Felt", (0.018, 0.018, 0.022), 0.95)
    surface("M_Ruby", (0.35, 0.02, 0.03), 0.6)
    surface("M_Straw", (0.42, 0.30, 0.12), 0.9)
    surface("M_Linen", (0.55, 0.50, 0.42), 0.9)

    dark, gold, iron = (0.03, 0.03, 0.035), (0.6, 0.38, 0.1), (0.2, 0.2, 0.21)
    outfit("M_Uniform", (0.14, 0.02, 0.018), dark, gold)
    outfit("M_OutfitSergeant", (0.05, 0.06, 0.16), dark, gold, skin=(0.36, 0.2, 0.13), broad=True)
    outfit("M_OutfitSmuggler", (0.14, 0.10, 0.06), (0.05, 0.05, 0.045), iron, shirt=(0.2, 0.05, 0.04))
    outfit("M_OutfitHask", (0.085, 0.015, 0.10), (0.04, 0.02, 0.05), gold, hair=(0.45, 0.43, 0.40), broad=True)
    outfit("M_OutfitMara", (0.05, 0.11, 0.13), (0.05, 0.045, 0.04), iron, skin=(0.24, 0.13, 0.08), hair=(0.015, 0.01, 0.01))
    outfit("M_OutfitQuill", (0.10, 0.07, 0.13), (0.07, 0.05, 0.09), (0.1, 0.35, 0.3), hair=(0.6, 0.6, 0.58))
    outfit("M_OutfitOdd", (0.36, 0.32, 0.25), (0.09, 0.06, 0.04), (0.06, 0.04, 0.03), hair=(0.25, 0.09, 0.03), broad=True)
    outfit("M_OutfitPell", (0.025, 0.08, 0.05), (0.35, 0.31, 0.24), gold, hair=(0.3, 0.2, 0.08), broad=True)
    outfit("M_OutfitWren", (0.08, 0.10, 0.12), (0.30, 0.28, 0.24), (0.6, 0.6, 0.62), hair=(0.22, 0.08, 0.03))
    outfit("M_OutfitSteward", (0.025, 0.025, 0.03), (0.02, 0.02, 0.025), (0.55, 0.5, 0.4), skin=(0.2, 0.11, 0.07), broad=True)
    outfit("M_OutfitLady", (0.26, 0.05, 0.10), (0.22, 0.04, 0.08), gold, hair=(0.35, 0.2, 0.06))
    outfit("M_OutfitGuest", (0.09, 0.12, 0.22), (0.07, 0.07, 0.08), (0.5, 0.48, 0.42), broad=True)
    outfit("M_OutfitTobias", (0.30, 0.27, 0.20), (0.12, 0.10, 0.08), (0.08, 0.06, 0.04), skin=(0.24, 0.13, 0.08), hair=(0.015, 0.01, 0.01), broad=True)
    outfit("M_OutfitServant", (0.06, 0.06, 0.065), (0.05, 0.05, 0.055), (0.6, 0.58, 0.52), shirt=(0.6, 0.58, 0.52))
    unreal.log("NIGHTVEIL looks done")


if __name__ == "__main__":
    main()

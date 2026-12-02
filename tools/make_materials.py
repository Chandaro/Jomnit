"""Creates the project's materials (run inside Unreal):
  UnrealEditor-Cmd.exe MotoFallSim.uproject -run=pythonscript -script=tools/make_materials.py

/Game/Sim/M_Surface : Color x VertexColor with two-scale procedural grain (asphalt, concrete, grass,
                      paint, car paint...). Parameters: Color, Roughness, Metallic, Grain, GrainScale.
/Game/Sim/M_Building: facade colour with a window grid (from world position).
"""
import unreal

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
FOLDER = "/Game/Sim"


def new_material(name):
    path = f"{FOLDER}/{name}"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("two_sided", True)
    return mat


def node(mat, cls, x, y):
    return mel.create_material_expression(mat, cls, x, y)


def scalar(mat, name, value, x, y):
    n = node(mat, unreal.MaterialExpressionScalarParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", value)
    return n


def vector(mat, name, value, x, y):
    n = node(mat, unreal.MaterialExpressionVectorParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", unreal.LinearColor(*value))
    return n


def binop(mat, cls, a, b, x, y, a_out="", b_out=""):
    n = node(mat, cls, x, y)
    mel.connect_material_expressions(a, a_out, n, "A")
    mel.connect_material_expressions(b, b_out, n, "B")
    return n


def noise(mat, scale, x, y):
    n = node(mat, unreal.MaterialExpressionNoise, x, y)
    n.set_editor_property("scale", scale)
    n.set_editor_property("quality", 1)
    n.set_editor_property("levels", 4)
    n.set_editor_property("output_min", 0.0)
    n.set_editor_property("output_max", 1.0)
    n.set_editor_property("turbulence", True)
    return n


# ---------------------------------------------------------------- M_Surface
m = new_material("M_Surface")
color = vector(m, "Color", (0.5, 0.5, 0.5, 1), -1000, -200)
vcol = node(m, unreal.MaterialExpressionVertexColor, -1000, 0)
grain_amt = scalar(m, "Grain", 0.35, -1000, 200)
n_fine = noise(m, 0.05, -1000, 400)    # ~20 cm grain
n_coarse = noise(m, 0.004, -1000, 600) # ~2.5 m patches
mix = binop(m, unreal.MaterialExpressionMultiply, n_fine, n_coarse, -800, 500)
half = node(m, unreal.MaterialExpressionConstant, -800, 700); half.set_editor_property("r", 0.25)
centered = binop(m, unreal.MaterialExpressionSubtract, mix, half, -650, 500)
scaled = binop(m, unreal.MaterialExpressionMultiply, centered, grain_amt, -500, 400)
one = node(m, unreal.MaterialExpressionConstant, -500, 600); one.set_editor_property("r", 1.0)
factor = binop(m, unreal.MaterialExpressionAdd, one, scaled, -350, 450)
tinted = binop(m, unreal.MaterialExpressionMultiply, color, vcol, -650, -100)
base = binop(m, unreal.MaterialExpressionMultiply, tinted, factor, -200, 0)
mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
rough = scalar(m, "Roughness", 0.85, -400, 800)
rough_var = binop(m, unreal.MaterialExpressionMultiply, rough, factor, -200, 800)
mel.connect_material_property(rough_var, "", unreal.MaterialProperty.MP_ROUGHNESS)
metal = scalar(m, "Metallic", 0.0, -400, 1000)
mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
mel.recompile_material(m)
eal.save_asset(m.get_path_name())

# ---------------------------------------------------------------- M_Building
b = new_material("M_Building")
wall = vector(b, "Color", (0.6, 0.55, 0.5, 1), -1200, -300)
vcolb = node(b, unreal.MaterialExpressionVertexColor, -1200, -100)
wallc = binop(b, unreal.MaterialExpressionMultiply, wall, vcolb, -1000, -200)
glass = vector(b, "Glass", (0.12, 0.15, 0.19, 1), -1200, 100)
wp = node(b, unreal.MaterialExpressionWorldPosition, -1600, 400)
mask_z = node(b, unreal.MaterialExpressionComponentMask, -1400, 400)
mask_z.set_editor_property("r", False); mask_z.set_editor_property("g", False); mask_z.set_editor_property("b", True)
mel.connect_material_expressions(wp, "", mask_z, "")
mask_xy = node(b, unreal.MaterialExpressionComponentMask, -1400, 600)
mask_xy.set_editor_property("r", True); mask_xy.set_editor_property("g", True); mask_xy.set_editor_property("b", False)
mel.connect_material_expressions(wp, "", mask_xy, "")
dot_xy = node(b, unreal.MaterialExpressionDotProduct, -1200, 600)
ones2 = node(b, unreal.MaterialExpressionConstant2Vector, -1400, 750)
ones2.set_editor_property("r", 1.0); ones2.set_editor_property("g", 1.0)
mel.connect_material_expressions(mask_xy, "", dot_xy, "A")
mel.connect_material_expressions(ones2, "", dot_xy, "B")


def stripes(src, period_cm, duty, x, y):
    """saturate((sin(2*pi*v/period) - duty) * 8)"""
    k = node(b, unreal.MaterialExpressionConstant, x - 200, y + 100); k.set_editor_property("r", 1.0 / period_cm)
    scaled_v = binop(b, unreal.MaterialExpressionMultiply, src, k, x - 100, y)
    s = node(b, unreal.MaterialExpressionSine, x, y)
    s.set_editor_property("period", 1.0)
    mel.connect_material_expressions(scaled_v, "", s, "")
    d = node(b, unreal.MaterialExpressionConstant, x, y + 100); d.set_editor_property("r", duty)
    sub = binop(b, unreal.MaterialExpressionSubtract, s, d, x + 100, y)
    eight = node(b, unreal.MaterialExpressionConstant, x + 100, y + 100); eight.set_editor_property("r", 8.0)
    mul = binop(b, unreal.MaterialExpressionMultiply, sub, eight, x + 200, y)
    sat = node(b, unreal.MaterialExpressionSaturate, x + 300, y)
    mel.connect_material_expressions(mul, "", sat, "")
    return sat


win_v = stripes(mask_z, 330.0, 0.1, -1000, 400)   # floors every 3.3 m
win_h = stripes(dot_xy, 260.0, 0.0, -1000, 650)   # bays every 2.6 m
win = binop(b, unreal.MaterialExpressionMultiply, win_v, win_h, -500, 500)
lerp = node(b, unreal.MaterialExpressionLinearInterpolate, -300, 0)
mel.connect_material_expressions(wallc, "", lerp, "A")
mel.connect_material_expressions(glass, "", lerp, "B")
mel.connect_material_expressions(win, "", lerp, "Alpha")
mel.connect_material_property(lerp, "", unreal.MaterialProperty.MP_BASE_COLOR)
r_wall = node(b, unreal.MaterialExpressionConstant, -500, 800); r_wall.set_editor_property("r", 0.9)
r_glass = node(b, unreal.MaterialExpressionConstant, -500, 900); r_glass.set_editor_property("r", 0.08)
rl = node(b, unreal.MaterialExpressionLinearInterpolate, -300, 850)
mel.connect_material_expressions(r_wall, "", rl, "A")
mel.connect_material_expressions(r_glass, "", rl, "B")
mel.connect_material_expressions(win, "", rl, "Alpha")
mel.connect_material_property(rl, "", unreal.MaterialProperty.MP_ROUGHNESS)
mel.recompile_material(b)
eal.save_asset(b.get_path_name())

unreal.log("MotoFallSim materials created")

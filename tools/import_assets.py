"""Import the Poly Haven assets (assets_src/) into Unreal and build textured materials.
  UnrealEditor-Cmd.exe MotoFallSim.uproject -run=pythonscript -script=tools/import_assets.py

Creates under /Game/Assets: textures, the sky cubemap, the tree and barrier meshes (Nanite on),
/Game/Sim/M_Tex (textured PBR surface, UVs in metres) and /Game/Sim/M_BuildingTex.
"""
import os
import unreal

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets_src").replace("\\", "/")
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def import_files(files, dest):
    tasks = []
    for f in files:
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", f)
        t.set_editor_property("destination_path", dest)
        t.set_editor_property("automated", True)
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("save", True)
        tasks.append(t)
    tools.import_asset_tasks(tasks)
    out = []
    for t in tasks:
        out += list(t.get_editor_property("imported_object_paths"))
    return out


# ------------------------------------------------------------- textures
TEX = ["asphalt_02", "leafy_grass", "concrete_pavement", "beige_wall_001", "brick_wall_003"]
for tid in TEX:
    files = [f"{ROOT}/{tid}/{tid}_{k}.jpg" for k in ("diff", "nor", "rough")]
    paths = import_files(files, f"/Game/Assets/Tex/{tid}")
    for p in paths:
        tex = unreal.load_asset(p)
        if not isinstance(tex, unreal.Texture2D):
            continue
        name = tex.get_name()
        if name.endswith("_nor"):
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb", False)
            tex.set_editor_property("flip_green_channel", True)  # OpenGL -> DirectX normals
        elif name.endswith("_rough"):
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            tex.set_editor_property("srgb", False)
        eal.save_loaded_asset(tex)
    unreal.log(f"imported textures {tid}")

# ------------------------------------------------------------- sky
import_files([f"{ROOT}/kloofendal_48d_partly_cloudy_puresky/kloofendal_48d_partly_cloudy_puresky.hdr"], "/Game/Assets/Sky")
unreal.log("imported sky")

# ------------------------------------------------------------- models (Nanite)
sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
for mid in ["island_tree_01", "concrete_road_barrier"]:
    paths = import_files([f"{ROOT}/{mid}/{mid}_1k.gltf"], f"/Game/Assets/Models/{mid}")
    for p in eal.list_assets(f"/Game/Assets/Models/{mid}", recursive=True):
        a = unreal.load_asset(p)
        if isinstance(a, unreal.StaticMesh):
            ns = a.get_editor_property("nanite_settings")
            ns.set_editor_property("enabled", True)
            sms.set_nanite_settings(a, ns, apply_changes=True)
            eal.save_loaded_asset(a)
            unreal.log(f"static mesh {p} nanite on, bounds {a.get_bounds().box_extent}")
    unreal.log(f"imported model {mid}")


# ------------------------------------------------------------- materials
def new_material(name):
    path = f"/Game/Sim/{name}"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    m = tools.create_asset(name, "/Game/Sim", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("two_sided", True)
    return m


def node(m, cls, x, y):
    return mel.create_material_expression(m, cls, x, y)


def scalar(m, name, v, x, y):
    n = node(m, unreal.MaterialExpressionScalarParameter, x, y)
    n.set_editor_property("parameter_name", name); n.set_editor_property("default_value", v)
    return n


def vector(m, name, v, x, y):
    n = node(m, unreal.MaterialExpressionVectorParameter, x, y)
    n.set_editor_property("parameter_name", name); n.set_editor_property("default_value", unreal.LinearColor(*v))
    return n


def tex_param(m, name, default, x, y, uv, sampler):
    n = node(m, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("texture", unreal.load_asset(default))
    n.set_editor_property("sampler_type", sampler)
    mel.connect_material_expressions(uv, "", n, "UVs")
    return n


def binop(m, cls, a, b, x, y, ao="", bo=""):
    n = node(m, cls, x, y)
    mel.connect_material_expressions(a, ao, n, "A"); mel.connect_material_expressions(b, bo, n, "B")
    return n


def textured(m, base_x):
    """UV (metres) / TileSize -> diffuse, normal, roughness samplers."""
    tc = node(m, unreal.MaterialExpressionTextureCoordinate, base_x - 600, 0)
    tile = scalar(m, "TileSize", 3.0, base_x - 600, 150)
    uv = binop(m, unreal.MaterialExpressionDivide, tc, tile, base_x - 450, 50)
    d = tex_param(m, "Diffuse", "/Game/Assets/Tex/asphalt_02/asphalt_02_diff", base_x - 250, -200, uv, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    n = tex_param(m, "Normal", "/Game/Assets/Tex/asphalt_02/asphalt_02_nor", base_x - 250, 100, uv, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    r = tex_param(m, "Rough", "/Game/Assets/Tex/asphalt_02/asphalt_02_rough", base_x - 250, 400, uv, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    return d, n, r


# M_Tex: Tint x VertexColor x Diffuse; roughness x RoughMul (wet road -> low); normal strength
m = new_material("M_Tex")
d, n, r = textured(m, 0)
tint = vector(m, "Tint", (1, 1, 1, 1), -250, -400)
vc = node(m, unreal.MaterialExpressionVertexColor, -250, -550)
c1 = binop(m, unreal.MaterialExpressionMultiply, d, tint, 0, -300, "RGB", "")
c2 = binop(m, unreal.MaterialExpressionMultiply, c1, vc, 150, -300, "", "")
mel.connect_material_property(c2, "", unreal.MaterialProperty.MP_BASE_COLOR)
rmul = scalar(m, "RoughMul", 1.0, -250, 650)
r2 = binop(m, unreal.MaterialExpressionMultiply, r, rmul, 0, 450, "R", "")
mel.connect_material_property(r2, "", unreal.MaterialProperty.MP_ROUGHNESS)
nstr = scalar(m, "NormalStrength", 1.0, -250, 250)
flat = node(m, unreal.MaterialExpressionConstant3Vector, -100, 300); flat.set_editor_property("constant", unreal.LinearColor(0, 0, 1, 1))
nl = node(m, unreal.MaterialExpressionLinearInterpolate, 150, 150)
mel.connect_material_expressions(flat, "", nl, "A"); mel.connect_material_expressions(n, "RGB", nl, "B"); mel.connect_material_expressions(nstr, "", nl, "Alpha")
mel.connect_material_property(nl, "", unreal.MaterialProperty.MP_NORMAL)
mel.recompile_material(m); eal.save_asset(m.get_path_name())

# M_BuildingTex: textured wall with a window grid (world position), glass reflects the sky
b = new_material("M_BuildingTex")
d, n, r = textured(b, 0)
tint = vector(b, "Tint", (1, 1, 1, 1), -250, -400)
vc = node(b, unreal.MaterialExpressionVertexColor, -250, -550)
w1 = binop(b, unreal.MaterialExpressionMultiply, d, tint, 0, -300, "RGB", "")
wall = binop(b, unreal.MaterialExpressionMultiply, w1, vc, 150, -300)
glass = vector(b, "Glass", (0.10, 0.13, 0.17, 1), 150, -500)
wp = node(b, unreal.MaterialExpressionWorldPosition, -900, 700)
mz = node(b, unreal.MaterialExpressionComponentMask, -750, 700)
mz.set_editor_property("r", False); mz.set_editor_property("g", False); mz.set_editor_property("b", True)
mel.connect_material_expressions(wp, "", mz, "")
mxy = node(b, unreal.MaterialExpressionComponentMask, -750, 850)
mxy.set_editor_property("r", True); mxy.set_editor_property("g", True); mxy.set_editor_property("b", False)
mel.connect_material_expressions(wp, "", mxy, "")
dxy = node(b, unreal.MaterialExpressionDotProduct, -600, 850)
ones = node(b, unreal.MaterialExpressionConstant2Vector, -750, 1000)
ones.set_editor_property("r", 1.0); ones.set_editor_property("g", 1.0)
mel.connect_material_expressions(mxy, "", dxy, "A"); mel.connect_material_expressions(ones, "", dxy, "B")


def stripes(src, period, duty, x, y):
    k = node(b, unreal.MaterialExpressionConstant, x - 150, y + 100); k.set_editor_property("r", 1.0 / period)
    sv = binop(b, unreal.MaterialExpressionMultiply, src, k, x - 50, y)
    s = node(b, unreal.MaterialExpressionSine, x + 50, y); s.set_editor_property("period", 1.0)
    mel.connect_material_expressions(sv, "", s, "")
    dc = node(b, unreal.MaterialExpressionConstant, x + 50, y + 100); dc.set_editor_property("r", duty)
    sub = binop(b, unreal.MaterialExpressionSubtract, s, dc, x + 150, y)
    e = node(b, unreal.MaterialExpressionConstant, x + 150, y + 100); e.set_editor_property("r", 10.0)
    mul = binop(b, unreal.MaterialExpressionMultiply, sub, e, x + 250, y)
    sat = node(b, unreal.MaterialExpressionSaturate, x + 350, y)
    mel.connect_material_expressions(mul, "", sat, "")
    return sat


wv = stripes(mz, 330.0, 0.25, -500, 700)
wh = stripes(dxy, 260.0, 0.2, -500, 900)
win = binop(b, unreal.MaterialExpressionMultiply, wv, wh, 0, 800)
lerp = node(b, unreal.MaterialExpressionLinearInterpolate, 350, -300)
mel.connect_material_expressions(wall, "", lerp, "A"); mel.connect_material_expressions(glass, "", lerp, "B"); mel.connect_material_expressions(win, "", lerp, "Alpha")
mel.connect_material_property(lerp, "", unreal.MaterialProperty.MP_BASE_COLOR)
g_r = node(b, unreal.MaterialExpressionConstant, 150, 650); g_r.set_editor_property("r", 0.05)
rl = node(b, unreal.MaterialExpressionLinearInterpolate, 350, 450)
mel.connect_material_expressions(r, "R", rl, "A"); mel.connect_material_expressions(g_r, "", rl, "B"); mel.connect_material_expressions(win, "", rl, "Alpha")
mel.connect_material_property(rl, "", unreal.MaterialProperty.MP_ROUGHNESS)
mt = node(b, unreal.MaterialExpressionConstant, 150, 750); mt.set_editor_property("r", 0.0)
ml = node(b, unreal.MaterialExpressionLinearInterpolate, 350, 600)
g_m = node(b, unreal.MaterialExpressionConstant, 150, 850); g_m.set_editor_property("r", 0.6)
mel.connect_material_expressions(mt, "", ml, "A"); mel.connect_material_expressions(g_m, "", ml, "B"); mel.connect_material_expressions(win, "", ml, "Alpha")
mel.connect_material_property(ml, "", unreal.MaterialProperty.MP_METALLIC)
fl = node(b, unreal.MaterialExpressionConstant3Vector, 150, 150); fl.set_editor_property("constant", unreal.LinearColor(0, 0, 1, 1))
nl = node(b, unreal.MaterialExpressionLinearInterpolate, 350, 150)
mel.connect_material_expressions(n, "RGB", nl, "A"); mel.connect_material_expressions(fl, "", nl, "B"); mel.connect_material_expressions(win, "", nl, "Alpha")
mel.connect_material_property(nl, "", unreal.MaterialProperty.MP_NORMAL)
mel.recompile_material(b); eal.save_asset(b.get_path_name())

for p in eal.list_assets("/Game/Assets", recursive=True):
    unreal.log(f"ASSET {p}")
unreal.log("MotoFallSim assets imported")

# When run in the full editor (-ExecutePythonScript), close it when done.
try:
    unreal.SystemLibrary.quit_editor()
except Exception:
    pass

"""Leaf material for the scanned tree: masked (cut-out), two-sided, from the original Poly Haven maps.
Run: .\\tools\\ue_py.ps1 tools\\make_leaves.py"""
import os
import unreal

T = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets_src", "island_tree_01", "textures").replace("\\", "/")
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
DEST = "/Game/Assets/Tex/leaves"

tasks = []
for f in ("island_tree_01_leaves_diff_1k.jpg", "island_tree_01_leaves_alpha_1k.png", "island_tree_01_leaves_nor_gl_1k.jpg"):
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", f"{T}/{f}")
    t.set_editor_property("destination_path", DEST)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", True)
    tasks.append(t)
tools.import_asset_tasks(tasks)

diff = unreal.load_asset(f"{DEST}/island_tree_01_leaves_diff_1k")
alpha = unreal.load_asset(f"{DEST}/island_tree_01_leaves_alpha_1k")
nor = unreal.load_asset(f"{DEST}/island_tree_01_leaves_nor_gl_1k")
alpha.set_editor_property("srgb", False)
alpha.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
nor.set_editor_property("srgb", False)
nor.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
nor.set_editor_property("flip_green_channel", True)
for x in (alpha, nor):
    eal.save_loaded_asset(x)

path = "/Game/Sim/M_Leaves"
if eal.does_asset_exist(path):
    eal.delete_asset(path)
m = tools.create_asset("M_Leaves", "/Game/Sim", unreal.Material, unreal.MaterialFactoryNew())
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
m.set_editor_property("two_sided", True)
m.set_editor_property("opacity_mask_clip_value", 0.5)


def sampler(tex, x, y, st):
    n = mel.create_material_expression(m, unreal.MaterialExpressionTextureSample, x, y)
    n.set_editor_property("texture", tex)
    n.set_editor_property("sampler_type", st)
    return n


d = sampler(diff, -500, -200, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
a = sampler(alpha, -500, 100, unreal.MaterialSamplerType.SAMPLERTYPE_GRAYSCALE)
n = sampler(nor, -500, 400, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
mel.connect_material_property(d, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(a, "R", unreal.MaterialProperty.MP_OPACITY_MASK)
mel.connect_material_property(n, "RGB", unreal.MaterialProperty.MP_NORMAL)
r = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -200, 300)
r.set_editor_property("r", 0.7)
mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
m.set_editor_property("used_with_instanced_static_meshes", True)
mel.recompile_material(m)
eal.save_asset(path)
unreal.log(f"LEAVES ok diff={diff.blueprint_get_size_x()} alpha={alpha.blueprint_get_size_x()}")
unreal.SystemLibrary.quit_editor()

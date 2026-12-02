"""Put M_Leaves on the tree mesh and rebuild its Nanite data (it was built while the leaves were translucent,
which Nanite leaves out). Run: .\\tools\\ue_py.ps1 tools\\rebuild_tree.py"""
import unreal

eal = unreal.EditorAssetLibrary
sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
mesh = unreal.load_asset("/Game/Assets/Models/island_tree_01/island_tree_01_1k/StaticMeshes/island_tree_01_1k")
leaves = unreal.load_asset("/Game/Sim/M_Leaves")
slot = mesh.get_material_index("island_tree_01_leaves")
mesh.set_material(slot, leaves)
ns = mesh.get_editor_property("nanite_settings")
ns.set_editor_property("enabled", False)
sms.set_nanite_settings(mesh, ns, apply_changes=True)
ns.set_editor_property("enabled", True)
# keep foliage coverage when Nanite simplifies thin leaf cards (UE 5.7: shape_preservation)
opts = [m for m in dir(unreal.NaniteShapePreservation) if m.isupper()]
unreal.log(f"TREE shape options {opts}")
ns.set_editor_property("shape_preservation", getattr(unreal.NaniteShapePreservation, "PRESERVE_AREA"))
sms.set_nanite_settings(mesh, ns, apply_changes=True)
eal.save_loaded_asset(mesh)
unreal.log(f"TREE slot {slot} -> {mesh.get_material(slot).get_name()} blend={mesh.get_material(slot).get_blend_mode()} nanite={mesh.get_editor_property('nanite_settings').get_editor_property('enabled')} shape={mesh.get_editor_property('nanite_settings').get_editor_property('shape_preservation')} tris={mesh.get_num_triangles(0)}")
unreal.SystemLibrary.quit_editor()

"""Make the scanned tree's leaves render with Nanite: switch the leaf material from the glTF
'Blend' (translucent) parent to the glTF 'Mask' (cut-out) two-sided parent.
Run in the editor: UnrealEditor.exe MotoFallSim.uproject -ExecutePythonScript=tools/fix_tree.py"""
import unreal

eal = unreal.EditorAssetLibrary
for p in eal.list_assets("/Game/Assets/Models/island_tree_01", recursive=True):
    a = unreal.load_asset(p)
    if not isinstance(a, unreal.MaterialInstanceConstant) or "leaves" not in a.get_name():
        continue
    parent = a.get_editor_property("parent")
    ppath = parent.get_path_name()
    unreal.log(f"TREEMAT leaves parent {ppath}")
    folder = ppath.rsplit("/", 1)[0]
    cand = [n for n in eal.list_assets(folder, recursive=False) if "MI_Default_Mask_DS" in n]
    unreal.log(f"TREEMAT candidates {cand}")
    if cand:
        mask_parent = unreal.load_asset(cand[0].split(".")[0])
        unreal.MaterialEditingLibrary.set_material_instance_parent(a, mask_parent)
        o = a.get_editor_property("base_property_overrides")
        o.set_editor_property("override_blend_mode", False)
        a.set_editor_property("base_property_overrides", o)
        unreal.MaterialEditingLibrary.update_material_instance(a)
        eal.save_loaded_asset(a)
        unreal.log(f"TREEMAT reparented to {cand[0]}")
        for name in unreal.MaterialEditingLibrary.get_texture_parameter_names(a):
            unreal.log(f"TREEMAT tex param {name} = {unreal.MaterialEditingLibrary.get_material_instance_texture_parameter_value(a, name)}")
unreal.SystemLibrary.quit_editor()

"""Compact report on the tree asset. Run: .\\tools\\ue_py.ps1 tools\\diag_tree.py"""
import unreal

mel = unreal.MaterialEditingLibrary
mesh = unreal.load_asset("/Game/Assets/Models/island_tree_01/island_tree_01_1k/StaticMeshes/island_tree_01_1k")
unreal.log(f"DIAG nanite={mesh.get_editor_property('nanite_settings').get_editor_property('enabled')} lods={mesh.get_num_lods()} sections={mesh.get_num_sections(0)}")
for i, sm in enumerate(mesh.get_editor_property("static_materials")):
    mi = sm.get_editor_property("material_interface")
    unreal.log(f"DIAG slot{i} {sm.get_editor_property('material_slot_name')} -> {mi.get_name() if mi else None} blend={mi.get_blend_mode() if mi else None}")
    if isinstance(mi, unreal.MaterialInstanceConstant):
        unreal.log(f"DIAG   parent={mi.get_editor_property('parent').get_name()}")
        for n in mel.get_scalar_parameter_names(mi):
            if any(k in str(n) for k in ("Alpha", "Opacity", "Cutoff", "Mask")):
                unreal.log(f"DIAG   {n}={mel.get_material_instance_scalar_parameter_value(mi, n):.3f}")
        for n in mel.get_vector_parameter_names(mi):
            if "BaseColor" in str(n):
                v = mel.get_material_instance_vector_parameter_value(mi, n)
                unreal.log(f"DIAG   {n}=({v.r:.2f},{v.g:.2f},{v.b:.2f},{v.a:.2f})")
tex = unreal.load_asset("/Game/Assets/Models/island_tree_01/island_tree_01_1k/Textures/island_tree_01_leaves_diff-island_tree_01_leaves_alpha")
unreal.log(f"DIAG leaf texture {tex.blueprint_get_size_x()}x{tex.blueprint_get_size_y()} compression={tex.get_editor_property('compression_settings')} alpha_kept={not tex.get_editor_property('compression_no_alpha')}")
unreal.SystemLibrary.quit_editor()

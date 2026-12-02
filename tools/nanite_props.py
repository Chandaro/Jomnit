import unreal
mesh = unreal.load_asset("/Game/Assets/Models/island_tree_01/island_tree_01_1k/StaticMeshes/island_tree_01_1k")
ns = mesh.get_editor_property("nanite_settings")
names = [n for n in dir(ns) if not n.startswith("_") and n not in ("cast", "copy", "assign", "static_struct", "export_text", "import_text", "to_tuple", "get_editor_property", "set_editor_property", "set_editor_properties", "get_editor_property_names")]
unreal.log("NANITE " + " ".join(names))
for n in names:
    try:
        unreal.log(f"NANITE {n}={ns.get_editor_property(n)}")
    except Exception:
        pass
unreal.SystemLibrary.quit_editor()

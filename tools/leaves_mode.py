"""Switch M_Leaves between OPAQUE (test) and MASKED. Mode from the file tools/leaves_mode.txt."""
import os
import unreal
mode = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "leaves_mode.txt")).read().strip()
m = unreal.load_asset("/Game/Sim/M_Leaves")
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE if mode == "opaque" else unreal.BlendMode.BLEND_MASKED)
unreal.MaterialEditingLibrary.recompile_material(m)
unreal.EditorAssetLibrary.save_asset("/Game/Sim/M_Leaves")
unreal.log(f"LEAVESMODE {m.get_editor_property('blend_mode')}")
unreal.SystemLibrary.quit_editor()

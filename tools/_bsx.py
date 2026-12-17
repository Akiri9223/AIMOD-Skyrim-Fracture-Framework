import sys
sys.path.insert(0, r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly")
from pyn import pynifly as pyn
nif = pyn.NifFile(r"A:\Skyrim Mods\mods\Test Objects\meshes\Test Objects\Test Objects.nif")
root = nif.rootNode
b = root.get_extra_data("BSXFlags")
print("BSXFlags object:", type(b).__name__ if b else None)
if b is not None:
    for attr in ("value", "integer", "intvalue", "flags"):
        v = getattr(b, attr, None)
        if v is not None:
            print(f"  {attr} = {v} ({hex(v)})" if isinstance(v, int) else f"  {attr} = {v}")

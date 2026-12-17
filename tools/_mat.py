import sys
sys.path.insert(0, r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly")
from pyn.pynifly import SkyrimHavokMaterial
print("3741512247 ->", SkyrimHavokMaterial(3741512247).name if 3741512247 in [m.value for m in SkyrimHavokMaterial] else "NOT IN ENUM")
vals = {m.value: m.name for m in SkyrimHavokMaterial}
print("total:", len(vals))
for v, n in list(vals.items()):
    if "STONE" in n or v in (0, 3741512247):
        print(f"  {v:>12} = {n}")

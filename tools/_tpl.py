import sys, struct
sys.path.insert(0, r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly")
from pyn import bhk_autopack as ap
t = ap._DYN_INERTIA_TEMPLATE
print("dyn_inertia template len:", len(t))
print(t.hex(" "))
print("floats:")
for i in range(0, len(t), 4):
    v = struct.unpack_from("<f", t, i)[0]
    print(f"  +0x{i:02X} = {v:.6g}")

import sys
sys.path.insert(0, r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly")
from pyn import pynifly as pyn

def shape(path):
    nif = pyn.NifFile(path)
    for name, n in nif.nodes.items():
        c = n.collision_object
        if c is not None:
            return nif, name, c.body.shape
    return nif, None, None

for tag, path in (("没问题", r"C:\Users\Chipachipy\Desktop\没问题.nif"), ("有问题", r"C:\Users\Chipachipy\Desktop\有问题.nif")):
    nif, name, s = shape(path)
    print(f"=== {tag} / {name} / {type(s).__name__} ===")
    print("  attrs:", [a for a in dir(s) if not a.startswith("_") and not callable(getattr(s, a, None))])
    p = s.properties
    print("  props:", {k: getattr(p, k) for k in dir(p) if not k.startswith("_") and isinstance(getattr(p, k, None), (int, float))})
    for a in ("normals", "verts", "vertices"):
        if hasattr(s, a):
            v = getattr(s, a)
            print(f"  {a}: n={len(v)}")
            for row in v[:10]:
                print("     ", tuple(round(float(x), 4) for x in row))

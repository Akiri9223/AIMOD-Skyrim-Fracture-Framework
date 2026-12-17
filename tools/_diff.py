import sys
sys.path.insert(0, r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly")
from pyn import pynifly as pyn

def body(path):
    nif = pyn.NifFile(path)
    for name, n in nif.nodes.items():
        c = n.collision_object
        if c is not None:
            return nif, n, c, c.body
    return nif, None, None, None

g = body(r"C:\Users\Chipachipy\Desktop\没问题.nif")
b = body(r"C:\Users\Chipachipy\Desktop\有问题.nif")

def props(bd):
    p = bd.properties
    d = {}
    for k in dir(p):
        if k.startswith("_") or k in ("logger", "nifly", "extract", "extract_field", "load", "copy", "copyto", "compare", "bufSize", "bufType"):
            continue
        try:
            v = getattr(p, k)
        except Exception:
            continue
        if callable(v):
            continue
        d[k] = v
    return d

pg, pb = props(g[3]), props(b[3])
print("=== 刚体字段差异 ===")
for k in sorted(set(pg) | set(pb)):
    vg, vb = pg.get(k), pb.get(k)
    if vg != vb:
        print(f"  {k:<32} 没问题={vg!r}   有问题={vb!r}")

def shape_info(bd):
    s = bd.shape
    sp = s.properties
    out = {"type": type(s).__name__}
    for k in dir(sp):
        if k.startswith("_") or callable(getattr(sp, k, None)) or k in ("logger", "nifly"):
            continue
        try:
            v = getattr(sp, k)
        except Exception:
            continue
        if k.startswith(("num", "radius", "length", "dimensions")):
            out[k] = v
    # 尝试取顶点
    for attr in ("verts", "vertices", "verts_data", "vertex_data", "points"):
        if hasattr(s, attr):
            try:
                v = getattr(s, attr)
                out["n_" + attr] = len(v)
                out[attr] = v[:8] if hasattr(v, "__getitem__") else v
            except Exception as e:
                out["n_" + attr] = f"<{e}>"
    return out

print()
print("=== 形状（没问题）===")
print(shape_info(g[3]))
print("=== 形状（有问题）===")
print(shape_info(b[3]))

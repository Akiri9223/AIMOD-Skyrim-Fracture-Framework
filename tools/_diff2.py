import sys
sys.path.insert(0, r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly")
from pyn import pynifly as pyn

def info(path):
    nif = pyn.NifFile(path)
    out = {}
    for name, n in nif.nodes.items():
        if n.collision_object is None:
            continue
        c = n.collision_object
        b = c.body
        p = b.properties
        s = b.shape
        sp = s.properties
        def arr(v, n):
            return [round(float(v[i]), 5) for i in range(n)]
        out[name] = {
            "col_flags": getattr(c.properties, "flags", None),
            "body": {k: getattr(p, k) for k in dir(p)
                     if not k.startswith("_") and not callable(getattr(p, k, None))
                     and k not in ("logger", "nifly")},
            "arrays": {
                "translation": arr(p.translation, 4),
                "rotation": arr(p.rotation, 4),
                "linearVelocity": arr(p.linearVelocity, 4),
                "angularVelocity": arr(p.angularVelocity, 4),
                "center": arr(p.center, 4),
                "inertiaMatrix": arr(p.inertiaMatrix, 12),
            },
            "unknownBytes04": bytes(p.unknownBytes04).hex(" "),
            "unknownBytes12": bytes(p.unknownBytes12).hex(" "),
            "shape": {k: getattr(sp, k) for k in dir(sp)
                      if not k.startswith("_") and not callable(getattr(sp, k, None))
                      and k not in ("logger", "nifly")},
            "normals": [tuple(round(float(x), 5) for x in r) for r in (s.normals or [])],
            "verts": [tuple(round(float(x), 5) for x in r) for r in (s.vertices or [])],
        }
    return out

g = info(r"C:\Users\Chipachipy\Desktop\没问题.nif")
b = info(r"C:\Users\Chipachipy\Desktop\有问题.nif")

for node in g:
    if node not in b:
        print("node missing in bad:", node); continue
    G, B = g[node], b[node]
    print(f"=== node {node} ===")
    for k in sorted(set(G["body"]) | set(B["body"])):
        vg, vb = G["body"].get(k), B["body"].get(k)
        if vg != vb:
            print(f"  body.{k:<32} good={vg!r}  bad={vb!r}")
    for k in G["arrays"]:
        if G["arrays"][k] != B["arrays"][k]:
            print(f"  {k:<32} good={G['arrays'][k]}  bad={B['arrays'][k]}")
    for k in ("unknownBytes04", "unknownBytes12", "col_flags"):
        if G[k] != B[k]:
            print(f"  {k:<32} good={G[k]!r}  bad={B[k]!r}")
    for k in sorted(set(G["shape"]) | set(B["shape"])):
        vg, vb = G["shape"].get(k), B["shape"].get(k)
        if vg != vb:
            print(f"  shape.{k:<30} good={vg!r}  bad={vb!r}")
    if G["normals"] != B["normals"]:
        print("  normals differ:")
        print("    good:", G["normals"])
        print("    bad :", B["normals"])
    if G["verts"] != B["verts"]:
        print("  verts differ (前4):")
        print("    good:", G["verts"][:4])
        print("    bad :", B["verts"][:4])

import sys
sys.path.insert(0, r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly")
from pyn import pynifly as pyn
p = r"A:\Skyrim Modding\SkyrimDev\Projects\SkyrimNativeLab\out\有问题_fixed.nif"
nif = pyn.NifFile(p)
print("blocks ok, root:", nif.rootNode.name)
for name, n in nif.nodes.items():
    c = n.collision_object
    if c is None: continue
    b = c.body; pr = b.properties
    inert = [round(float(pr.inertiaMatrix[i]),3) for i in range(12)]
    print(f"{name}: inertia={inert} radius={b.shape.properties.bhkRadius:.3f} "
          f"motion={pr.motionSystem} mass={pr.mass} layer={pr.collisionFilter_layer}")
    print("  verts:", len(b.shape.vertices), "normals:", len(b.shape.normals))

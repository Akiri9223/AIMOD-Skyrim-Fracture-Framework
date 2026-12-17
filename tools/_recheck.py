import sys
sys.path.insert(0, r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly")
from pyn import pynifly as pyn
p = r"A:\Skyrim Modding\SkyrimDev\Projects\SkyrimNativeLab\out\_fields_test.nif"
nif = pyn.NifFile(p)
print("root:", nif.rootNode.name, "nodes:", list(nif.nodes.keys()))
for name, n in nif.nodes.items():
    print(f"  {name}: collisionID={getattr(n.properties, 'collisionID', 'n/a')}")
    c = n.collision_object
    if c is None:
        print("    collision_object -> None")
        continue
    print(f"    flags={c.properties.flags} bodyID={c.properties.bodyID}")
    b = c.body
    if b is None:
        print("    body -> None"); continue
    pr = b.properties
    print(f"    motion={pr.motionSystem} layer={pr.collisionFilter_layer} quality={pr.qualityType} "
          f"fric={pr.friction} callback={pr.processContactCallbackDelay}")

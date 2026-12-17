import sys
sys.path.insert(0, r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly")
from pyn import pynifly as pyn

nif = pyn.NifFile(r"A:\Skyrim Mods\mods\Test Objects\meshes\Test Objects\Test Objects.nif")
for name in ("Cube_i", "Cube_f_02"):
    n = nif.nodes[name]
    c = n.collision_object
    print(f"--- {name} ---")
    print("   col props:", {k: getattr(c.properties, k) for k in dir(c.properties) if not k.startswith("_") and not callable(getattr(c.properties, k, None))})
    b = c.body
    p = b.properties
    for key in ("motionSystem", "mass", "collisionFilter_layer", "collisionFilter_group", "collisionResponse",
                "deactivatorType", "solverDeactivation", "qualityType", "autoRemoveLevel", "bodyFlags",
                "collisionFilterCopy_layer", "timeFactor", "gravityFactor", "numShapeKeysInContactPointProps",
                "forceCollideOntoPpu", "responseModifierFlag"):
        print(f"   {key} = {getattr(p, key, None)}")
    print("   shape:", type(b.shape).__name__, "shapeID", getattr(p, "shapeID", None))

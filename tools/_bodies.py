import sys
sys.path.insert(0, r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly")
from pyn import pynifly as pyn
nif = pyn.NifFile(r"A:\Skyrim Mods\mods\Test Objects\meshes\Test Objects\Test Objects.nif")
for name in ("Cube_i", "Cube_f_01", "Cube_f_02", "Cube_f_08"):
    n = nif.nodes[name]
    c = n.collision_object
    print(f"{name}: col={type(c).__name__} body={type(c.body).__name__} motionSystem={c.body.properties.motionSystem} mass={c.body.properties.mass} layer={c.body.properties.collisionFilter_layer}")

import sys, shutil
sys.path.insert(0, r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly")
from pyn import pynifly as pyn
from pyn.blocks.collision import bhkCOFlags

print("bhkCOFlags members:", [(f.name, f.value) for f in bhkCOFlags])

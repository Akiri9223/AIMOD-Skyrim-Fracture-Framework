import sys
sys.path.insert(0, r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly")
# 只看纯 python 的 structs/枚举注册表，避免 import bpy
import importlib.util, types
spec = importlib.util.find_spec("pyn.structs")
print("structs spec:", spec.origin if spec else None)

import sys, shutil
sys.path.insert(0, r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly")
from pyn import pynifly as pyn

SRC = r"C:\Users\Chipachipy\Desktop\有问题.nif"
OUT = r"A:\Skyrim Modding\SkyrimDev\Projects\SkyrimNativeLab\out"

def run(tag, mutate):
    p = f"{OUT}\\_iso_{tag}.nif"
    shutil.copyfile(SRC, p)
    nif = pyn.NifFile(p)
    for name, node in nif.nodes.items():
        c = node.collision_object
        if c is None: continue
        mutate(c)
    nif.filepath = p
    nif.save()
    nif2 = pyn.NifFile(p)
    cols = [n for n in nif2.nodes.values() if n.collision_object is not None]
    import os
    print(f"[{tag}] size={os.path.getsize(p)} collision_objs={len(cols)}")
    for n in cols:
        c = n.collision_object
        b = c.body
        print(f"    flags={c.properties.flags} motion={b.properties.motionSystem if b else None} "
              f"layer={b.properties.collisionFilter_layer if b else None}")
    nif2.close()

def only_body(c):
    b = c.body
    b.properties.motionSystem = 4
    b.properties.collisionFilter_layer = 4
    b.write_properties()

def only_collobj(c):
    c.properties.flags = 1 | (1 << 7)
    c.write_properties()

def both(c):
    b = c.body
    b.properties.motionSystem = 4
    b.write_properties()
    c.properties.flags = 1 | (1 << 7)
    c.write_properties()

run("body", only_body)
run("collobj", only_collobj)
run("both", both)

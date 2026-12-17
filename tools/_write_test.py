import sys, shutil
sys.path.insert(0, r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly")
from pyn import pynifly as pyn

work = r"A:\Skyrim Modding\SkyrimDev\Projects\SkyrimNativeLab\out\_fields_test.nif"
shutil.copyfile(r"C:\Users\Chipachipy\Desktop\有问题.nif", work)

nif = pyn.NifFile(work)
for name, node in nif.nodes.items():
    c = node.collision_object
    if c is None: continue
    print("collision obj props:", [k for k in dir(c.properties) if not k.startswith("_")])
    body = c.body
    p = body.properties
    target = dict(
        motionSystem=4, collisionFilter_layer=4, collisionFilter_group=1,
        qualityType=3, deactivatorType=1, solverDeactivation=4,
        penetrationDepth=0.15, gravityFactor=1.0, timeFactor=1.0,
        friction=0.9, restitution=0.1, rollingFrictionMult=0.1,
        maxLinearVelocity=104.4, maxAngularVelocity=31.57,
        processContactCallbackDelay=0, bodyFlags=0, broadPhaseType=1,
        collisionResponse=1, numShapeKeysInContactPointProps=0,
        forceCollideOntoPpu=0, autoRemoveLevel=0, responseModifierFlag=0,
        unknownInt1=0,
    )
    for k, v in target.items():
        setattr(p, k, v)
    body.write_properties()

    # 碰撞对象 flags：ACTIVE(1) | SYNC_ON_UPDATE(1<<7)
    c.properties.flags = 1 | (1 << 7)
    try:
        c.write_properties()
        print("  collision flags write: OK")
    except Exception as e:
        print("  collision flags write FAILED:", e)
nif.filepath = work
nif.save()

nif2 = pyn.NifFile(work)
for name, node in nif2.nodes.items():
    c = node.collision_object
    if c is None: continue
    p = c.body.properties
    print(f"  {name}: motion={p.motionSystem} layer={p.collisionFilter_layer} group={p.collisionFilter_group} "
          f"quality={p.qualityType} deact={p.deactivatorType} solver={p.solverDeactivation} "
          f"fric={p.friction} rest={p.restitution} roll={p.rollingFrictionMult} "
          f"callback={p.processContactCallbackDelay} broad={p.broadPhaseType} bodyFlags={p.bodyFlags}")
    print(f"     collision flags = {c.properties.flags}")

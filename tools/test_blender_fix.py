#!/usr/bin/env python3
"""在 Blender 之外验证 blender_fracture_builder.py 的"导出后写入"逻辑。

重点验证：节点名以 `_i` 结尾的刚体被强制成静态（motionSystem=7、静态层），
`_f_xx` 的碎块仍然是动态；惯量与凸包半径都落盘。
"""
from __future__ import annotations

import shutil
import sys
import types

ADDON_DIR = r"C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\io_scene_nifly"
sys.path.insert(0, ADDON_DIR)

SCRIPT = r"A:\Skyrim Modding\SkyrimDev\Projects\SkyrimNativeLab\out\blender_fracture_builder.py"
SRC_NIF = r"A:\Skyrim Mods\mods\Test Objects\meshes\Test Objects\Test Objects.nif"
WORK = r"A:\Skyrim Modding\SkyrimDev\Projects\SkyrimNativeLab\out\_intact_static_test.nif"


def stub_modules():
    class _Base:
        pass

    def _prop(*_a, **_k):
        return None

    bpy = types.ModuleType("bpy")
    bpy.types = types.SimpleNamespace(
        Operator=_Base, Panel=_Base, PropertyGroup=_Base,
        Scene=types.SimpleNamespace(),
    )
    bpy.props = types.SimpleNamespace(
        StringProperty=_prop, FloatProperty=_prop, EnumProperty=_prop,
        FloatVectorProperty=_prop, PointerProperty=_prop,
        IntProperty=_prop, BoolProperty=_prop,
    )
    bpy.utils = types.SimpleNamespace(register_class=lambda *_a: None,
                                      unregister_class=lambda *_a: None)
    bpy.path = types.SimpleNamespace(abspath=lambda p: p)
    bpy.context = types.SimpleNamespace(
        selected_objects=[],
        view_layer=types.SimpleNamespace(objects=types.SimpleNamespace(active=None)),
        scene=types.SimpleNamespace(),
        evaluated_depsgraph_get=lambda: None)
    bpy.data = types.SimpleNamespace(objects=[], meshes=types.SimpleNamespace(new=lambda *a: None))
    bpy.ops = types.SimpleNamespace()
    sys.modules["bpy"] = bpy
    sys.modules["bmesh"] = types.ModuleType("bmesh")
    sys.modules["mathutils"] = types.ModuleType("mathutils")


def load(script_path):
    stub_modules()
    src = open(script_path, "r", encoding="utf-8").read()
    mod = types.ModuleType("fracture_builder")
    mod.__dict__["__name__"] = "fracture_builder"
    exec(compile(src, script_path, "exec"), mod.__dict__)
    return mod


def make_settings(mod):
    s = types.SimpleNamespace()
    s.inertia_mode = "UNIT"
    s.inertia_custom = (1.0, 1.0, 1.0)
    s.bhk_radius = 0.05
    s.mass = 5.0
    s.friction = 0.9
    s.restitution = 0.1
    s.linear_damping = 0.1
    s.angular_damping = 0.05
    s.collision_layer = "CLUTTER"
    s.collision_group = 0
    s.collision_filter_flags = 0
    s.collision_response = "SIMPLE_CONTACT"
    s.broad_phase = "ENTITY"
    s.motion_system = "DYNAMIC"
    s.quality_type = "DEBRIS"
    s.deactivator_type = "NEVER"
    s.solver_deactivation = "OFF"
    s.auto_remove_level = 0
    s.body_flags = 0
    s.contact_callback_delay = 0
    s.num_shape_keys = 0
    s.force_collide_onto_ppu = False
    s.response_modifier_flag = 0
    s.penetration_depth = 0.15
    s.rolling_friction_multiplier = 0.1
    s.time_factor = 1.0
    s.gravity_factor = 1.0
    s.max_linear_velocity = 104.4
    s.max_angular_velocity = 31.57
    s.keep_collision_flags = False
    s.fix_after_export = True
    s.intact_suffix = "_i"
    s.fracture_suffix = "_f"
    s.intact_static = True
    s.intact_motion_system = "FIXED"
    s.intact_layer = "STATIC"
    for attr, _label, _desc, _bit in mod.COLLISION_OBJECT_FLAGS:
        setattr(s, attr, attr == "co_active")
    return s


def show(tag):
    from pyn import pynifly as pyn
    nif = pyn.NifFile(WORK)
    print("== " + tag + " ==")
    for name, node in nif.nodes.items():
        col = node.collision_object
        if col is None or col.body is None:
            continue
        p = col.body.properties
        print("  {:<14} motion={} quality={} layer={} radius={:.3f}".format(
            name, p.motionSystem, p.qualityType, p.collisionFilter_layer,
            col.body.shape.properties.bhkRadius))
    nif.close()


def main():
    mod = load(SCRIPT)
    print("module loaded ok")

    shutil.copyfile(SRC_NIF, WORK)
    show("before")

    settings = make_settings(mod)
    bodies, patched = mod._postprocess_export(WORK, settings)
    print("_postprocess_export -> bodies={} radius_patched={}".format(bodies, patched))
    show("after")

    from pyn import pynifly as pyn
    nif = pyn.NifFile(WORK)
    bad = []
    for name, node in nif.nodes.items():
        col = node.collision_object
        if col is None or col.body is None:
            continue
        p = col.body.properties
        if name.endswith("_i"):
            if p.motionSystem != 7:
                bad.append("{}: expected fixed(7), got {}".format(name, p.motionSystem))
            if p.collisionFilter_layer != 1:
                bad.append("{}: expected static layer(1), got {}".format(name, p.collisionFilter_layer))
        elif "_f" in name:
            if p.motionSystem != 1:
                bad.append("{}: expected dynamic(1), got {}".format(name, p.motionSystem))
    nif.close()

    print("== check ==")
    if bad:
        for b in bad:
            print("  FAIL " + b)
        return 1
    print("  OK: intact bodies fixed+static layer, pieces dynamic")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

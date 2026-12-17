#!/usr/bin/env python3
"""离线验证插件里的"碎裂关系图"纯函数：相邻 / 支撑 / VFX 规则 / JSON 组装。

用一个 2x2x2 的立方体切成 8 块做基准：
  - 每块应该正好有 3 个面相邻的邻居（不多不少，不能把边/角接触算进来）
  - 上层 4 块各自被下面那块托着，下层 4 块没有支撑者
"""
from __future__ import annotations

import sys
import types

SCRIPT = r"A:\Skyrim Modding\SkyrimDev\Projects\SkyrimNativeLab\out\blender_fracture_builder.py"


def stub_modules():
    class _Base:
        pass

    def _prop(*_a, **_k):
        return None

    bpy = types.ModuleType("bpy")
    bpy.types = types.SimpleNamespace(Operator=_Base, Panel=_Base, PropertyGroup=_Base,
                                      Scene=types.SimpleNamespace())
    bpy.props = types.SimpleNamespace(
        StringProperty=_prop, FloatProperty=_prop, EnumProperty=_prop,
        FloatVectorProperty=_prop, PointerProperty=_prop,
        IntProperty=_prop, BoolProperty=_prop)
    bpy.utils = types.SimpleNamespace(register_class=lambda *a: None, unregister_class=lambda *a: None)
    bpy.path = types.SimpleNamespace(abspath=lambda p: p)
    bpy.context = types.SimpleNamespace(selected_objects=[],
                                        view_layer=types.SimpleNamespace(objects=types.SimpleNamespace(active=None)),
                                        scene=types.SimpleNamespace(), evaluated_depsgraph_get=lambda: None)
    bpy.data = types.SimpleNamespace(objects=[], meshes=types.SimpleNamespace(new=lambda *a: None))
    bpy.ops = types.SimpleNamespace()
    sys.modules["bpy"] = bpy
    sys.modules["bmesh"] = types.ModuleType("bmesh")
    sys.modules["mathutils"] = types.ModuleType("mathutils")


def load():
    stub_modules()
    src = open(SCRIPT, "r", encoding="utf-8").read()
    mod = types.ModuleType("fracture_builder")
    mod.__dict__["__name__"] = "fracture_builder"
    exec(compile(src, SCRIPT, "exec"), mod.__dict__)
    return mod


def cube_fragments():
    frags = []
    for ix in range(2):
        for iy in range(2):
            for iz in range(2):
                x0, y0, z0 = ix * 1.0, iy * 1.0, iz * 1.0
                verts = []
                for dx in (0.0, 1.0):
                    for dy in (0.0, 1.0):
                        for dz in (0.0, 1.0):
                            verts.append((x0 + dx, y0 + dy, z0 + dz))
                frags.append({
                    "id": "Cube_f_{:02d}".format(len(frags) + 1),
                    "verts": verts,
                    "center": (x0 + 0.5, y0 + 0.5, z0 + 0.5),
                })
    return frags


def _install_fake_scene(mod, with_colliders=False):
    """给 bpy 桩塞一个假场景：Cube_i + Cube_f（8 个碎块）。"""
    import types

    class FakeMatrix:
        @staticmethod
        def Identity(_n):
            return FakeMatrix()

        def inverted(self):
            return self

        def __matmul__(self, other):
            return other

    fake_mathutils = types.ModuleType("mathutils")
    fake_mathutils.Matrix = FakeMatrix
    sys.modules["mathutils"] = fake_mathutils
    mod.bpy = sys.modules["bpy"]
    mod.bpy.data = types.SimpleNamespace()

    class Obj:
        def __init__(self, name, kind='EMPTY', verts=None):
            self.name = name
            self.type = kind
            self.children = []
            self.matrix_world = FakeMatrix()
            self._props = {}
            if verts is not None:
                self.data = types.SimpleNamespace(
                    vertices=[types.SimpleNamespace(co=v) for v in verts])
            else:
                self.data = None

        # ID 自定义属性的最小模拟
        def get(self, key, default=None):
            return self._props.get(key, default)

        def __setitem__(self, key, value):
            self._props[key] = value

        def __getitem__(self, key):
            return self._props[key]

        def __contains__(self, key):
            return key in self._props

        def __delitem__(self, key):
            self._props.pop(key, None)

    def unit_cube(x0, y0, z0):
        out = []
        for dx in (0.0, 1.0):
            for dy in (0.0, 1.0):
                for dz in (0.0, 1.0):
                    out.append((x0 + dx, y0 + dy, z0 + dz))
        return out

    root = Obj("DestructionRoot")
    intact = Obj("Cube_i")
    group = Obj("Cube_f")
    group.parent = root
    root.children = [intact, group]

    for n in range(8):
        ix, iy, iz = (n // 4) % 2, (n // 2) % 2, n % 2
        piece = Obj("Cube_f_{:02d}".format(n + 1))
        piece.parent = group
        mesh = Obj("Cube_f_{:02d}_Mesh".format(n + 1), kind='MESH',
                   verts=unit_cube(ix * 1.0, iy * 1.0, iz * 1.0))
        piece.children = [mesh]
        mesh.parent = piece
        group.children.append(piece)
        if with_colliders:
            coll = Obj("bhkConvexVerticesShape_{}".format(piece.name), kind='MESH',
                       verts=unit_cube(ix * 1.0, iy * 1.0, iz * 1.0))
            coll.parent = piece
            piece.children.append(coll)

    objects = [root, intact, group] + [c for p in group.children for c in [p] + p.children]
    mod.bpy.data.objects = objects
    mod.bpy.data.objects_get = None

    class Objects(list):
        def get(self, name, default=None):
            for o in self:
                if o.name == name:
                    return o
            return default

    mod.bpy.data.objects = Objects(objects)


def test_bpy_pipeline(mod):
    print("== bpy 管线（假场景：8 块立方体）==")
    _install_fake_scene(mod)

    settings = types.SimpleNamespace()
    settings.intact_suffix = "_i"
    settings.fracture_suffix = "_f"
    settings.adjacency_tolerance = 0.02
    settings.max_hop = 3

    # 模拟"选中碎块后一键指定"：直接写碎块节点上的自定义属性
    pieces = mod.bpy.data.objects.get("Cube_f").children
    pieces[0]["fracture_impact"] = "SmokeBurst&FireballExp01"
    pieces[0]["fracture_impact_dur"] = 1.0
    pieces[0]["fracture_launch"] = 500.0
    pieces[1]["fracture_attach"] = "EmberTrail"
    pieces[1]["fracture_attach_dur"] = 4.0

    data = mod._build_graph_json(settings, "Test Objects.nif")
    print("  version={} nif={} sites={}".format(data["version"], data["nif"], len(data["sites"])))
    site = data["sites"][0]
    print("  site={} fragments={} max_hop={}".format(site["site"], len(site["fragments"]), site["max_hop"]))

    out = r"A:\Skyrim Modding\SkyrimDev\Projects\SkyrimNativeLab\out\_graph_test.json"
    n = mod._write_graph_json(settings, out, "Test Objects.nif")
    print("  _write_graph_json -> {} sites, file={}".format(n, out))

    ok = True
    frags = site["fragments"]
    if len(frags) != 8 or site["site"] != "Cube":
        ok = False
    if len(frags[0]["neighbors"]) != 3:
        ok = False
    with_vfx = [f for f in frags if f["impact_vfx"] or f["attach_vfx"]]
    if len(with_vfx) != 2:
        ok = False
    # impact 现在会读 fracture_impact_dur（1.0）；attach 仍读 fracture_attach_dur（4.0）
    impact_lifetimes = [e["lifetime"] for f in frags for e in f["impact_vfx"]]
    attach_lifetimes = [e["lifetime"] for f in frags for e in f["attach_vfx"]]
    print("  impact lifetimes = {}  attach lifetimes = {}".format(impact_lifetimes, attach_lifetimes))
    if not impact_lifetimes or any(abs(v - 1.0) > 1e-6 for v in impact_lifetimes):
        ok = False
    if attach_lifetimes != [4.0]:
        ok = False
    # 初始弹射：只有设了 fracture_launch 的那块写 launch
    pulled = [f for f in frags if f.get("launch")]
    if len(pulled) != 1 or pulled[0].get("launch", {}).get("speed") != 500.0:
        ok = False
    print("  launch({}) = {}".format(len(pulled), pulled[0].get("launch") if pulled else None))
    print("  " + ("OK" if ok else "FAIL"))
    return ok


def test_launch_batch(mod):
    """批量弹射：统一力度 / 按体积分档 / 写 up-spread-spin。"""
    print("== 批量弹射 ==")
    _install_fake_scene(mod)
    import types

    settings = types.SimpleNamespace()
    settings.intact_suffix = "_i"
    settings.fracture_suffix = "_f"
    settings.launch_speed = 600.0
    settings.launch_up = 0.3
    settings.launch_spread = 5.0
    settings.launch_spin = 20.0
    settings.launch_by_size = False
    settings.launch_write_tuning = False

    ok = True

    nodes = mod._iter_all_piece_nodes(settings)
    print("  找到碎块节点:", len(nodes))
    if len(nodes) != 8:
        ok = False

    written = mod._apply_launch_batch(nodes, settings)
    uniform = [n.get("fracture_launch") for n in nodes]
    print("  统一力度 ->", sorted(set(uniform)))
    if written != 8 or set(uniform) != {600.0}:
        ok = False
    if any("fracture_launch_up" in n for n in nodes):
        ok = False

    # 把其中一块缩小到 1/8 体积，开按体积分档 + 写 tuning
    small = nodes[0]
    mesh = mod._mesh_of(small)
    mesh.data.vertices = [types.SimpleNamespace(co=(v.co[0] * 0.5, v.co[1] * 0.5, v.co[2] * 0.5))
                          for v in mesh.data.vertices]
    settings.launch_by_size = True
    settings.launch_write_tuning = True
    mod._apply_launch_batch(nodes, settings)

    speeds = {n.name: n.get("fracture_launch") for n in nodes}
    print("  按体积分档 -> 小块 {} / 其它 {}".format(speeds[small.name], speeds[nodes[1].name]))
    if not speeds[small.name] > speeds[nodes[1].name]:
        ok = False
    if nodes[1].get("fracture_launch_up") != 0.3:
        ok = False
    if nodes[1].get("fracture_launch_spread") != 5.0:
        ok = False

    # clear
    for key in ("fracture_launch", "fracture_launch_up",
                "fracture_launch_spread", "fracture_launch_spin"):
        if key in nodes[1]:
            del nodes[1][key]
    print("  清除后 key 数:", len([k for k in ("fracture_launch", "fracture_launch_up")
                                   if k in nodes[1]]))
    if "fracture_launch" in nodes[1]:
        ok = False

    print("  " + ("OK" if ok else "FAIL"))
    return ok


def test_rigid_helpers(mod):
    """碰撞对象 flags 的字符串规则 + 参数复制（"复制到整组/全部"用的就是它）。"""
    print("== 刚体参数工具 ==")
    ok = True

    props = types.SimpleNamespace(
        keep_collision_flags=False, co_active=True, co_notify=False, co_set_local=False,
        co_dbg_display=False, co_use_vel=False, co_reset=False, co_sync_on_update=False,
        co_anim_targeted=False, co_dismembered_limb=False)
    flags = mod._collision_flags_string(props)
    print("  只勾 ACTIVE ->", flags)
    if flags != "ACTIVE":
        ok = False

    props.co_sync_on_update = True
    flags = mod._collision_flags_string(props)
    print("  ACTIVE+SYNC ->", flags)
    if flags != "ACTIVE|SYNC_ON_UPDATE":
        ok = False

    props.co_active = False
    props.co_sync_on_update = False
    flags = mod._collision_flags_string(props)
    print("  全不勾 ->", repr(flags))
    if flags != "":
        ok = False

    props.keep_collision_flags = True
    flags = mod._collision_flags_string(props)
    print("  保持原样 ->", flags)
    if flags is not None:
        ok = False

    src = types.SimpleNamespace(mass=9.5, motion_system="BOX_INERTIA",
                                inertia_custom=[1.0, 2.0, 3.0])
    dst = types.SimpleNamespace()
    copied = mod._copy_props(src, dst)
    print("  复制字段 {} 个：mass={} motion={} inertia={}".format(
        copied, getattr(dst, "mass", None), getattr(dst, "motion_system", None),
        getattr(dst, "inertia_custom", None)))
    if dst.mass != 9.5 or dst.motion_system != "BOX_INERTIA":
        ok = False
    if tuple(dst.inertia_custom) != (1.0, 2.0, 3.0):
        ok = False

    print("  " + ("OK" if ok else "FAIL"))
    return ok


def test_physics_targets(mod):
    """选中多块时，应用范围要覆盖所有选中的碰撞体（这是之前只应用到一块的 bug）。"""
    print("== 应用到选中的范围 ==")
    _install_fake_scene(mod, with_colliders=True)
    settings = types.SimpleNamespace(fracture_suffix="_f", intact_suffix="_i")

    group = mod.bpy.data.objects.get("Cube_f")
    pieces = list(group.children)
    meshes = [p.children[0] for p in pieces]

    ok = True

    ctx = types.SimpleNamespace(selected_objects=meshes, active_object=meshes[0])
    targets = mod._target_colliders(ctx, settings, 'SELECTED')
    print("  选中 8 个碎块网格 -> {} 个碰撞体".format(len(targets)))
    if len(targets) != 8 or len(set(id(t) for t in targets)) != 8:
        ok = False

    ctx.selected_objects = [group]
    ctx.active_object = group
    targets = mod._target_colliders(ctx, settings, 'SELECTED')
    print("  只选中整个 _f 组 -> {} 个碰撞体".format(len(targets)))
    if len(targets) != 8:
        ok = False

    ctx.selected_objects = [pieces[0]]
    ctx.active_object = pieces[0]
    site_targets = mod._target_colliders(ctx, settings, 'SITE')
    print("  选中一块 + 整组模式 -> {} 个碰撞体".format(len(site_targets)))
    if len(site_targets) != 8:
        ok = False

    # 复制：把"面板那块"的参数复制给所有目标
    source = mod._collider_of(pieces[0])
    for coll in site_targets:
        coll.mod_rigid = types.SimpleNamespace()
    source.mod_rigid = types.SimpleNamespace(mass=42.0, motion_system="BOX_INERTIA")
    copied = mod._propagate_props(source, site_targets)
    masses = [getattr(c.mod_rigid, "mass", None) for c in site_targets]
    print("  复制 -> {} 个目标，mass = {}".format(copied, masses[:3]))
    if copied != len(site_targets) - 1:
        ok = False
    if any(m != 42.0 for m in masses):
        ok = False

    print("  " + ("OK" if ok else "FAIL"))
    return ok


def _rigid_ns(mod, **overrides):
    """一套最小可用的刚体参数命名空间（模拟 MOD_RigidProps）。"""
    ns = types.SimpleNamespace(
        motion_system="DYNAMIC", quality_type="DEBRIS",
        collision_layer="STATIC", collision_group=0, collision_filter_flags=0,
        collision_response="SIMPLE_CONTACT", broad_phase="ENTITY",
        deactivator_type="NEVER", solver_deactivation="OFF",
        auto_remove_level=0, body_flags=0,
        contact_callback_delay=0, num_shape_keys=0, force_collide_onto_ppu=False,
        response_modifier_flag=0, penetration_depth=0.15, rolling_friction_multiplier=0.1,
        time_factor=1.0, gravity_factor=1.0,
        linear_damping=0.1, angular_damping=0.05,
        max_linear_velocity=104.4, max_angular_velocity=31.57,
        mass=5.0, friction=0.9, restitution=0.1)
    for key, value in overrides.items():
        setattr(ns, key, value)
    return ns


def test_body_fields(mod):
    """完整模型的运动系统要跟着面板走（曾经被硬写成 DYNAMIC）。"""
    print("== bhkRigidBody 字段（_i 运动系统）==")
    settings = types.SimpleNamespace(
        intact_static=True, intact_layer="STATIC", intact_collision_filter_flags=0)
    ok = True

    values = mod._body_field_values(_rigid_ns(mod), settings, a_is_intact=True)
    print("  _i 面板=DYNAMIC -> motion={} quality={}".format(
        values["motionSystem"], values["qualityType"]))
    if values["motionSystem"] != mod.MOTION_SYSTEM_VALUES["DYNAMIC"]:
        ok = False
    # 动态的 _i 必须用动态档 quality，否则会穿地
    if values["qualityType"] != mod.QUALITY_VALUES["DEBRIS"]:
        ok = False

    fixed = _rigid_ns(mod, motion_system="FIXED")
    values = mod._body_field_values(fixed, settings, a_is_intact=True)
    print("  _i 面板=FIXED   -> motion={} quality={}".format(
        values["motionSystem"], values["qualityType"]))
    if values["motionSystem"] != mod.MOTION_SYSTEM_VALUES["FIXED"]:
        ok = False
    if values["qualityType"] != mod.QUALITY_VALUES["FIXED"]:
        ok = False

    values = mod._body_field_values(fixed, settings, a_is_intact=False)
    print("  碎块面板=FIXED  -> motion={} quality={}".format(
        values["motionSystem"], values["qualityType"]))
    if values["motionSystem"] != mod.MOTION_SYSTEM_VALUES["FIXED"]:
        ok = False
    if values["qualityType"] != mod.QUALITY_VALUES["DEBRIS"]:
        ok = False

    print("  " + ("OK" if ok else "FAIL"))
    return ok


def test_static_motion_excluded(mod):
    """v3.17：Motion System 不是 1/2/3 的块要移出关系网，并写 motion_system。"""
    print("== 静态运动系统移出关系网 ==")
    frags = cube_fragments()
    frags[0]["motion_system"] = 5   # FIXED
    frags[1]["motion_system"] = 4   # KEYFRAMED
    static_ids = {frags[0]["id"], frags[1]["id"]}
    adjacency = mod._compute_adjacency(frags, 0.02)
    supported_by, supports = mod._compute_support(frags, adjacency)
    data = mod._build_site_json("Cube", "Test Objects.nif", frags, adjacency,
                                supported_by, supports, max_hop=3)
    ok = True
    for entry in data["fragments"]:
        edges = entry["neighbors"] + entry["supported_by"] + entry["supports"]
        if entry["id"] in static_ids:
            if edges:
                print("  FAIL 静态块仍有边: {} {}".format(entry["id"], edges))
                ok = False
            if entry.get("motion_system") not in (4, 5):
                print("  FAIL 静态块没写 motion_system: {}".format(entry["id"]))
                ok = False
        else:
            if static_ids & set(edges):
                print("  FAIL 动态块仍连着静态块: {} {}".format(entry["id"], edges))
                ok = False
            if "motion_system" in entry:
                print("  FAIL 动态块不该写 motion_system: {}".format(entry["id"]))
                ok = False
    # 静态块本身还在 fragments 里（要显示成静止模型），只是边被清空
    if len(data["fragments"]) != len(frags):
        ok = False
    print("  " + ("OK" if ok else "FAIL"))
    return ok


def main():
    mod = load()
    print("module loaded")

    frags = cube_fragments()
    adj = mod._compute_adjacency(frags, tolerance=0.02)
    supported_by, supports = mod._compute_support(frags, adj)

    ok = True
    print("== 相邻（期望每块 3 个）==")
    for f in frags:
        n = sorted(adj[f["id"]])
        flag = "OK" if len(n) == 3 else "FAIL"
        if len(n) != 3:
            ok = False
        print("  {} {} -> {}".format(flag, f["id"], n))

    print("== 支撑（上层每块 1 个支撑者，下层 0 个）==")
    for f in frags:
        z = f["center"][2]
        want = 1 if z > 0.75 else 0
        got = len(supported_by[f["id"]])
        flag = "OK" if got == want else "FAIL"
        if got != want:
            ok = False
        print("  {} {} z={} supported_by={} supports={}".format(
            flag, f["id"], z, sorted(supported_by[f["id"]]), sorted(supports[f["id"]])))

    print("== VFX 规则解析 ==")
    rules = mod._parse_vfx_rules(
        "impact SmokeBurst = Cube_f_01, Cube_f_02\n"
        "impact Fireball 10.0 2.0 = Cube_f_04\n"
        "attach EmberTrail 5.0 = Cube_f_01\n"
        "attach Effects\\\\Fx\\\\Frost.nif = Cube_f_03\n")
    for fid in sorted(rules):
        print("  {} -> {}".format(fid, rules[fid]))
    if rules.get("Cube_f_02", {}).get("impact", {}).get("lifetime") != -1.0:
        ok = False
    if rules.get("Cube_f_01", {}).get("impact", {}).get("lifetime") != -1.0:
        ok = False
    if rules.get("Cube_f_04", {}).get("impact", {}).get("lifetime") != 10.0:
        ok = False
    if rules.get("Cube_f_04", {}).get("impact", {}).get("scale") != 2.0:
        ok = False
    if rules.get("Cube_f_01", {}).get("attach", {}).get("lifetime") != 5.0:
        ok = False
    if rules.get("Cube_f_03", {}).get("attach", {}).get("model") != "Effects\\\\Fx\\\\Frost.nif":
        ok = False

    print("== JSON 组装 ==")
    data = mod._build_site_json("Cube", "Test Objects.nif", frags, adj, supported_by, supports, max_hop=3)
    print("  site={} max_hop={} fragments={}".format(data["site"], data["max_hop"], len(data["fragments"])))
    import json
    print("  第一块:", json.dumps(data["fragments"][0], ensure_ascii=False))
    if data["fragments"][0]["impact_vfx"] != []:
        ok = False

    print("== 初始弹射字段 ==")
    frags2 = cube_fragments()
    frags2[0]["launch"] = {"speed": 420.0, "up": 0.3, "spread": 6.0, "spin": 30.0}
    data2 = mod._build_site_json("Cube", "Test Objects.nif", frags2, adj, supported_by, supports,
                                 max_hop=3, launch_default=350.0)
    print("  launch_default =", data2.get("launch_default"))
    print("  Cube_f_01 launch =", data2["fragments"][0].get("launch"))
    if data2.get("launch_default") != 350.0:
        ok = False
    if (data2["fragments"][0].get("launch") or {}).get("speed") != 420.0:
        ok = False
    if "launch" in data2["fragments"][1]:
        ok = False

    print("== 结果 ==")
    bpy_ok = test_bpy_pipeline(mod)
    launch_ok = test_launch_batch(mod)
    rigid_ok = test_rigid_helpers(mod)
    target_ok = test_physics_targets(mod)
    fields_ok = test_body_fields(mod)
    static_ok = test_static_motion_excluded(mod)
    ok = ok and bpy_ok and launch_ok and rigid_ok and target_ok and fields_ok and static_ok
    print("  ALL OK" if ok else "  有 FAIL，见上面")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())

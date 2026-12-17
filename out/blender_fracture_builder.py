bl_info = {
    "name": "Skyrim Modular Fracture Builder",
    "author": "AI Assistant",
    "version": (3, 45),
    "blender": (4, 0, 0),
    "location": "View3D > Sidebar > Skyrim Mod",
    "description": "模块化破碎模型生成 + 每块刚体参数（面板跟随选中）/ 碰撞 Flags / 初始弹射力度",
    "category": "Import-Export",
}

import bpy
import bmesh
import os
import struct
import mathutils

# v3.39：面编辑工具用到的两个模块
from mathutils import Vector
from mathutils.bvhtree import BVHTree

# ===========================================================================
# 说明
#
# pyNifly 从 Blender 导出 Skyrim 碰撞时，只认这几项：
#   rb.mass / friction / restitution / *_damping / collision_margin
#   pyn_fo4phys: inertia, gravity_factor, max_lin_vel, max_ang_vel, filter_hex
#   pyn_collisionobj.flags（字符串，如 "ACTIVE|SYNC_ON_UPDATE"）
# 其余刚体字段（Motion System / Quality / Layer / 解算器 / 接触参数…）它不读，
# 于是写出来的永远是默认值。本脚本的做法：
#   1) 碰撞对象 flags —— 导出时通过 pyn_collisionobj.flags 原生写入；
#   2) 其余刚体字段 —— 导出后重新打开 NIF，写到 bhkRigidBody 块里再存回；
#   3) 惯性矩阵 —— pyNifly 会写成退化矩阵，导出后改正（UNIT/AUTO/CUSTOM）；
#   4) 凸包半径 —— nifly.setBlock 不支持该类块，按字节锚点改写。
# ===========================================================================

# ------------------------------ 枚举表 ------------------------------
MOTION_SYSTEMS = [
    ("DYNAMIC", "1 · DYNAMIC 动态", "会被物理模拟（推荐给碎块）"),
    ("SPHERE_INERTIA", "2 · SPHERE_INERTIA 球惯量", ""),
    ("BOX_INERTIA", "3 · BOX_INERTIA 盒惯量", ""),
    ("KEYFRAMED", "4 · KEYFRAMED 关键帧", "由动画/节点驱动，物理不推动它"),
    ("FIXED", "5 · FIXED 固定", "完全不动（静态物件）"),
    ("THIN_BOX_INERTIA", "6 · THIN_BOX_INERTIA", ""),
    ("CHARACTER", "7 · CHARACTER", ""),
]
# Skyrim SE hkpMotion::MotionType 的真实数值：
# 0 invalid, 1 dynamic, 2 sphere, 3 box, 4 keyframed, 5 fixed, 6 thin box, 7 character
MOTION_SYSTEM_VALUES = {
    "DYNAMIC": 1, "SPHERE_INERTIA": 2, "BOX_INERTIA": 3,
    "KEYFRAMED": 4, "FIXED": 5, "THIN_BOX_INERTIA": 6, "CHARACTER": 7,
}

# v3.17：只有 1/2/3 是“动态物体”的运动系统。4 KEYFRAMED、5 FIXED、6/7 都视为静态块：
#   - 不写进 neighbors / supported_by / supports；
#   - JSON 里写 "motion_system": N，插件看到非 1/2/3 就永不释放它。
DYNAMIC_MOTION_SYSTEMS = (1, 2, 3)


def _is_dynamic_motion(value):
    """Motion System 是否为动态（1/2/3）。解析失败/没写时按动态处理，保持旧行为。"""
    try:
        return int(value) in DYNAMIC_MOTION_SYSTEMS
    except (TypeError, ValueError):
        return True


def _piece_motion_system(node, settings):
    """读这一块碰撞对象的 Motion System；找不到碰撞对象时按 DYNAMIC。"""
    try:
        props = _props_for_node(node.name, settings)
    except Exception:
        props = None
    motion = getattr(props, "motion_system", "DYNAMIC") if props is not None else "DYNAMIC"
    return MOTION_SYSTEM_VALUES.get(motion, 1)

LAYERS = [
    ("STATIC", "1 · SKYL_STATIC 静态", ""),
    ("ANIMSTATIC", "2 · SKYL_ANIMSTATIC 动画静态", ""),
    ("TRANSPARENT", "3 · SKYL_TRANSPARENT", ""),
    ("CLUTTER", "4 · SKYL_CLUTTER 杂物", "可推动的小物件"),
    ("WEAPON", "5 · SKYL_WEAPON 武器", ""),
    ("PROJECTILE", "6 · SKYL_PROJECTILE 投射物", ""),
    ("BIPED", "8 · SKYL_BIPED 角色", ""),
    ("PROPS", "10 · SKYL_PROPS 道具", ""),
    ("TRIGGER", "12 · SKYL_TRIGGER 触发器", ""),
    ("TERRAIN", "13 · SKYL_TERRAIN 地形", ""),
    ("TRAP", "14 · SKYL_TRAP 陷阱", ""),
    ("NONCOLLIDABLE", "15 · SKYL_NONCOLLIDABLE 不参与碰撞", "用来临时关掉碰撞"),
    ("GROUND", "17 · SKYL_GROUND 地面", ""),
    ("DEBRIS_SMALL", "19 · SKYL_DEBRIS_SMALL 小碎片", ""),
    ("DEBRIS_LARGE", "20 · SKYL_DEBRIS_LARGE 大碎片", ""),
    ("CLUTTER_LARGE", "29 · SKYL_CLUTTER_LARGE 大杂物", ""),
]
LAYER_VALUES = {
    "STATIC": 1, "ANIMSTATIC": 2, "TRANSPARENT": 3, "CLUTTER": 4, "WEAPON": 5,
    "PROJECTILE": 6, "BIPED": 8, "PROPS": 10, "TRIGGER": 12, "TERRAIN": 13,
    "TRAP": 14, "NONCOLLIDABLE": 15, "GROUND": 17, "DEBRIS_SMALL": 19,
    "DEBRIS_LARGE": 20, "CLUTTER_LARGE": 29,
}

QUALITY_TYPES = [
    ("FIXED", "1 · MO_QUAL_FIXED", "静态物件常用"),
    ("KEYFRAMED", "2 · MO_QUAL_KEYFRAMED", ""),
    ("DEBRIS", "3 · MO_QUAL_DEBRIS", "碎块推荐，抗抖动"),
    ("MOVING", "4 · MO_QUAL_MOVING", ""),
    ("CRITICAL", "5 · MO_QUAL_CRITICAL", ""),
    ("BULLET", "6 · MO_QUAL_BULLET", ""),
    ("USER", "7 · MO_QUAL_USER", ""),
    ("CHARACTER", "8 · MO_QUAL_CHARACTER", ""),
    ("INVALID", "0 · MO_QUAL_INVALID", ""),
]
QUALITY_VALUES = {
    "FIXED": 1, "KEYFRAMED": 2, "DEBRIS": 3, "MOVING": 4, "CRITICAL": 5,
    "BULLET": 6, "USER": 7, "CHARACTER": 8, "INVALID": 0,
}

DEACTIVATORS = [("NEVER", "1 · DEACTIVATOR_NEVER 不休眠", ""),
                ("SPATIAL", "2 · DEACTIVATOR_SPATIAL", ""),
                ("INVALID", "0 · INVALID", "")]
DEACTIVATOR_VALUES = {"NEVER": 1, "SPATIAL": 2, "INVALID": 0}

SOLVERS = [("OFF", "1 · SOLVER_DEACTIVATION_OFF 关闭", ""),
           ("LOW", "2 · LOW", ""), ("MED", "3 · MED", ""), ("HIGH", "4 · HIGH", ""),
           ("INVALID", "0 · INVALID", "")]
SOLVER_VALUES = {"OFF": 1, "LOW": 2, "MED": 3, "HIGH": 4, "INVALID": 0}

RESPONSES = [("SIMPLE_CONTACT", "1 · RESPONSE_SIMPLE_CONTACT", ""),
             ("REPORTING", "2 · REPORTING", ""), ("NONE", "3 · NONE", ""),
             ("INVALID", "0 · INVALID", "")]
RESPONSE_VALUES = {"SIMPLE_CONTACT": 1, "REPORTING": 2, "NONE": 3, "INVALID": 0}

BROADPHASES = [("ENTITY", "1 · BROAD_PHASE_ENTITY", ""),
               ("PHANTOM", "2 · PHANTOM", ""), ("PHASE_BORDER", "3 · PHASE_BORDER", ""),
               ("INVALID", "0 · INVALID", "")]
BROADPHASE_VALUES = {"ENTITY": 1, "PHANTOM": 2, "PHASE_BORDER": 3, "INVALID": 0}

IDENTITY_MATRIX = (1.0, 0.0, 0.0, 0.0,
                   0.0, 1.0, 0.0, 0.0,
                   0.0, 0.0, 1.0, 0.0)

DEFAULT_EFFECT_DIR = "Effects\\"

# v3.31：没有单独设置的碎块，自动采点默认取几个（面板里"这块的发射点数量"=-1 时用这个）
DEFAULT_EMIT_COUNT = 3


# ===========================================================================
# 碎裂关系图（相邻 / 支撑）+ VFX 规则
# 这些函数只吃普通 Python 数据，不碰 bpy，方便离线测试。
# ===========================================================================
def _parse_vfx_rules(text, default_dir=DEFAULT_EFFECT_DIR):
    """解析面板里的多行 VFX 规则。

        impact SmokeBurst 2.0 = cube_f_01, cube_f_02          # 旧格式：2.0 = 缩放，时长 -1
        impact SmokeBurst 10.0 2.0 = cube_f_01                # 新格式：10.0 = 时长，2.0 = 缩放
        attach EmberTrail 5.0 2.0 = cube_f_01, cube_f_02      # 5.0 = 时长，2.0 = 缩放

    impact 的时长：-1 = 由特效 NIF 自己决定（旧行为）；>0 = 到点停发射，已有粒子自然死亡。
    只写一个数字时仍按旧格式当缩放，避免旧规则被改义。
    返回 {fragment_id: {"impact": {...}, "attach": {...}}}
    """
    rules = {}
    if not text:
        return rules

    # Blender 的 StringProperty 是单行的，所以除换行外也支持用 ; 分隔多条规则
    for raw in text.replace(";", "\n").splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or line.startswith(";"):
            continue
        if "=" not in line:
            continue
        left, right = line.split("=", 1)

        tokens = left.split()
        if len(tokens) < 2:
            continue
        kind = tokens[0].lower()
        if kind not in ("impact", "attach"):
            continue

        name = tokens[1].strip('"')
        lifetime = -1.0 if kind == "impact" else 5.0
        scale = 1.0
        if kind == "impact":
            if len(tokens) >= 4:
                # 新格式：impact Name lifetime scale
                try:
                    lifetime = float(tokens[2])
                except ValueError:
                    lifetime = -1.0
                try:
                    scale = float(tokens[3])
                except ValueError:
                    scale = 1.0
            elif len(tokens) >= 3:
                # 旧格式：impact Name scale（时长仍由 NIF 决定）
                try:
                    scale = float(tokens[2])
                except ValueError:
                    scale = 1.0
        else:
            if len(tokens) >= 3:
                try:
                    lifetime = float(tokens[2])
                except ValueError:
                    lifetime = 5.0
            if len(tokens) >= 4:
                try:
                    scale = float(tokens[3])
                except ValueError:
                    scale = 1.0

        model = name if ("\\" in name or "/" in name or name.lower().endswith(".nif")) else (default_dir + name + ".nif")

        ids = [t.strip() for t in right.split(",") if t.strip()]
        for frag_id in ids:
            entry = rules.setdefault(frag_id, {})
            if kind == "impact":
                entry["impact"] = {"model": model,
                                   "lifetime": lifetime,
                                   "scale": scale,
                                   "follow": False}
            else:
                entry["attach"] = {"model": model,
                                   "lifetime": lifetime,
                                   "scale": scale,
                                   "follow": True}
    return rules


def _fragment_aabb(fragment):
    verts = fragment["verts"]
    xs = [v[0] for v in verts]
    ys = [v[1] for v in verts]
    zs = [v[2] for v in verts]
    return (min(xs), min(ys), min(zs)), (max(xs), max(ys), max(zs))


def _compute_adjacency(fragments, tolerance=0.5):
    """顶点级相邻判定：两块有顶点落进同一个 tolerance 立方格 → 判为相邻。

    fragments: [{"id": str, "verts": [(x,y,z), ...]}, ...]
    返回 {id: set(邻居 id)}。
    """
    if not fragments:
        return {}

    aabbs = {f["id"]: _fragment_aabb(f) for f in fragments}
    cells = {}
    for f in fragments:
        occupied = set()
        for v in f["verts"]:
            occupied.add((round(v[0] / tolerance), round(v[1] / tolerance), round(v[2] / tolerance)))
        cells[f["id"]] = occupied

    def aabb_overlap(a, b):
        (amin, amax), (bmin, bmax) = a, b
        for i in range(3):
            if amin[i] - tolerance > bmax[i] or bmin[i] - tolerance > amax[i]:
                return False
        return True

    adjacency = {f["id"]: set() for f in fragments}
    ids = [f["id"] for f in fragments]
    for i in range(len(ids)):
        for j in range(i + 1, len(ids)):
            a, b = ids[i], ids[j]
            if not aabb_overlap(aabbs[a], aabbs[b]):
                continue
            # 数"有多少个 b 的顶点落在 a 的顶点格附近"：
            # 面接触通常有 >=3 个共享顶点，边接触 2 个、角接触 1 个，
            # 用 3 做阈值可以把"只是挨着边/角"排除掉。
            shared = 0
            for (cx, cy, cz) in cells[b]:
                found = False
                for dx in (-1, 0, 1):
                    for dy in (-1, 0, 1):
                        for dz in (-1, 0, 1):
                            if (cx + dx, cy + dy, cz + dz) in cells[a]:
                                found = True
                                break
                        if found:
                            break
                    if found:
                        break
                if found:
                    shared += 1
                    if shared >= 3:
                        break
            if shared >= 3:
                adjacency[a].add(b)
                adjacency[b].add(a)
    return adjacency


def _compute_support(fragments, adjacency):
    """由相邻关系推出支撑方向（Z 轴向上，Skyrim 惯例）。

    返回 (supported_by, supports)，都是 {id: set(id)}。
    """
    centers = {f["id"]: f["center"] for f in fragments}
    heights = {}
    for f in fragments:
        (_, _, zmin), (_, _, zmax) = _fragment_aabb(f)
        heights[f["id"]] = max(zmax - zmin, 1e-3)

    supported_by = {f["id"]: set() for f in fragments}
    supports = {f["id"]: set() for f in fragments}

    for a, neighbours in adjacency.items():
        for b in neighbours:
            dz = centers[a][2] - centers[b][2]
            eps = 0.25 * min(heights[a], heights[b])
            if dz > eps:
                supported_by[a].add(b)   # a 在 b 上面，被 b 托着
                supports[b].add(a)
            elif -dz > eps:
                supported_by[b].add(a)
                supports[a].add(b)
    return supported_by, supports


def _effect_model_path(name):
    """特效名 -> 模型路径。

    - 直接贴 BSA Browser 里的路径（magic\\fireballexp01.nif）最稳；
    - 前面多余的 meshes\\ / data\\meshes\\ 会被去掉（模型路径不含这两段）；
    - 只写名字（不含 \\）时才补默认的 Effects\\ 前缀。
    """
    name = (name or "").strip().strip('"')
    if not name:
        return None

    lowered = name.lower().replace("/", "\\")
    for prefix in ("data\\meshes\\", "meshes\\"):
        if lowered.startswith(prefix):
            name = name[len(prefix):]
            break

    if "\\" in name:
        return name if name.lower().endswith(".nif") else name + ".nif"
    if name.lower().endswith(".nif"):
        return name
    return DEFAULT_EFFECT_DIR + name + ".nif"


def _vfx_entries(effect_text, duration, follow, scale=1.0):
	"""'A&B' + 持续时间/缩放 -> [{model, lifetime, scale, follow, points?}, ...]

	v3.26：每条规则可以带 "@N" 后缀，表示"这条特效在碎块上取 N 个发射点"：
	    "fx\\dust.nif@3 & fx\\spark.nif"
	不带 @N 时不写 points（插件用这块导出的**全部** emit_points；碎块没有点就还是单点）。
	"""
	entries = []
	for raw in (effect_text or "").split("&"):
		item = (raw or "").strip()
		# v3.44（方案 A）：每条特效可以带自己的参数  model[@N][*scale][*duration]
		#   fx\dust.nif              → 全部用面板默认
		#   fx\dust.nif@3            → 3 个发射点
		#   fx\dust.nif@3*1.5        → 3 个点 + 缩放 1.5
		#   fx\dust.nif*2.0*3.0      → 缩放 2.0 + 时长 3.0（跳过 @）
		item_scale = None
		item_duration = None
		parts = item.split("*")
		item = parts[0].strip()
		if len(parts) >= 2 and parts[1].strip():
			try:
				item_scale = float(parts[1].strip())
			except ValueError:
				item_scale = None
		if len(parts) >= 3 and parts[2].strip():
			try:
				item_duration = float(parts[2].strip())
			except ValueError:
				item_duration = None

		points = 0
		if "@" in item:
			path_part, _, tail = item.rpartition("@")
			try:
				points = int(tail.strip())
			except ValueError:
				points = 0
			else:
				item = path_part

		model = _effect_model_path(item)
		if model:
			entry = {
				"model": model,
				"lifetime": float(item_duration if item_duration is not None else duration),
				"scale": float(item_scale if item_scale is not None else scale),
				"follow": bool(follow),
			}
			if points > 0:
				entry["points"] = int(points)
			entries.append(entry)
	return entries


def _fragment_node_of(obj):
    """把选中的网格换算成它所属的碎块 NiNode（也就是 JSON 里的 id）。"""
    if obj is None:
        return None
    if obj.type == 'MESH' and obj.parent is not None:
        return obj.parent
    return obj


def _piece_volume(node):
    """碎块的包围盒体积（只用于"按体积分档"，单位无所谓）。"""
    mesh = _mesh_of(node)
    if mesh is None:
        return 0.0
    try:
        d = mesh.dimensions
        volume = float(d.x) * float(d.y) * float(d.z)
        if volume > 0.0:
            return volume
    except Exception:
        pass
    try:
        verts = [v.co for v in mesh.data.vertices]
        if not verts:
            return 0.0
        xs = [v[0] for v in verts]
        ys = [v[1] for v in verts]
        zs = [v[2] for v in verts]
        return max((max(xs) - min(xs)) * (max(ys) - min(ys)) * (max(zs) - min(zs)), 0.0)
    except Exception:
        return 0.0


def _site_piece_nodes(group_obj):
    """一个 _f 组下面所有带网格的碎块节点。"""
    out = []
    if group_obj is None:
        return out
    for child in getattr(group_obj, "children", []):
        if _mesh_of(child) is not None:
            out.append(child)
    return out


def _iter_all_piece_nodes(settings):
    out = []
    for _base, _intact, group in _iter_sites(settings):
        out.extend(_site_piece_nodes(group))
    return out


def _apply_launch_batch(nodes, settings):
    """给一批碎块节点写 fracture_launch（可选 up/spread/spin，可选按体积分档）。

    返回实际写入的碎块数。力度单位是"游戏单位/秒"（70 ≈ 1 米/秒）。
    """
    speed = float(getattr(settings, "launch_speed", 0.0) or 0.0)
    if speed <= 0.0 or not nodes:
        return 0

    up = float(getattr(settings, "launch_up", 0.25))
    spread = float(getattr(settings, "launch_spread", 8.0))
    spin = float(getattr(settings, "launch_spin", 40.0))
    write_tuning = bool(getattr(settings, "launch_write_tuning", False))
    by_size = bool(getattr(settings, "launch_by_size", False))

    speeds = {node: speed for node in nodes}
    if by_size:
        volumes = {node: _piece_volume(node) for node in nodes}
        valid = sorted(v for v in volumes.values() if v > 0.0)
        if valid:
            median = valid[len(valid) // 2]
            for node, volume in volumes.items():
                if volume <= 0.0:
                    continue
                scale = (median / volume) ** (1.0 / 3.0)
                # 大块慢、小块快，限制在 0.55x ~ 1.6x
                speeds[node] = speed * min(max(scale, 0.55), 1.6)

    count = 0
    for node, node_speed in speeds.items():
        node["fracture_launch"] = round(float(node_speed), 1)
        if write_tuning:
            node["fracture_launch_up"] = up
            node["fracture_launch_spread"] = spread
            node["fracture_launch_spin"] = spin
        count += 1
    return count



# ---------------------------------------------------------------------------
# v3.25：特效发射点（emit_points）
#   目的：让"碎块冒特效"能落在碎块表面的具体位置，而不是包围球外的一个点。
#   两种来源：
#     ① 手动：碎块网格上的顶点组（默认名字 fx_emit），权重 ≥ 0 的顶点就是发射点；
#     ② 自动：从碎块三角形里采点（面积加权 + 大面保底 + 面内最远点 + 朝外优先）。
#   输出的坐标一律是**碎块节点局部空间**（插件会用 piece->world * p，和运行时一致），
#   单位是游戏单位（= NIF 单位），不需要再乘 70。
# ---------------------------------------------------------------------------
def _v3_add(a, b):
	return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def _v3_sub(a, b):
	return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _v3_mul(a, s):
	return (a[0] * s, a[1] * s, a[2] * s)


def _v3_dot(a, b):
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _v3_len(a):
	return (a[0] * a[0] + a[1] * a[1] + a[2] * a[2]) ** 0.5


def _v3_norm(a):
	l = _v3_len(a)
	if l < 1e-9:
		return (0.0, 0.0, 1.0)
	return (a[0] / l, a[1] / l, a[2] / l)


def _v3_dist(a, b):
	return _v3_len(_v3_sub(a, b))


def _tri_area(a, b, c):
	ab = _v3_sub(b, a)
	ac = _v3_sub(c, a)
	cross = (ab[1] * ac[2] - ab[2] * ac[1],
	         ab[2] * ac[0] - ab[0] * ac[2],
	         ab[0] * ac[1] - ab[1] * ac[0])
	return 0.5 * _v3_len(cross)


def _tri_normal(a, b, c):
	ab = _v3_sub(b, a)
	ac = _v3_sub(c, a)
	cross = (ab[1] * ac[2] - ab[2] * ac[1],
	         ab[2] * ac[0] - ab[0] * ac[2],
	         ab[0] * ac[1] - ab[1] * ac[0])
	return _v3_norm(cross)


def _pick_spread_points(candidates, count):
	"""从 [(point, weight)] 里挑 count 个"尽量分散"的点（最远点采样 + 权重）。

	纯数学、可离线单测。返回挑中的 [(point, weight)]。
	"""
	if not candidates or count <= 0:
		return []
	chosen = [max(candidates, key=lambda cp: cp[1])]   # 先取权重最高的
	while len(chosen) < count:
		best = None
		best_score = -1.0
		for p, weight in candidates:
			if any(_v3_dist(p, q[0]) < 1e-3 for q in chosen):
				continue
			dmin = min(_v3_dist(p, q[0]) for q in chosen)
			score = dmin * weight
			if score > best_score:
				best_score = score
				best = (p, weight)
		if best is None:
			break
		chosen.append(best)
	return chosen


def _emit_points_from_vertices(vertices, count, seed):
	"""v3.33：从**网格顶点**里挑发射点（vertex 模式，观感最接近"从棱角冒"）。

	vertices: [(point, weight, scale)]，坐标空间由调用方决定。
	返回 [(point, scale)]。
	"""
	import random

	if not vertices or count <= 0:
		return []
	candidates = [(p, w) for p, w, _s in vertices]
	picked = _pick_spread_points(candidates, count)
	scale_of = {}
	for p, _w, s in vertices:
		scale_of[p] = s
	return [(p, scale_of.get(p, 1.0)) for p, _w in picked]


def _emit_points_from_tris(tris, count, seed, center=None):
	"""从三角形集合里挑 count 个"看起来好"的发射点（纯数学，可离线单测）。

	tris: [(p0, p1, p2, normal, area)]，坐标空间由调用方决定。
	返回 [(point, scale)]：
	  - 按法线主轴分桶（长方体 → 6 个面），名额按**面积比例**分配，大面保底；
	  - 桶内用"最远点"挑选，避免所有点挤在一处（长条块会沿长轴分开）；
	  - 朝外的面权重更高（法线与"中心→点"同向），避免从背面/底面冒；
	  - scale 按该面的尺寸给：面越大单个特效铺得越开。
	"""
	import random

	tri_list = [t for t in tris if t[4] > 1e-6]
	if not tri_list or count <= 0:
		return []

	if center is None:
		total = sum(t[4] for t in tri_list)
		cx = sum(t[4] * (t[0][0] + t[1][0] + t[2][0]) / 3.0 for t in tri_list) / total
		cy = sum(t[4] * (t[0][1] + t[1][1] + t[2][1]) / 3.0 for t in tri_list) / total
		cz = sum(t[4] * (t[0][2] + t[1][2] + t[2][2]) / 3.0 for t in tri_list) / total
		center = (cx, cy, cz)

	# ① 按法线主轴分桶
	buckets = {}
	for t in tri_list:
		n = t[3]
		axis = 0
		if abs(n[1]) > abs(n[axis]):
			axis = 1
		if abs(n[2]) > abs(n[axis]):
			axis = 2
		key = (axis, 1 if n[axis] >= 0.0 else -1)
		b = buckets.get(key)
		if b is None:
			b = {"area": 0.0, "tris": [], "lo": list(t[0]), "hi": list(t[0])}
			buckets[key] = b
		b["area"] += t[4]
		b["tris"].append(t)
		for p in (t[1], t[2]):
			for i in range(3):
				if p[i] < b["lo"][i]:
					b["lo"][i] = p[i]
				if p[i] > b["hi"][i]:
					b["hi"][i] = p[i]

	# ② 名额分配：大面先各保底 1 个，剩下的按"每个名额摊到的面积"给
	order = sorted(buckets.keys(), key=lambda k: -buckets[k]["area"])
	quota = {k: 0 for k in buckets}
	for k in order[:min(count, len(order))]:
		quota[k] = 1
	left = count - sum(quota.values())
	while left > 0:
		best = max(buckets.keys(), key=lambda k: buckets[k]["area"] / (quota[k] + 1.0))
		quota[best] += 1
		left -= 1

	# ③ 桶内采点 + 最远点挑选
	rnd = random.Random("{}|{}".format(seed, count))
	out = []
	for key in order:
		b = buckets[key]
		n_points = quota.get(key, 0)
		if n_points <= 0:
			continue

		candidates = []
		cand_count = max(32, n_points * 20)
		for _ in range(cand_count):
			# 面积加权选三角形
			r = rnd.random() * b["area"]
			acc = 0.0
			tri = b["tris"][-1]
			for t in b["tris"]:
				acc += t[4]
				if r <= acc:
					tri = t
					break
			# 三角形内均匀取一点（重心坐标）
			u = rnd.random()
			v = rnd.random()
			if u + v > 1.0:
				u = 1.0 - u
				v = 1.0 - v
			w = 1.0 - u - v
			p = (tri[0][0] * w + tri[1][0] * u + tri[2][0] * v,
			     tri[0][1] * w + tri[1][1] * u + tri[2][1] * v,
			     tri[0][2] * w + tri[1][2] * u + tri[2][2] * v)
			facing = max(0.0, _v3_dot(tri[3], _v3_norm(_v3_sub(p, center))))
			candidates.append((p, 0.25 + 0.75 * facing))

		if not candidates:
			continue

		chosen = _pick_spread_points(candidates, n_points)

		extent = max(b["hi"][0] - b["lo"][0], b["hi"][1] - b["lo"][1], b["hi"][2] - b["lo"][2])
		scale = max(0.6, min(2.0, extent / 64.0))
		for p, _w in chosen:
			out.append((p, scale))

	return out[:count]


def _find_emit_vertex_group(a_mesh_obj, a_name):
	"""在网格对象上找名字匹配的顶点组（大小写不敏感、忽略首尾空格）。

	返回 (vg 或 None, 说明文字)。
	"""
	want = (a_name or "").strip().lower()
	if not want:
		return None, "顶点组名字为空"
	try:
		names = [vg.name for vg in a_mesh_obj.vertex_groups]
	except Exception as exc:  # noqa: BLE001
		return None, "读 '{}' 的顶点组失败（{}）".format(getattr(a_mesh_obj, "name", "?"), exc)
	for vg in a_mesh_obj.vertex_groups:
		if (vg.name or "").strip().lower() == want:
			return vg, ""
	return None, "在 '{}' 上没找到顶点组 '{}'（该对象上的组：{}）".format(
		getattr(a_mesh_obj, "name", "?"), a_name, names or "无")


def _face_scale_at_vertex(mesh, a_vertex_index, a_mesh_to_piece):
	"""标记点所在的最大那个面的 s（和自动采点同一套公式：clamp(面最长边/64, 0.6, 2.0)）。

	找不到相邻面（退化几何）时返回 1.0。
	"""
	import mathutils

	best = 0.0
	try:
		for poly in mesh.polygons:
			if a_vertex_index not in poly.vertices:
				continue
			lo = [1e30, 1e30, 1e30]
			hi = [-1e30, -1e30, -1e30]
			for vi in poly.vertices:
				co = a_mesh_to_piece @ mesh.vertices[vi].co
				for i in range(3):
					v = (co.x, co.y, co.z)[i]
					if v < lo[i]:
						lo[i] = v
					if v > hi[i]:
						hi[i] = v
			extent = max(hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2])
			if extent > best:
				best = extent
	except Exception:
		return 1.0
	if best <= 0.0:
		return 1.0
	return max(0.6, min(2.0, best / 64.0))


def _emit_points_for_piece(piece_obj, mesh_obj, settings):
	"""返回 (points, source)：points = [{"p": [x, y, z], "w": 权重, "s": 缩放}]，
	坐标是碎块节点局部空间；source = "manual" / "auto" / ""（没导出）。

	v3.29：支持"按碎块"覆盖 —— 碎块对象上的自定义属性
	  fracture_emit_count（-1/缺省 = 默认 3 个；>=0 = 这块用这个数量）
	  fracture_emit_scale（-1/缺省 = 自动按面尺寸；>0 = 这块所有点都用这个 s）
	v3.31：不再有"全局数量 / 全局手动 s"，一律按碎块设置（默认见 DEFAULT_EMIT_COUNT）
	"""
	if not getattr(settings, "export_emit_points", True):
		return [], ""

	try:
		piece_inv = piece_obj.matrix_world.inverted()
		mesh_to_piece = piece_inv @ mesh_obj.matrix_world
	except Exception:
		return [], ""

	mesh = mesh_obj.data
	group_name = (getattr(settings, "emit_vertex_group", "fx_emit") or "fx_emit").strip()
	if not group_name:
		group_name = "fx_emit"

	# v3.29：按碎块覆盖
	piece_count = _prop_num(piece_obj, "fracture_emit_count", -1)
	piece_scale = _prop_num(piece_obj, "fracture_emit_scale", -1.0)

	# v3.37：数量设成 0 = 这块**完全不导出 emit_points**（手动顶点组也不管）——
	# 用来单独关掉某几块的特效发射点。日志里明确写出来，免得以为是"漏了"。
	if piece_count == 0:
		print("[FractureLab] 特效发射点 '{}'：数量=0，这块不导出 emit_points（特效会用旧单点）".format(
			piece_obj.name))
		return [], ""

	# ① 手动：顶点组（权重 = 优先级/概率）
	manual = []
	# v3.31：只认碎块自己的 fracture_emit_scale；没有就按面自动算
	manual_fixed_s = piece_scale if piece_scale > 0.0 else -1.0

	# v3.32：顶点组可能建在碎块对象自己身上、也可能在它的网格子物体上；
	# 名字大小写/首尾空格也不该影响匹配。找不到时把"该对象上到底有哪些组"打出来。
	vg_candidates = []
	for candidate in [mesh_obj, piece_obj] + list(getattr(piece_obj, "children", []) or []):
		if candidate is None or candidate in vg_candidates:
			continue
		if getattr(candidate, "type", "") == 'MESH':
			vg_candidates.append(candidate)

	vg = None
	vg_reason = ""
	for candidate in vg_candidates:
		vg, vg_reason = _find_emit_vertex_group(candidate, group_name)
		if vg is not None:
			mesh_obj = candidate          # 组在哪个 mesh 上，就用那个 mesh 的顶点
			try:
				mesh_to_piece = piece_obj.matrix_world.inverted() @ mesh_obj.matrix_world
			except Exception:
				pass
			mesh = mesh_obj.data
			break

	try:
		if vg is not None:
			vg_index = vg.index

			for v in mesh.vertices:
				for g in v.groups:
					if g.group != vg_index or g.weight <= 0.001:
						continue
					co = mesh_to_piece @ v.co
					if manual_fixed_s > 0.0:
						point_scale = manual_fixed_s
					else:
						point_scale = _face_scale_at_vertex(mesh, v.index, mesh_to_piece)
					manual.append({
						"p": [round(float(co.x), 2), round(float(co.y), 2), round(float(co.z), 2)],
						"w": round(float(g.weight), 3),
						"s": round(float(point_scale), 2),
					})

					break
			if not manual:
				print("[FractureLab] 特效发射点 '{}'：顶点组 '{}' 存在但 0 个顶点有权重"
					  "（编辑模式选中顶点 → Vertex Groups → Assign，权重别设 0）→ 改用自动采点".format(
						  piece_obj.name, vg.name))
		else:
			print("[FractureLab] 特效发射点 '{}'：{} → 改用自动采点".format(piece_obj.name, vg_reason))
	except Exception as exc:  # noqa: BLE001
		print("[FractureLab] 读顶点组 '{}' 失败（{}），改走自动采点".format(group_name, exc))
		manual = []

	if manual:
		print("[FractureLab] 特效发射点 '{}'：手动 {} 个（顶点组 '{}'，网格 '{}'）".format(
			piece_obj.name, len(manual), vg.name, mesh_obj.name))
		return manual, "manual"

	# ② 自动
	count = piece_count if piece_count >= 0 else DEFAULT_EMIT_COUNT
	if count <= 0:
		return [], ""

	# v3.34：按碎块覆盖优先，其次全局默认
	piece_mode = str(_prop(piece_obj, "fracture_emit_mode", "") or "").upper()
	sample_mode = piece_mode if piece_mode in ('VERTEX', 'FACE') else getattr(settings, "emit_sample_mode", 'VERTEX')

	# ②.a v3.33：顶点模式 —— 只在网格顶点里挑（观感 ≈ 手动标记）
	if sample_mode == 'VERTEX':
		try:
			# 每个顶点：相邻面的面积和（权重，1..2）、相邻最大面尺寸（s）
			adj_area = {}
			adj_extent = {}
			for poly in mesh.polygons:
				vs = list(poly.vertices)
				pts = [mesh_to_piece @ mesh.vertices[i].co for i in vs]
				lo = [min(p[k] for p in pts) for k in range(3)]
				hi = [max(p[k] for p in pts) for k in range(3)]
				extent = max(hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2])
				area = float(getattr(poly, "area", 0.0))
				for vi in vs:
					adj_area[vi] = adj_area.get(vi, 0.0) + area
					adj_extent[vi] = max(adj_extent.get(vi, 0.0), extent)

			max_area = max(adj_area.values()) if adj_area else 1.0
			if max_area <= 0.0:
				max_area = 1.0

			candidates = []
			seen = {}
			for v in mesh.vertices:
				co = mesh_to_piece @ v.co
				key = (round(co.x, 2), round(co.y, 2), round(co.z, 2))
				weight = 1.0 + adj_area.get(v.index, 0.0) / max_area
				ext = adj_extent.get(v.index, 0.0)
				vscale = max(0.6, min(2.0, ext / 64.0)) if ext > 0.0 else 1.0
				if key in seen:
					idx = seen[key]
					prev = candidates[idx]
					candidates[idx] = (prev[0], prev[1] + weight, prev[2])
				else:
					seen[key] = len(candidates)
					candidates.append(((co.x, co.y, co.z), weight, vscale))
		except Exception as exc:  # noqa: BLE001
			print("[FractureLab] 顶点模式采点失败 '{}'：{}（改用面模式）".format(piece_obj.name, exc))
			candidates = []

		if candidates:
			picked = _emit_points_from_vertices(candidates, count, piece_obj.name)
			out = []
			for p, s in picked:
				s_value = piece_scale if piece_scale > 0.0 else s
				out.append({
					"p": [round(p[0], 2), round(p[1], 2), round(p[2], 2)],
					"w": 1.0,
					"s": round(float(s_value), 2),
				})
			if out:
				print("[FractureLab] 特效发射点 '{}'：自动(顶点) {} 个（候选顶点 {} 个）".format(
					piece_obj.name, len(out), len(candidates)))
			return out, ("auto" if out else "")

	# ②.b 面模式：从三角形内部采样
	tris = []
	try:
		# Blender 4.x/5.x 都还有 calc_loop_triangles()；万一以后删了就直接读 loop_triangles
		try:
			mesh.calc_loop_triangles()
		except AttributeError:
			pass
		rot = mesh_to_piece.to_3x3()
		for lt in mesh.loop_triangles:
			if len(lt.vertices) != 3:
				continue
			pts = [mesh_to_piece @ mesh.vertices[i].co for i in lt.vertices]
			p0 = (pts[0].x, pts[0].y, pts[0].z)
			p1 = (pts[1].x, pts[1].y, pts[1].z)
			p2 = (pts[2].x, pts[2].y, pts[2].z)
			n = rot @ lt.normal
			tris.append((p0, p1, p2, _v3_norm((n.x, n.y, n.z)), _tri_area(p0, p1, p2)))
	except Exception as exc:  # noqa: BLE001
		print("[FractureLab] 自动采点失败 '{}'：{}".format(piece_obj.name, exc))
		return [], ""

	points = _emit_points_from_tris(tris, count, piece_obj.name)
	out = []
	for p, s in points:
		# v3.29：这块如果单独设了 s，就全部用它；否则用采点算出来的面尺寸
		s_value = piece_scale if piece_scale > 0.0 else s
		out.append({
			"p": [round(p[0], 2), round(p[1], 2), round(p[2], 2)],
			"w": 1.0,
			"s": round(s_value, 2),
		})
	if out:
		print("[FractureLab] 特效发射点 '{}'：自动 {} 个（数量{}，s{}）".format(
			piece_obj.name, len(out),
			count, "(按面)" if piece_scale <= 0.0 else "={:.2f}(本块)".format(piece_scale)))
	return out, ("auto" if out else "")



def _build_site_json(site_name, nif_name, fragments, adjacency, supported_by, supports,
                     max_hop=3, tolerance=0.5, launch_default=0.0):
    """组装一个 site 的 JSON 字典。fragments 里可以带 impact_vfx / attach_vfx / launch。"""
    # v3.17：运动系统不是 1/2/3 的块从关系网里移除（不支撑、不被支撑、不连锁），
    # 并在 JSON 里写 "motion_system": N，让插件也不释放它（永久保持静止）。
    static_ids = {f["id"] for f in fragments if not _is_dynamic_motion(f.get("motion_system", 1))}

    def _edges(source, fid):
        if fid in static_ids:
            return []
        return sorted(x for x in source.get(fid, set()) if x not in static_ids)

    entries = []
    for f in sorted(fragments, key=lambda x: x["id"]):
        fid = f["id"]
        (bx0, by0, bz0), (bx1, by1, bz1) = _fragment_aabb(f)
        entry = {
            "id": fid,
            "center": [round(c, 3) for c in f["center"]],
            "bounds": [round(bx1 - bx0, 3), round(by1 - by0, 3), round(bz1 - bz0, 3)],
            "neighbors": _edges(adjacency, fid),
            "supported_by": _edges(supported_by, fid),
            "supports": _edges(supports, fid),
            "impact_vfx": f.get("impact_vfx") or [],
            "attach_vfx": f.get("attach_vfx") or [],
        }
        if fid in static_ids:
            entry["motion_system"] = int(f.get("motion_system", 5))
        # v3.25：特效发射点（空列表就不写，保持 JSON 精简）
        if f.get("emit_points"):
            entry["emit_points"] = f["emit_points"]
        # 只有这一块单独设了力度才写 launch，其余走 site 级 launch_default
        if f.get("launch"):
            entry["launch"] = f["launch"]
        # v3.38：力的影响倍率（1.0 = 默认，不写，保持 JSON 精简）
        force_scale = float(f.get("force", 1.0) or 1.0)
        if abs(force_scale - 1.0) > 0.001:
            entry["force"] = round(force_scale, 3)
        # v3.42：法术/龙吼自旋（<0 = 跟随 INI，不写，保持 JSON 精简）
        blast_spin = float(f.get("blast_spin", -1.0))
        if blast_spin >= 0.0:
            entry["blast_spin"] = round(blast_spin, 1)
        entries.append(entry)

    site = {
        "site": site_name,
        "nif": nif_name,
        "max_hop": int(max_hop),
        "tolerance": float(tolerance),
        "fragments": entries,
    }
    if launch_default and float(launch_default) > 0.0:
        site["launch_default"] = float(launch_default)
    return site

COLLISION_OBJECT_FLAGS = [
    ("co_active", "ACTIVE (1)", "碰撞体生效", 1),
    ("co_notify", "NOTIFY (0x4)", "接触通知", 1 << 2),
    ("co_set_local", "SET_LOCAL (0x8)", "使用本地变换", 1 << 3),
    ("co_dbg_display", "DBG_DISPLAY (0x10)", "调试显示", 1 << 4),
    ("co_use_vel", "USE_VEL (0x20)", "使用速度", 1 << 5),
    ("co_reset", "RESET (0x40)", "重置", 1 << 6),
    ("co_sync_on_update", "SYNC_ON_UPDATE (0x80)", "场景更新时同步变换", 1 << 7),
    ("co_anim_targeted", "ANIM_TARGETED (0x400)", "被动画驱动", 1 << 10),
    ("co_dismembered_limb", "DISMEMBERED_LIMB (0x800)", "断肢", 1 << 11),
]
CO_FLAG_NAMES = {
    "co_active": "ACTIVE",
    "co_notify": "NOTIFY",
    "co_set_local": "SET_LOCAL",
    "co_dbg_display": "DBG_DISPLAY",
    "co_use_vel": "USE_VEL",
    "co_reset": "RESET",
    "co_sync_on_update": "SYNC_ON_UPDATE",
    "co_anim_targeted": "ANIM_TARGETED",
    "co_dismembered_limb": "DISMEMBERED_LIMB",
}


def _wrap_sites(sites, nif_name="", version=1):
    """JSON 顶层结构。"""
    return {
        "version": version,
        "nif": nif_name,
        "sites": sites,
    }


# ---------------------------------------------------------------------------
# bpy 侧：扫场景里的 _i/_f 配对，读碎块顶点，组装 JSON
# ---------------------------------------------------------------------------
def _iter_sites(settings):
    """遍历场景里所有 <名>_i / <名>_f 配对。"""
    try:
        objects = bpy.data.objects
    except Exception:
        return
    suffix = settings.intact_suffix
    if not suffix:
        return
    for obj in objects:
        name = obj.name
        if not name.endswith(suffix):
            continue
        base = name[:-len(suffix)]
        if not base:
            continue
        group = objects.get(base + settings.fracture_suffix)
        if group is None:
            continue
        yield base, obj, group


def _mesh_of(piece):
    if piece.type == 'MESH' and piece.data is not None:
        return piece
    for sub in piece.children:
        if sub.type == 'MESH' and sub.data is not None:
            return sub
    return None


def _prop(obj, key, default=None):
    """安全读取 ID 自定义属性（bpy 对象和测试里的假对象都适用）。"""
    try:
        value = obj.get(key, default)
        return value if value is not None else default
    except Exception:
        return default


def _prop_num(obj, key, default):
    """读数值自定义属性：**只有"没有这个属性"才用 default，0 必须原样返回**。

    （v3.37：以前到处写 `_prop(...) or -1`，0 是 falsy 会被吃成 -1 ——
     "把数量设成 0" 就变成了"用默认 3"，这正是用户报的那个 bug。）
    """
    value = _prop(obj, key, None)
    if value is None:
        return default
    try:
        return type(default)(value)
    except Exception:  # noqa: BLE001
        return default


def _collect_site_fragments(settings, group_obj):
    """读碎块网格顶点，坐标空间 = _f 节点的局部空间（和 JSON 约定一致）。"""
    from mathutils import Matrix

    inv = group_obj.matrix_world.inverted() if group_obj else Matrix.Identity(4)
    fragments = []

    for child in group_obj.children:
        mesh_obj = _mesh_of(child)
        if mesh_obj is None:
            continue

        xform = inv @ mesh_obj.matrix_world
        try:
            verts = [tuple(xform @ v.co) for v in mesh_obj.data.vertices]
        except Exception:
            continue
        if not verts:
            continue

        xs = [v[0] for v in verts]
        ys = [v[1] for v in verts]
        zs = [v[2] for v in verts]
        center = ((min(xs) + max(xs)) * 0.5,
                  (min(ys) + max(ys)) * 0.5,
                  (min(zs) + max(zs)) * 0.5)

        # v3.25：特效发射点（手动画的顶点组优先，否则自动采点），碎块节点局部空间
        emit_points, emit_src = _emit_points_for_piece(child, mesh_obj, settings)

        # 特效按碎块 NiNode 上保存的自定义属性读取
        fragments.append({
            "id": child.name,
            "verts": verts,
            "center": center,
            "emit_points": emit_points,
            "emit_src": emit_src,
            "motion_system": _piece_motion_system(child, settings),
            "impact_vfx": _vfx_entries(_prop(child, "fracture_impact", ""),
                                       float(_prop(child, "fracture_impact_dur", -1.0)), False,
                                       float(_prop(child, "fracture_impact_scale", 1.0))),
            "attach_vfx": _vfx_entries(_prop(child, "fracture_attach", ""),
                                       float(_prop(child, "fracture_attach_dur", 5.0)), True,
                                       float(_prop(child, "fracture_attach_scale", 1.0))),
            # 初始弹射：fracture_launch 是这一块的力度；>0 才写进 JSON
            "launch": _fragment_launch(settings, child),
            # v3.38：力的影响倍率（JSON 的 "force"，1.0 = 正常；越大越容易被爆炸/龙吼推飞）
            "force": _piece_force_scale(child),
            # v3.40：每块的「法术/龙吼自旋」（度/秒）；-1 = 不写，插件用 INI 的 fBlastSpin
            "blast_spin": _piece_blast_spin(child),
        })
        # v3.40：-1 时保持 JSON 精简（不写这个字段）
        if fragments[-1]["blast_spin"] < 0.0:
            fragments[-1].pop("blast_spin", None)
    return fragments


def _emit_summary_text(name, count_text, scale_text, mode_text, force_text, spin_text):
    """面板「按碎块」汇总行（v3.43：抽成独立函数，避免面板里格式化写错把整个 draw 打断）。"""
    return "{}：数量={}  s={}  采样={}  力={:.2f}  自旋={}".format(
        name, count_text, scale_text, mode_text, float(force_text), spin_text)


def _piece_blast_spin(piece):
    """每块的「法术/龙吼自旋」（度/秒，v3.40）。

    读碎块对象上的自定义属性 fracture_blast_spin；没有就是 -1（跟随 INI 的 fBlastSpin）。
    """
    value = _prop(piece, "fracture_blast_spin", None)
    if value is None:
        return -1.0
    try:
        value = float(value)
    except Exception:  # noqa: BLE001
        return -1.0
    return max(-1.0, min(5000.0, value))


def _piece_force_scale(piece):
    """每块碎块对"外力（爆炸/龙吼）"的敏感度倍率（v3.38）。

    读碎块对象上的自定义属性 fracture_force；没有就是 1.0（原有行为）。
    0 = 完全不被冲击推动（但仍可被直接命中打碎）。
    """
    value = _prop(piece, "fracture_force", None)
    if value is None:
        return 1.0
    try:
        value = float(value)
    except Exception:  # noqa: BLE001
        return 1.0
    return max(0.0, min(1000.0, value))


def _fragment_launch(settings, child):
    """读这一块碎块的弹射设置；没有单独设置就返回 None（用 site 默认值）。"""
    speed = float(_prop(child, "fracture_launch", 0.0) or 0.0)
    if speed <= 0.0:
        return None
    return {
        "speed": speed,
        "up": float(_prop(child, "fracture_launch_up", getattr(settings, "launch_up", 0.25))),
        "spread": float(_prop(child, "fracture_launch_spread", getattr(settings, "launch_spread", 8.0))),
        "spin": float(_prop(child, "fracture_launch_spin", getattr(settings, "launch_spin", 40.0))),
    }


def _build_graph_json(settings, nif_name=""):
    """把场景里所有 site 组装成一份 JSON 文档。"""
    tolerance = float(settings.adjacency_tolerance)
    sites = []

    for base, _intact_obj, group_obj in _iter_sites(settings):
        fragments = _collect_site_fragments(settings, group_obj)
        if not fragments:
            continue
        static_count = sum(1 for f in fragments if not _is_dynamic_motion(f.get("motion_system", 1)))
        if static_count:
            print("[FractureLab] site '{}': {} 块运动系统为静态（非 1/2/3），已移出关系网".format(base, static_count))
        adjacency = _compute_adjacency(fragments, tolerance)
        supported_by, supports = _compute_support(fragments, adjacency)
        sites.append(_build_site_json(base, nif_name, fragments, adjacency,
                                      supported_by, supports,
                                      int(settings.max_hop), tolerance,
                                      float(getattr(settings, "launch_speed", 0.0))))
    return _wrap_sites(sites, nif_name)


def _write_graph_json(settings, path, nif_name=""):
    import json

    data = _build_graph_json(settings, nif_name or os.path.basename(path))
    if not data["sites"]:
        print("[FractureLab] 场景里没有找到 _i/_f 配对，跳过 JSON")
        return 0

    with open(path, "w", encoding="utf-8") as fh:
        json.dump(data, fh, ensure_ascii=False, indent=2)

    total = sum(len(s["fragments"]) for s in data["sites"])
    print("[FractureLab] 已写出 {}（{} 个 site，{} 个碎块）".format(path, len(data["sites"]), total))
    emit_total = sum(len(f.get("emit_points") or []) for s in data["sites"] for f in s["fragments"])
    emit_pieces = sum(1 for s in data["sites"] for f in s["fragments"] if f.get("emit_points"))
    if emit_total:
        manual_pieces = sum(1 for s in data["sites"] for f in s["fragments"] if f.get("emit_src") == "manual")
        auto_pieces = sum(1 for s in data["sites"] for f in s["fragments"] if f.get("emit_src") == "auto")
        print("[FractureLab] 特效发射点：{} 块共 {} 个点（手动 {} 块 / 自动 {} 块）".format(
            emit_pieces, emit_total, manual_pieces, auto_pieces))
    return len(data["sites"])


# ===========================================================================
# 导出后修正
# ===========================================================================
def _nif_api():
    try:
        from io_scene_nifly.pyn.pynifly import NifFile
        return NifFile
    except Exception:
        pass
    try:
        from pyn.pynifly import NifFile
        return NifFile
    except Exception:
        return None


def _shape_bounds(shape):
    verts = getattr(shape, "vertices", None)
    if not verts:
        return None
    xs = [float(v[0]) for v in verts]
    ys = [float(v[1]) for v in verts]
    zs = [float(v[2]) for v in verts]
    return ((max(xs) - min(xs)) * 0.5,
            (max(ys) - min(ys)) * 0.5,
            (max(zs) - min(zs)) * 0.5)


def _box_inertia(half, mass):
    hx, hy, hz = half
    return (mass / 3.0 * (hy * hy + hz * hz),
            mass / 3.0 * (hx * hx + hz * hz),
            mass / 3.0 * (hx * hx + hy * hy))


def _inertia_matrix(props, body, mass):
    mode = getattr(props, "inertia_mode", 'UNIT')
    if mode == 'UNIT':
        return IDENTITY_MATRIX
    if mode == 'CUSTOM':
        a, b, c = getattr(props, "inertia_custom", (1.0, 1.0, 1.0))
        return (a, 0.0, 0.0, 0.0,
                0.0, b, 0.0, 0.0,
                0.0, 0.0, c, 0.0)
    half = _shape_bounds(body.shape) if getattr(body, "shape", None) is not None else None
    if half is None or mass <= 0.0:
        return IDENTITY_MATRIX
    ixx, iyy, izz = _box_inertia(half, mass)
    return (ixx, 0.0, 0.0, 0.0,
            0.0, iyy, 0.0, 0.0,
            0.0, 0.0, izz, 0.0)


def _body_field_values(props, settings, a_is_intact=False):
    """把一个碰撞体的参数翻译成 bhkRigidBody 的属性值。

    props 是这一块碰撞体自己的 MOD_RigidProps。
    v3.22：不再有 `intact_layer` / `intact_collision_filter_flags` 这类站点级覆盖 ——
    `_i` 和碎块一样，层 / flags / 形状全部以这块碰撞体自己的参数为准。

    a_is_intact = True 时（节点名以完整模型后缀结尾），按"静态"处理：
    pyNifly 写死解析出来的是动态刚体，如果不在导出后改回 MO_SYS_FIXED，
    游戏里 _i 会自己往下掉，还会带着整份引用的根节点一起动。
    """
    values = {
        "motionSystem": MOTION_SYSTEM_VALUES[props.motion_system],
        "collisionFilter_layer": LAYER_VALUES[props.collision_layer],
        "collisionFilter_group": int(props.collision_group),
        "collisionFilter_flags": int(props.collision_filter_flags),
        "collisionFilterCopy_layer": LAYER_VALUES[props.collision_layer],
        "collisionFilterCopy_group": int(props.collision_group),
        "collisionFilterCopy_flags": int(props.collision_filter_flags),
        "collisionResponse": RESPONSE_VALUES[props.collision_response],
        "broadPhaseType": BROADPHASE_VALUES[props.broad_phase],
        "qualityType": QUALITY_VALUES[props.quality_type],
        "deactivatorType": DEACTIVATOR_VALUES[props.deactivator_type],
        "solverDeactivation": SOLVER_VALUES[props.solver_deactivation],
        "autoRemoveLevel": int(props.auto_remove_level),
        "bodyFlags": int(props.body_flags),
        "processContactCallbackDelay": int(props.contact_callback_delay),
        "numShapeKeysInContactPointProps": int(props.num_shape_keys),
        "forceCollideOntoPpu": 1 if props.force_collide_onto_ppu else 0,
        "responseModifierFlag": int(props.response_modifier_flag),
        "penetrationDepth": float(props.penetration_depth),
        "rollingFrictionMult": float(props.rolling_friction_multiplier),
        "timeFactor": float(props.time_factor),
        "gravityFactor": float(props.gravity_factor),
        "linearDamping": float(props.linear_damping),
        "angularDamping": float(props.angular_damping),
        "maxLinearVelocity": float(props.max_linear_velocity),
        "maxAngularVelocity": float(props.max_angular_velocity),
        "mass": float(props.mass),
        "friction": float(props.friction),
        "restitution": float(props.restitution),
    }

    if a_is_intact:
        # 完整模型的 Motion System 按这一块自己的值写（面板设 FIXED 就写 FIXED）。
        # quality 跟着运动系统走：
        #   FIXED  → MO_QUAL_FIXED（静态体该有的档）
        #   动态   → 用面板里的 quality（默认 DEBRIS），否则动态刚体带静态档会穿地
        if values["motionSystem"] == MOTION_SYSTEM_VALUES["FIXED"]:
            values["qualityType"] = QUALITY_VALUES["FIXED"]
        # v3.22：层 / filter flags / 形状全部以这块碰撞体自己的参数为准
        # （以前这里会用 settings.intact_layer / intact_collision_filter_flags 覆盖，
        #  导致"每节点自定义"对 _i 失效；已删除那两个站点级设置）。
    return values


def _patch_shape_radius_bytes(path, material, old_radius, new_radius):
    """bhkConvexVerticesShape 开头是 material(u32) + radius(f32)，按锚点改写。"""
    if abs(old_radius - new_radius) < 1e-5:
        return 0
    data = bytearray(open(path, "rb").read())
    needle = struct.pack("<I", int(material)) + struct.pack("<f", float(old_radius))
    replacement = struct.pack("<f", float(new_radius))
    count = 0
    idx = data.find(needle)
    while idx >= 0:
        data[idx + 4:idx + 8] = replacement
        count += 1
        idx = data.find(needle, idx + 8)
    if count:
        open(path, "wb").write(data)
    return count


def _strict_props_for_node(node_name):
    """v3.21：只在真的找到"这个节点的碰撞体对象"时返回它的参数。

    返回 (props, 来源说明)；找不到返回 (None, None)。
    查找顺序：
      1. 按脚本的命名约定 `bhkConvexVerticesShape_<节点>` / `bhkMoppBvTreeShape_<节点>`；
      2. 按"碰撞体挂在哪个节点下"（父对象名 == 节点名）—— 用户改了碰撞体名字也能命中；
      3. 名字以 `_<节点>` 结尾。
    以前只有第 1 条，名字对不上就会**静默**退回场景默认值，面板选 MOPP 也不生效。
    """
    for obj_name in ("bhkConvexVerticesShape_{}".format(node_name), "bhkMoppBvTreeShape_{}".format(node_name)):
        obj = bpy.data.objects.get(obj_name)
        if obj is not None and hasattr(obj, "mod_rigid"):
            return obj.mod_rigid, obj.name

    for obj in bpy.data.objects:
        if not hasattr(obj, "mod_rigid"):
            continue
        parent = getattr(obj, "parent", None)
        if parent is not None and getattr(parent, "name", None) == node_name:
            return obj.mod_rigid, obj.name

    suffix = "_" + node_name
    for obj in bpy.data.objects:
        if hasattr(obj, "mod_rigid") and obj.name.endswith(suffix):
            return obj.mod_rigid, obj.name

    return None, None


def _props_for_node(node_name, settings):
    """按 NIF 节点名找对应的 Blender 碰撞体，返回它自己的刚体参数。

    找不到（比如场景已关掉、只重写已有 NIF）就用场景里的"新建默认值"。
    """
    try:
        obj = bpy.data.objects.get("bhkConvexVerticesShape_{}".format(node_name))
    except Exception:
        obj = None
    if obj is not None and hasattr(obj, "mod_rigid"):
        return obj.mod_rigid
    return getattr(settings, "rigid_defaults", None)


def _intact_mesh_nodes(nif, a_node_name):
    """收集完整模型节点下面【所有】网格节点（BSTriShape / BSDynamicTriShape）。

    v3.18：以前只取第一个直接子形状，多形状的完整模型会只生成"半个"碰撞。
    现在会遍历整棵子树（支持中间夹 NiNode 的结构），全部交给调用方合并。
    """
    out = []
    for other in nif.nodes.values():
        if type(other).__name__ not in ("BSTriShape", "BSDynamicTriShape"):
            continue
        node = getattr(other, "parent", None)
        guard = 0
        while node is not None and guard < 64:
            guard += 1
            if getattr(node, "name", None) == a_node_name:
                out.append(other)
                break
            node = getattr(node, "parent", None)
    return out


def _intact_mesh_node(nif, a_node_name):
    """兼容旧调用点：返回第一个网格节点。"""
    nodes = _intact_mesh_nodes(nif, a_node_name)
    return nodes[0] if nodes else None


def _apply_node_transform(node, a_v):
    """v 在 node 的局部空间 → node 父节点的局部空间。"""
    try:
        xf = node.transform
        r = xf.rotation
        s = float(xf.scale)
        t = xf.translation
        return (
            t[0] + s * (r[0][0] * a_v[0] + r[0][1] * a_v[1] + r[0][2] * a_v[2]),
            t[1] + s * (r[1][0] * a_v[0] + r[1][1] * a_v[1] + r[1][2] * a_v[2]),
            t[2] + s * (r[2][0] * a_v[0] + r[2][1] * a_v[1] + r[2][2] * a_v[2]),
        )
    except Exception:
        return (a_v[0], a_v[1], a_v[2])


def _mesh_verts_in_root_space(mesh_node, a_root_name):
    """把网格顶点换算到"碰撞体所在节点"（_i）的局部空间。

    v3.18：支持中间夹着 NiNode 的结构（逐级把父节点变换乘上去）。
    找不到根时退回旧行为（只用网格自己的变换）。
    """
    chain = []
    node = mesh_node
    guard = 0
    hit_root = False
    while node is not None and guard < 64:
        guard += 1
        if getattr(node, "name", None) == a_root_name:
            hit_root = True
            break
        chain.append(node)
        node = getattr(node, "parent", None)

    verts = list(getattr(mesh_node, "verts", None) or [])
    if not hit_root:
        return [_apply_node_transform(mesh_node, v) for v in verts]

    out = []
    for v in verts:
        p = (v[0], v[1], v[2])
        for item in chain:  # mesh → 它的父 → … → root 的直接子节点
            p = _apply_node_transform(item, p)
        out.append(p)
    return out


def _node_local_vert(a_mesh_node, a_v):
    """网格顶点 → 它父节点（也就是碰撞体所在节点）的局部坐标。"""
    return _apply_node_transform(a_mesh_node, a_v)


def _mopp_api():
    """拿到 (bhkMoppBvTreeShape 类, HAVOC_SCALE_FACTOR)。

    **绝对不要 `import pyn.blocks.collision`**：pyn 的 blocks 之间有循环 import，
    直接以它作为入口会报
    `cannot import name 'bhkShape' from partially initialized module`。
    正确入口是 `pynifly`（它按 base→collision→nodes… 的顺序把 blocks 全部加载完），
    加载完之后 `blocks.collision` 里就有 `bhkMoppBvTreeShape` 了。
    """
    import sys as _sys
    import importlib as _importlib

    NifFile = _nif_api()
    module_name = getattr(NifFile, "__module__", "") if NifFile is not None else ""

    roots = []
    if module_name.endswith(".pynifly"):
        roots.append(module_name[: -len(".pynifly")])
    for root in ("io_scene_nifly.pyn", "pyn"):
        if root not in roots:
            roots.append(root)

    cls = None
    sf = 0.0
    for root in roots:
        pynifly_mod = _sys.modules.get(root + ".pynifly")
        if pynifly_mod is None:
            try:
                pynifly_mod = _importlib.import_module(root + ".pynifly")
            except Exception:
                pynifly_mod = None
        if pynifly_mod is None:
            continue
        if cls is None:
            cls = getattr(pynifly_mod, "bhkMoppBvTreeShape", None)
        if not sf:
            sf = float(getattr(pynifly_mod, "HAVOC_SCALE_FACTOR", 0) or 0)
        if cls is None:
            coll = _sys.modules.get(root + ".blocks.collision")
            if coll is not None and hasattr(coll, "bhkMoppBvTreeShape"):
                cls = getattr(coll, "bhkMoppBvTreeShape")
        if cls is not None:
            break

    if cls is None:
        raise RuntimeError("找不到 bhkMoppBvTreeShape（pynifly 未加载完成）")
    return cls, sf or 70.0


def _swap_intact_collisions(nif, settings):
    """把完整模型（_i）的凸包碰撞换成三角网 MOPP（每三角形带材质）。

    原版引擎对"固定不动的物体"走三角网碰撞那条路（每三角形有 material），
    凸包没有三角形材质，于是法术击中时找不到 impact data → 不出 decal。
    换成 bhkMoppBvTreeShape + bhkCompressedMeshShape 后,decal 就正常了。

    v3.18：`_i` 下面有多个 BSTriShape 时，把它们的顶点/三角形**合并**成一份 MOPP。
    插件只管理 `_i` 自己那一颗刚体（完整模型必须是单碰撞体），所以多形状必须合并；
    只取第一个形状会让碰撞只剩一半。
    """
    try:
        mopp_cls, sf = _mopp_api()
    except Exception as exc:  # noqa: BLE001
        print("[FractureLab] 换三角网碰撞失败（拿不到 pyNifly 的 MOPP API）:", exc)
        return 0

    suffix = getattr(settings, "intact_suffix", "_i") or "_i"
    intact_nodes = [(name, node) for name, node in list(nif.nodes.items())
                    if name.endswith(suffix)]
    if not intact_nodes:
        print("[FractureLab] 三角网碰撞：NIF 里没有以 '{}' 结尾的节点，跳过".format(suffix))
        return 0

    swapped = 0
    for name, node in intact_nodes:
        col = getattr(node, "collision_object", None)
        body = getattr(col, "body", None) if col is not None else None
        if body is None:
            print("[FractureLab] 三角网碰撞：'{}' 没有碰撞刚体，跳过".format(name))
            continue
        convex = _mopp_from_node(nif, name, body, sf, mopp_cls)
        if convex:
            swapped += 1
    if swapped:
        print("[FractureLab] 三角网碰撞：{} 个 _i 节点，替换 {} 个".format(
            len(intact_nodes), swapped))
    else:
        print("[FractureLab] 三角网碰撞：{} 个 _i 节点，一个都没替换（看上面的跳过原因）".format(
            len(intact_nodes)))
    return swapped


def _mopp_from_node(nif, a_node_name, a_body, a_sf, a_mopp_cls):
    """把一个节点的凸包碰撞换成三角网（合并它子树下所有网格）。

    v3.20：抽出来给两处复用 —— `4b` 按钮，以及「Collision Shape = MOPP」的逐节点转换。
    返回 True = 真的换了。
    """
    body = a_body
    shape = getattr(body, "shape", None)
    shape_type = type(shape).__name__ if shape is not None else "None"
    if shape_type == "bhkMoppBvTreeShape":
        return False  # 已经是三角网
    if shape_type != "bhkConvexVerticesShape":
        print("[FractureLab] 三角网碰撞：'{}' 当前形状是 {}（不是凸包，跳过）".format(
            a_node_name, shape_type))
        return False

    mesh_nodes = _intact_mesh_nodes(nif, a_node_name)
    if not mesh_nodes:
        print("[FractureLab] 三角网碰撞：'{}' 下面找不到网格节点（跳过）".format(a_node_name))
        return False

    # v3.18：把该节点下【所有】形状合并成一份三角网。
    # 插件只管理节点自己那一颗刚体，所以完整模型必须是"单碰撞体"；
    # 多形状的房子如果只取第一个形状，碰撞就只有一半（打另一半没反应）。
    hk_verts = []
    merged_tris = []
    used_shapes = 0
    for mesh_node in mesh_nodes:
        part_verts = list(getattr(mesh_node, "verts", None) or [])
        part_tris = list(getattr(mesh_node, "tris", None) or [])
        if not part_verts or not part_tris:
            continue
        base = len(hk_verts)
        for local in _mesh_verts_in_root_space(mesh_node, a_node_name):
            hk_verts.append((local[0] / a_sf, local[1] / a_sf, local[2] / a_sf))
        for t in part_tris:
            merged_tris.append((int(t[0]) + base, int(t[1]) + base, int(t[2]) + base))
        used_shapes += 1

    if not hk_verts or not merged_tris:
        print("[FractureLab] 三角网碰撞：'{}' 的网格没有三角形（跳过）".format(a_node_name))
        return False

    material = int(getattr(shape.properties, "bhkMaterial", 0))
    radius = float(getattr(shape.properties, "bhkRadius", 0.05))

    try:
        mopp = a_mopp_cls.Create(
            nif, hk_verts, merged_tris, "SKYRIMSE",
            radius=radius, material=material,
            face_materials=[material] * len(merged_tris),
            parent=body)
        body.properties.shapeID = mopp.id
        body.write_properties()
        print("[FractureLab] '{}' 的碰撞换成三角网：{} 个形状 / {} 顶点 / {} 三角形，材质 0x{:X}".format(
            a_node_name, used_shapes, len(hk_verts), len(merged_tris), material))
        return True
    except Exception as exc:  # noqa: BLE001
        print("[FractureLab] '{}' 换三角网碰撞失败，保留凸包: {}".format(a_node_name, exc))
        return False


def _apply_requested_mopp(nif, settings):
    """v3.20：按每个碰撞体面板上的 `Collision Shape = MOPP` 把凸包换成三角网。

    Havok 的动态刚体不支持三角网，所以**运动系统是动态的块会被跳过**（保持凸包），
    并打印原因 —— 绝不为了"能转"而悄悄改运动系统。

    v3.21：每个碰撞体都打一行 `当前 / 面板 / 来源 / motion`，面板没生效时能直接看出原因
    （最常见的是"来源=默认值"：碰撞体对象名和节点名对不上，以前会静默退回默认值）。
    """
    try:
        mopp_cls, sf = _mopp_api()
    except Exception as exc:  # noqa: BLE001
        print("[FractureLab] 逐节点 MOPP 转换跳过（拿不到 pyNifly 的 MOPP API）:", exc)
        return 0

    converted = 0
    skipped_dynamic = 0
    not_found = 0
    for name, node in list(nif.nodes.items()):
        col = getattr(node, "collision_object", None)
        body = getattr(col, "body", None) if col is not None else None
        if body is None:
            continue
        shape = getattr(body, "shape", None)
        shape_type = type(shape).__name__ if shape is not None else "-"

        props, src = _strict_props_for_node(name)
        if props is None:
            props = getattr(settings, "rigid_defaults", None)
            src = "默认值（没找到这个节点的碰撞体对象）"
            not_found += 1
        requested = getattr(props, "collision_shape", "CONVEX") if props is not None else "CONVEX"
        # v3.24：以**已经写进 NIF 的** motionSystem 为准（1/2/3/6 = 动态类，Havok 不支持三角网）。
        # 面板值可能和最终写入值不一致（之前就因为查找别名不同出现过 MOPP + DYNAMIC）。
        written_motion = getattr(body.properties, "motionSystem", None)
        panel_motion = getattr(props, "motion_system", "?") if props is not None else "?"
        print("[FractureLab] 碰撞体 '{}': 当前={} 面板={} 来源={} 面板motion={} 写入motion={}".format(
            name, shape_type, requested, src, panel_motion, written_motion))

        if requested != 'MOPP':
            continue
        if isinstance(written_motion, int) and written_motion in (1, 2, 3, 6):
            print("[FractureLab] '{}' 最终的运动系统是动态（motionSystem={}）：Havok 不支持动态三角网，"
                  "保持凸包（想用 MOPP 就把这块的 Motion System 设成 FIXED/KEYFRAMED，"
                  "并让它成为锁定块）".format(name, written_motion))
            skipped_dynamic += 1
            continue
        if _mopp_from_node(nif, name, body, sf, mopp_cls):
            converted += 1

    if converted or skipped_dynamic or not_found:
        print("[FractureLab] 逐节点 MOPP：转换 {} 个，运动系统是动态跳过 {} 个，找不到碰撞体对象 {} 个".format(
            converted, skipped_dynamic, not_found))
    return converted


def _postprocess_export(path, settings):
    """导出后把刚体参数写进 NIF。返回 (刚体数, 半径改写数)。"""
    NifFile = _nif_api()
    if NifFile is None:
        print("[FractureLab] 找不到 pyNifly 的 Python API，跳过刚体参数修正")
        return 0, 0

    nif = NifFile(path)
    bodies = 0
    failed = 0
    intact_bodies = 0
    intact_motion = "?"
    radius_jobs = []

    for node in nif.nodes.values():
        col = node.collision_object
        if col is None or getattr(col, "body", None) is None:
            continue
        body = col.body
        p = body.properties

        # 节点名决定这份刚体按"完整模型"还是"碎块"处理，以及用哪一份参数
        node_name = node.name or ""
        is_intact = bool(settings.intact_suffix) and node_name.endswith(settings.intact_suffix)
        # v3.24：先用"严格查找"（父对象名 / 名字后缀都能命中），和逐节点 MOPP 用同一份参数。
        # 以前这里只用 `bhkConvexVerticesShape_<节点>` 一种名字，名字对不上就退回场景默认值，
        # 结果同一个节点"形状按面板、运动系统按默认值" —— 会出现 MOPP + DYNAMIC 的非法组合。
        props, props_src = _strict_props_for_node(node_name)
        if props is None:
            props = _props_for_node(node_name, settings)
            props_src = "默认值"
        if props is None:
            continue
        field_values = _body_field_values(props, settings, is_intact)
        if is_intact:
            intact_bodies += 1
            intact_motion = getattr(props, "motion_system", "?")

        for field, value in field_values.items():
            try:
                if hasattr(p, field):
                    setattr(p, field, value)
            except Exception:
                failed += 1

        matrix = _inertia_matrix(props, body, float(field_values["mass"]))
        for i, v in enumerate(matrix):
            p.inertiaMatrix[i] = v

        # 生成时不带初速度，避免自己滑走
        for attr in ("linearVelocity", "angularVelocity", "center"):
            arr = getattr(p, attr, None)
            if arr is not None:
                for i in range(4):
                    arr[i] = 0.0

        # 注意：只能写 body 块；对 bhkCollisionObject 调 write_properties()
        # 会把 target/body 链接写坏、整个碰撞被丢弃（实测）。
        body.write_properties()
        bodies += 1

        shape = getattr(body, "shape", None)
        if shape is not None and hasattr(shape.properties, "bhkRadius"):
            radius_jobs.append((int(shape.properties.bhkMaterial),
                                float(shape.properties.bhkRadius),
                                float(props.bhk_radius)))

    # v3.20：先按每个碰撞体自己的 `Collision Shape` 走一遍
    # （面板里逐节点指定 MOPP 的块，在这里转成三角网；动态块会被跳过并打印原因）。
    by_panel = _apply_requested_mopp(nif, settings)

    # v3.22：`intact_mesh_collision` 站点级开关已删除 —— _i 的碰撞形状一律按
    # 「这块碰撞体自己的 Collision Shape」决定（新建 _i 默认就是 MOPP）。
    # 这里只提示"_i 用凸包导出"的情况（否则法术/血迹 decal 会缺失）。
    for name, node in list(nif.nodes.items()):
        if not name.endswith(getattr(settings, "intact_suffix", "_i") or "_i"):
            continue
        col = getattr(node, "collision_object", None)
        body = getattr(col, "body", None) if col is not None else None
        shape = getattr(body, "shape", None) if body is not None else None
        if shape is None:
            continue
        if type(shape).__name__ == "bhkConvexVerticesShape":
            print("[FractureLab] 注意：'{}' 是用【凸包】导出的 —— 原版法术/血迹 decal 拿不到。"
                  "想用三角网就把该碰撞体的 Collision Shape 改成 MOPP（或导出后点 4b）".format(name))

    if by_panel:
        print("[FractureLab] 三角网汇总：按面板设置转换 {} 个".format(by_panel))

    nif.filepath = path
    nif.save()

    patched = 0
    for material, old_radius, new_radius in radius_jobs:
        patched += _patch_shape_radius_bytes(path, material, old_radius, new_radius)

    print(f"[FractureLab] 已写入 {bodies} 个刚体（跳过 {failed} 个不支持的字段），"
          f"其中 {intact_bodies} 个完整模型刚体（运动系统={intact_motion}）；"
          f"三角网碰撞 {by_panel} 个；半径改写 {patched} 处")

    # v3.36：导出后核对节点名 —— 空名字说明对象名丢了（或某些节点被合并），
    # 插件按 "_i"/"_f" 后缀找不到，游戏里就等于没接管。
    try:
        empty_names = [n for n in nif.nodes if not (n or "").strip()]
        intact_names = [n for n in nif.nodes if (n or "").endswith(settings.intact_suffix)]
        pieces_group = [n for n in nif.nodes if (n or "").endswith(settings.fracture_suffix)]
        print("[FractureLab] 节点名检查：{} 个节点，空名字 {} 个；_i={}，_f={}".format(
            len(nif.nodes), len(empty_names), intact_names, pieces_group))
        if empty_names:
            print("[FractureLab] ⚠ 有 {} 个节点没有名字（NifSkope 里会显示为空）——"
                  "通常是 Blender 里对应对象被改名/删空；请检查这些块".format(len(empty_names)))
    except Exception as exc:  # noqa: BLE001
        print("[FractureLab] 节点名检查失败：{}".format(exc))

    return bodies, patched


# ===========================================================================
# 场景搭建（原有逻辑）
# ===========================================================================
def _deselect_all():
    for obj in bpy.context.selected_objects:
        obj.select_set(False)


def _set_active(context, obj):
    context.view_layer.objects.active = obj
    obj.select_set(True)


def _preserve_parent(obj, parent):
    world = obj.matrix_world.copy()
    obj.parent = parent
    obj.matrix_world = world


def _get_root(context):
    root_name = "DestructionRoot"
    root = bpy.data.objects.get(root_name)
    if not root:
        root = bpy.data.objects.new(root_name, None)
        context.collection.objects.link(root)
    # BSXFlags 由用户在 NifSkope 里处理；脚本不再自动生成，根节点保持 NiNode。
    root["pynBlockName"] = "NiNode"
    root["pynRoot"] = True
    return root


def _make_safe_collision_mesh(source_obj, name, depsgraph):
    """直接使用原网格作为碰撞体，保证贴合；顶点中心归零。"""
    eval_obj = source_obj.evaluated_get(depsgraph)
    eval_mesh = eval_obj.to_mesh()
    try:
        bm = bmesh.new()
        bm.from_mesh(eval_mesh)

        if not bm.verts:
            raise RuntimeError("Mesh has no vertices")

        bm.transform(eval_obj.matrix_world)

        min_v = mathutils.Vector((float('inf'),) * 3)
        max_v = mathutils.Vector((float('-inf'),) * 3)
        for v in bm.verts:
            for i in range(3):
                min_v[i] = min(min_v[i], v.co[i])
                max_v[i] = max(max_v[i], v.co[i])

        center = (min_v + max_v) / 2.0
        for v in bm.verts:
            v.co -= center

        bmesh.ops.triangulate(bm, faces=bm.faces)

        mesh = bpy.data.meshes.new(name)
        bm.to_mesh(mesh)
        bm.free()

        mesh.materials.clear()
        while mesh.uv_layers:
            mesh.uv_layers.remove(mesh.uv_layers[0])
        mesh.uv_layers.new(name="UVMap")
        for loop in mesh.loops:
            mesh.uv_layers[0].data[loop.index].uv = (0.0, 0.0)
        return mesh
    finally:
        eval_obj.to_mesh_clear()


def _collision_flags_string(props):
    """碰撞对象 flags（bhkCollisionObject.flags）→ pyNifly 认识的字符串。

    返回 None = 保持原样（完全不碰这个字段）；"" = 显式清零；
    其它 = 勾选的位名用 | 连接。
    """
    if getattr(props, "keep_collision_flags", True):
        return None
    names = [CO_FLAG_NAMES[attr] for attr, _label, _desc, _bit in COLLISION_OBJECT_FLAGS
             if getattr(props, attr, False)]
    return "|".join(names)


def _world_bbox_center(objs):
    """多个物体在世界空间的 AABB 并集中心。"""
    min_v = mathutils.Vector((float('inf'),) * 3)
    max_v = mathutils.Vector((float('-inf'),) * 3)
    for obj in objs:
        for corner in obj.bound_box:
            p = obj.matrix_world @ mathutils.Vector(corner)
            for i in range(3):
                min_v[i] = min(min_v[i], p[i])
                max_v[i] = max(max_v[i], p[i])
    if min_v.x == float('inf'):
        return mathutils.Vector((0.0, 0.0, 0.0))
    return (min_v + max_v) / 2.0


def _make_merged_collision_mesh(source_objs, name, depsgraph):
    """v3.19：把多个网格的几何合成【一份】碰撞网格（世界空间），中心归零。

    完整模型必须是"单碰撞体"（一个 bhkCollisionObject 挂在 `_i` 上，覆盖全部形状），
    所以多选网格时要合并，而不是每个网格各生成一个碰撞体。
    """
    verts = []
    faces = []
    for source_obj in source_objs:
        eval_obj = source_obj.evaluated_get(depsgraph)
        eval_mesh = eval_obj.to_mesh()
        try:
            mw = eval_obj.matrix_world
            base = len(verts)
            for v in eval_mesh.vertices:
                p = mw @ v.co
                verts.append((p.x, p.y, p.z))
            eval_mesh.calc_loop_triangles()
            for tri in eval_mesh.loop_triangles:
                faces.append((base + tri.vertices[0], base + tri.vertices[1], base + tri.vertices[2]))
        finally:
            eval_obj.to_mesh_clear()

    if not verts or not faces:
        raise RuntimeError("Merged mesh has no geometry")

    min_v = [float('inf')] * 3
    max_v = [float('-inf')] * 3
    for p in verts:
        for i in range(3):
            min_v[i] = min(min_v[i], p[i])
            max_v[i] = max(max_v[i], p[i])
    center = [(min_v[i] + max_v[i]) * 0.5 for i in range(3)]
    verts = [(p[0] - center[0], p[1] - center[1], p[2] - center[2]) for p in verts]

    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()

    mesh.materials.clear()
    while mesh.uv_layers:
        mesh.uv_layers.remove(mesh.uv_layers[0])
    mesh.uv_layers.new(name="UVMap")
    for loop in mesh.loops:
        mesh.uv_layers[0].data[loop.index].uv = (0.0, 0.0)
    return mesh


def _init_collider_props(coll_obj, settings):
    """新建碰撞体时，把场景里的"新建默认值"抄到它自己的属性组上。"""
    defaults = getattr(settings, "rigid_defaults", None)
    if defaults is not None and hasattr(coll_obj, "mod_rigid"):
        _copy_props(defaults, coll_obj.mod_rigid)


def _apply_physics(coll_obj, props, settings, a_intact=False):
    """把某一套刚体参数写到这个碰撞体对象上（Blender 刚体 + pyNifly 自定义属性）。"""
    coll_obj["pynBlockName"] = "bhkConvexVerticesShape"
    coll_obj["pynCollisionShapeType"] = "convex"
    coll_obj.hide_render = True
    coll_obj.display_type = 'WIRE'

    if not coll_obj.rigid_body:
        bpy.ops.object.select_all(action='DESELECT')
        _set_active(bpy.context, coll_obj)
        bpy.ops.rigidbody.object_add()

    rb = coll_obj.rigid_body
    # 完整模型的碰撞体必须是静态：pyNifly 会把 ACTIVE 的刚体写成动态，
    # 而动态的 _i 在游戏里会自己往下掉、还会拖着整个引用的根节点一起移动。
    if a_intact and settings.intact_static:
        rb.type = 'PASSIVE'
    else:
        rb.type = 'ACTIVE'
    rb.mass = props.mass
    rb.friction = props.friction
    rb.restitution = props.restitution
    rb.linear_damping = props.linear_damping
    rb.angular_damping = props.angular_damping
    rb.use_margin = True
    rb.collision_margin = props.bhk_radius
    rb.collision_shape = 'CONVEX_HULL'

    # 碰撞对象 flags：pyNifly 会在导出时读这个字符串。
    # 以前对 _i 特判成 ""（结果勾了 ACTIVE 也不生效）；现在整块都按同一套勾选写。
    flags = _collision_flags_string(props)
    if flags is not None and hasattr(coll_obj, "pyn_collisionobj"):
        coll_obj.pyn_collisionobj.flags = flags

    if hasattr(coll_obj, "pyn_collshape"):
        coll_obj.pyn_collshape.bhkMaterial = props.havok_material
        coll_obj.pyn_collshape.bhkRadius = props.bhk_radius
    else:
        coll_obj["bhkMaterial"] = props.havok_material
        coll_obj["bhkRadius"] = props.bhk_radius

    # 惯性矩阵：导出时用这里给出的 3 个值，导出后再按模式改写
    if hasattr(coll_obj, "pyn_fo4phys"):
        coll_obj.pyn_fo4phys.inertia = props.inertia_custom


def _align_origin_to_center(obj, context):
    _deselect_all()
    _set_active(context, obj)
    bpy.ops.object.origin_set(type='ORIGIN_GEOMETRY', center='BOUNDS')
    return obj.matrix_world.translation.copy()


# ===========================================================================
# 属性 / 运算符
# ===========================================================================

# 每个碰撞体自己的刚体参数。面板显示的就是"当前选中物体"的这一份。
# 顺序也是"复制到其它物体"时逐个拷贝的顺序。
RIGID_PROP_NAMES = (
    "mass", "friction", "restitution", "linear_damping", "angular_damping",
    "bhk_radius", "havok_material",
    "collision_shape",
    "motion_system", "quality_type", "collision_layer", "collision_group",
    "collision_filter_flags", "collision_response", "broad_phase",
    "deactivator_type", "solver_deactivation", "auto_remove_level", "body_flags",
    "contact_callback_delay", "num_shape_keys", "force_collide_onto_ppu",
    "response_modifier_flag", "penetration_depth", "rolling_friction_multiplier",
    "time_factor", "gravity_factor", "max_linear_velocity", "max_angular_velocity",
    "inertia_mode", "inertia_custom",
    "keep_collision_flags",
    "co_active", "co_notify", "co_set_local", "co_dbg_display", "co_use_vel",
    "co_reset", "co_sync_on_update", "co_anim_targeted", "co_dismembered_limb",
)


class MOD_RigidProps(bpy.types.PropertyGroup):
    """挂在每个碰撞体物体上的 NifSkope 刚体参数（bhkRigidBody + bhkCollisionObject）。"""

    # v3.20：每个碰撞体可以单独选"导出成凸包还是三角网（MOPP）"。
    # 凸包：会变成动态刚体的碎块必须用这个（Havok 的动态刚体不支持三角网）。
    # MOPP：只允许永久静态的块（完整模型 `_i`、锁定碎块 motion system 4-7）；
    #       好处是不穿模、法术/箭的命中判定准、每三角形带材质 → 有 impact decal。
    collision_shape: bpy.props.EnumProperty(
        name="碰撞形状 Collision Shape",
        items=[
            ('CONVEX', "凸包 bhkConvexVerticesShape", "会变动态的碎块用这个（默认）"),
            ('MOPP', "三角网 bhkMoppBvTreeShape", "只能用于永久静态（完整模型 / 锁定碎块）：不穿模、有 decal"),
        ],
        default='CONVEX',
        description="导出后决定这个节点生成的碰撞形状；MOPP 要求运动系统不是 DYNAMIC/SPHERE/BOX",
    )

    # ---- 基础物理（Blender 刚体 / 导出时生效）----
    mass: bpy.props.FloatProperty(name="质量 Mass", default=5.0)
    friction: bpy.props.FloatProperty(name="摩擦力 Friction", default=0.9)
    restitution: bpy.props.FloatProperty(name="弹性 Restitution", default=0.1)
    linear_damping: bpy.props.FloatProperty(name="线性阻尼", default=0.1)
    angular_damping: bpy.props.FloatProperty(name="角度阻尼", default=0.05)
    bhk_radius: bpy.props.FloatProperty(
        name="凸包半径 bhkRadius", default=0.05, min=0.005, max=1.0,
        description="Bethesda 惯例 0.05；太小会穿透/抖动，太大会悬空")
    havok_material: bpy.props.EnumProperty(
        name="物理材质",
        items=[('STONE', "石头", ""), ('WOOD', "木头", ""), ('METAL', "金属", ""), ('GLASS', "玻璃", "")],
        default='STONE')

    # ---- 刚体参数（导出后写入）----
    collision_layer: bpy.props.EnumProperty(name="碰撞层 Layer", items=LAYERS, default='STATIC')
    collision_group: bpy.props.IntProperty(name="Group", default=0, min=0, max=65535)
    collision_filter_flags: bpy.props.IntProperty(name="Flags(Filter)", default=0, min=0, max=65535)
    collision_response: bpy.props.EnumProperty(name="Collision Response", items=RESPONSES, default='SIMPLE_CONTACT')
    broad_phase: bpy.props.EnumProperty(name="Broad Phase", items=BROADPHASES, default='ENTITY')

    motion_system: bpy.props.EnumProperty(name="运动系统 Motion System", items=MOTION_SYSTEMS, default='DYNAMIC')
    quality_type: bpy.props.EnumProperty(name="Quality Type", items=QUALITY_TYPES, default='DEBRIS')
    deactivator_type: bpy.props.EnumProperty(name="Deactivator", items=DEACTIVATORS, default='NEVER')
    solver_deactivation: bpy.props.EnumProperty(name="Solver Deactivation", items=SOLVERS, default='OFF')
    auto_remove_level: bpy.props.IntProperty(name="Auto Remove Level", default=0, min=0, max=255)
    body_flags: bpy.props.IntProperty(name="Body Flags", default=0, min=0, max=65535)

    contact_callback_delay: bpy.props.IntProperty(name="Contact Callback Delay", default=0, min=0, max=65535)
    num_shape_keys: bpy.props.IntProperty(name="Num Shape Keys", default=0, min=0, max=255)
    force_collide_onto_ppu: bpy.props.BoolProperty(name="Force Collide Onto PPU", default=False)
    response_modifier_flag: bpy.props.IntProperty(name="Response Modifier", default=0, min=0, max=255)
    penetration_depth: bpy.props.FloatProperty(name="穿透深度", default=0.15)
    rolling_friction_multiplier: bpy.props.FloatProperty(name="滚动摩擦倍数", default=0.1)
    time_factor: bpy.props.FloatProperty(name="Time Factor", default=1.0)
    gravity_factor: bpy.props.FloatProperty(name="Gravity Factor", default=1.0)
    max_linear_velocity: bpy.props.FloatProperty(name="最大线速度", default=104.4)
    max_angular_velocity: bpy.props.FloatProperty(name="最大角速度", default=31.57)

    # ---- 惯性矩阵 ----
    inertia_mode: bpy.props.EnumProperty(
        name="惯性矩阵",
        items=[
            ('UNIT', "单位矩阵 (推荐)", "和 NifSkope 生成的碰撞一致，最稳"),
            ('AUTO', "按包围盒自动计算", "用凸包包围盒+质量算盒子惯量，翻滚更真实"),
            ('CUSTOM', "自定义对角值", "手动填 Ixx / Iyy / Izz"),
        ], default='UNIT')
    inertia_custom: bpy.props.FloatVectorProperty(
        name="自定义惯量", size=3, default=(1.0, 1.0, 1.0), min=0.0,
        description="只有惯性矩阵选 CUSTOM 时生效")

    # ---- 碰撞对象 flags（bhkCollisionObject.flags）----
    keep_collision_flags: bpy.props.BoolProperty(
        name="保持原样", default=True,
        description="勾上 = 不动 bhkCollisionObject flags；取消勾选后按下面勾选的位写入")
    co_active: bpy.props.BoolProperty(name="ACTIVE (1)", default=True)
    co_notify: bpy.props.BoolProperty(name="NOTIFY (0x4)", default=False)
    co_set_local: bpy.props.BoolProperty(name="SET_LOCAL (0x8)", default=False)
    co_dbg_display: bpy.props.BoolProperty(name="DBG_DISPLAY (0x10)", default=False)
    co_use_vel: bpy.props.BoolProperty(name="USE_VEL (0x20)", default=False)
    co_reset: bpy.props.BoolProperty(name="RESET (0x40)", default=False)
    co_sync_on_update: bpy.props.BoolProperty(name="SYNC_ON_UPDATE (0x80)", default=False)
    co_anim_targeted: bpy.props.BoolProperty(name="ANIM_TARGETED (0x400)", default=False)
    co_dismembered_limb: bpy.props.BoolProperty(name="DISMEMBERED_LIMB (0x800)", default=False)


def _copy_props(src, dst, names=RIGID_PROP_NAMES):
    """把一份刚体参数逐个字段抄到另一份上（用于"复制到整组/全部"和新建默认值）。"""
    copied = 0
    for name in names:
        try:
            value = getattr(src, name)
        except Exception:
            continue
        try:
            if name == "inertia_custom":
                setattr(dst, name, tuple(value))
            else:
                setattr(dst, name, value)
            copied += 1
        except Exception:
            pass
    return copied


class MOD_Settings(bpy.types.PropertyGroup):
    module_name: bpy.props.StringProperty(name="模块名", default="Cube")
    export_path: bpy.props.StringProperty(name="导出路径", default="//Destruction.nif", subtype='FILE_PATH')
    target_game: bpy.props.EnumProperty(
        name="目标游戏", items=[('SKYRIMSE', "Skyrim SE / AE", ""), ('SKYRIM', "Skyrim LE", "")], default='SKYRIMSE')

    # ---- 导出后修正 ----
    fix_after_export: bpy.props.BoolProperty(name="导出后自动写入刚体参数", default=True)

    # ---- 完整模型（_i）单独处理 ----
    intact_suffix: bpy.props.StringProperty(name="完整模型后缀", default="_i")
    fracture_suffix: bpy.props.StringProperty(name="碎块组后缀", default="_f")
    intact_static: bpy.props.BoolProperty(
        name="新建 _i 碰撞体设为静态",
        default=True,
        description="pyNifly 默认会把所有刚体写成动态；勾选后新建的 _i 碰撞体直接是 "
                    "Motion System=FIXED，避免它自己下落并拖动根节点。"
                    "（只影响新建；已有碰撞体按它自己的刚体参数导出）")
    # v3.22：intact_layer / intact_collision_filter_flags / intact_mesh_collision 已删除。
    # 这三项以前会在导出时覆盖每个 _i 碰撞体自己的参数，导致"每节点自定义"对 _i 不生效。
    # 现在 _i 和碎块一样，全部以「每个碰撞体自己的刚体参数」为准。
    # （新建 _i 时会把 intact_static / MOPP 的默认值写进它自己的参数，见 MOD_OT_build_intact）

    # 新建碰撞体时用的默认刚体参数（面板里可以"把当前选中参数设为默认"）
    rigid_defaults: bpy.props.PointerProperty(type=MOD_RigidProps)

    # ---- 碎裂关系图 / JSON ----
    json_export_path: bpy.props.StringProperty(
        name="JSON 路径", default="//Destruction.json", subtype='FILE_PATH',
        description="跟随 NIF 放在同一目录、同名 .json，游戏里按 NIF 路径推导")
    max_hop: bpy.props.IntProperty(
        name="一次命中最多释放几块（含被打中的）", default=3, min=0, max=64,
        description="1 = 只碎被击中的那一块（完全无连锁）；2 = 再带 1 块；0 = 不限（整条支撑链塌到底）")
    adjacency_tolerance: bpy.props.FloatProperty(
        name="相邻容差", default=0.5, min=0.01, max=20.0,
        description="两块顶点距离小于这个值算接触；单位是模型单位")

    # ---- v3.25：特效发射点 ----
    export_emit_points: bpy.props.BoolProperty(
        name="导出特效发射点", default=True,
        description="给每个碎块写 emit_points：特效可以从碎块表面的具体位置冒出来。"
                    "有顶点组就用手动标记的点，没有就自动采点")
    emit_vertex_group: bpy.props.StringProperty(
        name="手动发射点顶点组", default="fx_emit",
        description="碎块网格上这个顶点组里的顶点就是发射点；权重可以当优先级/概率。"
                    "组不存在或没有顶点时才走自动采点")
    emit_sample_mode: bpy.props.EnumProperty(
        name="默认自动采样方式",
        items=[
            ('VERTEX', "顶点（从棱角冒）", "只在网格顶点里挑，观感最接近'从顶点发出'"),
            ('FACE', "面（面内部位）", "在三角形内部按面积加权取样，分布更均匀但会落在面中间"),
        ],
        default='VERTEX',
        description="没有单独设置的碎块用这个；每个碎块也可以在「特效发射点（按碎块）」里覆盖")
    # v3.34：按碎块的采样方式（INHERIT = 跟随上面的默认值）
    # v3.38：力的影响倍率（写进碎块自定义属性 fracture_force，导出成 JSON 的 "force"）
    emit_piece_force: bpy.props.FloatProperty(
        name="力的影响倍率", default=1.0, min=0.0, max=1000.0,
        description="这块被爆炸/龙吼冲击时飞得多远：1 = 正常；0 = 完全不被推（仍可被打碎）；2.5 = 很轻")
    # v3.40：每块的「法术/龙吼自旋」（度/秒）；-1 = 跟随 INI 的 fBlastSpin
    emit_piece_blast_spin: bpy.props.FloatProperty(
        name="法术/龙吼自旋", default=-1.0, min=-1.0, max=5000.0,
        description="这块被爆炸/龙吼吹飞时转多快（度/秒）：-1 = 跟随 INI 的 fBlastSpin；"
                    "0 = 不转；建议 120~500")
    emit_piece_mode: bpy.props.EnumProperty(
        name="这块的采样方式",
        items=[
            ('INHERIT', "默认（全局）", "用「默认自动采样方式」"),
            ('VERTEX', "顶点（从棱角冒）", "只在网格顶点里挑"),
            ('FACE', "面（面内部位）", "面积加权在面内取点"),
        ],
        default='INHERIT',
        description="按碎块单独指定自动采点方式；选「默认」就跟随全局")
    # v3.31：不再有"全局自动数量 / 全局手动 s"，一律按碎块设置（默认数量 3、s 按面自动）
    # v3.29：这两项是"面板当前值"，用「应用给选中碎块」写到每个碎块自己的自定义属性上
    emit_piece_count: bpy.props.IntProperty(        name="这块的发射点数量", default=-1, min=-1, max=32,
        description="按碎块单独设置自动采点数量：-1 = 默认 3 个；>=0 = 这块用这个数量")
    emit_piece_scale: bpy.props.FloatProperty(
        name="这块的缩放 s", default=-1.0, min=-1.0, max=10.0,
        description="按碎块单独设置 s：-1 = 自动（按面尺寸）；>0 = 这块的所有发射点都用这个值")

    # ---- 初始弹射（碎块从静态变动态时受到的力）----
    launch_speed: bpy.props.FloatProperty(
        name="弹射力度（默认）", default=0.0, min=0.0, max=3000.0,
        description="写进 JSON 的 site 级 launch_default，单位：游戏单位/秒（70 ≈ 1 米/秒）。"
                    "0 = 不弹射；每块碎块可以用自定义属性 fracture_launch 单独覆盖")
    launch_up: bpy.props.FloatProperty(
        name="弹射上抬", default=0.25, min=0.0, max=2.0,
        description="额外向上的比例，让碎块飞出来而不是贴着地面滑")
    launch_spread: bpy.props.FloatProperty(
        name="弹射锥角（度）", default=8.0, min=0.0, max=80.0,
        description="在攻击方向周围随机散开的锥角，0 = 全部同向")
    launch_spin: bpy.props.FloatProperty(
        name="弹射自旋（度/秒）", default=40.0, min=0.0, max=720.0,
        description="随机自旋速度上限")
    launch_by_size: bpy.props.BoolProperty(
        name="按体积分档", default=False,
        description="批量设置时按碎块体积的立方根缩放力度：大块飞得慢、小块飞得快（0.55x~1.6x）")
    launch_write_tuning: bpy.props.BoolProperty(
        name="同时写 up/spread/spin", default=False,
        description="给每块也写 fracture_launch_up/_spread/_spin；不勾就只写力度，其余走 site 默认值")
    # ---- 特效指定（按碎块保存，选中后一键指定）----
    impact_effect_text: bpy.props.StringProperty(
        name="impact 特效", default="",
        description="多个特效用 & 分隔，例如 SmokeBurst&fireballexp01；留空则清除。"
                    "可以在名字后面加 @N 指定这条特效取几个发射点（例如 fx\\dust.nif@3）")
    impact_duration: bpy.props.FloatProperty(
        name="impact 持续时间", default=-1.0, min=-1.0, max=600.0,
        description="-1 = 由特效 NIF 自己决定（旧行为）；>0 = 到点停发射，已有粒子自然死亡（秒）")
    impact_scale: bpy.props.FloatProperty(
        name="impact 缩放", default=1.0, min=0.01, max=100.0,
        description="impact 特效整体缩放；持续时间见上面的 impact 持续时间")
    attach_effect_text: bpy.props.StringProperty(
        name="attach 特效", default="",
        description="多个特效用 & 分隔；会跟随碎块掉落。同样支持 @N 指定发射点数")
    attach_duration: bpy.props.FloatProperty(
        name="attach 持续时间", default=5.0, min=0.05, max=600.0)
    attach_scale: bpy.props.FloatProperty(
        name="attach 缩放", default=1.0, min=0.01, max=100.0,
        description="attach 特效整体缩放")

    # ---- v3.39：面编辑工具（编辑模式-面）----
    # 1) UV 展开 + 每个 UV 岛独立归一化：固定参数，只做按钮
    # 2) 选择 Cell Fracture 内部面：下面 6 个参数可调
    interior_dist_tolerance: bpy.props.FloatProperty(
        name="距离容差", default=0.005, min=0.0, max=1.0, precision=4,
        description="世界空间距离容差：两块表面在这个距离内才算贴合")
    interior_normal_threshold: bpy.props.FloatProperty(
        name="法线阈值", default=-0.90, min=-1.0, max=1.0, precision=2,
        description="必须是相反方向的法线：点积 <= 这个值才算内部面（-1 = 完全相反）")
    interior_min_coverage: bpy.props.FloatProperty(
        name="命中比例", default=0.30, min=0.0, max=1.0, precision=2,
        description="面积采样命中比例：采样点里至少这么多比例要命中对面")
    interior_min_hits: bpy.props.IntProperty(
        name="最少命中点", default=3, min=1, max=1000,
        description="至少有多少个采样点命中了法线相反的对面表面")
    interior_max_samples: bpy.props.IntProperty(
        name="最大采样点", default=120, min=4, max=2000,
        description="每个面最多采多少个点（越大越准、越慢）")
    interior_subdivision: bpy.props.IntProperty(
        name="三角形采样密度", default=5, min=1, max=20,
        description="三角化后每条边的细分段数（密度 5 ≈ 每三角形 21 个点）")


class MOD_OT_build_intact(bpy.types.Operator):
    bl_idname = "mod.build_intact"
    bl_label = "1. 生成完整模块 (_i)"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        settings = context.scene.mod_settings
        name = settings.module_name
        if not name:
            self.report({'ERROR'}, "请输入模块名")
            return {'CANCELLED'}
        root = _get_root(context)
        depsgraph = context.evaluated_depsgraph_get()
        selected_meshes = [o for o in context.selected_objects if o.type == 'MESH']
        if not selected_meshes:
            self.report({'ERROR'}, "请选中完整模型网格")
            return {'CANCELLED'}

        node_name = f"{name}_i"
        coll_name = f"bhkConvexVerticesShape_{node_name}"
        multi = len(selected_meshes) > 1

        # v3.19：完整模型必须是"单碰撞体"（插件只管理 _i 自己那颗刚体），
        # 所以多选网格时要合并成一份碰撞；以前是每个网格各生成一个碰撞体。
        # 位置：单个网格保持旧行为（对齐它自己的中心）；多个网格用世界 AABB 并集中心，
        # 否则 _i 会被放到"最后一个网格"的中心上，子网格全都会偏。
        if multi:
            center_world = _world_bbox_center(selected_meshes)
        else:
            center_world = _align_origin_to_center(selected_meshes[0], context)

        node = bpy.data.objects.get(node_name)
        if not node:
            node = bpy.data.objects.new(node_name, None)
            context.collection.objects.link(node)
            node["pynBlockName"] = "NiNode"
        node.matrix_world.translation = center_world
        _preserve_parent(node, root)

        # 先把所有网格挂到同一个 _i 下（保持各自世界位置不变）。
        for index, mesh in enumerate(selected_meshes):
            mesh.name = f"{node_name}_Mesh" if not multi else f"{node_name}_Mesh_{index + 1}"
            mesh["pynBlockName"] = "BSTriShape"
            _preserve_parent(mesh, node)

        # 重复点按钮时清掉上一次生成的碰撞体 / 约束，避免一个 _i 上挂出好几颗刚体。
        for old in [o for o in list(bpy.data.objects)
                    if o.name == coll_name or o.name.startswith(coll_name + ".")]:
            bpy.data.objects.remove(old, do_unlink=True)
        for old_con in list(node.constraints):
            if old_con.name == "CollisionLink" or old_con.name.startswith("CollisionLink."):
                node.constraints.remove(old_con)

        if multi:
            hull_mesh = _make_merged_collision_mesh(selected_meshes, coll_name, depsgraph)
        else:
            hull_mesh = _make_safe_collision_mesh(selected_meshes[0], coll_name, depsgraph)
        coll_obj = bpy.data.objects.new(coll_name, hull_mesh)
        context.collection.objects.link(coll_obj)

        coll_obj.matrix_world = node.matrix_world.copy()
        _preserve_parent(coll_obj, node)

        con = node.constraints.new(type='COPY_TRANSFORMS')
        con.name = "CollisionLink"
        con.target = coll_obj
        _init_collider_props(coll_obj, settings)
        # v3.22：新建的 _i 碰撞体默认就是"三角网 + 静态"，
        # 而且这两个值直接写进它**自己的**刚体参数（不再有站点级覆盖）。
        coll_obj.mod_rigid.collision_shape = 'MOPP'
        if settings.intact_static:
            # 完整模型默认就是静态体：让面板值和实际导出保持一致（FIXED + MO_QUAL_FIXED）。
            # 想让它自由落体，就在这里把 Motion System 改成 DYNAMIC 再应用/导出。
            coll_obj.mod_rigid.motion_system = 'FIXED'
            coll_obj.mod_rigid.quality_type = 'FIXED'
        _apply_physics(coll_obj, coll_obj.mod_rigid, settings, a_intact=True)

        self.report({'INFO'},
                    f"成功生成 {node_name} 模块（{len(selected_meshes)} 个网格 + 1 个合并碰撞体）")
        return {'FINISHED'}


class MOD_OT_build_debris(bpy.types.Operator):
    bl_idname = "mod.build_debris"
    bl_label = "2. 生成碎块模块 (_f)"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        settings = context.scene.mod_settings
        name = settings.module_name
        if not name:
            self.report({'ERROR'}, "请输入模块名")
            return {'CANCELLED'}
        root = _get_root(context)
        depsgraph = context.evaluated_depsgraph_get()
        selected_meshes = [o for o in context.selected_objects if o.type == 'MESH']
        if not selected_meshes:
            self.report({'ERROR'}, "请选中碎块网格")
            return {'CANCELLED'}

        debris_parent_name = f"{name}_f"
        debris_parent = bpy.data.objects.get(debris_parent_name)
        if not debris_parent:
            debris_parent = bpy.data.objects.new(debris_parent_name, None)
            context.collection.objects.link(debris_parent)
            debris_parent["pynBlockName"] = "NiNode"
        _preserve_parent(debris_parent, root)

        for i, mesh in enumerate(selected_meshes):
            piece_name = f"{debris_parent_name}_{i+1:02d}"
            center_world = _align_origin_to_center(mesh, context)

            piece_node = bpy.data.objects.new(piece_name, None)
            context.collection.objects.link(piece_node)
            piece_node["pynBlockName"] = "NiNode"
            piece_node.matrix_world.translation = center_world
            _preserve_parent(piece_node, debris_parent)

            mesh.name = f"{piece_name}_Mesh"
            mesh["pynBlockName"] = "BSTriShape"
            _preserve_parent(mesh, piece_node)

            hull_mesh = _make_safe_collision_mesh(mesh, f"bhkConvexVerticesShape_{piece_name}", depsgraph)
            coll_obj = bpy.data.objects.new(f"bhkConvexVerticesShape_{piece_name}", hull_mesh)
            context.collection.objects.link(coll_obj)

            coll_obj.matrix_world = piece_node.matrix_world.copy()
            _preserve_parent(coll_obj, piece_node)

            con = piece_node.constraints.new(type='COPY_TRANSFORMS')
            con.name = "CollisionLink"
            con.target = coll_obj
            _init_collider_props(coll_obj, settings)
            _apply_physics(coll_obj, coll_obj.mod_rigid, settings, a_intact=False)

        self.report({'INFO'}, f"成功生成 {name}_f 的 {len(selected_meshes)} 个碎块")
        return {'FINISHED'}


def _is_collider(obj):
    return obj is not None and (obj.name or "").startswith("bhkConvexVerticesShape_")


def _all_colliders():
    try:
        objects = list(bpy.data.objects)
    except Exception:
        return []
    return [obj for obj in objects if _is_collider(obj)]


def _collider_of(obj):
    """把选中的东西换算成它的碰撞体对象。

    支持：碰撞体本身 / 碎块节点空物体 / 碎块网格 / 完整模型节点 / 整组（_f）。
    """
    if obj is None:
        return None
    if _is_collider(obj):
        return obj
    # 自己或父级的子物体里找（碎块节点 → 碰撞体；碎块网格 → 父节点 → 碰撞体）
    for base in (obj, getattr(obj, "parent", None)):
        for child in getattr(base, "children", []):
            if _is_collider(child):
                return child
    # 整组（_f）：再往下一层找碎块节点
    for child in getattr(obj, "children", []):
        for grand in getattr(child, "children", []):
            if _is_collider(grand):
                return grand
    return None


def _group_of(obj, settings):
    """往上找到这个对象所属的 _f 组（整组）。"""
    node = obj
    for _ in range(4):
        if node is None:
            return None
        if settings.fracture_suffix and (node.name or "").endswith(settings.fracture_suffix):
            return node
        node = getattr(node, "parent", None)
    return None


def _colliders_in_site(group_obj):
    out = []
    for piece in _site_piece_nodes(group_obj):
        coll = _collider_of(piece)
        if coll is not None and coll not in out:
            out.append(coll)
    return out


def _colliders_of_selection(obj, settings):
    """一个选中物体展开成它代表的碰撞体列表。

    - 碰撞体本身 → 它自己
    - 整组（_f）→ 组里所有碎块的碰撞体
    - 碎块节点 / 碎块网格 / 完整模型节点 → 它们各自的碰撞体
    """
    if obj is None:
        return []
    if _is_collider(obj):
        return [obj]
    if settings.fracture_suffix and (obj.name or "").endswith(settings.fracture_suffix):
        group_colliders = _colliders_in_site(obj)
        if group_colliders:
            return group_colliders
    coll = _collider_of(obj)
    return [coll] if coll is not None else []


def _target_colliders(context, settings, mode):
    """按范围收集要处理的碰撞体：SELECTED / SITE（选中所在的 _f 整组）/ ALL。"""
    if mode == 'ALL':
        return _all_colliders()

    out = []
    for obj in context.selected_objects:
        if mode == 'SITE':
            group = _group_of(obj, settings)
            candidates = _colliders_in_site(group) if group is not None else []
            if not candidates:
                candidates = _colliders_of_selection(obj, settings)
        else:
            candidates = _colliders_of_selection(obj, settings)
        for coll in candidates:
            if coll not in out:
                out.append(coll)
    return out


def _propagate_props(source, targets):
    """把 source 物的刚体参数复制给 targets（不碰 Blender 刚体），返回复制的目标数。"""
    if source is None:
        return 0
    copied = 0
    for coll in targets:
        if coll is source:
            continue
        _copy_props(source.mod_rigid, coll.mod_rigid)
        copied += 1
    return copied


def _is_intact_collider(coll, settings):
    return bool(settings.intact_suffix) and settings.intact_suffix in (coll.name or "")


def _active_collider(context):
    """面板要显示的那个碰撞体：优先当前激活物体，其次第一个选中的物体。"""
    coll = _collider_of(getattr(context, "active_object", None))
    if coll is not None:
        return coll
    for candidate in getattr(context, "selected_objects", None) or []:
        coll = _collider_of(candidate)
        if coll is not None:
            return coll
    return None


class MOD_OT_apply_physics_selected(bpy.types.Operator):
    bl_idname = "mod.apply_physics_selected"
    bl_label = "应用到选中的碰撞体"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        settings = context.scene.mod_settings
        source = _active_collider(context)
        if source is None:
            self.report({'WARNING'}, "先选中碰撞体（bhkConvexVerticesShape_…）或它的父空物体")
            return {'CANCELLED'}

        targets = _target_colliders(context, settings, 'SELECTED')
        if not targets:
            self.report({'WARNING'}, "选中的物体里没有碰撞体")
            return {'CANCELLED'}

        # 面板里编辑的是"当前激活物体"的那份参数；这里把它复制给所有选中的碰撞体，
        # 再逐块写回 Blender 刚体 / pyNifly 字段（否则其它块只会用它们自己的旧值）。
        copied = _propagate_props(source, targets)
        for coll in targets:
            _apply_physics(coll, coll.mod_rigid, settings,
                           a_intact=_is_intact_collider(coll, settings))
        self.report({'INFO'}, "已把 {} 的参数复制给 {} 个碰撞体并应用（共 {} 个）".format(
            source.name, copied, len(targets)))
        return {'FINISHED'}


class MOD_OT_propagate_physics(bpy.types.Operator):
    bl_idname = "mod.propagate_physics"
    bl_label = "把当前参数复制给其它碰撞体"
    bl_options = {'REGISTER', 'UNDO'}

    mode: bpy.props.EnumProperty(
        name="范围",
        items=[
            ('SELECTED', "选中", "复制给选中的碰撞体"),
            ('SITE', "整组", "复制给同一个 _f 组里的所有碎块碰撞体"),
            ('ALL', "全部", "复制给场景里所有碰撞体（含完整模型）"),
        ],
        default='SITE')

    def execute(self, context):
        settings = context.scene.mod_settings
        source = _active_collider(context)
        if source is None:
            self.report({'WARNING'}, "先选中一个碰撞体作为复制来源")
            return {'CANCELLED'}

        targets = _target_colliders(context, settings, self.mode)
        if not targets:
            self.report({'WARNING'}, "没有找到要复制到的碰撞体")
            return {'CANCELLED'}

        copied = _propagate_props(source, targets)
        for coll in targets:
            _apply_physics(coll, coll.mod_rigid, settings,
                           a_intact=_is_intact_collider(coll, settings))
        self.report({'INFO'}, "把 {} 的参数复制给了 {} 个碰撞体".format(source.name, copied))
        return {'FINISHED'}


class MOD_OT_set_physics_default(bpy.types.Operator):
    bl_idname = "mod.set_physics_default"
    bl_label = "把当前参数设为新建默认值"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        settings = context.scene.mod_settings
        source = _collider_of(context.active_object)
        if source is None:
            self.report({'WARNING'}, "先选中一个碰撞体")
            return {'CANCELLED'}
        _copy_props(source.mod_rigid, settings.rigid_defaults)
        self.report({'INFO'}, "已把 {} 的参数保存为新建碰撞体的默认值".format(source.name))
        return {'FINISHED'}


class MOD_OT_fix_exported(bpy.types.Operator):
    bl_idname = "mod.fix_exported"
    bl_label = "5. 只重写已有 NIF 的刚体参数"
    bl_options = {'REGISTER'}

    def execute(self, context):
        settings = context.scene.mod_settings
        path = bpy.path.abspath(settings.export_path)
        if not path.lower().endswith(".nif"):
            path += ".nif"
        if not os.path.exists(path):
            self.report({'ERROR'}, f"找不到文件: {path}")
            return {'CANCELLED'}
        bodies, patched = _postprocess_export(path, settings)
        if bodies == 0:
            self.report({'WARNING'}, "这个 NIF 里没有找到刚体（或 pyNifly API 不可用）")
            return {'CANCELLED'}
        self.report({'INFO'}, f"重写了 {bodies} 个刚体（半径改写 {patched} 处；每块用自己的参数）")
        return {'FINISHED'}


class MOD_OT_assign_vfx(bpy.types.Operator):
    bl_idname = "mod.assign_vfx"
    bl_label = "指定特效给选中碎块"
    bl_options = {'REGISTER', 'UNDO'}

    kind: bpy.props.EnumProperty(
        name="类型", items=[('IMPACT', "Impact", ""), ('ATTACH', "Attach", "")], default='IMPACT')

    def execute(self, context):
        settings = context.scene.mod_settings
        selected = list(context.selected_objects)
        if not selected:
            self.report({'WARNING'}, "先选中碎块网格或碎块节点")
            return {'CANCELLED'}

        if self.kind == 'IMPACT':
            text = settings.impact_effect_text
            scale = settings.impact_scale
            duration = float(getattr(settings, "impact_duration", -1.0))
            key_text, key_dur, key_scale = "fracture_impact", "fracture_impact_dur", "fracture_impact_scale"
        else:
            text = settings.attach_effect_text
            duration = settings.attach_duration
            scale = settings.attach_scale
            key_text, key_dur, key_scale = "fracture_attach", "fracture_attach_dur", "fracture_attach_scale"

        count = 0
        for obj in selected:
            node = _fragment_node_of(obj)
            if node is None or settings.fracture_suffix not in (node.name or ""):
                continue
            node[key_text] = text
            node[key_dur] = float(duration)
            node[key_scale] = float(scale)
            count += 1

        if count == 0:
            self.report({'WARNING'}, "选中的对象里没有碎块节点（名字里应包含 {}）".format(settings.fracture_suffix))
            return {'CANCELLED'}
        self.report({'INFO'}, "已更新 {} 个碎块的 {} 特效".format(count, self.kind.lower()))
        return {'FINISHED'}


class MOD_OT_clear_vfx(bpy.types.Operator):
    bl_idname = "mod.clear_vfx"
    bl_label = "清除选中碎块的特效"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        settings = context.scene.mod_settings
        count = 0
        for obj in context.selected_objects:
            node = _fragment_node_of(obj)
            if node is None or settings.fracture_suffix not in (node.name or ""):
                continue
            for key in ("fracture_impact", "fracture_impact_dur", "fracture_impact_scale",
                        "fracture_attach", "fracture_attach_dur", "fracture_attach_scale"):
                if key in node:
                    del node[key]
            count += 1
        if count == 0:
            self.report({'WARNING'}, "没有选中碎块")
            return {'CANCELLED'}
        self.report({'INFO'}, "已清除 {} 个碎块的特效".format(count))
        return {'FINISHED'}


class MOD_OT_assign_launch(bpy.types.Operator):
    bl_idname = "mod.assign_launch"
    bl_label = "批量设置初始弹射力度"
    bl_options = {'REGISTER', 'UNDO'}

    mode: bpy.props.EnumProperty(
        name="范围",
        items=[
            ('SELECTED', "选中碎块", "只给选中的碎块"),
            ('SITE', "选中碎块所在整组", "给同一个 _f 组里的所有碎块"),
            ('ALL', "场景全部碎块", "给场景里所有 _i/_f 配对"),
        ],
        default='SELECTED')

    def execute(self, context):
        settings = context.scene.mod_settings
        speed = float(settings.launch_speed)
        if speed <= 0.0:
            self.report({'WARNING'}, "先把面板里的「弹射力度（默认）」设成大于 0")
            return {'CANCELLED'}

        nodes = []
        if self.mode == 'ALL':
            nodes = _iter_all_piece_nodes(settings)
        else:
            for obj in context.selected_objects:
                node = _fragment_node_of(obj)
                if node is None:
                    continue
                if self.mode == 'SITE':
                    candidates = _site_piece_nodes(getattr(node, "parent", None))
                else:
                    candidates = [node]
                for candidate in candidates:
                    if candidate not in nodes and settings.fracture_suffix in (candidate.name or ""):
                        nodes.append(candidate)

        count = _apply_launch_batch(nodes, settings)
        if count == 0:
            self.report({'WARNING'}, "没有可设置的碎块（先选中碎块，或检查后缀 {}）".format(
                settings.fracture_suffix))
            return {'CANCELLED'}
        self.report({'INFO'}, "已给 {} 个碎块设置弹射力度：{} 单位/秒{}".format(
            count, round(speed), "（按体积分档）" if settings.launch_by_size else ""))
        return {'FINISHED'}


class MOD_OT_assign_emit(bpy.types.Operator):
    """把面板里的「这块的发射点数量 / s / 采样方式」写到碎块上（v3.29）。"""
    bl_idname = "mod.assign_emit"
    bl_label = "应用发射点参数给碎块"
    bl_options = {'REGISTER', 'UNDO'}

    # v3.35：只写"当前活动对象"，避免误改整组
    active_only: bpy.props.BoolProperty(name="只给活动对象", default=False)

    def execute(self, context):
        settings = context.scene.mod_settings
        count = int(getattr(settings, "emit_piece_count", -1))
        scale = float(getattr(settings, "emit_piece_scale", -1.0))

        if self.active_only:
            candidates = [context.active_object] if context.active_object is not None else []
        else:
            candidates = list(context.selected_objects)

        written = 0
        names = []
        for obj in candidates:
            node = _fragment_node_of(obj)
            if node is None or settings.fracture_suffix not in (node.name or ""):
                continue
            if count >= 0:
                node["fracture_emit_count"] = count
            else:
                if "fracture_emit_count" in node:
                    del node["fracture_emit_count"]
            if scale > 0.0:
                node["fracture_emit_scale"] = scale
            else:
                if "fracture_emit_scale" in node:
                    del node["fracture_emit_scale"]
            mode = str(getattr(settings, "emit_piece_mode", 'INHERIT') or 'INHERIT').upper()
            if mode in ('VERTEX', 'FACE'):
                node["fracture_emit_mode"] = mode
            else:
                if "fracture_emit_mode" in node:
                    del node["fracture_emit_mode"]
            # v3.38：力的影响倍率（1.0 = 默认，不存属性，保持 .blend/JSON 干净）
            force_scale = float(getattr(settings, "emit_piece_force", 1.0) or 1.0)
            if abs(force_scale - 1.0) > 0.001:
                node["fracture_force"] = force_scale
            else:
                if "fracture_force" in node:
                    del node["fracture_force"]
            # v3.40：法术/龙吼自旋（-1 = 跟随 INI，不存属性）
            blast_spin = float(getattr(settings, "emit_piece_blast_spin", -1.0))
            if blast_spin >= 0.0:
                node["fracture_blast_spin"] = blast_spin
            else:
                if "fracture_blast_spin" in node:
                    del node["fracture_blast_spin"]
            written += 1

        if written == 0:
            self.report({'WARNING'}, "没有选中碎块节点（名字里应包含 {}）".format(settings.fracture_suffix))
            return {'CANCELLED'}
        mode = str(getattr(settings, "emit_piece_mode", 'INHERIT') or 'INHERIT').upper()
        self.report({'INFO'}, "已给 {} 个碎块写入：数量={}，s={}，采样方式={}".format(
            written,
            "默认(3)" if count < 0 else count,
            "自动(按面)" if scale <= 0.0 else scale,
            "默认(全局)" if mode not in ('VERTEX', 'FACE') else mode))
        return {'FINISHED'}


class MOD_OT_clear_emit(bpy.types.Operator):
    """清掉选中碎块上的发射点自定义设置，恢复用全局值。"""
    bl_idname = "mod.clear_emit"
    bl_label = "清除选中碎块的发射点设置"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        removed = 0
        for obj in context.selected_objects:
            node = _fragment_node_of(obj)
            if node is None:
                continue
            hit = False
            for key in ("fracture_emit_count", "fracture_emit_scale", "fracture_emit_mode", "fracture_force"):
                if key in node:
                    del node[key]
                    hit = True
            if hit:
                removed += 1
        if removed == 0:
            self.report({'WARNING'}, "选中的碎块上没有发射点设置")
            return {'CANCELLED'}
        self.report({'INFO'}, "已清除 {} 个碎块的发射点设置".format(removed))
        return {'FINISHED'}


class MOD_OT_load_emit(bpy.types.Operator):
    """把当前选中碎块上已有的设置读回面板（方便改完再应用）。"""
    bl_idname = "mod.load_emit"
    bl_label = "读取选中碎块的设置到面板"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        settings = context.scene.mod_settings
        for obj in context.selected_objects:
            node = _fragment_node_of(obj)
            if node is None or settings.fracture_suffix not in (node.name or ""):
                continue
            settings.emit_piece_count = _prop_num(node, "fracture_emit_count", -1)
            settings.emit_piece_scale = _prop_num(node, "fracture_emit_scale", -1.0)
            mode = str(_prop(node, "fracture_emit_mode", "") or "").upper()
            settings.emit_piece_mode = mode if mode in ('VERTEX', 'FACE') else 'INHERIT'
            settings.emit_piece_force = _prop_num(node, "fracture_force", 1.0)
            settings.emit_piece_blast_spin = _prop_num(node, "fracture_blast_spin", -1.0)
            self.report({'INFO'}, "已读入 '{}' 的设置".format(node.name))
            return {'FINISHED'}
        self.report({'WARNING'}, "先选中一个碎块节点")
        return {'CANCELLED'}


class MOD_OT_clear_launch(bpy.types.Operator):
    bl_idname = "mod.clear_launch"
    bl_label = "清除选中碎块的弹射设置"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        count = 0
        for obj in context.selected_objects:
            node = _fragment_node_of(obj)
            if node is None:
                continue
            removed = False
            for key in ("fracture_launch", "fracture_launch_up",
                        "fracture_launch_spread", "fracture_launch_spin"):
                if key in node:
                    del node[key]
                    removed = True
            if removed:
                count += 1
        if count == 0:
            self.report({'WARNING'}, "选中的碎块上没有弹射设置")
            return {'CANCELLED'}
        self.report({'INFO'}, "已清除 {} 个碎块的弹射设置".format(count))
        return {'FINISHED'}


class MOD_OT_export_json(bpy.types.Operator):
    bl_idname = "mod.export_json"
    bl_label = "6. 只导出 JSON（碎裂关系图）"
    bl_options = {'REGISTER'}

    def execute(self, context):
        settings = context.scene.mod_settings
        path = bpy.path.abspath(settings.json_export_path)
        if not path.lower().endswith(".json"):
            path += ".json"
        os.makedirs(os.path.dirname(path) or ".", exist_ok=True)

        nif_name = os.path.splitext(os.path.basename(bpy.path.abspath(settings.export_path)))[0] + ".nif"
        count = _write_graph_json(settings, path, nif_name)
        if count == 0:
            self.report({'WARNING'}, "场景里没有找到 _i/_f 配对")
            return {'CANCELLED'}
        self.report({'INFO'}, "已导出 {} 个 site 的 JSON".format(count))
        return {'FINISHED'}


class MOD_OT_swap_mesh_collision(bpy.types.Operator):
    bl_idname = "mod.swap_intact_mesh_collision"
    bl_label = "4b. 只改已有 NIF：_i 换三角网碰撞"
    bl_description = ("不重新导出，直接把「导出路径」指向的 NIF 里 _i 的凸包换成三角网碰撞"
                      "（原版 decal 需要三角网；碎块不动）")

    def execute(self, context):
        settings = context.scene.mod_settings
        path = bpy.path.abspath(settings.export_path)
        if not path.lower().endswith(".nif"):
            path += ".nif"
        if not os.path.exists(path):
            self.report({'ERROR'}, "找不到 NIF: {}".format(path))
            return {'CANCELLED'}
        try:
            NifFile = _nif_api()
            nif = NifFile(path)
            count = _swap_intact_collisions(nif, settings)
            if count:
                nif.filepath = path
                nif.save()
        except Exception as exc:  # noqa: BLE001
            self.report({'ERROR'}, "换三角网碰撞失败: {}".format(exc))
            return {'CANCELLED'}
        if count == 0:
            self.report({'WARNING'}, "没有任何 _i 被替换，看控制台里的跳过原因")
            return {'CANCELLED'}
        self.report({'INFO'}, "已把 {} 个 _i 换成三角网碰撞".format(count))
        return {'FINISHED'}


class MOD_OT_export(bpy.types.Operator):
    bl_idname = "mod.export"
    bl_label = "3. 导出 NIF"

    def execute(self, context):
        settings = context.scene.mod_settings
        path = bpy.path.abspath(settings.export_path)
        if not path.lower().endswith(".nif"):
            path += ".nif"
        os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
        root = bpy.data.objects.get("DestructionRoot")
        if not root:
            self.report({'ERROR'}, "找不到根节点！请先生成模块。")
            return {'CANCELLED'}

        # 导出前把每个碰撞体自己的参数写回 Blender 刚体 / pyNifly 字段。
        # 面板改的是"每块自己的值"，不点一次"应用"也应该跟着进 NIF（幂等操作）。
        synced = 0
        for coll in _all_colliders():
            try:
                _apply_physics(coll, coll.mod_rigid, settings,
                               a_intact=_is_intact_collider(coll, settings))
                synced += 1
            except Exception:
                pass

        root["pynBlockName"] = "NiNode"

        # v3.36：空名字防护 —— 导出时节点名来自对象名，空名字会让插件按后缀找不到 _i/_f，
        # NifSkope 里也会显示成"没名字的节点"。这里先兜住并提示。
        unnamed = [o for o in bpy.data.objects if not (o.name or "").strip()]
        if unnamed:
            for i, o in enumerate(unnamed):
                o.name = "Unnamed_Node_{:02d}".format(i + 1)
            self.report({'WARNING'}, "有 {} 个对象没有名字，已临时命名为 Unnamed_Node_xx".format(len(unnamed)))

        _deselect_all()
        _set_active(context, root)

        try:
            bpy.ops.export_scene.pynifly(
                'EXEC_DEFAULT',
                filepath=path,
                target_game=settings.target_game,
                blender_xf=False,
                intuit_defaults=False,
            )
        except Exception as e:
            self.report({'ERROR'}, f"导出失败: {str(e)}")
            return {'CANCELLED'}

        if settings.fix_after_export:
            try:
                bodies, patched = _postprocess_export(path, settings)
                self.report({'INFO'},
                            f"导出并修正完成: {os.path.basename(path)}（{bodies} 个刚体，"
                            f"{synced} 个碰撞体参数已同步，半径改写 {patched} 处）")
            except Exception as e:
                self.report({'ERROR'}, f"NIF 已导出，但刚体参数写入失败: {str(e)}")
                return {'FINISHED'}
        else:
            self.report({'INFO'}, f"成功导出至: {path}（未写入刚体参数）")

        # 顺带导出碎裂关系图 JSON（默认和 NIF 同目录同名）
        try:
            json_path = bpy.path.abspath(settings.json_export_path)
            if not json_path:
                json_path = os.path.splitext(path)[0] + ".json"
            if not json_path.lower().endswith(".json"):
                json_path += ".json"
            _write_graph_json(settings, json_path, os.path.basename(path))
        except Exception as e:
            self.report({'WARNING'}, f"NIF 已导出，但 JSON 写出失败: {str(e)}")

        return {'FINISHED'}


class MOD_OT_uv_normalize_selected(bpy.types.Operator):
    """对选中面做 Angle Based 展开，然后把每个 UV 岛各自缩放到 0~1"""
    bl_idname = "mod.uv_normalize_selected"
    bl_label = "对选中面执行 UV 展开和独立缩放"
    bl_options = {'REGISTER', 'UNDO'}

    @classmethod
    def poll(cls, context):
        return context.mode == 'EDIT_MESH' and context.object is not None

    # ---- UV 岛工具 ----
    @staticmethod
    def _edge_uvs(face, edge, uv_layer):
        for loop in face.loops:
            if loop.edge == edge:
                return {
                    loop.vert.index: loop[uv_layer].uv.copy(),
                    loop.link_loop_next.vert.index: loop.link_loop_next[uv_layer].uv.copy(),
                }
        return None

    @classmethod
    def _uv_connected(cls, face_a, face_b, edge, uv_layer, tolerance=0.00001):
        uv_a = cls._edge_uvs(face_a, edge, uv_layer)
        uv_b = cls._edge_uvs(face_b, edge, uv_layer)
        if uv_a is None or uv_b is None:
            return False
        for vertex_index in uv_a:
            if vertex_index not in uv_b:
                return False
            if (uv_a[vertex_index] - uv_b[vertex_index]).length > tolerance:
                return False
        return True

    @classmethod
    def _find_uv_islands(cls, bm, uv_layer):
        selected_faces = {face for face in bm.faces if face.select}
        visited = set()
        islands = []
        for face in selected_faces:
            if face in visited:
                continue
            stack = [face]
            island = []
            visited.add(face)
            while stack:
                current = stack.pop()
                island.append(current)
                for edge in current.edges:
                    for neighbor in edge.link_faces:
                        if neighbor not in selected_faces:
                            continue
                        if neighbor in visited:
                            continue
                        if cls._uv_connected(current, neighbor, edge, uv_layer):
                            visited.add(neighbor)
                            stack.append(neighbor)
            islands.append(island)
        return islands

    @staticmethod
    def _normalize_island(island, uv_layer, preserve_aspect=True):
        loops = [loop for face in island for loop in face.loops]
        if not loops:
            return False
        coordinates = [loop[uv_layer].uv for loop in loops]
        min_x = min(uv.x for uv in coordinates)
        max_x = max(uv.x for uv in coordinates)
        min_y = min(uv.y for uv in coordinates)
        max_y = max(uv.y for uv in coordinates)
        width = max_x - min_x
        height = max_y - min_y
        if width < 1e-10 or height < 1e-10:
            return False
        if preserve_aspect:
            scale = 1.0 / max(width, height)
            offset_x = (1.0 - width * scale) * 0.5
            offset_y = (1.0 - height * scale) * 0.5
            for loop in loops:
                uv = loop[uv_layer].uv
                uv.x = (uv.x - min_x) * scale + offset_x
                uv.y = (uv.y - min_y) * scale + offset_y
        else:
            for loop in loops:
                uv = loop[uv_layer].uv
                uv.x = (uv.x - min_x) / width
                uv.y = (uv.y - min_y) / height
        return True

    def execute(self, context):
        objects = [obj for obj in context.objects_in_mode_unique_data if obj.type == 'MESH']
        if not objects:
            self.report({'WARNING'}, "没有可用的网格对象（先进入编辑模式）")
            return {'CANCELLED'}

        object_data = {}
        for obj in objects:
            bm = bmesh.from_edit_mesh(obj.data)
            bm.faces.ensure_lookup_table()
            selected_faces = [face for face in bm.faces if face.select]
            if not selected_faces:
                continue
            uv_layer = bm.loops.layers.uv.active
            if uv_layer is None:
                uv_layer = bm.loops.layers.uv.new("UVMap")
            object_data[obj] = {"faces": len(selected_faces)}

        if not object_data:
            self.report({'WARNING'}, "没有选中任何面（切到面模式再选）")
            return {'CANCELLED'}

        # 1) 先做 Angle Based 展开（Blender 自己会按当前选区处理）
        try:
            bpy.ops.uv.unwrap(method='ANGLE_BASED', margin=0.001)
        except Exception as exc:  # noqa: BLE001
            self.report({'ERROR'}, "UV 展开失败：{}".format(exc))
            return {'CANCELLED'}

        # 2) 每个 UV 岛独立归一化
        total_faces = 0
        total_islands = 0
        for obj in object_data:
            bm = bmesh.from_edit_mesh(obj.data)
            uv_layer = bm.loops.layers.uv.active
            if uv_layer is None:
                continue
            islands = self._find_uv_islands(bm, uv_layer)
            normalized = 0
            for island in islands:
                if self._normalize_island(island, uv_layer):
                    normalized += 1
            bmesh.update_edit_mesh(obj.data, loop_triangles=False, destructive=False)
            total_faces += object_data[obj]["faces"]
            total_islands += normalized
            print("[FractureLab] {}: {} faces, {} UV islands".format(
                obj.name, object_data[obj]["faces"], normalized))

        self.report({'INFO'}, "UV 展开完成：{} 个对象 / {} 个面 / {} 个 UV 岛".format(
            len(object_data), total_faces, total_islands))
        return {'FINISHED'}


class MOD_OT_select_interior_faces(bpy.types.Operator):
    """在多个 Cell Fracture 碎块之间，选出与别的碎块表面贴合（法线相反）的内部面"""
    bl_idname = "mod.select_interior_faces"
    bl_label = "选择 Cell Fracture 内部面"
    bl_options = {'REGISTER', 'UNDO'}

    @classmethod
    def poll(cls, context):
        return context.mode == 'EDIT_MESH' and context.object is not None

    @staticmethod
    def _world_normal(obj, normal):
        matrix = obj.matrix_world.to_3x3()
        return (matrix.inverted().transposed() @ normal).normalized()

    @staticmethod
    def _build_bvh(obj, bm):
        bm.verts.ensure_lookup_table()
        bm.faces.ensure_lookup_table()
        vertices = [obj.matrix_world @ v.co for v in bm.verts]
        polygons = [[v.index for v in face.verts] for face in bm.faces if len(face.verts) >= 3]
        if not polygons:
            return None
        return BVHTree.FromPolygons(vertices, polygons, all_triangles=False, epsilon=0.00001)

    @staticmethod
    def _triangle_samples(a, b, c, density):
        result = []
        for i in range(density + 1):
            for j in range(density + 1 - i):
                u = i / density
                v = j / density
                w = 1.0 - u - v
                result.append(a * w + b * u + c * v)
        return result

    @classmethod
    def _face_samples(cls, obj, face, max_samples, subdivision):
        world_verts = [obj.matrix_world @ v.co for v in face.verts]
        if not world_verts:
            return []
        center = sum(world_verts, Vector()) / len(world_verts)
        samples = [center]
        count = len(world_verts)
        for i, point in enumerate(world_verts):
            next_point = world_verts[(i + 1) % count]
            samples.append(point.lerp(center, 0.12))
            samples.append((point + next_point) * 0.5)

        temp_bm = bmesh.new()
        try:
            verts = [temp_bm.verts.new(p) for p in world_verts]
            polygon = temp_bm.faces.new(verts)
            bmesh.ops.triangulate(temp_bm, faces=[polygon])
            for tri in temp_bm.faces:
                a, b, c = [v.co.copy() for v in tri.verts]
                samples.extend(cls._triangle_samples(a, b, c, max(1, subdivision)))
                if len(samples) >= max_samples:
                    break
        except Exception:  # noqa: BLE001
            pass
        finally:
            temp_bm.free()

        unique = {}
        for point in samples:
            key = (round(point.x, 7), round(point.y, 7), round(point.z, 7))
            unique[key] = point
            if len(unique) >= max_samples:
                break
        return list(unique.values())

    @staticmethod
    def _find_opposite_surface(point, normal, other_bvhs, dist_tol, normal_threshold):
        for _other_obj, bvh in other_bvhs:
            if bvh is None:
                continue
            result = bvh.find_nearest(point, dist_tol)
            if result is None:
                continue
            location, other_normal, _index, distance = result
            if location is None or distance > dist_tol:
                continue
            if other_normal.length_squared < 0.5:
                continue
            other_normal.normalize()
            if normal.dot(other_normal) <= normal_threshold:
                return True
        return False

    def execute(self, context):
        s = context.scene.mod_settings
        dist_tol = s.interior_dist_tolerance
        normal_threshold = s.interior_normal_threshold
        min_coverage = s.interior_min_coverage
        min_hits = s.interior_min_hits
        max_samples = s.interior_max_samples
        subdivision = s.interior_subdivision

        objects = [obj for obj in context.objects_in_mode_unique_data if obj.type == 'MESH']
        if len(objects) < 2:
            self.report({'ERROR'}, "请先选中多个碎块对象（至少 2 个）再执行")
            return {'CANCELLED'}

        bmeshes = {}
        for obj in objects:
            bm = bmesh.from_edit_mesh(obj.data)
            bm.faces.ensure_lookup_table()
            bm.verts.ensure_lookup_table()
            bmeshes[obj] = bm

        bvhs = {obj: self._build_bvh(obj, bmeshes[obj]) for obj in objects}

        total_selected = 0
        total_checked = 0
        for obj in objects:
            bm = bmeshes[obj]
            other_bvhs = [(other, bvhs[other]) for other in objects if other != obj]
            for face in bm.faces:
                face.select_set(False)

            selected = 0
            for face in bm.faces:
                total_checked += 1
                normal = self._world_normal(obj, face.normal)
                samples = self._face_samples(obj, face, max_samples, subdivision)
                if len(samples) < min_hits:
                    continue
                hits = 0
                for point in samples:
                    if self._find_opposite_surface(point, normal, other_bvhs, dist_tol, normal_threshold):
                        hits += 1
                coverage = hits / len(samples)
                if hits >= min_hits and coverage >= min_coverage:
                    face.select_set(True)
                    selected += 1

            bm.select_flush_mode()
            bmesh.update_edit_mesh(obj.data, loop_triangles=False, destructive=False)
            total_selected += selected
            print("[FractureLab] {}: {} interior faces".format(obj.name, selected))

        try:
            context.tool_settings.mesh_select_mode = (False, False, True)
        except Exception:  # noqa: BLE001
            pass

        self.report({'INFO'}, "内部面检测完成：{} 个对象 / 检查 {} 面 / 选中 {} 面".format(
            len(objects), total_checked, total_selected))
        return {'FINISHED'}


class MOD_OT_clear_vertex_colors(bpy.types.Operator):
    """删除选中网格物体上的所有顶点色 / 颜色属性（Color Attributes）"""
    bl_idname = "mod.clear_vertex_colors"
    bl_label = "清除选择物体顶点色"
    bl_options = {'REGISTER', 'UNDO'}

    @classmethod
    def poll(cls, context):
        return any(obj.type == 'MESH' for obj in context.selected_objects)

    def execute(self, context):
        objects = [obj for obj in context.selected_objects if obj.type == 'MESH']
        if not objects:
            self.report({'WARNING'}, "没有选中任何网格物体")
            return {'CANCELLED'}

        total_removed = 0
        touched = 0
        for obj in objects:
            mesh = obj.data
            if mesh is None:
                continue
            attrs = mesh.color_attributes
            removed_here = 0
            # 逐个删（直接从 0 删到空，避免遍历时索引失效）
            while len(attrs) > 0:
                attrs.remove(attrs[0])
                removed_here += 1
            if removed_here:
                touched += 1
                total_removed += removed_here
                print("[FractureLab] {}: 删除 {} 个顶点色图层".format(obj.name, removed_here))

        self.report({'INFO'}, "已清除 {} 个物体的顶点色（共 {} 个图层）".format(touched, total_removed))
        print("[FractureLab] 完成：处理物体 {} 个，删除顶点颜色图层 {} 个".format(len(objects), total_removed))
        return {'FINISHED'}


class MOD_PT_panel(bpy.types.Panel):
    bl_label = "模块化物理破坏生成器"
    bl_idname = "MOD_PT_panel"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "Skyrim Mod"

    def draw(self, context):
        layout = self.layout
        s = context.scene.mod_settings

        # ---- v3.39：面编辑工具（编辑模式-面）----
        face_tools = layout.box()
        face_tools.label(text="面编辑工具（编辑模式 · 面模式）", icon='FACESEL')
        if context.mode != 'EDIT_MESH':
            face_tools.label(text="先选中网格并进入编辑模式（面模式）", icon='INFO')
        face_tools.operator("mod.uv_normalize_selected",
                            text="对选中面执行 UV 展开和独立缩放", icon='UV')

        face_tools.separator()
        face_tools.label(text="选择 Cell Fracture 内部面（参数）", icon='MOD_TRIANGULATE')
        col = face_tools.column(align=True)
        col.prop(s, "interior_dist_tolerance")
        col.prop(s, "interior_normal_threshold")
        col.prop(s, "interior_min_coverage")
        col.prop(s, "interior_min_hits")
        col.prop(s, "interior_max_samples")
        col.prop(s, "interior_subdivision")
        face_tools.operator("mod.select_interior_faces",
                            text="选择 Cell Fracture 内部面", icon='RESTRICT_SELECT_OFF')
        # v3.45：清掉选中网格上的顶点色 / 颜色属性
        face_tools.operator("mod.clear_vertex_colors",
                            text="清除选择物体顶点色", icon='COLOR')

        box = layout.box()
        box.label(text="模块设置", icon='SETTINGS')
        box.prop(s, "module_name")
        box.operator("mod.build_intact", icon='ADD')
        box.operator("mod.build_debris", icon='MESH_ICOSPHERE')

        # ---- 刚体参数：面板跟着"当前选中的碰撞体"走 ----
        coll = _active_collider(context)
        phys = layout.box()
        phys.label(text="刚体参数（NifSkope bhkRigidBody）", icon='PHYSICS')
        if coll is None:
            phys.label(text="选中碰撞体（bhkConvexVerticesShape_…）", icon='INFO')
            phys.label(text="或它的父空物体 / 整个 _f 组", icon='BLANK1')
            phys.label(text="面板会显示并编辑那个碰撞体自己的值", icon='BLANK1')
        else:
            p = coll.mod_rigid
            phys.label(text="当前: {}".format(coll.name), icon='OBJECT_DATA')
            selected_count = len(getattr(context, "selected_objects", None) or [])
            if selected_count > 1:
                phys.label(text="已选中 {} 个物体：应用会把这里的值复制给它们".format(selected_count),
                           icon='DUPLICATE')
            row = phys.row()
            row.prop(p, "mass")
            row.prop(p, "havok_material")
            row = phys.row()
            row.prop(p, "friction")
            row.prop(p, "restitution")
            row = phys.row()
            row.prop(p, "linear_damping")
            row.prop(p, "angular_damping")
            phys.prop(p, "bhk_radius")

            phys.separator()
            phys.prop(p, "collision_shape")
            phys.prop(p, "motion_system")
            phys.prop(p, "quality_type")
            row = phys.row()
            row.prop(p, "collision_layer")
            row.prop(p, "collision_group")
            row = phys.row()
            row.prop(p, "collision_filter_flags")
            row.prop(p, "body_flags")
            row = phys.row()
            row.prop(p, "collision_response")
            row.prop(p, "broad_phase")
            row = phys.row()
            row.prop(p, "deactivator_type")
            row.prop(p, "solver_deactivation")
            row = phys.row()
            row.prop(p, "auto_remove_level")
            row.prop(p, "num_shape_keys")
            row = phys.row()
            row.prop(p, "contact_callback_delay")
            row.prop(p, "response_modifier_flag")
            phys.prop(p, "force_collide_onto_ppu")
            row = phys.row()
            row.prop(p, "penetration_depth")
            row.prop(p, "rolling_friction_multiplier")
            row = phys.row()
            row.prop(p, "time_factor")
            row.prop(p, "gravity_factor")
            row = phys.row()
            row.prop(p, "max_linear_velocity")
            row.prop(p, "max_angular_velocity")

            phys.separator()
            phys.label(text="惯性矩阵", icon='ORIENTATION_GLOBAL')
            phys.prop(p, "inertia_mode")
            if p.inertia_mode == 'CUSTOM':
                phys.prop(p, "inertia_custom")

            phys.separator()
            phys.label(text="碰撞对象 Flags（bhkCollisionObject.flags）", icon='COLLAPSEMENU')
            phys.prop(p, "keep_collision_flags")
            flag_col = phys.column(align=True)
            flag_col.enabled = not p.keep_collision_flags
            for attr, label, _desc, _bit in COLLISION_OBJECT_FLAGS:
                flag_col.prop(p, attr, text=label)

            phys.separator()
            phys.operator("mod.apply_physics_selected", text="应用到选中的碰撞体", icon='CHECKMARK')
            row = phys.row(align=True)
            row.operator("mod.propagate_physics", text="复制到整组").mode = 'SITE'
            row.operator("mod.propagate_physics", text="复制到全部").mode = 'ALL'
            phys.operator("mod.set_physics_default", text="设为新建碰撞体的默认值", icon='PRESET')

        ibox = layout.box()
        ibox.label(text="新建完整模型（_i）时的默认值", icon='OBJECT_DATA')
        ibox.prop(s, "intact_static")
        ibox.label(text="v3.22：_i 的导出参数一律用「每个碰撞体自己的刚体参数」", icon='INFO')
        ibox.label(text="新建 _i 的碰撞体默认是：Motion=FIXED、Collision Shape=MOPP", icon='BLANK1')
        ibox.label(text="（MOPP 才有原版法术/血迹 decal；想用凸包就在刚体参数里改）", icon='BLANK1')

        launch = layout.box()
        launch.label(text="初始弹射（碎块由静态变动态时）", icon='FORCE_FORCE')
        launch.prop(s, "launch_speed")
        row = launch.row()
        row.prop(s, "launch_up")
        row.prop(s, "launch_spread")
        launch.prop(s, "launch_spin")
        launch.prop(s, "launch_by_size")
        launch.prop(s, "launch_write_tuning")
        row = launch.row(align=True)
        row.operator("mod.assign_launch", text="选中碎块").mode = 'SELECTED'
        row.operator("mod.assign_launch", text="整组").mode = 'SITE'
        row.operator("mod.assign_launch", text="全部").mode = 'ALL'
        launch.operator("mod.clear_launch", text="清除选中碎块的弹射", icon='X')
        launch.label(text="每块可覆盖：自定义属性 fracture_launch（游戏单位/秒）", icon='INFO')

        graph = layout.box()
        graph.label(text="特效指定（按碎块）", icon='SHADERFX')
        col = graph.column(align=True)
        col.prop(s, "impact_effect_text")
        col.prop(s, "impact_duration")
        col.prop(s, "impact_scale")
        op = col.operator("mod.assign_vfx", text="指定 impact 给选中碎块", icon='ADD')
        op.kind = 'IMPACT'
        col.separator()
        col.prop(s, "attach_effect_text")
        col.prop(s, "attach_duration")
        col.prop(s, "attach_scale")
        op = col.operator("mod.assign_vfx", text="指定 attach 给选中碎块", icon='ADD')
        op.kind = 'ATTACH'
        col.operator("mod.clear_vfx", text="清除选中碎块的特效", icon='X')
        col.label(text="每条可写：名字@点数*缩放*时长（例：fx\\dust.nif@3*1.5*3.0，后面可省略）", icon='INFO')
        col.label(text="不带 @N 时：有 emit_points 就用全部点（导几个用几个），没有就是单点", icon='BLANK1')

        node = _fragment_node_of(context.active_object)
        if node is not None and s.fracture_suffix in (node.name or ""):
            imp = _prop(node, "fracture_impact", "")
            att = _prop(node, "fracture_attach", "")
            graph.label(text="{}: impact={}  attach={}".format(
                node.name, imp or "无", att or "无") if (imp or att) else "{}: 未指定特效".format(node.name))

        # ---- v3.29：按碎块单独设置发射点数量 / s ----
        em = layout.box()
        em.label(text="特效发射点（按碎块）", icon='PARTICLES')
        ecol = em.column(align=True)
        ecol.prop(s, "emit_piece_count")
        ecol.prop(s, "emit_piece_scale")
        ecol.prop(s, "emit_piece_mode")
        ecol.prop(s, "emit_piece_force")
        ecol.prop(s, "emit_piece_blast_spin")
        row = ecol.row(align=True)
        row.operator("mod.assign_emit", text="应用给选中碎块", icon='ADD')
        row.operator("mod.clear_emit", text="清除", icon='X')
        op = ecol.operator("mod.assign_emit", text="只应用给当前活动碎块", icon='RESTRICT_SELECT_OFF')
        op.active_only = True
        ecol.operator("mod.load_emit", text="读取活动碎块的值到上面四个框", icon='IMPORT')

        # v3.35：把"这次会写到哪些碎块"明确显示出来，避免"以为只改一块、其实改了全部"
        targets = []
        active_piece = _fragment_node_of(context.active_object)
        for obj in context.selected_objects:
            piece = _fragment_node_of(obj)
            if piece is not None and s.fracture_suffix in (piece.name or "") and piece not in targets:
                targets.append(piece)
        active_name = (active_piece.name if active_piece is not None and
                       s.fracture_suffix in (active_piece.name or "") else "")
        ecol.label(text="面板当前对应：{}".format(active_name or "（没有选中碎块）"),
                   icon='OBJECT_DATA' if active_name else 'ERROR')
        ecol.label(text="「应用给选中碎块」会写入 {} 个：{}".format(
            len(targets), ", ".join(p.name for p in targets[:4]) + ("…" if len(targets) > 4 else "")
            if targets else "无"), icon='INFO')
        ecol.label(text="数量 -1 = 默认 3 个；0 = 不导出这类点；s -1 = 自动按面；采样「默认」= 跟随全局",
                   icon='BLANK1')

        # 逐个显示选中碎块当前的值（(本块) = 自己设过；(全局) = 跟随默认）
        shown = 0
        for piece in targets:
            cnt = _prop_num(piece, "fracture_emit_count", -1)
            sc = _prop_num(piece, "fracture_emit_scale", -1.0)
            md = str(_prop(piece, "fracture_emit_mode", "") or "").upper()
            fs = _prop_num(piece, "fracture_force", 1.0)
            if md == 'VERTEX':
                mode_text = "顶点(本块)"
            elif md == 'FACE':
                mode_text = "面(本块)"
            else:
                mode_text = "默认(全局={})".format(s.emit_sample_mode)
            if cnt == 0:
                count_text = "0(不导出)"
            elif cnt < 0:
                count_text = "默认({})".format(DEFAULT_EMIT_COUNT)
            else:
                count_text = str(cnt)
            # v3.42：把「法术/龙吼自旋」也显示出来（-1 = 跟随 INI）
            bs = _prop_num(piece, "fracture_blast_spin", -1.0)
            spin_text = "跟随INI" if bs < 0.0 else "{:.0f}°/s".format(bs)
            em.label(text=_emit_summary_text(
                piece.name, count_text,
                "自动(按面)" if sc <= 0.0 else "{:.2f}".format(sc),
                mode_text, fs, spin_text), icon='BLANK1')
            shown += 1
            if shown >= 8:
                em.label(text="…（还有更多选中的碎块）", icon='BLANK1')
                break
        if shown == 0:
            em.label(text="选中碎块节点后，这里显示它自己的设置", icon='BLANK1')

        box = layout.box()
        box.label(text="碎块关系图（JSON）", icon='FILE_SCRIPT')
        box.prop(s, "max_hop")
        box.prop(s, "adjacency_tolerance")
        box.label(text="特效路径建议直接贴 BSA Browser 的完整路径", icon='INFO')
        box.label(text="例如 magic\\fireballexp01.nif（去掉 meshes\\）", icon='BLANK1')
        box.prop(s, "json_export_path")
        box.separator()
        box.prop(s, "export_emit_points")
        if s.export_emit_points:
            box.prop(s, "emit_vertex_group")
            box.prop(s, "emit_sample_mode")
            box.label(text="有顶点组 => 用手动点；否则按上面的方式自动采点", icon='INFO')
            box.label(text="数量与缩放 s 在下面「特效发射点（按碎块）」里按碎块设置", icon='BLANK1')
        box.operator("mod.export_json", icon='EXPORT')

        box = layout.box()
        box.label(text="导出", icon='EXPORT')
        box.prop(s, "target_game")
        box.prop(s, "export_path")
        box.prop(s, "fix_after_export")
        box.operator("mod.export", icon='FILE_TICK')
        box.operator("mod.fix_exported", icon='FILE_REFRESH')
        box.operator("mod.swap_intact_mesh_collision", icon='MESH_ICOSPHERE')


# v3.35：选中碎块时把「特效发射点（按碎块）」的三个框自动填成它自己的设置。
# v3.34 用的 msgbus 在部分情况下不触发，这里改用 depsgraph_update_post（可靠），
# 并且**只在"活动对象真的换了"时才同步** —— 否则会把用户正在改的值覆盖掉。
_SYNC = {"name": "", "busy": False}


def _sync_emit_panel_from_active(*_args):
	if _SYNC["busy"]:
		return
	try:
		ctx = bpy.context
		layer = getattr(ctx, "view_layer", None)
		obj = getattr(layer.objects, "active", None) if layer is not None else None
		scene = getattr(ctx, "scene", None)
		if obj is None or scene is None:
			return
		node = _fragment_node_of(obj)
		name = (getattr(node, "name", "") or "") if node is not None else ""
		if name == _SYNC["name"]:
			return                      # 没换对象 → 什么都不做（别覆盖用户正在改的值）
		_SYNC["name"] = name
		settings = getattr(scene, "mod_settings", None)
		if settings is None or not name or settings.fracture_suffix not in name:
			return
		_SYNC["busy"] = True
		settings.emit_piece_count = _prop_num(node, "fracture_emit_count", -1)
		settings.emit_piece_scale = _prop_num(node, "fracture_emit_scale", -1.0)
		mode = str(_prop(node, "fracture_emit_mode", "") or "").upper()
		settings.emit_piece_mode = mode if mode in ('VERTEX', 'FACE') else 'INHERIT'
		settings.emit_piece_force = _prop_num(node, "fracture_force", 1.0)
		settings.emit_piece_blast_spin = _prop_num(node, "fracture_blast_spin", -1.0)
	except Exception:  # noqa: BLE001
		pass
	finally:
		_SYNC["busy"] = False


classes = (
    MOD_RigidProps,
    MOD_Settings,
    MOD_OT_build_intact,
    MOD_OT_build_debris,
    MOD_OT_apply_physics_selected,
    MOD_OT_propagate_physics,
    MOD_OT_set_physics_default,
    MOD_OT_fix_exported,
    MOD_OT_assign_vfx,
    MOD_OT_clear_vfx,
    MOD_OT_assign_launch,
    MOD_OT_clear_launch,
    MOD_OT_assign_emit,
    MOD_OT_clear_emit,
    MOD_OT_load_emit,
    MOD_OT_export_json,
    MOD_OT_export,
    MOD_OT_swap_mesh_collision,
    MOD_PT_panel,
    MOD_OT_uv_normalize_selected,
    MOD_OT_select_interior_faces,
    MOD_OT_clear_vertex_colors,
)


def register():
    for cls in classes:
        bpy.utils.register_class(cls)
    bpy.types.Scene.mod_settings = bpy.props.PointerProperty(type=MOD_Settings)
    bpy.types.Object.mod_rigid = bpy.props.PointerProperty(type=MOD_RigidProps)

    # v3.35：选中碎块时自动同步面板（depsgraph 更新时检查"活动对象是否换了"）
    try:
        if _sync_emit_panel_from_active not in bpy.app.handlers.depsgraph_update_post:
            bpy.app.handlers.depsgraph_update_post.append(_sync_emit_panel_from_active)
    except Exception as exc:  # noqa: BLE001
        print("[FractureLab] 注册选中同步失败（不影响导出）：{}".format(exc))


def unregister():
    try:
        if _sync_emit_panel_from_active in bpy.app.handlers.depsgraph_update_post:
            bpy.app.handlers.depsgraph_update_post.remove(_sync_emit_panel_from_active)
    except Exception:
        pass
    if hasattr(bpy.types.Scene, "mod_settings"):
        del bpy.types.Scene.mod_settings
    if hasattr(bpy.types.Object, "mod_rigid"):
        del bpy.types.Object.mod_rigid
    for cls in reversed(classes):
        bpy.utils.unregister_class(cls)


if __name__ == "__main__":
    register()

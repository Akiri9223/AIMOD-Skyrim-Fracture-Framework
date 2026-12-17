# SkyrimNativeLab 交接文档

> ⚠️ **2026-11-19 08:30：代码已回滚到备份 `1.5 修复法术碰撞和decal问题`（= v0.4.3）。**
> 现在 `src/`、`CMakeLists.txt`、`SkyrimNativeLab.ini` 都是 v0.4.3 的原样，部署的是备份里的
> 原装 DLL `902FF2D1`。**2.9 / 2.10 / 2.11 / 2.12 四节描述的是 v0.5.0–v0.6.1 的实验，当前代码里没有。**
> 回滚原因和折进去的教训见 **1.5 回滚记录**；那三份代码保留在 `_rollback_keep\v0.6.1_20261119_0822\`。
> 状态日期：2026-11-19 08:47，插件 **v0.4.3**（`902FF2D1`），Blender 脚本 **v3.15**（项目 `out\` 与 Blender 安装目录都已回滚）。

## 0. 新对话启动提示（可直接复制）

```text
继续修改 A:\Skyrim Modding\SkyrimDev\Projects\SkyrimNativeLab。
先读项目根目录的 HANDOVER.md。注意：当前代码是 v0.4.3（已回滚），
2.9~2.12 节是 v0.5.0~v0.6.1 的历史记录，里面的功能当前不在代码里。
当前安装目录是 A:\Skyrim Creation Kit Mods\mods\test plugin\skse\plugins，构建目录 build2。
不要重新引入自动生成 BSXFlags / 强制 BSFadeNode / 手动批量 MoveToWorld；
不要用 NifSkope 跨 NIF 粘贴 bhkCompressedMeshShape 那类块（会把引擎的场景图搞坏，见 2.8.3）。
如果以后要再动碎块物理：碎块变成动态之后不要再改它的碰撞状态，
也不要读 magicCasters（见 2.12.1 / 2.12.5，踩过闪退和上下瞬移）。
```


---

## 1. 项目概览

- 项目：`A:\Skyrim Modding\SkyrimDev\Projects\SkyrimNativeLab`
- 类型：SKSE 插件（C++23 / CommonLibSSE-NG / CMake / MSVC），游戏版本 **Skyrim SE/AE 1.6.1170**
- 构建目录：`build2`
- 产物：`build2\Release\SkyrimNativeLab.dll`
- 当前安装目录：
  `A:\Skyrim Creation Kit Mods\mods\test plugin\skse\plugins\SkyrimNativeLab.dll`
  `A:\Skyrim Creation Kit Mods\mods\test plugin\skse\plugins\SkyrimNativeLab.ini`
- 旧安装目录（历史遗留，不要再用）：
  `A:\Skyrim Mods\mods\test plugin\skse\plugins\`
- 动作：一个 NIF 里同时包含完整模型 `_i` 和碎块组 `_f`，被命中时隐藏 `_i`、显示/释放 `_f` 的刚体，并播放 JSON 配置的 impact/attach 特效。

当前部署 DLL SHA256 前缀：`902FF2D1`（2026-11-19 06:17，v0.4.3，**直接来自 1.5 备份**）。
从回滚后的源码重新编译会得到 `863C140D`（内容等价，只是构建元数据不同）。

> 历史版本：v0.6.1 = `EF4ADD59`，v0.6.0 = `1A471CD1`，v0.5.0 = `C4C0B9B2`，v0.2.0 = `BD42BD40`。
> 如果新日志第一行不是 `==== SkyrimNativeLab 0.4.3 ====`，说明装回去的是别的 DLL。

---

## 1.5 回滚记录（2026-11-19 08:30）

### 为什么回滚

v0.5.0 → v0.6.1 一共加了：法术/爆炸冲击力（2.9）、不依赖准星的选块（2.11.1）、
施法事件风压（2.11.4）、落地保护（2.11.5）。游戏里实测的结果是**越改越差**：

| 版本 | 实测结果 |
|---|---|
| v0.5.0 | 火球/闪电链能炸飞碎块，但**必须准星对着墙**；龙吼/冰风暴没反应；碎块偶尔沉地 |
| v0.6.0 | 选块修好了（准星偏开也能碎），但**冰风暴闪退**、碎块**上下瞬移 + 穿模**、龙吼判断写错 |
| v0.6.1 | 闪退和瞬移都修掉了，但**冰风暴/龙吼仍然没反应**，碎块**几乎每块都穿模丢碰撞** |

最后一次反馈是"几乎每块碎块变成动态时都会和其他模型穿模丢失碰撞"。既然 v0.4.3 没有这些
表现，就按用户要求回滚。

### 回滚做了什么

- `src\*`、`CMakeLists.txt`（VERSION 0.4.3）、`SkyrimNativeLab.ini` 全部换回 1.5 备份的原文件
  （逐文件 SHA256 校验一致）。
- 部署：直接复制备份里的 `SkyrimNativeLab\SkyrimNativeLab.dll`（`902FF2D1`）+ 它的 INI。
- `out\blender_fracture_builder.py` **也已回滚到 v3.15**（2026-11-19 08:47）：
  - 项目 `out\blender_fracture_builder.py`：87575 字节，`1096CFB9`，`"version": (3, 15)`；
  - Blender 安装目录 `%APPDATA%\Blender Foundation\Blender\5.2\scripts\addons\blender_fracture_builder.py`：
    同一个文件（逐字节一致），旧的 `__pycache__\blender_fracture_builder.cpython-313.pyc` 已删除；
  - 因此面板上**没有**「法术冲击倍率」`push_mult` 了，导出 JSON 也不会再写 `spell_push`；
  - 已经生成在磁盘上的 JSON 如果带 `spell_push` 字段，v0.4.3 插件会忽略，不用手改。
  - **改完必须重启 Blender**（或禁用/启用一次插件），Python 不会热重载已导入的模块。
- **没有**动测试资产（`Test Objects.nif/json`、`StoneWall` 的 JSON）。

### v0.4.3 有什么 / 没有什么

| 有 | 没有 |
|---|---|
| `_i`/`_f` 接管、命中断裂、支撑链连锁/悬空 | 法术/爆炸冲击力（`ForceSource`、`spell_push`） |
| 完整模型 decal（`_i` 三角网 MOPP，2.8） | 不依赖准星的选块（`PickNearestToPoint`） |
| 初始弹射（`[Launch]`、JSON `launch`） | 施法事件风压 / 爆炸引用 / 落地保护 |
| 逐块释放 + `RepairPiece` 干净重注册 | 施法/爆炸相关的一切（2.9~2.12） |

### 新代码放哪了

```text
_rollback_keep\v0.6.1_20261119_0822\src\                  v0.6.1 全套源码
_rollback_keep\v0.6.1_20261119_0822\SkyrimNativeLab.ini   v0.6.1 的 INI
_rollback_keep\v0.6.1_20261119_0822\bin\SkyrimNativeLab_v0.6.1.dll
_rollback_keep\HANDOVER_v0.4.3_backup.md                  1.5 备份里自带的旧交接文档
```

### 回滚后的建议（如果以后还要做"法术打碎墙"）

按**最小改动**重做，一次只加一件事，每件都进游戏确认：

1. 先只做"选块不依赖准星"（2.11.1 的 `PickNearestToPoint` + 冲击点），**不要**同时改物理。
2. 再做"法术/爆炸把碎块推出去"（2.9 的 `ForceSource` 那一套），**不要**碰运动类型/quality。
3. 碎块沉地这个问题，在 v0.4.3 上也要先复现/量化；不要用"模拟中搬刚体"的办法（2.12.4）。
4. 永远不要在动态碎块上 `SetMotionType` / `SetPosition` / `RemoveFromCurrentWorld`（2.12.5）。


---

## 2. 当前状态（**代码 = v0.4.3**）

> 下面的"已能工作"只列 v0.4.3 真正有的东西。2.9 之后的功能都随回滚消失了。

### 已能工作

- NIF 载入接管：`_i/_f` 发现、初始只显示 `_i`、`_f` 隐藏且不可撞。
- 命中断裂：`TESHit` → 进入碎块态、逐块释放、支撑链连锁/悬空检测。
- 特效：impact/attach 都能出现。
- 完整模型 decal：`_i` 用三角网碰撞（脚本 v3.12+ 的 `intact_mesh_collision`，导出后由 pyNifly 生成 MOPP），
  原版火焰/冰霜痕迹正常（2.8 节）。
- 初始弹射：JSON 每块 `launch` + INI `[Launch]`，方向来自挥动/命中点/瞄准 + 表面法线。
- 碎块物理：quality/层修复、逐块干净重注册（2.5 节）。

### 未解决（v0.4.3 自带，不是回滚搞坏的）

- **碎块偶尔和地面碰撞不一致**（有的块沉下去）。这是 1.5 备份本身的状态，2.5 节在查的就是它。
- 法术**没有冲击力**（v0.5.0 才有）；选块仍走"瞄准射线 → 包围球"（2.10.1 描述的老行为）。

### 三个问题在 v0.6.1 里的结论（仅供以后重做时参考，当前代码里没有）

1. **法术必须"准星指到目标"才会碎** → 根因是**选块**过度依赖瞄准射线，不是命中检测（2.10.1 / 2.11.1）。
2. **龙吼会发 `TESHit`**（一次吼叫 31 条，日志证实）；之前"龙吼不产生命中事件"的推断是错的。
   龙吼在运行时是 `SpellItem` + `SpellType::kVoicePower`，不是 `FormType::Shout`（2.12.2）。
3. **碎块沉地**：不是 quality 坏了（日志里 `quality=DEBRIS(3)`、`inWorld=是` 都正常），
   而是碎块互相挤压把它顶到地形表面以下，静态网格没有"内部"。**不要用"检测+SetPosition 拉回"**
   那种做法（会瞬移 + 再穿模）（2.12.4 / 2.12.6）。

> 2026-11-17 那轮"有的碎块穿地"的排查记录保留在 2.5 节（逐块重注册就是那时实现的）。


---

## 2.5 v0.3.0：离线查出来的事实 + 这一版改了什么（2026-11-18）

### 2.5.1 用工具读出来的 NIF 事实（`tools/dump_bodies.py`）

当前测试 NIF（`A:\Skyrim Creation Kit Mods\mods\Test Objects\meshes\Test Objects\Test Objects.nif`）：

```text
root: DestructionRoot [BSFadeNode]  BSXFlags=74 (0x4A)
53 块 Cube_f_xx:  motionSystem=DYNAMIC(1)  qualityType=FIXED(1)  mass=5  layer=20(DEBRIS_LARGE) group=0
                  deactivator=NEVER  solver=OFF  bhkCollisionObject.flags=1（只有 kActive）
Cube_i        :  motionSystem=INVALID(0)  qualityType=FIXED(1)  layer=1(STATIC)  flags=1
```

- **53 块碎块的碰撞参数完全一致**（脚本按签名分组验证过），所以“有的撞、有的不撞”不可能由 NIF 里
  的逐块差异解释，只可能是运行时状态不同。
- `qualityType=FIXED` 是重点：Havok 把 MO_QUAL_FIXED(1)/INVALID(0) 都当“静态档”，
  **静态-静态的碰撞对会被跳过**。碎块已经是动态刚体但 quality 还停在静态档时，和同样属于
  静态的地形之间完全不产生接触 → 直接穿地。
- 旧版 backup NIF（`...\meshes\Test Objects\backup\Test Objects.nif`，BSXFlags=463）：
  碎块 `bhkCollisionObject.flags=0`、层是 4(CLUTTER)/1(STATIC) 混用，quality 同样是 FIXED。
  也就是说这个 quality 问题旧版也存在。

> 旧 NIF 其实还在：`A:\Skyrim Creation Kit Mods\mods\Test Objects\meshes\Test Objects\backup\Test Objects.nif`
> （17 KB，2x2x2 的 8 块版本）。早先写“已无备份”不对，要做 A/B 可以直接用它。

### 2.5.2 pyNifly 必须注意的坑（本机 Blender 5.2 的 `pyn` 层）

- 只能 `from pyn.pynifly import NifFile`；直接 `from pyn.blocks.niffile import NifFile` 不会调用
  `NiObject.register_subclasses()`，所有 SE 块类型都会变成 “Unknown block type”。
- 改刚体字段后**必须** `body.properties.xxx = ...` 再 `body.write_properties()`，否则 `nif.save()`
  写不进去（只改 properties 就 save，重新打开还是旧值）。

### 2.5.3 v0.3.0 的新行为

`src/Fracture.{h,cpp}`：

- `FractureSite::RepairPiece(index, bhkWorld*)`——**逐块**“干净重注册”：
  1. 先在原地 `SetMotionType(kDynamic)`（0.2.0 用过的安全路径）；
  2. `bhkRigidBody::RemoveFromCurrentWorld()`，并**检查内层 `hkpRigidBody::world` 是否真的变空**；
     摘不掉就绝不 `MoveToWorld`（防止世界里出现两份刚体）；
  3. quality 是静态档（0/1）时改成 3（MO_QUAL_DEBRIS）；
  4. `bhkRigidBody::MoveToWorld(cell 的 bhkWorld)`，再验证 `hkpRigidBody::world == cellWorld`；
  5. 挂载后 quality 若又被写回静态档，再纠正一次。
- `FractureSite::LogPhysicsReport()`——进入碎块态时汇总“多少块真的在 Havok 世界 / quality 分布”。
  这一行能直接证明“卡住的碎块是不是根本没进世界”。
- `ReleasePiece` 记录释放时间；`TickProbes()` 在释放后 **0.7s 和 2.5s** 各打一行
  `[复核] motion quality inWorld colFlags body nodeDelta vel`；0.7s 那次若发现不在世界/quality 仍是
  静态档，会**再修一次**（每块最多一次）。
- `NodeBodyOffset()` 用 `刚体位置 × GetWorldScaleInverse()` 和节点 `world.translate` 比较；
  偏差 > 8 说明引擎没把刚体位姿同步回网格（那时才需要 `bSetSyncFlag` / `bManualSync`）。

`src/Config.{h,cpp}` / INI 新键（`[Physics]`）：

```ini
bRepairPieces=1   ; 1=干净重注册（新默认）；0=退回 0.2.0 的“只 SetMotionType”，用于 A/B
bPhysicsProbe=1   ; 1=打印上面的探针与汇总；排完问题可改 0
```

### 2.5.4 读日志的方法

```powershell
cd "A:\Skyrim Modding\SkyrimDev\Projects\SkyrimNativeLab"
& "C:\Users\Chipachipy\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe" tools\log_physics.py
```

`tools/log_physics.py` 按碎块汇总 quality(前/后)、是否在 world、nodeDelta、vy、最后阶段，
并给出“静态档 quality 几块 / 不在 world 几块 / 节点没跟上几块”。

同理，看 NIF 里的刚体参数：

```powershell
& "C:\Users\Chipachipy\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe" tools\dump_bodies.py "A:\Skyrim Creation Kit Mods\mods\Test Objects\meshes\Test Objects\Test Objects.nif"
```

### 2.5.5 下一次测试按顺序看三件事

1. `[物理汇总 进入碎块态]` 里“在 Havok 世界”是不是 53/53。不是 → 卡的块就是没注册的块。
2. 碎裂时 quality 是不是全在静态档 → 释放后是不是变成 `DEBRIS(3)`，`quality 1->3` 有没有失败。
3. `[复核 2.5s]` 的 `vel` 是否接近 0（停住了）、`nodeDelta` 是否 < 8（网格跟上了）。
   - vel 一直 ≈ -6.9 且 body 一路往下 → 还在穿地；
   - vel≈0 但 nodeDelta 大 → 物理对了、网格没同步，再开 `bSetSyncFlag=1` 或 `bManualSync=1`。

如果“重注册”整体不可行（`RemoveFromCurrentWorld` 总不生效、或挂回去 CTD），退路是：
`bRepairPieces=0` 只留探针，然后按数据回到“原地改 quality”，或把碎块 quality 在 NIF 里就改成
DEBRIS（`tools/dump_bodies.py` 顺手能写这种补丁）。

---

## 2.6 v0.4.0：初始弹射（碎块从静态转动态时按攻击方向受力）

用户需求：击中碎块、它从静态变动态的那一刻，按"这一击的力度方向"飞出去，**力度每块可配、
存在 JSON 里**；已经动态的碎块再被打不需要这个。

### 2.6.1 JSON 写法（`FragmentInfo`）

```json
// site 级默认力度（所有没单独写 launch 的碎块用它）
"launch_default": 400,

"fragments": [
  {
    "id": "StoneWall_f_01",
    "launch": 320
  },
  {
    "id": "StoneWall_f_02",
    "launch": { "speed": 380, "up": 0.25, "spread": 8, "spin": 40 }
  }
]
```

- `launch` 可以是数字（只写力度），也可以是对象。
- `speed`：**游戏单位/秒**（70 单位 ≈ 1 米/秒）。0/缺省 = 不弹射。
- `up`：额外上抬比例（默认 0.2/0.25），避免碎块贴着地面滑。
- `spread`：随机锥角（度），0 = 全部同方向。
- `spin`：随机自旋上限（度/秒）。
- 优先级：`fragment.launch.speed` > `site.launch_default` > INI `fLaunchDefaultSpeed`。
  想用 INI 的值整体覆盖时设 `bOverrideLaunchSpeed=1`（JSON 的 up/spread/spin 仍然生效）。

### 2.6.2 力度方向是怎么来的（`FractureSystem::GetAttackDirection`）

`iLaunchDirectionMode` 的自动模式（0，默认）**按命中类型分流**：

1. **投射物命中**（`TESHitEvent.projectile != 0`，也就是 Break 收到 `a_hitPoint`）：
   方向 = 玩家眼睛 → 命中点。这就是箭矢/法术的飞行方向，也避免了"射箭时弓在骨骼上抖动"
   被当成挥动方向。
2. **近战命中**：优先**武器挥动**方向。`SampleAttackSwing()` 在 Pump（每个输入事件）和
   Break 命中瞬间采玩家骨骼里 `Weapon` / `WeaponRight` / `MagicNode` / `MagicRight` 等节点的
   世界位置，两次采样的位移方向就是挥动方向（所以"从右往左砍 → 碎块往左飞"能体现）。
   要求采样年龄 < `fSwingMaxAgeSeconds` 且速度 > `fSwingMinSpeed`。
3. 挥动采样不成立时退回**命中点**，再退回**瞄准**（相机前方）。

强制单一来源（排错用）：`iLaunchDirectionMode=1` 只挥动、`2` 只命中点、`3` 只瞄准。

挥动节点指针有缓存，但会跟着玩家 3D 根重建失效并重找，且每 2 秒校验一次，避免悬空指针。
日志会写 `攻击方向来源=武器挥动/命中点/瞄准`、`弹射 N 块：方向来源=… 方向=(x,y,z)`。

### 2.6.3 施加方式

- 只在 `FractureSite::ReleasePiece` 里、`SetMotionType(kDynamic)` **之后**做一次：
  `bhkRigidBody::SetLinearVelocity` + `SetAngularVelocity`。所以天然满足"只在静态→动态那一瞬"。
- 向下的分量会被夹到 -0.35，再加 `up` 上抬，避免把碎块直接打进地里。
- 连锁/悬空释放的块（不是被直接命中的那块）力度乘 `fChainLaunchFactor`（默认 0.35），
  否则一次命中整面墙会像被炸开；设 0 就只让被打中的那块飞。
- 力度硬上限 3000 单位/秒，自旋上限 720 度/秒。

### 2.6.4 配套工具 / 脚本

```powershell
# 直接给现成 JSON 写弹射参数（按碎块体积自动分档，大块慢、小块快）
python tools/set_launch_values.py <json> --default 400 --base 450 --by-size --up 0.25 --spread 8 --spin 40
# 只看当前设置
python tools/set_launch_values.py <json> --show
```

Blender 生成器（v3.7）也会写这些字段：
- 面板 `初始弹射（碎块由静态变动态时）`：`launch_speed`（→ site 的 `launch_default`）、
  `launch_up` / `launch_spread` / `launch_spin`；
- **批量按钮**（`mod.assign_launch`）：「选中碎块 / 整组 / 全部」三个范围；
  勾 `launch_by_size`（按体积分档，0.55x~1.6x）、勾 `launch_write_tuning`
  （同时写 up/spread/spin）。实现函数是 `_apply_launch_batch(nodes, settings)`，纯函数、可单测；
- 清除：`mod.clear_launch` 删掉 `fracture_launch*` 自定义属性；
- 每块覆盖：对象自定义属性 `fracture_launch`、`fracture_launch_up/_spread/_spin`，
  只有 `fracture_launch > 0` 才写进 JSON。

测试：`python tools/test_fracture_graph.py`（覆盖统一力度、按体积分档、tuning 写入、清除）。

> 注意：现在游戏里测试的 StoneWall JSON 已经写入 `launch_default=400` 和 54 块按体积分档的
> 显式 `launch`（范围约 296–720），原文件备份为 `stonewallendl01ivy.json.bak`。
> 如果重新从 Blender 导出 JSON，这些手写值会被覆盖，需要在面板里把 `launch_speed` 设上。

### 2.6.5 v0.4.0 首测"感觉没力"的原因（2026-11-18，已验证）

v0.4.0 的日志证明**弹射本身是生效的**：

```text
[释放前] 'StoneWall_f_09': ... vel=(0.00,0.00,0.00)
弹射 'StoneWall_f_09': 方向来源=武器挥动 速度=(2.93,5.64,3.60) 自旋=(0.07,0.63,0.25)
[释放后] 'StoneWall_f_09': ... vel=(2.93,5.64,3.60)
[复核 0.7s] 'StoneWall_f_09': ... body=(260.8,-668.6,-0.2) vel=(-0.12,0.05,-1.32)
```

但实际只位移了 0.2~0.6 米就停住，原因有两个：

1. **用户的 INI `fLaunchDefaultSpeed` 根本没被用到。** 优先级是
   `fragment.launch` > `site.launch_default` > INI 默认值，而上一轮已经往 StoneWall 的 JSON
   写了 54 块显式 `launch`（296~720），所以改 INI 没有任何效果。
   → 新增 `bOverrideLaunchSpeed=1`：忽略 JSON 力度、全用 INI 值（JSON 的 up/spread/spin 保留）。
2. **方向大多指向墙的"内部"。** 只取相邻两帧的武器位移时，方向会抖，日志里出现过
   `dir=(0.23,0.96,0.14)` —— 命中面在 -Y 侧，这个方向是把碎块往墙里顶；碎块被推进墙体
   0.3~0.6 米后卡在邻居之间，看起来就像"完全没受力"。
   → 方向改成 **攻击方向 + 命中面法线** 混合（`fLaunchNormalBias=0.55`，法线已翻成
   "朝射线起点"，也就是从墙往外）；挥动方向改成取**最近 `fSwingWindowSeconds` 内的位移**，
   不再用相邻两帧。

### 2.6.6 还要盯的一件事：隐藏的 `_i` 是不是真的退出碰撞了

如果 `_i` 的刚体仍然参与碰撞，碎块就是被关在一个实心壳里，再大的力度也只能在壳内
弹 0.2~0.4 米（和首测现象完全一致）。v0.4.1 起每次碎裂会打一行：

```text
[物理汇总 隐藏完整模型] 'StoneWall_i': layer=15（期望 15=NONCOLLIDABLE），motion=5
```

- `layer=15` → 壳已经没了，剩下的是邻居挡路/力度问题。
- `layer=1` 之类 → `SetCollisionLayer` 没生效，下一步改成"碎裂时把 `_i` 的刚体从 Havok
  世界摘掉（RemoveFromCurrentWorld），复原时再 MoveToWorld 放回去"。

### 2.6.7 v0.4.1 的 INI（测试值）

```ini
[Launch]
bEnableLaunch=1
fLaunchMultiplier=1.0
fLaunchDefaultSpeed=700      ; 测试用：整体力度
bOverrideLaunchSpeed=1       ; 1 = 忽略 JSON 力度，全用上面这个值
fLaunchNormalBias=0.55       ; 0=纯攻击方向，1=纯表面法线
fSwingWindowSeconds=0.25
fChainLaunchFactor=0.35
```

调参顺序：`fLaunchDefaultSpeed`（整体力度）→ `fLaunchNormalBias`（往外/往攻击方向的配比）
→ `fLaunchMultiplier`（整体倍率）→ 满意后把 `bOverrideLaunchSpeed=0`，把数值写进 JSON 逐块微调。

---

## 2.7 Blender 插件 v3.8：刚体参数改成"每块自己的"

用户反馈：原来的"一键应用到所有碰撞体"太粗，而且面板只有一套全局值。改成**按物体存参数**：

- 新类 `MOD_RigidProps`（PropertyGroup），通过 `bpy.types.Object.mod_rigid` 挂在每个物体上：
  质量/摩擦/弹性/阻尼/凸包半径/材质、Motion System/Quality/Layer/Group/Flags(Filter)/
  Body Flags/Response/Broad Phase/Deactivator/Solver/接触参数、惯性矩阵、碰撞对象 flags 全部在里面。
- **面板的"刚体参数（NifSkope bhkRigidBody）"跟着选中走**：选中碰撞体
  （`bhkConvexVerticesShape_…`）、它的父空物体、或整个 `_f` 组，面板就会显示**那个碰撞体自己的值**；
  改完点「应用到选中的碰撞体」写回它的 Blender 刚体 + pyNifly 字段。
- **"基础物理"已合并进这个框**（它们本来就是同一个 bhkRigidBody 的字段），一次应用全写。
- 按钮的语义（v3.9 起）——**面板里编辑的永远是"当前激活物体"那一份参数**：

| 按钮 | 实际做的事 |
| --- | --- |
| `应用到选中的碰撞体` | 把激活物体的参数**复制**给所有选中的碰撞体（整组选中会自动展开成组里全部碎块），再逐块写回 Blender 刚体/pyNifly |
| `复制到整组` / `复制到全部` | 同上，但范围是同一个 `_f` 组 / 场景全部碰撞体（含 `_i`） |
| `设为新建碰撞体的默认值` | 把激活物体的参数存进 `settings.rigid_defaults` |

> v3.8 的 bug：`应用到选中的碰撞体` 当时是"对每个目标应用**它自己**存的值"，所以选中 54 块时
> 只有面板里那一块的参数变了，其余 53 块等于没改。v3.9 改成先从激活物体
> `_propagate_props(source, targets)` 复制，再统一应用；`_colliders_of_selection` 也会把
> "选中整组"展开成组里所有碎块的碰撞体。

- `3. 导出 NIF` 之前会**先把每个碰撞体自己的参数同步一遍**（`_apply_physics(coll, coll.mod_rigid, ...)`，
  幂等），所以面板里改了值就算忘了点"应用"，导出也会带上；日志会显示
  `N 个碰撞体参数已同步`。

- `_postprocess_export`（导出后重写 NIF 刚体参数）现在**按节点名找对应的 Blender 碰撞体**，
  用每块自己的参数；找不到才退回 `settings.rigid_defaults`。

### 2.7.1 修掉的 bug：完整模型的碰撞对象 flags 勾了不生效

旧代码在 `_apply_physics` 里对 `_i` 特判 `pyn_collisionobj.flags = ""`，所以取消"保持原样"、
只勾 ACTIVE 时，碎块写入了 ACTIVE，而 `_i` 永远是空。现在整块都按同一套勾选写
（`_collision_flags_string(props)`：`None` = 保持原样不动，`""` = 显式清零，其它 = `位名用|连接`）。

> 注意区分两个 "flags"：
> - `Flags(Filter)`（刚体里）→ `collisionFilter_flags`，`_i` 的对应值在"完整模型（_i）碰撞体"框里；
> - `碰撞对象 Flags`（bhkCollisionObject.flags，就是 NifSkope 里的 ACTIVE/SYNC_ON_UPDATE 那一栏）→ 现在在刚体参数框最下面。

### 2.7.2 生成时用哪套值

`1. 生成完整模块` / `2. 生成碎块模块` 新建碰撞体时，先把 `settings.rigid_defaults` 抄到新物体上
（`_init_collider_props`），再 `_apply_physics`。默认值就是 PropertyGroup 的默认：
mass 5 / friction 0.9 / DYNAMIC / DEBRIS / STATIC 层 / `keep_collision_flags=True`。

例外：`1. 生成完整模块` 时如果 `完整模型碰撞体设为静态` 勾着，会把新建 `_i` 碰撞体的
Motion System 直接设成 **FIXED**（面板值和实际导出保持一致，quality 随之写 `MO_QUAL_FIXED`）。

### 2.7.3 `_i` 能不能是动态的（v0.4.2 插件 + 脚本 v3.11）

- **脚本**：`_i` 的 Motion System 按面板值导出；`quality` 跟随运动系统 ——
  `FIXED` → `MO_QUAL_FIXED`，动态 → 用面板 quality（默认 `DEBRIS`，动态体带静态档会穿地）。
- **插件**：默认 `bFreezeIntact=1`，载入时把 `_i` 切成 `kFixed`（旧行为）。
  要让它保持 NIF 里的动态，把 INI 改成 `bFreezeIntact=0`：
  - `ShowIntact()` 不再碰 `_i` 的运动类型，日志会打
    `[物理汇总 完整模型] 'X_i': 未冻结（bFreezeIntact=0），运动类型保持 NIF 里的 N`；
  - `ShowFractured()` 隐藏 `_i` 时**仍然**冻结（隐藏刚体继续下坠会把碎块所在的整份引用拖走）。
- 动态 `_i` 的副作用（已知）：它会在载入时就往下掉，并带着整份引用的根节点一起动，
  碎块/特效也会跟着位移；只在明确要这个效果时用。

---

## 2.8 完整模型吃不到 decal 的问题（2026-11-19 定位 + 修复：插件 v0.4.3 / 脚本 v3.12）

### 2.8.1 现象

完整模型（`_i`）被火焰/冰霜法术击中**没有任何灼痕/痕迹**；一旦打碎、换成碎块（`_f`）后，
同一份模型又能正常出 decal。原版石墙在同位置完全正常。

JSON 里 `impact_vfx` / `attach_vfx` 都是 0 条（已核对），所以碎块上的特效 / 痕迹**是原版引擎给的**，
不是插件播的 —— 这个对照很关键，它排除了"自己播特效"的误导。

### 2.8.2 排查过程（都在 `.tmp` 探针上做，没动资产）

用 `NifFile` + NiflyDLL 对比「原版石墙 / `_i` / 碎块」的每个字段：

| 字段 | 原版石墙（有 decal） | `_i` | 碎块（有 decal） |
|---|---|---|---|
| 形状 | `bhkMoppBvTreeShape` + **`bhkCompressedMeshShape`（每三角形带材质）** | `bhkConvexVerticesShape` | `bhkConvexVerticesShape` |
| 节点 flags | 0x808000E | 0 | 0 |
| 碰撞对象 flags | 129 | 1 | 1 |
| Quality / Motion | INVALID / FIXED | FIXED / INVALID(导出值) | FIXED(NIF) / DYNAMIC |

排除掉的：`kNoDecals` 节点位（都是 0）、形状材质（全部相同 `0xDF02F237` = STONE 的哈希值）、
节点层级（碎块也在子节点）、BSXFlags（共享）、以及"插件改坏了 `_i` 的运动类型"
（日志里没有 `运动切换 'X_i'`，载入时 `_i` 已经是 fixed，插件走了快速返回）。

用户实测：把 `_i` 的凸包换成原版墙的 `bhkMoppBvTreeShape` 后 **decal 正常** —— 结论确定：

> **原版引擎在"固定不动的物体"上走三角网碰撞那条路，靠每三角形的 Havok 材质决定 impact data；
> 凸包只有 body 级材质、没有三角形材质，所以拿不到 impact data → 没有 decal。
> 动态碎块走的是动态物体那条路，用 body 材质就够，所以凸包也能出 decal。**

### 2.8.3 修复：导出后把 `_i` 的凸包换成三角网（脚本 v3.12）

**不要用 NifSkope 跨 NIF 粘贴 `bhkCompressedMeshShapeData` / `bhkCompressedMeshShape` / `bhkMoppBvTreeShape`。**
试过：decal 有了，但引擎运行期的场景图里 `_f` 子树消失（`Discover` 找不到 `StoneWall_f`），
插件接管失败 → `_i` 和 `_f` 同时显示（z-fighting 闪烁）、打不碎。Nifly 读这个文件一切正常，
引擎却读歪了 —— 这类块内部带量化数据和块引用，跨文件粘贴极易出这种"半加载"。

正确做法是让 pyNifly 自己生成（它自带 `bhkMoppBvTreeShape.Create` + `bhkCompressedMeshShape.Create`
+ `pyn/mopp_compiler.py`）：

- 脚本面板「完整模型」框里新增 **`intact_mesh_collision`（默认勾上）**
  "完整模型用三角网碰撞（能吃 decal）"。
- 实现在 `_postprocess_export()` → `_swap_intact_collisions()`：导出后打开 NIF，
  只处理名字以 `_i` 结尾、当前形状是 `bhkConvexVerticesShape` 的节点，
  取它下面网格节点的顶点/三角形（`_node_local_vert()` 换算到节点局部空间，再 ÷ `HAVOC_SCALE_FACTOR`），
  用原凸包的 `bhkMaterial` / `bhkRadius` 生成 MOPP，然后把 body 的 `shapeID` 指过去。
- 只换 `_i`，碎块保持凸包（动态体不需要三角网，54 块全换白白吃性能）。
- 失败时打印 `换三角网碰撞失败，保留凸包: ...` 并保留凸包，不会把 NIF 写坏。
- 导出日志末尾会多一段：`三角网碰撞 N 个；半径改写 M 处`。

已验证（`.tmp/verify_mopp_swap.py`，走的是真实 builder 代码 + 假 bpy 测试台）：
`bhkConvexVerticesShape` → `bhkMoppBvTreeShape` + `bhkCompressedMeshShape`（934 三角形，材质 0xDF02F237），
重新读回结构正确。**引擎里能不能出 decal 还需要进游戏确认。**

> 注意：`pyn` 的 `HAVOC_SCALE_FACTOR` 是 **69.99**，是"哈沃克→游戏"的倍数；
> 游戏单位→哈沃克要 **除以** 它。乘错了会出现
> `Collision chunk spans ... Havok units (max 65.535); vertices will be clamped`，碰撞直接坏掉。

### 2.8.4 顺手修的两处（插件 v0.4.3）

1. **INI 键名 bug**：解析器只认 `blaunchenabled`，而 INI 里一直写的是 `bEnableLaunch`，
   于是这个"总开关"从来没生效过（默认 true 才没暴露）。现在两个键名都认。
2. **诊断日志**：`Discover` 里"有 `_i` 但找不到 `_f`"的分支现在会在 `bPhysicsProbe=1` 时，
   每个引用打一次运行期场景图的节点名（最多 80 个）。下次再遇到"引擎看不到某个节点"，
   日志里能直接看到引擎到底加载了什么。

### 2.8.5 版本 / 部署

- 插件 **v0.4.3**，部署 SHA256 前缀 `902FF2D1`（2026-11-19 06:17，当时版本；当前版本见第 1 节）
- Blender 脚本 **v3.15**（已装到 `%APPDATA%\Blender Foundation\Blender\5.2\scripts\addons\blender_fracture_builder.py`）
- 改完记得重启 Blender（或禁用/启用一次插件），否则跑的还是旧代码。

### 2.8.6 v3.13：为什么勾了三角网碰撞还是凸包

**症状**：面板勾了「完整模型用三角网碰撞」，导出的 `_i` 仍然是 `bhkConvexVerticesShape`。

后处理确实挂在面板的「3. 导出 NIF」里（`settings.fix_after_export` 为真时调用
`_postprocess_export()` → `_swap_intact_collisions()`）。所以要么是：

1. **走了 pyNifly 自己的导出**（File → Export → Nifly）：那条路不经过我们的后处理；
2. 「导出后自动写入刚体参数」没勾；
3. 被静默跳过（旧版每个 `continue` 都不打日志，看不出来）。

v3.13 的改动：

- 每个跳过原因都打印，例如
  `三角网碰撞：'StoneWall_i' 当前形状是 bhkConvexVerticesShape` / `... 没有碰撞刚体` /
  `... 下面找不到网格节点`，最后还有一行
  `三角网碰撞：N 个 _i 节点，替换 M 个`（M=0 时会提示"看上面的跳过原因"）。
- 新增按钮 **「4b. 只改已有 NIF：_i 换三角网碰撞」**（`mod.swap_intact_mesh_collision`）：
  不重新导出，直接对「导出路径」指向的 NIF 做替换，适合已导出/走错导出按钮的情况。

### 2.8.7 v3.15：`partially initialized module` 循环 import（两个入口都踩过）

报错原文：

```text
[FractureLab] 换三角网碰撞失败:
cannot import name 'bhkShape' from partially initialized module 'pyn.blocks.collision'
(most likely due to a circular import)
```

**复现**（`python -c` 单独跑）：在一个干净进程里

```python
import pyn.blocks.collision          # ← 必挂，循环 import
import pyn.pynifly; import pyn.blocks.collision   # ← 正常
```

原因：`pyn/blocks/collision.py` 通过 `blocks.base` 间接回到 `pynifly`，**以它作为第一个入口**
就会撞上循环；`pynifly` 是按 base→collision→nodes… 的顺序加载的，所以必须先 import 它。

修法（脚本 **v3.15**，`_mopp_api()`）：

1. 找 `NifFile.__module__` 对应的**包根**（`io_scene_nifly.pyn` 或 `pyn`）；
2. 只 `import <根>.pynifly`（已经在 `sys.modules` 里就直接用）；
3. 从 `pynifly` 的命名空间取 `bhkMoppBvTreeShape` / `HAVOC_SCALE_FACTOR`；
4. 实在没有再退到 `sys.modules[<根>.blocks.collision]` —— 只从 `sys.modules` **读**，不 import。

> 结论：这个插件里要碰 pyn 的块类，入口只能是 `pynifly`，不能是 `pyn.blocks.*`。

---

## 2.9 法术/爆炸冲击力（插件 v0.5.0 / 脚本 v3.16，2026-11-19）

> 🚫 **已随 2026-11-19 08:30 的回滚移除**（当前代码 = v0.4.3）。本节保留，作为以后重做时的参考实现。

### 2.9.1 目标

带"力"的法术命中时，把碎块按力的方向推出去；力度可以按**每块**给倍率（和弹射力度同一套思路）：

- 火球爆炸 → 碎块从爆点往外飞
- 冰锥击中 → 碎块沿投射物方向被推出去
- 龙吼冲击波 → 碎块顺着施法者→目标的方向被吹飞
- 已经碎裂的碎块被爆炸/冲击波扫到 → 再追加一次速度

**自动检测的边界**：检测走 `TESHit` 的命中来源，原版和用同一套机制（Explosion / Projectile / 非武器施法者）
做的 mod 法术都会命中；纯脚本自己 `ApplyHavokImpulse` 的 mod 检测不到（那是 v2 的活）。

### 2.9.2 检测逻辑（`Events.cpp` → `ForceSource`）

| 命中来源 | 判定 | 方向 | 力度 |
|---|---|---|---|
| `cause` 的 base 是 `FormType::Explosion` | `kExplosion` | 爆点 → 每块（径向） | `BGSExplosion.data.force` × 倍率，按 距离/radius 衰减 |
| `projectile != 0` | `kProjectile` | 施法者 → 投射物落点 | `fSpellPushDefaultSpeed` × 倍率 |
| `cause` 是 Actor 且 base 不是 Weapon | `kShout` | 施法者 → 目标 | 同上 |
| 其余（近战） | `kNone` | 走原来的挥动/瞄准逻辑 | 原 `[Launch]` 那套 |

注意：`BGSExplosion` 的 `force/radius` 在 `data` 子结构里（`explosion->data.force`），CommonLib 的成员名容易写错。

### 2.9.3 INI（`[SpellPush]`）

```ini
bEnableSpellPush=1
fSpellPushMultiplier=1.0      ; 全局倍率
fSpellPushDefaultSpeed=600    ; 投射物/龙吼的基础速度（游戏单位/秒）
fExplosionSpeedScale=8.0      ; force → 速度的换算倍率（原版火球 force≈40~100）
fSpellPushRadiusScale=1.0
fSpellPushMaxSpeed=3000
bSpellPushAffectsReleased=1
fSpellPushUpBias=0.25
```

### 2.9.4 每块参数（JSON `spell_push`）

```json
{ "id": "StoneWall_f_01", "spell_push": { "mult": 2.0 } },
{ "id": "StoneWall_f_02", "spell_push": { "mult": 1.5, "up": 0.3, "spread": 8 } }
```

- `mult`：这一块的倍率（1 = 标准，0 = 这块完全不动），默认 1.0
- `up`：额外向上比例，不写就用 INI 的 `fSpellPushUpBias`
- `spread`：随机锥角（度）
- 站点级 `spell_push_default`（数字）也可以写，默认 1.0

Blender 面板：每个碰撞体的「法术冲击（每一块自己的倍率）」→ `push_mult`；
"应用到选中/全部" 会一起复制（已加进 `RIGID_PROP_NAMES`）。
导出 JSON 时只有 `push_mult != 1` 才写 `spell_push`，JSON 里其余块是 `null`（插件按 1.0 处理）。

### 2.9.5 日志

```text
  冲击来源=爆炸 force=50.0 radius=250.0
  冲击 'StoneWall_f_07': 来源=爆炸冲击 距离=120.3 倍率=1.00 力度=398.7 dir=(0.71,0.12,0.69)
  冲击波追加推动 12 块已释放碎块
  弹射 54 块：方向来源=爆炸冲击 ...
```

### 2.9.6 已知限制 / 下一步

- **没有命中事件的力**（冰风暴"风"扫过已经落地的碎块、冲击波只擦过附近）不会触发 `TESHit`，
  v1 覆盖不到 → 需要 v2（钩 `hkpMotion::ApplyLinearImpulse` 虚函数，CommonLib 没给偏移，
  或"每 0.2s 对锥形范围内的碎块补一次冲量"的假风）。
- 爆炸只处理**被命中的那个引用**的碎块，不会波及旁边别的可破坏单元（想做的话按半径扫 nearby refs）。
- `fExplosionSpeedScale=8.0` 是拍的初值，手感靠调这个。



---

## 2.10 v0.5.0 实测结果与当时的三个未解决问题（2026-11-19 07:30，**已由 2.11 处理**）

> 本节保留 v0.5.0 的现场记录，方便对照。**2.10.2 的推断有一条是错的**（见那里的更正），
> 实际修法在 **2.11**。

实测结论（v0.5.0 + 脚本 v3.16）：

| 测试 | 结果 |
|---|---|
| 闪电链 / 火球，**准星对着墙** | 生效：碎裂 + 碎块被推开 |
| 闪电链 / 火球，**准星没对着墙** | 完全没反应 |
| 龙吼（不卸之力），准星对着墙 | 没反应 |
| 冰风暴，准星对着墙 | 没反应 |

### 2.10.1 为什么"必须准星指到"才碎（`Break` 的选块逻辑）

`src/FractureSystem.cpp` 的 `Break()` 在释放碎块之前必须选中一块（`picked`），选法有两条：

1. **物理射线**：`from` = 玩家眼睛（有投射物命中点时）或瞄准射线起点，`to` = 命中点，
   `PickBodyAlongRay(a_ref, from, to, &normal)` → 打到 body 后 `site->FindPieceByBody(body)`。
   **如果射线打到的是完整模型 `_i` 的刚体，`FindPieceByBody` 返回空**（它不是碎块 body）。
2. **包围球兜底**：`site->PickAlongRay(ray, releaseRadius)` —— 用的是**瞄准射线**
   （玩家眼睛 + 朝向，`GetPlayerAimRay()`），**和法术的真实命中点无关**。

命中点只用来打第 1 条射线，而准星不在物体上时：
射线打不到碎块（或者打到 `_i` 被丢弃）、包围球测试也失败 → `picked` 为空 →
`Break` 直接 `return false`，日志是
`'X' 被攻击命中，但单元 'Y' 已经没有可释放的碎块`。

所以这不是"命中检测用射线"的问题——`TESHit` 是引擎给的，确实命中了；
**问题在"选哪一块"这一步过度依赖准星**。

**修法（建议新对话第一件事）**：

1. 新增 `FractureSite::PickNearestToPoint(const RE::NiPoint3& a_point, float a_radius)`：
   按碎块包围球中心到命中点的 3D 距离找最近的块（半径外就返回空）。
2. `Break()` 里，只要 `a_hitPoint` 存在就**先用** `PickNearestToPoint`，失败再用射线；
   或者把顺序改成：命中点最近块 → 物理射线 → 包围球/瞄准射线。
3. 射线打到 `_i` 刚体时（`FindPieceByBody` 失败）也退回命中点最近块。
4. 爆炸类可以直接选中"爆点半径内的所有块"，不再要求唯一 `picked`。

> 顺带：真要做"范围破坏"，`fReleaseRadius > 0` 时应该按命中点/爆点取半径内的块，
> 而不是按瞄准射线取（现在的实现只看射线）。

### 2.10.2 为什么龙吼 / 冰风暴没反应（v1 的根本限制）

> **更正（v0.6.0 实测日志）**：**龙吼是会发 `TESHit` 的**，一次吼叫对同一面墙能发 31 条
> （`命中事件: 目标='' 武器=0x439c0 投射物=0x0 → 冲击来源=龙吼/推击`）。
> 所以"龙吼不产生命中事件"这个前提是错的 —— 没反应的真正原因是**选块失败**（和 2.10.1 同一个 bug），
> 加上当时只有 2 次成功，且都是"准星正好压在墙上"（`选中方式=包围球`）。
> 冰风暴仍然没有直接证据（日志里没有单独隔离它），所以在 v0.6.0 里给了风压兜底，
> 本次测试要重点看日志里 `施法事件` / `施法风压` / `爆炸引用` 这几行。

原始推断（保留）：v1 只认 `TESHit` 事件，而这两类：

- **不卸之力（FUS RO DAH）**：推力是对 actor / 动态物体施加的，墙是 `TESObjectSTAT` 静态引用，
  引擎很可能**根本不对它做命中处理**，也就没有 `TESHit`。
- **冰风暴**：持续的锥形 AoE（"风"），力是逐帧/范围施加的，同样不产生命中事件。

所以不是方向算错，是**检测入口就收不到**。可选方案（按落地成本排序）：

| 方案 | 做法 | 风险 |
|---|---|---|
| a. 检测 Explosion 引用 | 已挂 `TESObjectLoadedEvent`：先加日志确认运行时生成的 `Explosion` 引用会不会触发它；会的话就在那里按爆点/半径给附近 site 的碎块施加速度，完全不依赖 `TESHit` | 低，先加日志验证 |
| b. 玩家施法轮询 | 每 0.2s 检查玩家是否在施放 shout / 双持 spell，用玩家朝向 + `fSpellPushDefaultSpeed` 对锥形范围内已释放碎块施加"风" | 低，但只对玩家自己有效 |
| c. 钩 Havok 冲量 | `hkpMotion::ApplyLinearImpulse`（虚函数，vtable index 13） | 高：CommonLib 没给偏移，要特征码扫描，跨版本易崩 |

建议：**先做 a + b**（一两天能验证），c 留到最后。

### 2.10.3 碎块落地后丢碰撞、穿进地面

现象：碎块落地后**有时**丢碰撞穿地；以前版本似乎没有。

最可疑（v0.5.0 新增）：

1. **高速隧穿**：`fSpellPushMaxSpeed=3000`（≈43 米/秒）、`fExplosionSpeedScale=8`
   会让碎块速度很高，小凸包 + 地形 heightfield 没有 CCD 就会直接穿过去。
2. **只设速度、没唤醒**：`FractureSite::AddPieceVelocity()` 只 `SetLinearVelocity`，
   被 set 的刚体如果处于 deactivated 状态可能保持休眠（`WakePieces()` 只在 release 时调用）。

排查顺序（**不要先回退 `RepairPiece`**，那是 2.5 节修的另一件事）：

1. 把 `fSpellPushMaxSpeed` 降到 **900**、`fExplosionSpeedScale` 降到 **3**，看穿地是否消失
   → 消失就基本确认是速度导致的隧穿。
2. 看日志 `[复核 0.7s] / [复核 2.5s]`：穿地那块的 `world=` 是否已经是 `0x0`、
   `quality=` 是否还是 3（DEBRIS）、`motion=` 是否还是 2。
3. 在 `AddPieceVelocity()` 写完速度后补一次 `WakeNode(node)`（已有 helper）再测。
4. 如果确认是隧穿，只能靠**限速**（引擎没暴露 CCD 开关），
   可以按 mass 给不同上限（`mass` 小 → 上限低）。

> 相关数据：`RepairPiece` 的 quality 修复仍在运行（2.5 节），日志里能看到
> `quality 1->3`、`54/54 块在 Havok 世界` 这类行，先确认这些行在穿地时是否还正常。

---

## 2.11 v0.6.0：选块不再依赖准星 + 龙吼/持续法术风压 + 落地保护（2026-11-19 08:00）

> ⚠️ **本节是 v0.6.0 的记录。其中三处已被 2.12（v0.6.1）推翻删除**：
> 落地保护（`CaptureFloor`/`TickGroundGuard`/`RescuePiece`）、`WakePieceBody` 唤醒、
> `TickCasterWind` 施法器轮询。**选块（2.11.1/2.11.2）仍然有效，是现在的实现。**
> 看代码时以 2.12 为准。

本轮只改了插件（`src/`），**Blender 脚本没动**（仍是 v3.16）。DLL `1A471CD1`。

> 🚫 **已随 2026-11-19 08:30 的回滚移除**（当前代码 = v0.4.3）。本节保留，作为以后重做时的参考实现。

### 2.11.1 选块：从"瞄准射线"改成"冲击点"

`FractureSystem::Break()` 现在先算一个**冲击点**（`impact`），再围绕它选块：

| 顺序 | 来源 | 说明 |
|---|---|---|
| 1 | `a_hitPoint`（投射物落点） | 引擎给的，最准 |
| 2 | `ForceSource::origin`（爆炸点 / 投射物位置） | 爆心就是冲击点 |
| 3 | 瞄准射线投影 | 把"单元中心"投影到射线上得到最近点（不是必须打中） |
| 4 | 单元包围球中心 | 最后兜底 |

选块顺序（`Break` 里的 4a~4d）：

1. **物理射线**（有命中点时 `眼睛 → 命中点`，否则沿瞄准射线）：打到碎块 body 就精确选中，顺便拿表面法线；
2. **`FractureSite::PickNearestToPoint(impact, fHitPickRadius)`** ← **新增，主路径**
   距离按**包围球表面**算（球心远的大块也能被选中）；
3. **`PickAlongRay(ray, 0, fAimPickSlack)`**：包围球兜底，宽容度默认 128 单位（旧版只有 8 + 半径）；
4. **`PickNearestToPoint(单元中心, 0)`**：只要还有没释放的块就一定选得中。

`Break` 现在**不会再因为"选不到块"而 return false**（除非真的全碎了）——这一点就是"准星没对着也能碎"的关键。

**单元选择**也跟着改了：有冲击点时按"完整模型中心离冲击点最近"选单元，不再看准星；
没有冲击点时才用瞄准射线（包围球判定加了 `fAimPickSlack` 宽容度）。

**范围破坏**：`fReleaseRadius`（近战）/ `fForceReleaseRadius`（法术/爆炸/龙吼）现在都按
**冲击点距离**算，`FractureSite::CollectNearPoint()` 会把半径内的块一起加进 `releaseOrder`。
旧版是按瞄准射线的垂直距离算，准星一偏就选不到——这也是"必须准星指着"的另一半原因。

**全碎之后的命中**：如果单元已经全碎、这一击还带力，会把冲击点附近的**已释放碎块**再吹一次
（`AddPieceVelocity` + 新的 `WakePieceBody`），而不是直接 return false。

### 2.11.2 一个被日志推翻的推断

v0.5.0 的 2.10.2 认为"龙吼不产生 `TESHit`"。实测日志（`B:\My documents\My Games\Skyrim.INI\SKSE\SkyrimNativeLab.log`）：

```text
[07:34:36.829] 命中事件: 目标='' 武器=0x439c0 投射物=0x0
[07:34:36.830]   冲击来源=龙吼/推击
...（同一秒内 31 条）
```

而其中只有 2 次真的碎裂，且 `选中方式=包围球`（就是准星压在墙上的那两次）。
所以 **v0.6.0 的 2.11.1 本身就修掉了龙吼的问题**；风压（2.11.4）只是兜底。

### 2.11.3 新增的 INI 段（**v0.6.1 已删掉其中的 `[Ground]` 整段和 `bWakeBeforePush`**）

```ini
[Pick]
bPickNearestToHitPoint=1   ; 0 = 退回 v0.5.0 的纯射线选块（A/B 用）
fHitPickRadius=0           ; "离冲击点最近"的搜索半径，0 = 不限
fAimPickSlack=128          ; 射线兜底的额外宽容度（游戏单位）

[Physics]
iPieceQuality=3            ; 3=DEBRIS 4=MOVING（A/B 用）；现在放在这里

[CastWind]
bEnableCastWind=1
fCastWindRange=700
fCastWindHalfAngleDeg=45
fCastWindSpeed=500
fCastWindDelaySeconds=0.7  ; 有飞行时间的法术，施放后多久补一次风压；0 = 关掉这条兜底
```

`[Fracture]` 新增 `fForceReleaseRadius=0`（0 = 只放一块，维持旧手感；200 左右 = 一击打掉一片）。
`[SpellPush]` 的值也降了：`fExplosionSpeedScale` 8.0 → **3.0**，`fSpellPushMaxSpeed` 3000 → **1200**；
v0.6.1 把 `bWakeBeforePush` 换成了 `fPushCooldownSeconds=0.15`。

### 2.11.4 龙吼 / 持续法术的风压（新文件内容都在 `FractureSystem.cpp` + `Events.cpp`）

三条入口，互相兜底：

1. **`TESSpellCastEvent`**（`Events.cpp` 新 sink `SpellCastEventSink`）——**v0.6.1 起唯一的触发源**：
   - v0.6.0 的判断是 `FormType::Shout`，**错的**；v0.6.1 改成
     `spellItem->GetSpellType() == SpellType::kVoicePower`（2.12.2）；
   - 龙吼 → 立刻推；持续型（`kConcentration`）→ 立刻推一次；其它瞄准型 → 排队
     `fCastWindDelaySeconds` 秒后推（TESHit 先到就去重跳过）；
   - 每次施法打一行 `施法事件: … FormType=… 法术类型=… 施法方式=… 投递方式=…`（debug）。
2. ~~`TickCasterWind()`：直接读 `magicCasters[slot]`~~ —— **v0.6.0 的闪退源，已删除（2.12.1）**。
3. **`OnExplosionRef()`**：`TESObjectLoadedEvent` 里发现加载的引用 `base->GetFormType() == FormType::Explosion`
   → 用 `BGSExplosion.data.force/radius` 对半径内所有已接管单元的**爆点**施力，完全不依赖 `TESHit`。
   日志：`爆炸引用: … force=… radius=…` / `爆炸波及 N 个可破坏单元`。

`PushWind()` 的筛选：距离 `fCastWindRange`、锥形半角、**视线检查**。视线检查的要点：
未释放的碎块和 `_i` 都是 `kNonCollidable`，射线会直接穿过去，所以判定条件是
"命中的东西比墙心更近、且不是自己的块"才算被挡住（不能用"命中了就算挡住"，那会永远挡住）。

防重复：`Break()` 会记 `_lastHitAt[formID] = now`，风压在 **600ms** 内看到某引用刚被 `TESHit`
处理过就跳过。延迟风压默认 `0.7s`（比常见投射物飞行时间更长），所以正常出手时
是 `TESHit` 先到、风压被去重；只有"引擎没发命中事件"时风压才真正生效。

### 2.11.5 落地保护（穿地）

**日志证据**（v0.5.0 现场）：碎块释放 0.7s 时就已经在地面以下（`body z=-3.3`，地面约 `z=-2`），
2.5s 时到 `z=-21~-25`、`vel=-19`（自由落体），而同一次释放的另几块正常停在 `z=-1.7~-2.0`。
`quality=DEBRIS(3)`、`inWorld=是`、layer 1 —— 状态完全正常，所以**不是 quality/注册问题**。
结论：碎块被**相邻碎块的 depenetration** 顶到了地形表面以下（12 块本来互相穿插），
Havok 的静态网格没有"内外"，一旦进去就只会继续掉。高速冲击会加重它，但不是唯一原因。

实现（**v0.6.1 全部删除，见 2.12.4；下面是 v0.6.0 的做法，只作历史记录**）：

- `FractureSite::CaptureFloor()`：**在 `ShowFractured()` 之前**（这时 `_i`/`_f` 都不可碰撞，
  射线不会打到自己）从"墙体最低点 − 40"往下打 20000 单位，记下 `floorZ`。
  打不到（或打到自己身上）会重试一次并打日志 `[地面] 单元 'X': 地面 z=…`。
- `FractureSite::TickGroundGuard()`：每 `fGroundGuardIntervalSeconds` 检查一次已释放碎块，
  `刚体 z < floorZ - fGroundGuardDepth` 就判定穿地 → `RescuePiece()`：
  清零线速度/角速度 → `bhkRigidBody::SetPosition()` 抬到 `floorZ + 半径/2 + 4`。
- 日志：`[落地保护] …` / `落地检查：…`。

> 为什么删掉：`CaptureFloor` 用的 `worldBound` 在实际运行里偏低 60+ 单位，
> 射线起点直接落在地形内部 → 一次都没测到地面 → 保护从未生效；
> 而"在模拟中间 SetPosition"这种做法本身就会造成瞬移/穿模。**不要再加回来。**

---

## 2.12 v0.6.1：修 v0.6.0 自己引入的三个新问题（闪退 / 上下瞬移 / 龙吼无效）（2026-11-19 08:20）

> 🚫 **已随 2026-11-19 08:30 的回滚移除**（当前代码 = v0.4.3）。
> 本节的价值在**教训**：2.12.1（别读 magicCasters）、2.12.3（别在动态碎块上切运动类型）、
> 2.12.4（别用 SetPosition 抢救穿地）——以后重做时务必避开。

> 现场日志：`B:\My documents\My Games\Skyrim.INI\SKSE\SkyrimNativeLab.log`，会话 08:06:49–08:08:14。

### 2.12.1 冰风暴闪退：`TickCasterWind` 直接读了施法器内存

v0.6.0 为了让"持续施法"也有风压，每个 Pump tick 读
`player->GetActorRuntimeData().magicCasters[slot]`、`caster->state`、`caster->currentSpell`。

实测只有**冰风暴（持续型法术）会崩**，龙吼不崩 —— 这正好等于
"只有手上施法器进入 `kCasting` 才会执行到那段代码"。

**结论：这条运行时内存布局在这台机器上不可信，已整段删除（`TickCasterWind`）。**
风压现在只由 `TESSpellCastEvent` 事件驱动，完全不碰施法器内存。

> 教训：不要靠猜 `ACTOR_RUNTIME_DATA` 里的指针数组，宁可少一个功能也不要崩。

### 2.12.2 龙吼"没反应"：判断条件写错了

v0.6.0 用 `spell->GetFormType() == FormType::Shout` 判断龙吼 —— **永远不成立**：

```text
施法事件: 施法者='Prisoner' 法术='冷酷之力 - 伏斯 洛 达' [00013F3A] FormType=22
```

这里的 22 是**十进制 22 = 0x16 = `FormType::Spell`**（不是 0x22 = STAT）。
运行时"龙吼"是一个 **SpellItem**（`TESShout` 只是它的数据来源）。

v0.6.1 改成 `MagicItem::GetSpellType() == MagicSystem::SpellType::kVoicePower`（=11 Voice），
日志现在会打 `法术类型=N`，下次能直接确认。

> 另外：08:07:54 那次龙吼其实**碎成功了 4 块**（`选中方式=最近冲击点`），
> 说明 2.11.1 的选块修复是有效的；"完全没反应"的是没有命中事件的那几次。

### 2.12.3 碎块上下瞬移：`WakePieceBody` 在模拟中间把刚体切 fixed 再切回 dynamic

日志里能看到 5 次 `运动切换 'X': 2 -> 5` 紧跟 `5 -> 2`（08:08:03 一次、08:08:11 四次），
全部来自"龙吼的二次推动"里的 `WakePieceBody`。

切到 fixed 时刚体不再被模拟；切回 dynamic 时引擎按节点/旧位姿重新安放它 ——
玩家看到的就是"在地面上下瞬移"，而且重新安放会插进别的碎块/地形 → 穿模。

**已删除 `WakePieceBody`。** 碎块变成动态之后，插件只写速度，不再碰运动类型。

### 2.12.4 地面保护：日志证明它根本没生效，也一并删掉

v0.6.0 里 `CaptureFloor` 只跑过一次：

```text
[地面] 单元 'StoneWall': 向下射线没打到底面，落地保护关闭（墙体最低点 z=-235.0）
```

墙的真实底部大约在 z≈-168，而 `worldBound` 推出来的"最低点"低到 -235 ——
射线从那里往下打时已经在地形内部，当然打不到地面 → `floorKnown=false` → 整个保护关闭。

所以 v0.6.0 的"上下瞬移"**不是**地面保护造成的，而是 2.12.3 的运动类型切换。
但既然它既没生效、又会在斜坡/堆叠上误判，**整段删除**（`CaptureFloor` / `TickGroundGuard` /
`RescuePiece` / 相关 INI 键都去掉了）。

### 2.12.5 现在的硬规则（别破坏）

碎块被 `ReleasePiece` 变成动态**之后**：

| 允许 | 禁止 |
|---|---|
| `SetLinearVelocity` / `SetAngularVelocity`（二次冲击） | `SetMotionType`（除非"还没释放"或"恢复成完整模型"） |
| 只读探针日志（`DescribePhysics` / `TickProbes`） | `SetPosition`、`SetQualityType`、改 layer |
| | `RemoveFromCurrentWorld` / `MoveToWorld` |

v0.6.0 的 0.7s 探针里"复核不合格就再 `RepairPiece` 一次"也删了 —— 现在只警告、不改状态。

一次龙吼会连发十几条 `TESHit`，所以 `AddPieceVelocity` 加了 `fPushCooldownSeconds`（默认 0.15s）节流，
避免同一块被连续加速。

### 2.12.6 还没解决的

- 碎块**偶尔**还是会沉进地面（2.10.3 的老问题）。v0.6.1 只做了限速，没有再"抢救"。
  如果以后还要治，正确方向是**减少初始互相挤压**（释放时沿法线给微小偏移 / 分批释放），
  而不是在模拟中间搬刚体。
- 龙吼 / 冰风暴能不能"只靠风压"生效，看这次日志：`龙吼风压` / `持续法术风压` /
  `没推动任何单元（候选 N，太远 N，不在锥形 N，被挡住 N）`。

---

## 3. 当前代码实际行为（重要，**v0.4.3**）


`src/Fracture.cpp`：

- `FractureSite::ShowIntact()`
  - 显示 `_i`、隐藏 `_f`；
  - `_i`：`SetLayer(originalLayer)` + `SetNodeMotion(kFixed, false)`
    ——**但 `bFreezeIntact=0` 时不碰运动系统**，完全按 NIF 里作者写的来（v0.4.2）；
  - 每个碎块：`SetLayer(kNonCollidable)` + `SetNodeMotion(kFixed, false)`。
- `FractureSite::ShowFractured()`
  - 隐藏 `_i`、显示 `_f`；
  - `_i`：`SetLayer(kNonCollidable)` + `kFixed`（**这一处不受 `bFreezeIntact` 影响**：
    隐藏刚体若继续下坠，会把碎块所在的整份引用一起拖走）；
  - 每个碎块：`SetLayer(originalLayer)`（**只恢复 NIF 原层，不再用配置层**）+ `kFixed`；
  - `settings.setSyncFlag` 打开时给碎块碰撞对象打 `ACTIVE|SYNC_ON_UPDATE`（当前 INI 为 0）。
- `FractureSite::ReleasePiece()`
  - **不改 layer**；
  - `repairPieces=1` 时走 `RepairPiece()`（单块干净重注册：切动态 → 摘除/重挂 → quality 静态档修正成 3）；
    `repairPieces=0` 时只 `SetNodeMotion(kDynamic, true)`（0.2.0 的旧路径，A/B 用）；
  - 有 `a_launch` 时在这一刻写线速度/角速度。
- `FractureSite::TickProbes()`：释放后 0.7s / 2.5s 打印刚体状态；
  0.7s 那次若发现"不在 Havok 世界 / quality 还是静态档"，会**再 `RepairPiece` 一次**（每块只一次）。
- `FractureSite::PickAlongRay(ray, radius)`：只按瞄准射线的包围球距离选块（这就是 2.10.1 说的老限制）。
- `FractureSite::AddPieceVelocity()`：**v0.4.3 没有这个函数**（v0.5.0 才加）。
- `RepairPiece()` 里那套"单块、先摘后挂、摘不掉就不挂"的 `RemoveFromCurrentWorld` / `MoveToWorld` 仍然存在
  （只在释放那一刻 + 0.7s 复核时跑）。

`src/FractureSystem.cpp`：

- `Break()`：瞄准射线选单元 → 首次命中切碎块态 → Havok 射线打刚体 / 包围球兜底选块 →
  关系图支撑链/悬空 → 逐块 `ReleasePiece` + `[Launch]` 弹射 → 特效。
- `GetAttackDirection()`：武器挥动 / 命中点 / 瞄准（`iLaunchDirectionMode`）。
- **没有** `ForceSource`、`OnExplosionRef`、`OnSpellCast`、`PushWind`、`PickNearestToPoint`。

### 3.2 配置

`src/Config.h` 当前字段（v0.4.3，共 28 项）：

```text
intactSuffix=_i / fractureSuffix=_f
logSceneGraph / verboseLog / resetDelaySeconds / fractureOnHit / allowVisualOnlyFracture
sweepIntervalSeconds / sweepRadius
setSyncFlag / manualSync / repairPieces / physicsProbe / freezeIntact
launchEnabled / launchMultiplier / launchDefaultSpeed / launchDirectionMode
swingMaxAgeSeconds / swingMinSpeed / chainLaunchFactor / overrideLaunchSpeed
launchNormalBias / swingWindowSeconds
releaseRadius
enableVfx / vfxSelfTest
supportMode
```

**已删除**（历史）：
- `bSwitchCollisionLayer` / `iDynamicCollisionLayer` / `ToCollisionLayer()`
- v0.5.0–v0.6.1 期间的 `[SpellPush] / [Pick] / [Ground] / [CastWind]` 全部没有（回滚掉了）。

部署 INI 当前关键值（v0.4.3 原装）：

```ini
bSetSyncFlag=0
bManualSync=0
bEnableVfx=1
bVfxSelfTest=0
fReleaseRadius=0
iSupportMode=1
bPhysicsProbe=1
bRepairPieces=1
bFreezeIntact=1     ; 0 = 不冻结 _i，按 NIF 里的运动系统
bEnableLaunch=1
fLaunchDefaultSpeed=700
bOverrideLaunchSpeed=1
fLaunchNormalBias=0.55
fChainLaunchFactor=0.35
```

日志路径（本机 Documents 被重定向）：

```text
B:\My documents\My Games\Skyrim.INI\SKSE\SkyrimNativeLab.log
```

日志里已有的诊断（v0.4.3 实际会出现的）：

```text
完整模型 'Cube': wrapperWorld=... hkWorld=... cellWorld=...
完整模型 'Cube': world=(...) layer=... motion=... body=(...)
碰撞射线诊断: 'Cube' -> 命中完整模型/未知 | 命中碎块 | 未命中
'X' 被攻击命中：单元 'Y' 释放 N 块（选中方式=碰撞体|包围球，连锁 …，已释放 …）
[复核 0.7s] / [复核 2.5s] '碎块': motion=.. quality=.. inWorld=.. body=.. nodeDelta=.. vel=..
[物理汇总 进入碎块态] … / [物理汇总 隐藏完整模型] …
弹射 N 块：方向来源=…，方向=(…)
```

> v0.5.0–v0.6.1 才有的日志（`选中方式=最近冲击点`、`施法事件`、`龙吼风压`、`爆炸引用`、
> `[地面]`、`[落地保护]`）**现在不会出现**，因为那些代码已随回滚移除。

注意：`bhkRigidBody::world` 包装字段经常是 0，**不能**用它判断是否在 Havok world；
真实判断看 `body->referencedObject` 转型出的 `hkpRigidBody::world`。

### 3.3 特效

`src/Vfx.cpp`：

- 主路线：
  - 有同模型 `BGSArtObject` 且 follow=true/scale=1 时用 `TESObjectREFR::ApplyArtObject`；
  - 否则 `BSModelDB::Demand` 加载 NIF，挂到 `cell3D`（follow=false）或碎块节点（follow=true）。
- `RUNNING`：`UpdateVfx()` 在 `Pump()` 里按真实 elapsed 调 `NiControllerManager::Update` + `node->Update`；
- impact 不再用 JSON lifetime：调用处传 `-1`，按 `NiControllerSequence` 的 begin/end 决定；attach 仍用 JSON lifetime。
- `ForceEffectVisible` 会在 sequence 不 active 时强制 unhide/alpha；active 时不覆盖 alpha。
- 当前 `bVfxSelfTest=0`，诊断探针已删。

> 注意：`UpdateVfx` 目前仍由 `Pump`（输入/命中事件）驱动。站着不动时特效动画可能停；这是已知限制，新对话可考虑真·每帧 tick，但不要用“任务里再排任务”的写法（项目里踩过队列爆满）。

---

## 4. Blender 脚本（`out/blender_fracture_builder.py`，当前版本 **3.15**）

> ⚠️ 2026-11-19 08:47 已随插件一起回滚到 **v3.15**（`1096CFB9`）。
> 下面摘要里的 **v3.16「法术冲击倍率 `push_mult`」当前不在脚本里**；
> `_mopp_api()`（v3.15）等更早的修复都在。重启 Blender 后才生效。

### v3.8 → v3.16 变化摘要（只看这段就够）

- **每块的刚体参数**改成"每块自己的"（`mod_rigid` PropertyGroup，v3.8）：面板上的值只作用于
  当前碰撞体，"应用到选中/全部"会先复制再写。`RIGID_PROP_NAMES` 里现在也包含 `push_mult`。
- `_i` 的 Motion System 按面板值导出；quality 跟随运动系统（FIXED→`MO_QUAL_FIXED`，动态→面板 quality）。
- 修掉"完整模型碰撞对象 flags 勾了不生效"（v3.8，去掉 `_i` 的特判）。
- **`intact_mesh_collision`（v3.12，默认勾上）**：导出后把 `_i` 的凸包换成三角网 MOPP
  （`bhkMoppBvTreeShape` + `bhkCompressedMeshShape`，每三角形带材质），
  这样完整模型才能吃到原版法术/血迹 decal（见 2.8）。实现是 `_swap_intact_collisions()`。
- **「4b. 只改已有 NIF：_i 换三角网碰撞」**（v3.13）：不重新导出，直接改「导出路径」那个 NIF。
- `_mopp_api()`（v3.15）：取 pyNifly 的 MOPP 类**只能走 `pynifly`**，绝不能 `import pyn.blocks.collision`
  （循环 import，会报 `partially initialized module`）。
- **法术冲击倍率**（v3.16）：每个碰撞体面板上有「法术冲击倍率」`push_mult`，
  导出成 JSON 每块的 `spell_push: { "mult": ... }`（`!= 1` 才写）。
- 导出日志新增：`三角网碰撞 N 个；半径改写 M 处`。

### 早期行为（保留，仍然有效）

- 根节点 **`NiNode`**，`pynBlockName="NiNode"`；**不再自动生成 BSXFlags**；
- BSXFlags 由用户在 NifSkope 手动处理（用户发现 pyNifly 自动生成的 BSXFlags 数据损坏，会导致完全没碰撞）；
- `MOTION_SYSTEM_VALUES` 已修正为 Skyrim 的 1..7：

```python
DYNAMIC=1, SPHERE_INERTIA=2, BOX_INERTIA=3,
KEYFRAMED=4, FIXED=5, THIN_BOX_INERTIA=6, CHARACTER=7
```

- `_i`（完整模型）的 Motion System **按面板里那一块自己的值导出**（v3.10 起）：
  默认 DYNAMIC，插件加载时切 `kFixed`；如果手动设成 FIXED 也会照写（引擎按静态体加载，
  插件 ShowIntact 走"已经是目标类型"的快速路径，实测不影响命中）。quality 固定写
  `MO_QUAL_FIXED`，避免动态档 quality 让箭矢穿过完整模型。
- impact / attach 都支持 `scale`；impact JSON 的 `lifetime` 写 `-1.0`（插件忽略，按特效自身时长）。
- `keep_collision_flags` 默认 **True**：不写 `bhkCollisionObject.flags`，保持旧版 0；
- `_i` 的 body filter flags 可单独设置，默认 0；
- 不再有根 BSXFlags / BSFadeNode 选项。

### NIF 制作现状

- 根节点：当前测试 NIF 手动改成 `BSFadeNode` + BSXFlags 74；
- 如果重新用 3.5 导出，根会回到 `NiNode` 且没有 BSXFlags，需要 NifSkope 手动加；
- 用户明确要求回退自动 BSX / 自动 BSFadeNode，不要重新加回来。

---

## 5. 构建 / 部署

```powershell
cd "A:\Skyrim Modding\SkyrimDev\Projects\SkyrimNativeLab"
cmake --build build2 --config Release
```

部署：

```powershell
Copy-Item "build2\Release\SkyrimNativeLab.dll" `
  "A:\Skyrim Creation Kit Mods\mods\test plugin\skse\plugins\SkyrimNativeLab.dll" -Force
Copy-Item "SkyrimNativeLab.ini" `
  "A:\Skyrim Creation Kit Mods\mods\test plugin\skse\plugins\SkyrimNativeLab.ini" -Force
```

注意：

- **改过源码后必须真的重编译**：如果源码文件的时间戳比 `build2` 里的 obj 旧（例如从备份覆盖回来），
  MSBuild 会跳过编译、直接把旧 DLL 链出来。用 `cmake --build build2 --config Release --clean-first`。
  **回滚这次就是靠 `--clean-first` 才真的重编了**（备份里的源文件比 obj 旧）。
- 部署后核对：`(Get-FileHash ...).Hash` 与日志第一行 `==== SkyrimNativeLab 0.4.3 ====`。
  现在装的是备份原装 DLL `902FF2D1`；从回滚后的源码重编会得到 `863C140D`（内容等价）。
- **部署目录在会话工作区之外**：DSH 的文件沙箱（workspace-write）会拒绝写
  `A:\Skyrim Creation Kit Mods\...`，`Copy-Item` 需要一次性 `danger-full-access` 授权；报错是
  `对路径 ... 的访问被拒绝`，不是文件被游戏占用（先 `Get-Process SkyrimSE` 确认没有在跑）。
  同理，**回滚时把备份文件写回 `src\` 也需要 `danger-full-access`**（`src\` 对普通 shell 写是拒绝的），
  而 HANDOVER/INI/CMakeLists 在项目根目录可以直接写。
- Blender 脚本改完要重启 Blender（或禁用/启用一次插件），单文件装在
  `%APPDATA%\Blender Foundation\Blender\5.2\scripts\addons\blender_fracture_builder.py`。
- 校验工具：`python tools\test_fracture_graph.py`（应为 `ALL OK`）。

CMake 已配置好；重新配置参考 `README.md` 第 2 节。

---

## 6. 测试步骤（v0.4.3）

1. MO2 用 SKSE 启动，读档/进到 Riverwood 那面石墙（或 `Test Objects`）。
2. 日志确认：
   - `==== SkyrimNativeLab 0.4.3 ====`
   - `已注册 TESHit / TESObjectLoaded / TESCellAttachDetach 监听`（**没有** TESSpellCast，那是 v0.6）
   - `已接管 '...'，1 个可破坏单元`
3. **近战/箭**打完整模型：应碎裂、显示碎块、按 `[Launch]` 飞出去。
4. **法术**：火球/闪电链命中墙时应该**只碎裂、不额外推飞**（没有 v0.5.0 的 `spell_push`）；
   准星必须对着墙（2.10.1 的老限制回来了）。
5. **碎块物理**：`[复核 0.7s]/[复核 2.5s]` 看 `quality/inWorld/vel`；
   偶尔沉地是 1.5 备份自带的老问题（2.5 节在查的就是它）。
6. 完整模型 decal（2.8）：对**完整模型**喷火焰/冰霜应留痕。
7. 特效：impact/attach 应出现；`bVfxSelfTest=1` 可做诊断，正式测试改回 0。




---

## 7. 重要 API / ID（1.6.1170）

```cpp
RE::BSModelDB::Demand(const char*, NiPointer<NiNode>&, const DBTraits::ArgsType&)
// RELOCATION_ID(74040, 75782)

RE::TESObjectREFR::ApplyArtObject(BGSArtObject*, float, TESObjectREFR*, bool, bool, NiAVObject*, bool)
// RELOCATION_ID(22289, 22769)

RE::TESDataHandler::CreateReferenceAtLocation(...)
// 需要可放置 TESBoundObject；ARTO 不是常规可放置类型

RE::BSTempEffectParticle::Spawn(...)
// 29218/30071；本机旧版返回非空但不渲染，已弃用
```

`BGSArtObject` 在 CommonLibSSE-NG 3.7.0 没有 `CreateInstance`。

---

## 8. 文件地图

```text
src/main.cpp                 SKSE 入口/日志
src/Config.{h,cpp}           INI 读取（已删碰撞层配置）
src/Fracture.{h,cpp}         节点扫描、_i/_f 状态切换、ReleasePiece、碰撞工具
src/FractureSystem.{h,cpp}   按引用管理、命中/连锁、选块、爆炸/风压、Pump、日志诊断
src/FractureGraph.{h,cpp}    JSON 关系图/VFX 配置读取
src/Vfx.{h,cpp}              impact/attach 特效、BSModelDB/ARTO、特效回收
src/Events.{h,cpp}           TESHit / TESObjectLoaded / TESCellAttachDetach / TESSpellCast / NiNodeUpdate / 输入
out/blender_fracture_builder.py   Blender 3.5 生成器
tools/dump_bodies.py         读 NIF 的每个刚体参数（pyNifly pyn 层，纯 Python 可跑）
tools/log_physics.py         汇总日志里的物理探针（v0.3.0 新格式）
tools/nif_collision_dump.py  另一份 NIF 碰撞 dump（需要 Blender addon 路径）
README.md                    项目说明/测试步骤
HANDOVER.md                  本文件
```

当前测试 NIF：

```text
A:\Skyrim Creation Kit Mods\mods\Test Objects\meshes\Test Objects\Test Objects.nif
A:\Skyrim Creation Kit Mods\mods\Test Objects\meshes\Test Objects\Test Objects.json
```

旧版 backup NIF **还在**（2026-11-18 确认）：

```text
A:\Skyrim Creation Kit Mods\mods\Test Objects\meshes\Test Objects\backup\Test Objects.nif
```

17 KB，2x2x2 的 8 块版本，BSXFlags=463、碎块 flags=0、层 4/1 混用（详见 2.5.1），可以直接做新旧 A/B。

工作区 `.tmp` 里还有几个当时的实验副本（不是正式资产）：

```text
.tmp\Test Objects_bsx463.nif
.tmp\Test Objects_colflags0.nif
.tmp\Test Objects_motion1.nif
```

---

## 9. 不要重复的坑

1. **不要再自动生成 BSXFlags / 强制 BSFadeNode。** 用户实测 pyNifly 自动生成的 BSXFlags 数据损坏，导致完全没碰撞。
2. **不要批量 `MoveToWorld`。** 会导致重复 body、卡空中、瞬移。v0.3.0 的 `RepairPiece` 是“单块 + 先摘后挂 + 摘不掉就不挂”，照抄这个顺序；不要退回“直接对所有块 MoveToWorld”。
3. **不要用 `bhkRigidBody::world` 判断。** 看 `body->referencedObject` 的 `hkpRigidBody::world`。
   （`RemoveFromCurrentWorld` 是否生效也必须用内层 `hkpRigidBody::world` 复核，包装字段不可信。）
4. **不要用 INI 二次改碎块碰撞层。** 用户要求保持 NifSkope 里的层；已删除。
5. **不要重新加 `bSwitchCollisionLayer` / `iDynamicCollisionLayer`。**
6. **不要把未释放碎块全部手动注册进 world。** 会造成碎块堆叠/穿透/卡顿。
7. **特效动画不要靠“任务里再排任务”做每帧 tick。** 项目里踩过 SKSE 任务队列爆满。
8. **collisionFilter_flags=0 不是“关闭所有碰撞”**；用户实测同 NIF 多刚体 flags=0 不互撞，但不是无碰撞。不要把它当“无碰撞”开关。
9. **quality 的静态档（INVALID=0 / FIXED=1）不是“不影响碰撞”的装饰字段。** 动态碎块留在静态档时，Havok 会跳过它和地形组成的静态-静态对 → 穿地。
10. **pyNifly 改刚体字段必须 `body.write_properties()` 再 save**，否则写入被静默丢弃；且必须 `from pyn.pynifly import NifFile`（否则 SE 块类型全部未注册）。
11. **`motionSystem=INVALID(0)` 的 `_i` 仍然能被箭命中**（本期实测），不要仅因为这一项就重做 NIF。
12. **不要用 NifSkope 跨 NIF 粘贴 `bhkCompressedMeshShape` / `bhkCompressedMeshShapeData` / `bhkMoppBvTreeShape`。**
    Nifly 能读，但引擎会读歪：运行期场景图里 `_f` 子树直接消失（`Discover` 报"找不到 `_f`"），
    表现为 `_i` 和 `_f` 同时显示（z-fighting）+ 打不碎。正确做法是用 pyNifly 生成（2.8.3）。
13. **不要 `import pyn.blocks.collision`**。`pyn` 的 blocks 之间有循环 import，以它作为第一个入口必然报
    `cannot import name 'bhkShape' from partially initialized module`。入口只能是 `pynifly`
    （见 `_mopp_api()`，2.8.7）。
14. **`BGSExplosion` 的 `force` / `radius` 在 `data` 子结构里**（`explosion->data.force`），
    直接写 `explosion->force` 编译不过（v0.5.0 踩过）。
15. **不要退回"只用瞄准射线选块"**（v0.5.0 的 bug，2.10.1 / 2.11.1）。
    "命中点已经拿到了"不等于"能选中碎块"；必须走 `PickNearestToPoint(冲击点)`。
16. **风压的视线检查不能用"射线命中了就算被挡住"**：未释放碎块和 `_i` 都是 `kNonCollidable`，
    射线会直接穿过它们，那样会永远判定"被挡住"。正确条件是
    "命中点比目标更近 + 不是自己的块"（2.11.4）。
17. **`TESObjectLoadedEvent` 里要排除 Explosion 引用**：它们不是普通引用，
    不能走 `OnReferenceLoaded`，要走 `OnExplosionRef`（2.11.4）。
18. **碎块穿地不是"quality 坏了"**：日志里穿地块的 `quality=DEBRIS(3)`、`inWorld=是`、
    `motion=2` 全都正常，它只是**在地形表面以下**。不要因为穿地就回退 `RepairPiece`。
19. **碎块变成动态之后不要再改它的碰撞状态**（2.12.5）。v0.6.0 的 `WakePieceBody`（fixed→dynamic）
    和"复核不合格再重注册"都会让刚体在模拟中间被重新安放 → 上下瞬移 + 穿模。
    现在只允许写速度 + 只读日志。
20. **不要读 `GetActorRuntimeData().magicCasters[...]`**：v0.6.0 用它做施法轮询，
    冰风暴（持续型法术）直接闪退。施法识别只能靠 `TESSpellCastEvent` + `SpellItem` 的公开虚函数。
21. **龙吼在运行时是 `SpellItem` 而不是 `FormType::Shout`**：判断用
    `GetSpellType() == MagicSystem::SpellType::kVoicePower`（=11）。
    日志里 `FormType=22` 是十进制 22 = 0x16 = Spell，不是 STAT。
22. **`worldBound` 不能当成"节点真实最低点"用**：v0.6.0 用 `min(center.z - radius)` 算墙体底部，
    算出来比实际低 60+ 单位（因为碎块的世界变换/包围球和刚体位置并不总是一致）。
    要用射线测高度，就得换别的锚点（例如先用 `bhkRigidBody::GetPosition`）。

---

## 10. 建议的下一步（2026-11-19 08:30 回滚后）

**当前基线 = v0.4.3（1.5 备份）。先确认它真的恢复了原样，再考虑加功能。**

1. **先验证回滚**（按第 6 节）：
   - 日志第一行 `==== SkyrimNativeLab 0.4.3 ====`；
   - 近战/箭打墙正常碎裂、弹射正常；
   - **碎块不应该再出现"每块都穿模丢碰撞"和"上下瞬移"**（那两个是 v0.6.x 的代码造成的）。
   - 如果 v0.4.3 也开始沉地，先记录 `复核 2.5s` 的 `body z / quality / inWorld`，
     那说明本机环境和以前不同，先别改代码。
2. **如果还想要"法术打碎墙"**，按 1.5 回滚记录里的最小改动顺序重做：
   - 第 1 步只加"选块不依赖准星"（2.11.1 的思路，不动物理）；
   - 第 2 步再加"法术把碎块推出去"（2.9 的 `ForceSource`），**不碰运动类型/quality**；
   - 每步都单独编译、单独进游戏验证，不要一次加两件事。
3. **绝对不要**做的事（都踩过）：
   - 在动态碎块上 `SetMotionType` / `SetPosition` / `RemoveFromCurrentWorld`（2.12.3 / 2.12.5）；
   - 读 `GetActorRuntimeData().magicCasters[...]`（2.12.1，闪退）；
   - 用 `worldBound` 当墙体最低点去测地面（2.12.4，偏低 60+ 单位）。
4. **可用的历史代码**：`_rollback_keep\v0.6.1_20261119_0822\src\`（v0.6.1 全套）、
   `_rollback_keep\HANDOVER_v0.4.3_backup.md`（1.5 备份自带文档）。
   引用这些代码时，务必把 2.12 的教训一起带上。
5. 已知遗留（v0.4.3 也有）：特效/探针挂在 `Pump` 上，玩家完全不动时 Pump 不跑；NPC 施法无特殊处理。





---

## 3. v0.4.4 – v0.4.12 变更记录（2026-11-20 ~ 2026-11-21）

> 这一段是"触发层重做"的完整记录。当前状态与未解决问题以 `HANDOVER.md` 为准。

### 3.1 目标

把"物理破坏的触发"从"玩家准星 + 包围球"改成"真实碰撞点 + 游戏自己的力系统"，
让玩家和 NPC 一视同仁，并让法术按"有没有冲击力"决定是否触发。

### 3.2 逐版做了什么

| 版本 | 内容 | 结果 |
|---|---|---|
| 0.4.4 | 读 `TESHitEvent::cause` 当攻击者；接触点射线（玩家准星/攻击者武器）；`PickNearestToPoint` 选块；`ShowFractured` 后移到算完接触点之后 | NPC 命中能触发了；玩家不再"准星偏一点就选不中" |
| 0.4.5 | 爆炸引用触发（`FormType::Explosion` + `BGSExplosion::data.force`）；无力法术拦截 | **拦截无效**：把 `TESHitEvent::projectile` 当成引用去查，静默失败 |
| 0.4.6 | `source`/`projectile` 改按**表单**解析；三处读 force；`TESSpellCastEvent` 记施法朝向 | 火球脱离准星成功；火舌仍触发（它的投射物 force=5.0） |
| 0.4.7 | 用投射物类型（喷射/锥形/光束）判定持续法术 | 火舌修好，但**龙吼被误判**成持续法术（它的冲击波也是 cone） |
| 0.4.8 | 改用 `EffectSetting::data.castingType == kConcentration` 判定持续施法；`kVoicePower` 走瞬时路径 | 龙吼能触发了（但施法瞬间就碎，违和） |
| 0.4.9 | 冲击波按 `距离 / 3000` 延迟（`_pendingForces`，≤0.6s） | 龙吼手感正确 |
| 0.4.10 | "打已分离碎块"守卫（`NearestPieceIncludingReleased`）+ 分帧释放（120ms） | 守卫偶发生效；**分帧没解决穿地** |
| 0.4.11 | 删除"眼睛→模型中心"兜底；释放前地面探测 + 抬升（`LiftAboveGround`） | 兜底删除有效；**抬升只覆盖 2/16，穿地仍在** |
| 0.4.12 | 显式状态机 `PieceStage`；无接触点即不触发；删 `PickAlongRay` 兜底；`LogGroundProbe` 三处诊断 | **问题一修复**；问题二有实测数据（v0.4.13 结案，见本文件第 4 节 / HANDOVER.md 2.2） |

### 3.3 关键教训（新增）

1. `TESHitEvent::source` / `projectile` 是**表单 ID**，不是引用（`LookupByID<TESObjectREFR>` 会静默失败）。
2. 持续施法要用 `castingType == kConcentration` 判断，**不要**用投射物类型（龙吼也是 cone）。
3. 火舌的投射物 force = 5.0，所以"force > 0 就是有力法术"这个判据不成立。
4. 一切"猜接触点"的兜底都会把"打地上的碎块"映射成"打墙"，必须删干净。
5. 分帧释放、加厚凸包、抬升，都没能解决"碎块动态化后不与地面碰撞"。

### 3.4 问题二的实测数据（2026-11-21，v0.4.12）

16 块释放、4 块在 2.5s 掉到 -23 ~ -26（Havok 单位）。释放时地面探测显示它们**在地面之上**
（距 +2 ~ +22 游戏单位），0.7s 时已在地面以下 28 单位。穿地块与正常块的 `[释放后]` 完全一致
（`quality=DEBRIS(3) layer=1/129 inWorld=是 colFlags=0xa9`）。

首要假设：`RepairPiece` 因为包装字段 `bhkRigidBody::world` 为空，**永远走"原地改 quality"**
而不做 `RemoveFromCurrentWorld → MoveToWorld`，broadphase 里仍是静态档记录。
验证方法见 `HANDOVER.md` 11.1。

### 3.5 没改的东西

`RepairPiece` 的顺序、quality=3、速度写入、`ShowIntact/ShowFractured` 的层与冻结、
`MoveToWorld` 的条件——全部保持 v0.4.3 原样。v0.4.12 只多了一次"切动态前的地面抬升"。

---

## 4. v0.4.13（2026-11-21）：穿地问题结案 —— quality 的档位

### 4.1 结论（先看这个）

**碎块碰撞体的 `quality type` 是穿地的直接原因：**

| quality | 结果 |
|---|---|
| `0 INVALID` / `1 FIXED` | 静态档，和地形（同样是静态档）组成静态-静态对，Havok **整对跳过** → 完全没碰撞 |
| `3 DEBRIS` | 能碰，但属于"廉价碰撞"档，允许穿透固定几何体/地形 → **一部分碎块穿模掉到地下** |
| `4 MOVING` | 正常完整碰撞 → 不穿模 |

### 4.2 怎么查出来的（时间顺序）

1. **先排除了所有"状态字段"**（2026-11-21 上午，v0.4.12 实测）：穿地块与正常块的
   `motion / quality(=DEBRIS) / inWorld / layer=1 / colFlags / nodeDelta` 完全一样；
   而且同一批里 75% 的块最后都正常停在地面上 → 不是"没注册"。
2. **排除 layer**：写了个工具把 `Skyrim.esm` 的 55 条 `COLL` 记录的 `CNAM`（"和谁碰"的表）解出来，
   `L_STATIC(1)` 明确包含 `L_TERRAIN(13)` / `L_GROUND(17)`。层从来不是问题。
3. **找到几何背景**：读 NIF 里每块凸包的顶点（`tools/piece_hull_dump.py`），贴地那排的凸包底面
   全部对齐墙底，而墙底在地形面以下 18~27 游戏单位 → 贴地碎块一出生就有一截埋在地形里。
   （`LiftAboveGround` 只按"刚体中心 +2"抬，抬不动 20~80 的埋深，所以一直无效。）
4. **关键 A/B**：把碎块 NIF 的 `qualityType` 从 `FIXED(1)` 改成 `MOVING(4)`（这次重导也把碎块从
   12 块变成了 11 块），同时 `bRepairPieces=0`（不让插件改 quality）→ 进游戏，`[释放后] quality=MOVING(4)`，
   **11 块全部停住、没有一块在地面以下**。
5. **反过来验证**：`bRepairPieces=0` + NIF 仍写 `FIXED(1)` → 引擎在切动态时把 quality 还原成
   `1`（静态档），**碎块变成动态后一块都撞不到**（这就是"旧路径完全没碰撞"的真相）。
6. **读代码找到覆盖点**：`RepairPiece` 在 `SetMotionType` **之前**读 quality，读到的是冻结态的
   `0`，于是 `if (qualityBefore < 3) SetQualityType(3)` 永远成立 —— NIF 里的 `MOVING(4)`
   在切换后被引擎还原、随即又被它覆盖成 `DEBRIS(3)`。日志里 `quality 0->3` 就是这一步。

### 4.3 一轮走过弯路（记下来，别重复）

- 07:30 / 07:45 两场测试把 `fLaunchMultiplier` 调到了 5~10，碎块以 40~50 Havok 单位/秒飞出去，
  2.5s 时还在 30 米高空（`bodyZ` 四百多），**看起来"没有穿地"其实只是还没落地**。
  用高速弹射去"补手感"会同时毁掉所有穿地判读，必须把倍率保持在 1.0 再测。
- 曾经把 `MoveToWorld`/`RemoveFromCurrentWorld`（"干净重注册"）当作重点怀疑对象。
  实际上这些子刚体的 `bhkWorldObject::world` 一直是空，那两条路径**从 v0.3.0 起就没执行过**，
  所以它们既不是原因、也从来没有起过作用 —— 现已整段删除。

### 4.4 v0.4.13 改了什么

```text
1. 删 FractureSite::RepairPiece()、Settings::repairPieces、INI 的 bRepairPieces
   （连带 RemoveFromCurrentWorld / MoveToWorld 那套死代码）。
2. ReleasePiece 只剩一条路径：SetMotionType(kDynamic) → 之后读 quality →
   只有还在静态档(0/1/2)才兜底写 MOVING(4) 并打 warn。
3. TickProbes 的 0.7s "再重注册一次"改成只告警，不改物理状态。
4. 版本号 0.4.13（CMakeLists + main.cpp）；README 配置表同步。
5. Blender 脚本删掉"碎块凸包加厚"补丁（piece_hull_inflate / MOD_OT_inflate_piece_hulls / 面板 4c），
   回到 v3.15 纯版，hash 1096CFB9。
```

### 4.5 顺带发现 / 遗留

- MOVING 档下碎块不再"飞出来"：它们被还没释放的 fixed 邻居夹在墙里，10 m/s 的冲量被吸收。
  **旧的弹射手感其实是 DEBRIS 允许穿透带来的副作用。** 方案见 `HANDOVER.md` 2.4 / 11.2。
- 重新导出的石墙 NIF 只有 11 块（原来 12 块），JSON 里还有 f_12。
- `LiftAboveGround` 仍在跑，按刚体中心抬、射线会打到别的东西（实测抬过 69 单位），建议删或重写。


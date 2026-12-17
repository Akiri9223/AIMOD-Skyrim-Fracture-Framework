# SkyrimNativeLab — 可破坏 NIF（完整模型 / 碎块）运行时切换插件

一个 SKSE 插件（C++ / CommonLibSSE-NG），让「一份 NIF 里同时包含完整模型和碎块模型」的物件
在游戏里表现为：**平时是完整模型，被攻击后变成一堆有动态物理的碎块**。

不需要 Papyrus 脚本、不需要 esp 记录特殊数据，纯粹按节点名识别。

* 游戏版本：Skyrim SE/AE **1.6.1170**（`COMPATIBLE_RUNTIMES "1.6.1170.0"`）
* 依赖：SKSE64 2.2.6+、Address Library for SKSE Plugins
* 编译产物：`SkyrimNativeLab.dll`
* **当前版本：v0.4.3**（Blender 脚本 v3.15）。交接文档、已知问题、硬规则和下一步见
  [`HANDOVER.md`](HANDOVER.md)；v0.5.0–v0.6.1 的试验记录（已回滚）见 [`HANDOVER_history.md`](HANDOVER_history.md)。

---

## 1. 它做什么

NIF 里用节点名区分两种状态：

| 节点 | 含义 |
| --- | --- |
| `<模型名>_i` | 完整模型（intact） |
| `<模型名>_f` | 碎块组（fracture），下面挂若干个 NiNode，每个 NiNode 是一块碎块 |

运行流程：

1. **模型载入时**（`TESObjectLoaded` / `NiNodeUpdate` 事件）
   * 找到所有 `_i` / `_f` 配对；
   * 显示 `_i` 整棵子树；
   * 隐藏 `_f` 整棵子树（视觉）；
   * 把 `_f` 下每块碎块的碰撞体移到 `kNonCollidable` 层并冻结成 `kFixed`，
     既不会掉下去，也不会让玩家/箭矢撞到看不见的东西。
2. **完整模型被命中时**（`TESHit` 事件：近战、箭矢、法术）
   * 隐藏 `_i`（视觉 + 碰撞）；
   * 显示 `_f`；
   * 每块碎块的碰撞体切到 `kDynamic` 并激活 → 受重力掉落、翻滚、互相碰撞。
3. **可选**：`fResetDelaySeconds` 秒后自动复原（测试时很好用）。

所有对引擎的改动都走 CommonLibSSE-NG 已有的封装，没有硬编码地址：

| 用途 | API |
| --- | --- |
| 显隐 | `RE::NiAVObject::SetAppCulled` / `GetAppCulled` |
| 碰撞层 | `RE::NiAVObject::SetCollisionLayer` / `GetCollisionLayer` |
| 刚体动态化 | `RE::NiAVObject::SetMotionType(hkpMotion::MotionType::kDynamic, …)` |
| 命中 | `RE::TESHitEvent` sink |
| 加载 | `RE::TESObjectLoadedEvent` sink + `SKSE::NiNodeUpdateEvent` sink |

---

## 2. 编译

已经配好的工具链（本机）：MSVC 14.51、CMake 4.5、vcpkg 在 `A:\Skyrim Modding\SkyrimDev\vcpkg`。

```powershell
cmake -S . -B build2 -G "Visual Studio 18 2026" -A x64 `
  -DCMAKE_TOOLCHAIN_FILE="A:/Skyrim Modding/SkyrimDev/vcpkg/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows `
  -DVCPKG_MANIFEST_INSTALL=OFF `
  -DVCPKG_INSTALLED_DIR="<本目录>/vcpkg_installed" `
  -DCMAKE_PREFIX_PATH="<本目录>/vcpkg_installed/x64-windows"

cmake --build build2 --config Release
```

产物在 `build2\Release\SkyrimNativeLab.dll`。

> 依赖已经装在 `vcpkg_installed/`（`commonlibsse-ng-ae` 3.7.0、fmt、spdlog）。
> 需要重新解析依赖时去掉 `-DVCPKG_MANIFEST_INSTALL=OFF`，让 vcpkg 按 `vcpkg.json` 安装。

## 3. 安装

把下面两个文件放进任意 mod 的对应位置（本机已放在 `A:\Skyrim Mods\mods\test plugin`）：

```
skse\plugins\SkyrimNativeLab.dll
skse\plugins\SkyrimNativeLab.ini
```

`fmt.dll` / `spdlog.dll` 由 CommonLibSSE-NG 以动态库方式依赖，游戏根目录已经有这两个文件；
换机器时把它们一起放到游戏根目录即可。

## 4. 配置文件

`Data\SKSE\Plugins\SkyrimNativeLab.ini`：

```ini
[General]
intactSuffix=_i            ; 完整模型节点后缀
fractureSuffix=_f          ; 碎块组节点后缀
bLogSceneGraph=0           ; 1 = 每次接管模型时把节点统计写进日志
bFractureOnHit=1           ; 1 = 命中即碎
fResetDelaySeconds=0       ; >0 = 碎裂后多少秒复原（测试用 5）

[Physics]
bSetSyncFlag=0             ; 1 = 给碎块碰撞对象加 kActive|kSyncOnUpdate（诊断用）
bManualSync=0              ; 1 = 插件自己把刚体位姿抄到碎块节点上（只同步平移）
bPhysicsProbe=1            ; 1 = 打印碎块释放前/后与 0.7s/2.5s 的物理状态
bFreezeIntact=1            ; 1 = 加载时把完整模型 _i 冻结成 kFixed；0 = 按 NIF 里的运动系统
```

插件按顺序找配置：游戏根目录 `Data\SKSE\Plugins\`、当前目录 `Data\SKSE\Plugins\`、
当前目录 `SKSE\Plugins\`、当前目录。找不到就用默认值（日志里会写一条 warn）。

## 4.1 特效（impact / attach）

碎块 JSON 里可以给每块配置命中特效和附着特效：

```json
"impact_vfx": [
  { "model": "magic\\fireballexp01.nif", "lifetime": 1.0, "scale": 1.0, "follow": false }
],
"attach_vfx": [
  { "model": "Magic\\Fireball01HandEffects.nif", "lifetime": 3.0, "scale": 1.0, "follow": true }
]
```

* `model`：`Data\meshes\` 下的相对路径，写成 `magic\fireballexp01.nif`、
  `meshes\magic\fireballexp01.nif`、`Data\meshes\magic\fireballexp01.nif` 都可以；
  正反斜杠会自动归一化。模型可以在原版/模组 BSA 里，也可以是散装 NIF。
* `follow=false`：特效固定在世界坐标（挂在 cell 的 3D 根节点上），不跟碎块走；
  `impact_vfx` 通常用这个。
* `follow=true`：特效挂到该碎块节点上，碎块被 Havok 带走时特效跟着走；
  `attach_vfx` 通常用这个。
* `lifetime`：秒，`scale`：整体缩放。NIF 特效到点后会从场景图里摘掉。

实现路线（为什么不是 `BSTempEffectParticle`）：

| 方案 | 结论 |
| --- | --- |
| `BSTempEffectParticle::Spawn`（29218 / 30071） | 1.6.1170 上返回非空但不渲染，已弃用 |
| `BGSArtObject` + `TESDataHandler::CreateReferenceAtLocation` | 本版 CommonLibSSE-NG 的 `BGSArtObject` 没有 `CreateInstance`；`CreateReferenceAtLocation` 需要“可放置的 `TESBoundObject`”，无法把任意 NIF 路径变成 form；只适合已有 ARTO 记录 |
| `TESObjectREFR::ApplyArtObject` | 引擎原生、跟随/生命周期最稳，但只能用于 Data 里**已存在**的同模型 ARTO；本插件在 `follow=true` 且能匹配到 ARTO 时优先用它 |
| `BSModelDB::Demand` + 场景图挂载 | 本插件的主路线。`Demand` 是引擎内部的 NiStream 加载器，负责 BSA/散装文件、shader 后处理；拿到 `NiNode` 后 `AttachChild` 到 cell3D（固定）或碎块节点（跟随） |

> 原版 ARTO 只有 200 多个，`magic\fireballexp01.nif` 这类特效模型通常没有对应 ARTO，
> 所以实际测试主要走 `BSModelDB` 路线；日志里会写 `VFX[NIF]` 或 `VFX[ARTO]` 便于区分。
> `ApplyArtObject` 没有缩放参数，所以 `follow=true` 且 `scale != 1` 时也会自动改走 NIF 路线。

v0.4.18 起（特效层，物理未动）：

* `releaseOrder`（这一击要释放的块）只收"当前 Attached 且没释放过"的块：
  JSON 支撑链是静态的，上一击已经分离的块仍然会满足"支撑者都没了"，必须查
  `PieceStageOf`/`IsReleased` 才会把它排除；否则特效会在已经躺在地上的旧碎块身上生成。
* `attach_vfx` / `impact_vfx` 的生成点不再用碎块中心，而是碎块中心 + 朝外方向 ×
  (`min(包围球半径×0.6, 32)` + `fVfxSpawnMargin`)；朝外方向优先用命中面法线。
  **不要**用 `bhkRigidBody::GetAabbWorldspace()`：它返回旋转后的世界 AABB，比碎块本身大 1.5~2 倍，
  会把特效推到 80+ 游戏单位外（看起来像落在之前掉下来的碎块上）。
* `impact_vfx` 会对这一击真正释放的**每一块**（含连锁块）生成；被击中的那块用命中点
  沿法线外移 `max(12, margin*2)`。
* `follow=false` 的特效挂到**引用根节点**（`a_ref->Get3D()`）而不是 `cell3D`：
  Skyrim 逐个引用更新 3D，挂 cell3D 的对象不会被每帧 Update，序列会停在第一帧。
* 淡出/收尾由**引擎每帧 tick** 驱动：给特效根节点和每个粒子系统节点各挂一个自定义
  `NiTimeController`，追加在控制器链末尾，引擎每帧更新完动画/粒子后回调。
  **不要**在 `Pump`（输入事件）里写材质/粒子值——会被随后的引擎更新覆盖
  （v0.4.15~v0.4.17 的淡出就是死在这里）。`bVfxTickFade=0` 可退回"到寿命直接回收"的旧行为。
* **v0.4.20 起，到寿命不再是"整体删除"**：JSON 的 `lifetime` 只表示"停止发射"。
  到点后停掉粒子发射器（含 `NiPSysEmitterCtlr`），已经存在的粒子按自己的 lifespan 自然死亡，
  引擎把所有粒子都移除后才回收节点（每帧数 `NiPSysData::numVertices`）。
  所以 JSON 写 5 秒 = 5 秒后不再冒新烟、旧烟自然散掉；实际总时长会略超 5 秒。
  网格（`BSTriShape`）没有自然死亡，仍用 `fVfxFadeSeconds` 的 alpha 淡出。
  `bVfxNaturalDrain=0` 退回 v0.4.19 的整体淡出；`fVfxDrainMaxSeconds` 是自然消散上限，
  超过它还有粒子活着就改用淡出收尾。
* **v0.4.21 起 impact VFX 也吃 JSON 的 `lifetime`**：
  `impact_vfx[].lifetime > 0` = 到点停发射（之后走上面的自然消散）；
  `<= 0` 或没写 = 由 NIF 自己的序列时长 / 3s 兜底决定（旧行为）。
  以前 impact 的 lifetime 被代码强制成 -1，所以 NIF 里设"无限发射"也会在 3 秒被停。
  Blender 面板新增“impact 持续时间”，写入 `fracture_impact_dur` → JSON `lifetime`。
* **v0.4.22 起有“完全无偏移”开关**：INI `bVfxSpawnAtCenter=1` 时特效直接生成在
  `worldBound.center`（attach、impact 命中块、连锁块全部生效），不再加
  `min(半径×0.6, 32)` + `fVfxSpawnMargin`，impact 命中块也不再沿法线外移 12。
  默认 `0` 是旧行为。注意碎块中心在石头内部，打开后特效很可能被石头挡住看不见；
  `fVfxSpawnMargin=0` **不等于**中心（基础偏移仍在）。
* **v0.4.23 修复 attach VFX 挡住选块**：attach VFX 是碎块节点的子节点，粒子扩散会把父节点
  `worldBound` 撑大；选块按“包围球表面距离”算，被撑大的块会一直“最近”，于是其他静态碎块
  全被判定成“打中已分离块”而不再碎裂。现在扫描时记一份干净包围球
  （`PieceState::cleanBoundLocalCenter/cleanBoundRadius`），`PickNearestToPoint`、
  `NearestPieceIncludingReleased`、`PickAlongRay`、`ReleaseAlongRay` 全部用它，
  不再读会变的 live `node->worldBound`。
* **v0.4.24：NIF 运动系统不是 1/2/3 的碎块永久静止。** JSON 每块可写 `"motion_system": N`
  （Blender v3.17 写入）：1/2/3（DYNAMIC/SPHERE/BOX）可释放；4/5/6/7 锁定，插件不释放它、
  不参与支撑链/悬空检测，打中它也不触发。Blender 会把这些块从
  `neighbors / supported_by / supports` 全部移除。插件不读 NIF，只认 JSON；
  在 Blender 面板改了 Motion System 要重新导出 NIF + JSON。
* **v0.4.25 锁定块看门狗（诊断）**：每 0.5s 检查所有 `motion_system` 非 1/2/3 的碎块，
  一旦它的刚体变成动态、或位置位移超过 0.5 Havok（≈35 游戏单位），就 warn
  `⚠ 锁定碎块 'X' 动了！…`；`ShowIntact/ShowFractured` 冻结失败也会 warn。
  用来确认“锁定块到底有没有被别的路径切动态”。
* **v0.4.26 读档/重进 cell 重置**：游戏存档会连碎块的节点/刚体位移一起存；`ShowIntact`
  现在会从 **NIF 模板**取原始 `local`，把 `_i`/`_f`/每块碎块和刚体拉回原位并重算包围球，
  避免“读档后墙位移错乱 / 表面完整一打就一地歪碎块”。3D 根节点和引用 `data` 位置不一致时
  也会按 `data` 重置。
  **实测：读档位移已修；但“传送走再回来打第二次”仍会碎裂位移怪，首要嫌疑是
  `LiftAboveGround`（会把刚体抬高 26~89、节点不跟），下一轮先关它。**
* 挂载前后会清理/校验 `NiAVObject::parent`：`BSModelDB` 返回缓存实例、`Clone()` 出来的节点
  可能带旧父节点，不清理会让特效跟着上一个碎块跑。
* 插件**不再**手工推进 `NiControllerManager`/`NiParticleSystem`（会和引擎的场景图时间打架）。
* `BSTempEffectParticle::Spawn` 仍是实验性开关 `bVfxUseTempEffect`（默认 0）：本机实测
  它返回对象但 `particleObject` 为空，所以只用于对照测试。

## 4.2 初始弹射（碎块从静态变动态时）

碎块被击中、由 `kFixed` 切成 `kDynamic` 的那一瞬间，可以按这一击的方向给一个初速度。
**力度按碎块写在 JSON 里**，方向由插件从这一击算出来，已经动态的碎块再被打不受影响。

```json
{
  "site": "StoneWall",
  "launch_default": 400,
  "fragments": [
    { "id": "StoneWall_f_01", "launch": 320 },
    { "id": "StoneWall_f_02", "launch": { "speed": 380, "up": 0.25, "spread": 8, "spin": 40 } }
  ]
}
```

* `launch` 可以只写数字（力度），也可以写对象。
* `speed`：游戏单位/秒（70 ≈ 1 米/秒）；0 或没写 = 不弹射。
* `up`：额外上抬比例；`spread`：随机锥角（度）；`spin`：随机自旋上限（度/秒）。
* 优先级：`fragment.launch` > `site.launch_default` > INI `fLaunchDefaultSpeed`。
  想整体试力度时把 `bOverrideLaunchSpeed=1`（忽略 JSON 力度，保留 up/spread/spin）。
* 力度方向 = 攻击方向 + 命中面法线（`fLaunchNormalBias` 控制比例）。只按攻击方向时，
  贴着墙砍容易把碎块顶进墙体里，看起来像"没受力"。

### 4.3 完整模型（_i）能不能动态

- 脚本里 `_i` 的 Motion System 按面板值导出；`quality` 跟随它（FIXED→`MO_QUAL_FIXED`，
  动态→面板的 quality，默认 `DEBRIS`）。
- 插件默认 `bFreezeIntact=1`，载入时把 `_i` 切成 `kFixed`。要让 NIF 的动态生效就设
  `bFreezeIntact=0`（会让完整模型自己掉落并拖动整份引用，慎用）；碎裂隐藏后仍会冻结。
* 力度方向来源（INI `iLaunchDirectionMode`）：0=自动（箭矢/法术用飞行方向；近战优先用武器
  挥动方向，其次命中点、瞄准），也可以强制只用其中一种。挥动方向来自玩家骨骼武器节点的
  位置采样，所以横向挥砍时碎块会朝挥砍方向飞。
* 连锁/悬空释放的块只拿 `fChainLaunchFactor`（默认 0.35）比例的力度。

批量写入/查看：

```powershell
python tools/set_launch_values.py <json> --default 400 --base 450 --by-size --up 0.25 --spread 8 --spin 40
python tools/set_launch_values.py <json> --show
```

Blender 面板里也能批量设置：`初始弹射（碎块由静态变动态时）` 框里把「弹射力度（默认）」填好，
然后点「选中碎块 / 整组 / 全部」三个按钮之一。勾「按体积分档」会按体积自动缩放（大块慢、
小块快，0.55x~1.6x）；勾「同时写 up/spread/spin」会把上抬/锥角/自旋也写进每块的自定义属性。
`清除选中碎块的弹射` 会删掉 `fracture_launch*` 这些自定义属性。

---

## 5. NIF 制作规范

用 `test objects.nif`（`A:\Skyrim Mods\mods\Test Objects\meshes\Test Objects\`）实测的结构：

```
DestructionRoot                (BSFadeNode)          <- 根，BSXFlags 打开碰撞相关位
├── Cube_f                     (NiNode)              <- 碎块组，本身不需要碰撞
│   ├── Cube_f_01              (NiNode + bhkCollisionObject) -> Cube_f_01_Mesh (BSTriShape)
│   ├── Cube_f_02              (NiNode + bhkCollisionObject) -> Cube_f_02_Mesh
│   ├── ...
│   └── Cube_f_08              (NiNode + bhkCollisionObject) -> Cube_f_08_Mesh
└── Cube_i                     (NiNode + bhkCollisionObject) -> Cube_i_Mesh
```

要点：

1. **命名**：`<模型名>_i` 与 `<模型名>_f` 必须是同一父节点下的兄弟（插件也会回退到全树按名字查找），
   模型名两处必须完全一致，包括大小写。2. **每块碎块各自带一个 `bhkCollisionObject`**（`bhkRigidBody` + 凸包/盒体形状）。
   插件是「切换已有刚体的状态」，不会凭空创建碰撞体；没有碰撞的碎块只能做视觉切换，
   日志会给出提示。
3. 碎块的刚体在 NIF 里写成 `Mass > 0`（示例里是 5.0），这样切成 `kDynamic` 后有正常的质量与惯性。
4. `Cube_f` 这种分组节点不要挂碰撞，碰撞挂在真正的碎块 NiNode 上。
5. 完整模型 `Cube_i` 也要有自己的碰撞体，否则碎裂后原地会留下一个"看不见但能挡路"的洞
   （插件会尝试把它的层切到 `kNonCollidable`，但没有碰撞体就无从切换）。

---

## 5.1 Blender 面板（v3.8）

**刚体参数是按物体存的**：选中哪个碰撞体，面板显示的就是它自己的值。

| 操作 | 说明 |
| --- | --- |
| 选中 `bhkConvexVerticesShape_…` / 它的父空物体 / 整个 `_f` 组 | 面板出现"刚体参数（NifSkope bhkRigidBody）"，显示该碰撞体的值 |
| 改完点 `应用到选中的碰撞体` | 把**当前面板这份值**复制给所有选中的碰撞体，并逐块写回 Blender 刚体 + pyNifly 字段。选中整组会自动展开成组里全部碎块 |
| `复制到整组` / `复制到全部` | 把当前选中的这份参数抄给同组 / 全部碰撞体，并一起应用 |
| `设为新建碰撞体的默认值` | 以后 `1./2. 生成模块` 新建的碰撞体用这套值 |

`3. 导出 NIF` 前会自动把每个碰撞体自己的参数同步进 Blender 刚体 / pyNifly 字段
（忘了点"应用"也不会丢）。

基础物理（质量/摩擦/弹性/阻尼/凸包半径）和 NifSkope 的 Motion System、Quality、Layer、
Body Flags、惯性矩阵、碰撞对象 Flags 都在同一个框里，一次应用全部写。
注意两个 "flags" 不是同一件事：

- `Flags(Filter)`：刚体里的 `collisionFilter_flags`；`_i` 的对应值在"完整模型（_i）碰撞体"框里；
- `碰撞对象 Flags`：`bhkCollisionObject.flags`（NifSkope 里的 ACTIVE / SYNC_ON_UPDATE 那一栏），
  现在整块（含 `_i`）都按同一套勾选写入，取消"保持原样"后勾 ACTIVE 会对 `_i` 也生效。

## 6. 日志与排错

日志：`Documents\My Games\Skyrim Special Edition\SKSE\SkyrimNativeLab.log`

正常接管一个模型时：

```
[NiNodeUpdate]: 已接管 'DestructionRoot ... [000XXXXX]'，1 个可破坏单元
可破坏单元 'Cube'：完整模型节点 'Cube_i'（碰撞 有），碎块组 'Cube_f'（8 块，其中 8 块带碰撞）
'TESHit': '...' 被攻击击碎：1 个单元 / 8 块动态碎块
```

常见情况：

| 日志 | 原因 |
| --- | --- |
| `没有 _i/_f 配对` | 命名不对，或 `_f` 不是 `_i` 的兄弟/同树节点 |
| `找不到对应的 'X_f'` | `_i` 存在但 `_f` 名字对不上 |
| `碎块 ... 0 块带碰撞` | 碎块 NiNode 上没挂 bhkCollisionObject，只会视觉消失，不会掉 |
| 完全看不到任何接管日志 | 该引用还没载入，或插件没被 SKSE 载入（先看日志文件有没有版本头） |

把 `bLogSceneGraph=1` 打开可以看到每个单元扫到多少节点，方便确认 NIF 结构。

---

## 7. 游戏内测试步骤

1. MO2 用 SKSE 启动游戏（Profile `Default` 里 `test plugin`、`Test Objects`、`Address Library All in One` 都已启用）。
2. 读档或新开游戏，进到放着 `Test Objects` 物件的地方（`Test Objects.esp` 里已有放置好的引用）。
3. 看日志 `Documents\My Games\Skyrim Special Edition\SKSE\SkyrimNativeLab.log`：

   ```
   [info] ==== SkyrimNativeLab 0.2.0 ====
   [info] 游戏版本 1.6.1170
   [info] Config: 已读取 ...\SkyrimNativeLab.ini (intact='_i' fracture='_f' ...)
   [info] 已注册 TESHit / TESObjectLoaded 监听
   [info] 已注册 NiNodeUpdate 监听
   [info] NiNodeUpdate: 已接管 'DestructionRoot [000XXXXX] @...'，1 个可破坏单元
   [info] 可破坏单元 'Cube'：完整模型节点 'Cube_i'（碰撞 有），碎块组 'Cube_f'（8 块，其中 8 块带碰撞）
   ```

4. 此时场景里只应该看到完整的立方体，碎块不可见、也撞不到。
5. 用武器 / 弓 / 法术打它一下：

   ```
   [info] 'TESHit': '...' 被攻击击碎：1 个单元 / 8 块动态碎块
   ```

   立方体消失，8 块碎块出现并掉落、翻滚。
6. 想反复测试就把 `fResetDelaySeconds=5`，5 秒后恢复成完整模型（碎块位置不会回到原位）。

### 7.1 特效测试

1. 第一次测试保持 `bEnableVfx=1`、`bVfxSelfTest=1`、`bVerboseLog=1`。
2. 用武器打一下立方体。自检会在命中碎块的 +X 方向 0 / 128 / 256 处、抬高 64 处
   各生成一个 6 秒特效（第三个是 3 倍大小），并额外给命中碎块挂一个 `follow=true` 的特效。
3. 日志里应能看到（本机日志实际在 `B:\My documents\My Games\Skyrim.INI\SKSE\SkyrimNativeLab.log`）：

   ```
   [info] VFX: 已索引 ... 个带模型的 BGSArtObject
   [debug] VFX[NIF]: 模型 'magic\fireballexp01.nif' 由 BSModelDB 加载为 'meshes\magic\fireballexp01.nif'（或 'magic\fireballexp01.nif'，取决于前缀）
   [debug] VFX: 父节点 '...' world=(...) scale=1.00，目标世界=(...)
   [debug] VFX[NIF]: 'FireBallExp01' 挂到 cell3D '...'，world=(...) scale=1.00
   ```

4. 画面上：命中点有一个火球爆炸，右侧三个偏移位置也有爆炸；跟随那个应该贴在碎块上一起掉落。
5. 6 秒后日志出现 `VFX: 回收 ...`。回收发生在 `Pump` 里（输入事件驱动 + 200ms 节流），
   所以最多会比 6 秒晚一点；如果玩家完全不动，可能要等下一次输入/事件。
6. 自检通过后把 `bVfxSelfTest=0`，避免每次进游戏第一次命中都多生成 4 个特效。

如果日志里出现：

```
VFX[NIF]: 模型 'magic\fireballexp01.nif' 加载失败（Data\meshes 下不存在，或 NIF 无法解析）
```

先看它上面的 `VFX: BSModelDB '...' 未加载（error=N）`：`error=1` 是路径不存在，
`error=4` 是类型不支持。把这两行和 `VFX:` 附近日志一起发回来即可定位是路径前缀、
BSA 挂载，还是 NIF 本身的问题。

如果第 3 步没有任何"已接管"日志，把 `bLogSceneGraph=1` 再试一次，日志会显示每个模型扫到多少节点；
仍然没有的话说明该引用的 3D 载入事件没触发或命名不匹配。

## 8. 已知限制与风险点

* **命中事件**：用的是 SKSE 的 `TESHit`（Papyrus `OnHit` 的底层事件）。绝大多数近战/箭矢/法术命中都会走这里；
  如果你的物件是被"范围伤害"或非标准方式击中而没反应，需要在插件里改写触发条件（例如监听 `bhkCollisionEvent`）。
* 碎裂是单向的：默认不会复原（`fResetDelaySeconds` 可开启自动复原）。
  复原时碎块会被重新冻结并恢复到原始碰撞层，但已经散开的碎块不会回到原位
  （位置由 Havok 接管，NIF 里的原始变换不会回写）。
* 碎块的物理由引擎模拟，若 NIF 里原本 `motionSystem` 就是 `kFixed` 且 `Mass=0`，
  切成 `kDynamic` 后表现为"推不动"，需要在 NIF 里给质量。
* 更换模型后需要让该引用重新载入 3D（进出 Cell 或重新读档），旧状态不会热更新。
* **特效**：`follow=true` 挂到碎块节点，`follow=false` 挂到 cell 的 3D 根节点；
  如果某个外部格子没有 `cell3D`，会退回到参考物根节点（日志会注明）。
  ARTO 路线只对 Data 里已有同模型 ARTO 的路径生效；其余走 `BSModelDB` + 场景图挂载。
  特效 NIF 建议用纯粒子/临时特效，不要把带碰撞的完整物件当特效加载。
* 引擎调用都包了 try/catch：万一某个 Address Library ID 在你的版本库里缺失，日志会写
  `引擎调用 'NiAVObject::SetMotionType' 失败: ...`，而不是直接崩游戏。

## 9. 目录结构

```
CMakeLists.txt              CMake + CommonLibSSE-NG 的 add_commonlibsse_plugin
vcpkg.json                  依赖：commonlibsse-ng-ae
SkyrimNativeLab.ini         默认配置，随 DLL 一起发布
src/PCH.h                   预编译头
src/Config.{h,cpp}          INI 读取
src/Fracture.{h,cpp}        节点扫描 + 单个可破坏单元的状态切换
src/FractureSystem.{h,cpp}  按引用管理状态、命中/复原、延时任务
src/Vfx.{h,cpp}             impact / attach 特效：BSModelDB 加载 + 场景图挂载 / ARTO 原生特效
src/Events.{h,cpp}          TESHit / TESObjectLoaded / NiNodeUpdate 监听
src/main.cpp                SKSE 插件入口
tools/nifly_dump.py         用 pyNifly 的 ctypes 绑定打印 NIF 场景图与碰撞结构
tools/nif_inspect.py        纯 Python 的 NIF 头部/块表探测（实验性）
tools/nif_scan.py           用块大小自校验定位块表（实验性）
```

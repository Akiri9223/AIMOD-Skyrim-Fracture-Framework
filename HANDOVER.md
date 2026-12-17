# FractureFramework 交接文档

> **当前代码 = v0.4.51，已编译并部署，已实测通过（2026-11-22 17:14 用户确认）。**
> **v0.4.36 起 mod 改名为 `FractureFramework`**（DLL / INI / 日志，见 2.19）。
> 之前的版本都叫 `SkyrimNativeLab`，历史快照里的文件名保持原样。
>
> **最新一条线（v0.4.38 → v0.4.51）都是围绕"一个 NIF 里除了 `_i`/`_f` 还有普通模型
> （`otherparts`）"修的，结论见 2.22，一句话版：**
>
> - **引擎**会在读档后把 NIF 里的静态刚体**激活成动态**（不是 mod 干的）；
> - 插件原来只冻结 `_i` / 碎块，`otherparts` 的刚体没人管 → 它掉走、滚到旁边；
> - 现在：`ShowIntact` + 每 500ms 定时 `Pump` 里做"兄弟节点体检"（重算 world/bound、
>   把**三角网**刚体按模板拉回原位并冻结），**凸包类动态装饰和 KEYFRAMED 动画体不碰**；
> - "必须走近才修复"的**真正原因**是**发现范围**：引用在相邻 cell 里、
>   肉眼可见但 `ForEachReference`/`ForEachReferenceInRange` 都枚举不到，
>   直到玩家走进那个 cell。现在改为遍历**整个已加载的 cell 网格**（`TES::gridCells`）。
>
> **v0.4.30–v0.4.36 这一串都是围绕"读档 / 传送回来之后的状态"修的，逐条见：**
>
> | 版本 | 修的问题 | 小节 |
> |---|---|---|
> | v0.4.30 | 传送回来后每一下都选中角落的 f_01 → 选块中心改用**刚体位姿**（`worldBound.center` 是垃圾） | 2.14 |
> | v0.4.31 | 读档前清空运行时状态；`BreakAlongForce` 不再解引用可能悬空的 map key | 2.15 |
> | v0.4.32 | 引用离开 cell（`attached=false`）时丢弃入口，避免保活旧 3D/Havok | 2.15 |
> | v0.4.33 | 碎块态存档/进出邻近 cell 后"完整模型消失、一打就没" → 可见性以 **NIF 模板**为准 + 自愈；`bForceIntactOnLoad` | 2.16 |
> | v0.4.34 | 视觉恢复但**没有碰撞** → 碰撞层同样以 NIF 模板为准 + 自愈 | 2.17 |
> | v0.4.35 | 闸门距离改成 INI 键 `fStuckPieceOverrideDistance` | 2.18 |
> | v0.4.36 | 改名 `FractureFramework`；INI 找不到新名字时回退旧名字 | 2.19 |
>
> **v0.4.38–v0.4.51 这一串（同一个问题，7 次修正才收敛）：**
>
> | 版本 | 做了什么 | 小节 |
> |---|---|---|
> | v0.4.38 | 加"引用根的直接子节点"诊断（先证明插件不可能 cull 掉兄弟节点） | 2.22 |
> | v0.4.39 | 修诊断取根（FormID→`Get3D()`）；补"读档后 +2s/+6s 强制完整" | 2.22 |
> | v0.4.41 | 怀疑 bound → 无条件重算兄弟节点包围球（不够） | 2.22 |
> | v0.4.42 | 发现子网格 world 没按 parent 更新 → 递归修子树 world/bound | 2.22 |
> | v0.4.43 | **真正主因**：兄弟节点刚体没人冻结 → 被引擎激活成动态掉走 → 拉回+冻结 | 2.22 |
> | v0.4.44 | 收窄规则：只冻结**三角网**刚体（凸包动态装饰不误伤） | 2.22 |
> | v0.4.45 | 删掉会撤销玩家破坏的定时补做 → 改周期"兄弟节点体检" | 2.22 |
> | v0.4.46–49 | 清扫从输入驱动 → 500ms 定时投递 → 跑完整 `Pump` | 2.22 |
> | v0.4.47 | 修"子节点世界矩阵未更新"的误判刷屏 | 2.22 |
> | v0.4.48 | 钉回条件从"当前动态"改成"已偏离模板"（修"靠近才修"的一半） | 2.22 |
> | v0.4.50 | 读档后对整个 cell 全量扫描（不够：跨 cell） | 2.22 |
> | v0.4.51 | **发现范围**：遍历整个已加载的 `TES::gridCells`（25 个 cell）→ 实测通过 | 2.22 |
>
> 这一串的共同根因：**`Discover` 跑在"已经处于碎块态"的实例上时，会把实例当前状态
> 当成"出厂状态"快照下来**（可见性、碰撞层）。现在这三样（local / 可见性 / 碰撞层）
> 一律以 `BSModelDB::Demand` 拿到的 **NIF 模板**为准。
>
> **问题 1 已在 v0.4.17 修复并实测通过**（`releaseOrder` 混进已分离碎块，见 2.6 #2）。
>
> **问题 2（到点突然整体消失）→ v0.4.20 已实现"停发射 + 粒子自然死亡"，attach 过渡已实测通过。**
> 到寿命时只停发射器（含 `NiPSysEmitterCtlr`），已有粒子按自己的 lifespan 死完才回收；
> 网格仍走 `fVfxFadeSeconds` 的 alpha 淡出；详见 4.9。
>
> **v0.4.21：impact VFX 也支持 JSON 的 `lifetime`。**
> - 以前 `FractureSystem` 把 impact 的 lifetime **强制成 -1**，所以 NIF 里设成"无限发射"也会在
>   3 秒（无序列）或序列时长处被停掉，JSON 写了也没用。
> - 现在（`VfxSpec::hasLifetime`）：
>   - `lifetime > 0` → 到点停发射，剩下的粒子自然死亡（**完全复用 v0.4.20 的收尾**，没有第二套逻辑）；
>   - `lifetime <= 0` 或 JSON 里没写 → 仍由 NIF 决定（旧行为，向后兼容）。
> - **没写 lifetime 时不会拿默认 1.0 当"1 秒"**：impact 会回退成 -1，attach 保持原样。
> - Blender 脚本 **v3.16**：面板新增"impact 持续时间"（写入 `fracture_impact_dur` → JSON `lifetime`）；
>   规则文本新格式 `impact 名字 时长 缩放 = 碎块`，只写一个数字仍是旧的"缩放"格式。
>
> **v0.4.22：新增 `bVfxSpawnAtCenter`（默认 0）。**
> - `1` = 特效直接生成在碎块中心（`worldBound.center`），**完全无偏移**；
>   attach、impact 命中块、impact 连锁块全部生效（impact 命中块也不再沿法线外移 12）。
> - `0` = 旧行为：中心 + `min(半径×0.6, 32)` + `fVfxSpawnMargin`；
>   impact 命中块再沿法线外移 `max(12, margin*2)`。
> - **注意**：碎块中心在石头内部，打开后特效很可能被石头挡住看不见（这就是当初加偏移的原因）。
>
> **v0.4.23：修"attach VFX 还挂着时，打其他静态碎块不触发碎裂"。**
> - 根因：attach VFX 是碎块节点的**子节点**，粒子扩散会把父节点的 `worldBound` 撑大；
>   选块用的是"包围球表面距离"（`|point-center| - radius`），被撑大的那块永远最近，
>   于是每一击都被判定成"打中的是已经分离的碎块" → 不触发。
>   三份日志完美对应：VFX 存活期间每次命中都落在挂了 VFX 的那块上，VFX 一回收立刻恢复正常。
> - 修复：扫描碎块时（挂任何特效之前）强制 `UpdateWorldBound()` 并记一份"干净包围球"
>   （`PieceState::cleanBoundLocalCenter / cleanBoundRadius`）；选块/距离判定全部改用
>   `PieceBoundCenter()/PieceBoundRadius()`，**不再读会变的 `node->worldBound`**。
>   影响 `PickNearestToPoint` / `NearestPieceIncludingReleased` / `PickAlongRay` / `ReleaseAlongRay`。
> - 这条修复不需要开关，默认生效；impact-only 场景本来就正常（impact 挂引用根节点，不改碎块 bound）。
>
> **v0.4.24：NIF 里运动系统不是 1/2/3 的碎块永久静止（不释放、不连锁）。**
> - 运动系统数字：1=DYNAMIC / 2=SPHERE_INERTIA / 3=BOX_INERTIA 才算“动态块”；
>   4=KEYFRAMED、5=FIXED、6=THIN_BOX、7=CHARACTER 一律视为静态块。
> - 数据来源：**JSON 的 `motion_system`**（Blender v3.17 写入）。旧 JSON 没写这个字段时按 1 处理，
>   完全向后兼容。
> - 插件：`Break` 开头把标记刷到 `PieceState::locked`；锁定的块不参与 `releaseOrder`、
>   不参与支撑链/悬空检测、`ReleasePiece` 直接拒绝；打中它本身也不触发（日志：
>   `打中的是固定碎块 'X'（NIF 运动系统=N，非动态），保持静止、不触发破坏`）。
> - Blender v3.17：读每块碰撞对象的 Motion System；非 1/2/3 的块**从 neighbors / supported_by / supports
>   全部移除**，并在 JSON 里写 `"motion_system": N`（只给锁定块写，动态块不写）。
> - **注意**：插件不直接读 NIF 文件，只认 JSON。改了 Blender 面板要**重新导出 JSON**；
>   只在 NifSkope 里改运动系统而不重导 JSON，插件不会知道。
>
> **v0.4.25：锁定块看门狗（诊断用）。**
> - `FractureSystem::Pump` 每 0.5s 对所有 `locked` 块检查一次：
>   刚体位置（Havok 单位）和建立基准时的位置比较，位移 > 0.5 Havok（≈35 游戏单位）
>   或 motion 变成动态 → **warn**。
> - 日志（看到就说明锁定块真的被动过，把它发回来）：
>   ```text
>   ⚠ 锁定碎块 'StoneWall_f_01' 动了！motion=…（…）位移=… Havok（≈… 游戏单位）body=(…) 基准=(…)
>   ⚠ 锁定碎块 'StoneWall_f_01' 的基准状态就是动态：motion=…（…）——它不该被释放
>   ⚠ 锁定碎块 'StoneWall_f_01' 冻结失败：motion=…（…），预期 5(FIXED)
>   ```
> - 基准在每次 `ShowIntact`/`ShowFractured` 后重置（位置变了就重新抓）。
>
> **v0.4.26：修“读档/重进 cell 后石墙位移错乱、一打就一地歪碎块”。**
> - 根因：游戏存档会连碎块的**节点/刚体位移**一起存；插件 `ShowIntact` 只改可见性和层，
>   不重置变换。读档后 `_i` 看起来正常，但 `_f`/刚体还停在上次物理位置，一打就原样露出来。
> - 修复：`Discover` 时先从 **NIF 模板**（`BSModelDB::Demand`）按节点名取原始 `local`
>   （`_i`、`_f`、每块碎块），保存到 `PieceState::originalLocal`；
>   `ShowIntact` / `ShowFractured` 开头调用 `ResetTransformsToOriginal()`：
>   - 节点 `local` 拉回原始值，`world = parent->world * local`；
>   - 刚体 `SetPositionAndRotation` 同步到同一变换（Havok 单位 + 四元数）；
>   - 重算 `cleanBound`。
> - 另外 `ResetRefRootToData()`：如果 3D 根节点和引用 `data` 的位置/角度差 >5 游戏单位 /
>   0.02 矩阵差，就按 `data` 重置根节点（只对带 `_i` 的引用做）。
> - 同一个 3D 再次附着（读档/重进 cell）时，`OnReferenceLoaded` 现在会重新 `ShowIntact`
>   并重置，而不是直接 return。
> - **注意**：如果存档里连引用的 `data.location/angle` 都被写坏了（不是 3D 节点，而是引用本身），
>   插件没有“原始摆放值”可恢复；这种情况只能读一次**装 mod 之前的存档**拿到干净坐标，
>   或者用 console 把墙重新摆回去。日志会 warn `3D 根节点和引用数据不一致…` 帮你判断。
>
> **2026-11-22 09:11–09:13 实测 v0.4.26：**
> - ✅ 读“装过 mod 的存档”**不再出现墙位移错乱**（`已把 33 块…重置` 生效）。
> - ❌ 打一次 → 传送到别处 → 传回来 → 再打：表面恢复完整，但碎块碎裂位置怪，
>   而且经常“某一块打不动/不变动态”。
> - **注意：f_01 和 LiftAboveGround 都不能解释“为什么只有第二次”**：
>   - 第一次击打（09:11:45）打的是 **f_16**；传送回来后前 3 次（09:13:22/23/25）打的是
>     **固定块 f_01**。所以“打不动”是**瞄准到了 f_01**，不是第二次特有；
>   - `[地面修正] f_05` 抬 26.8 在**第一次和第二次都有**（09:11:46.966 与 09:13:19.872，
>     `nodeDelta=26.8` 完全一样），所以它也不能解释时间差；只能算“视觉偏移”的嫌疑。
> - 日志里两次碎裂的**刚体位置/nodeDelta 没有可测差异**；剩下的差异是：
>   传送回来时插件把整面墙**重置组装**了（`ShowIntact`），第二次是从原始位置重新碎；
>   以及玩家瞄准点不同。下一步要做**对照实验**，见 11.0。
>
> 安全开关：`bVfxNaturalDrain=0` → 回到 v0.4.19 的整体淡出；`bVfxTickFade=0` → 到寿命直接回收（最旧行为）。
> `bVfxUseTempEffect` 保持 0（引擎临时特效本机实测 `particleObject` 为空）。
> **`bEnableVfx=0` 会让 impact/attach 全部不生成**（日志里连 `特效生成点` 都没有），排查时先看这个键。
>
> **v0.4.27：把"复位"做成真的复位（顺序 + 速度 + 旋转自校验）。**
> 起因：用户问"传送出去再回来，有没有办法让模型完全回到初始形态"。
> 查 09:11–09:13 那份日志后发现**两次碎裂的刚体位置是一样的，唯一从来没被核对过的是旋转**；
> 而复位本身有三处漏洞（详见 2.11）：
> 1. **顺序错**：`ResetTransformsToOriginal()` 在 `SetNodeMotion(kFixed)` **之前**跑，
>    而那时碎块正好是被引擎重新激活的**动态**刚体 —— 动态刚体的位姿由 Havok 每帧写回，
>    手写的 `SetPositionAndRotation` 随时会被覆盖。
> 2. **没清速度**：冻结不会替我们清掉上一场模拟留下的线速度/角速度，下一次释放会带着它出生。
> 3. **旋转从没被验证**：日志只有 `nodeDelta`（位置）。`QuatFromMatrix` 是手写的
>    （`NiMatrix3` 行主序 ↔ `hkQuaternion` 的 `(x,y,z,w)`，`hkRotation` 又是**列向量**布局），
>    约定差一次转置 = 33 块碎块整体歪掉，而位置日志完全看不出来。
>
> 改法（只动 `Fracture.cpp` 的复位路径）：
> - `ResetBodyFromNode(node, usedConj, freezeFirst)`：**先冻结 → 再摆位姿 → 摆完读回
>   `bhkRigidBody::GetTransform` 核对旋转**（差 >0.05 就试共轭四元数，留误差小的那个，
>   并打 `旋转约定：用共轭四元数才对`）→ 最后 `ZeroBodyVelocity`。两种约定都不会比 v0.4.26 更差。
> - `RepairAttachedPose()`：`ShowIntact` / `ShowFractured` 把碎块冻结完之后**再核对一遍位置**，
>   刚体偏离节点 >1 游戏单位的补一次，并 warn `冻结后有 N 块碎块的刚体不在原始位姿上…已补位`。
> - `DescribePhysics` 加了 `rotDelta=`（刚体旋转 vs 节点世界旋转的最大元素差，正常 `0.00`）。
>   **这一项是下一次测试最关键的判读依据**：两次碎裂的 `rotDelta` 不一样，就说明是旋转没复位；
>   两次都是 0.00 而画面仍然怪，问题就不在复位层（见 11.0 的下一步）。
> - `bFreezeIntact=0` 时 `_i` 仍然不被强制冻结（`ResetBodyFromNode` 的 `freezeFirst` 传的是这个开关）。
>
> **没有新增 INI 键**（33 个键不变），没有改碎块释放/选块/特效/碰撞。
> **实测结论（2026-11-22 09:44–09:46）：`rotDelta` 两次都是 0.00 —— 复位（含旋转）是准的，
> 它不是"第二次怪"的原因。** 这次实测把真正的元凶抓出来了，见 v0.4.28。
>
> **v0.4.28：卡在原位的已分离碎块不再锁死整面墙（真正的"打不动"根因）。**
> 09:45:56–09:46:20 那 19 次命中，日志全是：
> ```text
> 09:45:56.768  被攻击命中：打中的是已经分离的碎块 'StoneWall_f_06'（阶段=2），不触发新的破坏
> 09:46:00.067  … 'StoneWall_f_31'（阶段=2）…
> 09:46:19.054  … 'StoneWall_f_16'（阶段=2）…
> ```
> 而这两块的实测轨迹是（`[复核 0.7s]`）：
> ```text
> f_16 释放时 body=(261.8,-668.8,-0.9) vel=(-4.06,3.75,10.34)
>     0.7s   body=(261.9,-668.8,-0.9) vel=(0.01,0.00,0.00)   ← 位移 0.1 Havok，速度被邻居吃光
> f_31 0.7s   body=(258.7,-668.3,0.9) → 2.5s (259.4,-667.8,-1.8) ← 又弹回来卡住
> ```
> 也就是 2.4 的"弹射被夹住"：**碎块切了动态但没飞出去，留在自己的槽位里**。
> 它仍然是"离接触点最近的块"，于是 `Break` 1.9) 那道"打中的是已分离块 → 不触发"的闸门
> 把**之后每一击**都判死 —— 玩家看到的就是"打了很多下都不碎、被打的那块也不动"。**
> **注意：这跟"第一次/第二次"无关**，第一次同样会发生（09:44:46、09:44:52、09:45:02 都有被挡的记录），
> 只是那时墙上有 33 块、换角度打总能碰到别的块；等前排被打掉、卡住的块正好挡在接触点上，就彻底锁死。
>
> 改法（只动 `FractureSystem::Break` 的闸门 + 两个新的 `FractureSite` 方法）：
> - 闸门加一个例外：如果接触点旁边**还有 Attached 的块**（表面距离 ≤ **64** 游戏单位，`kStuckPieceOverrideDistance`），
>   说明玩家打的是墙（卡住那块只是挡在前面），**继续按打墙处理**，不再 return。
> - 同时给卡住那块**补推一记速度**（`NudgeReleasedPiece`，600 游戏单位/秒 + 上抬，方向用这一击的
>   `launchDir`）。**只写线速度/角速度**（硬规则允许），不改运动类型/位置/quality。
> - 只有当"最近的可碎块"也离得很远（>64）时，才仍按"打的是地上的碎块"处理、不触发。
> - 日志：
>   ```text
>   '… 被攻击命中：最近的是已分离的碎块 'f_16'，但墙上 'f_02' 离接触点只有 12.3，按“打墙”处理（并补推卡住那块）
>     补推卡住的碎块 'StoneWall_f_16': 速度=(4.10,-2.30,3.60)（Havok，方向=(0.35,-0.20,0.10)）
>   '… 被攻击命中：打中的是已经分离的碎块 'f_16'（阶段=2，最近的可碎块距离 138.4），不触发新的破坏
>   ```
> - 没新增 INI 键；`kStuckPieceOverrideDistance` 是代码里的常量，要调就改它。
>
> v0.4.17 及更早的历史见 `HANDOVER_history.md`；本文件只写"现在是什么、怎么改、别踩什么坑"。
> 状态日期：2026-11-22 09:55（v0.4.28 已部署、**未实测**；要测的东西见 11.0）。

---

## 0. 最重要的一条（别再踩）

**⚠️ 碎块碰撞体的 `quality type`：`DEBRIS` 会穿模，`MOVING` 不会。**

| quality | 结果 |
|---|---|
| `0 INVALID` / `1 FIXED`（静态档） | 和地形（也是静态档）组成静态-静态对，Havok **整对跳过** → 碎块变成动态后完全没有碰撞，100% 穿地 |
| `3 DEBRIS` | 能碰，但是"廉价碰撞"档：允许穿透固定几何体/地形 → **一部分碎块直接穿模掉到地下**（实测 2~3/11） |
| `4 MOVING` | 正常完整碰撞 → 没有穿模（实测 0/11） |

配套事实（都实测过）：

1. 碎块被冻结成 static 时（引擎加载时就会冻一次，`ShowIntact`/`ShowFractured` 也会调
   `SetMotionType(kFixed)`），quality 变成 `INVALID(0)`；而 `NiAVObject::SetMotionType(kDynamic)`
   那一刻 **引擎会把 quality 还原成 NIF 里写的值**。所以 NIF 里写 `MOVING(4)` 就够了，运行期不用改。
2. 反过来：NIF 里写 `FIXED(1)`，切动态后还原成静态档 → 一块都撞不到
   （这就是 `bRepairPieces=0` 时"完全没有碰撞"的原因，不是开关有问题，是 NIF 里写错了档）。
3. **读 quality 必须在 `SetMotionType` 之后**。切换之前读到的是冻结态的 `0`，不是 NIF 里的值。
   旧代码正因为读在之前，才会把 NIF 的 `MOVING(4)` 又覆盖成 `DEBRIS(3)`。
4. `layer` 不是问题：`Skyrim.esm` 里 55 条 `COLL` 记录的 `CNAM` 就是"和谁碰"的表，
   `L_STATIC(1)` 包含 `L_TERRAIN(13)` / `L_GROUND(17)`，碎块用 layer=1 完全没问题。
   （`tools/esm_coll_dump.py` 可复现。）
5. broadphase 没重建、包装字段 `bhkWorldObject::world` 为空 —— 实测证明这些**都不是**穿地的原因
   （同一套释放路径、同一个 layer/inWorld，只有 quality 不同，结果就完全不同）；
   它们只说明"干净重注册（摘下→重挂）"这条路根本走不通，所以相关代码已经删了。

---

## 0.1 新对话启动提示（可直接复制）

```text
继续改进 A:\Skyrim Modding\SkyrimDev\Projects\SkyrimNativeLab 这个 SKSE 插件
（**v0.4.36 起改名叫 FractureFramework**，产物 FractureFramework.dll / FractureFramework.ini / FractureFramework.log；
 目录名暂时还叫 SkyrimNativeLab。**基线 v0.4.51，已部署、已实测通过**）。
先读项目根目录的 HANDOVER.md（重点：2.22 普通模型/兄弟节点刚体（含"跨 cell 枚举"这条）/
 2.19 改名 / 2.16-2.17 可见性与碰撞层必须以 NIF 模板为准 / 2.14 选块中心必须用刚体位姿 /
 2.15 存档安全 / 2.18 闸门距离 / 2.4 弹射被夹住 / 2.6 特效 / 第 0 节 quality 结论 /
 10 硬规则 / 11 下一步），需要细节再查 HANDOVER_history.md。
插件安装目录：A:\Skyrim Creation Kit Mods\mods\test plugin\skse\plugins
构建目录：build2        日志：B:\My Documents\My Games\Skyrim.INI\SKSE\FractureFramework.log
当前快照：_rollback_keep\v0.4.51_20261122\（含可回滚的 v0.4.50 DLL）
          另有 v0.4.50 … v0.4.44_20261122\（这一串都是 otherparts/兄弟节点刚体那条线）
          以及 v0.4.43 / v0.4.42 / v0.4.41 / v0.4.40 / v0.4.39 / v0.4.38 / v0.4.37 / v0.4.36 … v0.4.20、
          v0.4.13_20261121\（46EF403A）
          （v0.4.35 及更早的快照里 DLL 仍叫 SkyrimNativeLab_0.4.xx.dll，回滚时按实际文件名复制）
Blender 脚本 v3.28（手动点可指定 s；emit_points 导出 + VFX 规则 @N；默认用全部点）：
  %APPDATA%\Blender Foundation\Blender\5.2\scripts\addons\blender_fracture_builder.py
要求：一次只改一件事，单独编译、单独进游戏验证；改动前先把 src 复制一份快照。
禁止：重新引入 RepairPiece / RemoveFromCurrentWorld / MoveToWorld；
      在 SetMotionType 之前读 quality；把碎块 quality 写成 DEBRIS/FIXED；
      在**动态态**下写碎块位姿（复位必须冻结后再写，见 2.11）；
      只用 nodeDelta 判断"复位好了"而不核对旋转；
      重新引入"猜接触点"的兜底；让 Detached 碎块参与破坏判定；
      在已变动态的碎块上改运动类型/位置/quality；批量 MoveToWorld；
      自动生成 BSXFlags / 强制 BSFadeNode / NifSkope 跨 NIF 粘贴 bhkCompressedMeshShape；
      **在兄弟节点体检里动 KEYFRAMED 刚体或凸包类动态装饰**（见 2.22 v0.4.44）；
      **用"玩家周围半径"或"只扫玩家所在 cell"来发现引用**（跨 cell 会 0 覆盖，见 2.22 v0.4.51）；
      手工用插件时间调 NiControllerManager::Update / manager->Start(0) / node->Update(时间)
      （会和引擎的场景图时间打架，见 4.9）。
```

---

## 1. 十秒速览

| 项目 | 值 |
|---|---|
| 插件版本 | **v0.5.0**（去掉 fmt/spdlog DLL 依赖，静态链接），`D12E9D86`，816,128 字节 |
| build2 产物 | `build2\Release\FractureFramework.dll`，`357AB56F` |
| **已部署 DLL** | `D12E9D86` —— v0.5.0（静态链接，无第三方 DLL 依赖） |
| INI | 项目副本 `5F26A487`（7,447 字节，5 段、**35 个键**）；**部署副本是 `6AA4AF78`** —— 用户 2026-11-24 02:02 本地把 `fVfxSpawnMargin` 改成 0（原 8），两份内容差这一行 |
| 源码 | `src\` 16 个文件；Events.cpp 13,731 / Fracture.cpp 95,039 / Fracture.h 18,623 / FractureSystem.cpp 76,765 / FractureSystem.h 8,633 / FractureGraph.cpp 7,722 / Vfx.cpp 48,366 / Config.cpp 8,839 / Config.h 7,444（字节） |
| 快照 | **最新：`_rollback_keep\v0.4.77_20261125\`（含 `0.4.77` 与 `0.4.76_prev`）；当前生效的是 `v0.4.76_20261125\`**（src + CMakeLists + INI + `FractureFramework_0.4.51.dll` + 可回滚的 `_0.4.50_prev.dll`）<br>这一串：v0.4.50 … v0.4.44、v0.4.43、v0.4.42、v0.4.41、v0.4.39、v0.4.38、v0.4.37、v0.4.36 … v0.4.27_20261122\ 均有<br>更早：`v0.4.26_20261122_unverified\` … `v0.4.20_20261122_unverified\`、`v0.4.13_20261121\`（老回滚点 `46EF403A`）、`v0.4.12_20261121\` |
| Blender 脚本 | **v3.45**（新增「清除选择物体顶点色」按钮），`17F02837`（项目 `out\` 与 addons 目录一致）<br>`tools\list_nif_names.py`：直接列 NIF 节点名（区分"NIF 没名字"和"NifSkope 没显示"） |
| 石墙资产 | NIF 274,617 字节 / **34 块**；JSON 33,888 字节 / 34 块（2026-11-21 10:58 重导） |
| 游戏版本 | Skyrim SE/AE **1.6.1170**，CommonLibSSE-NG，C++23，MSVC |

关键路径：

```text
项目          A:\Skyrim Modding\SkyrimDev\Projects\SkyrimNativeLab
插件安装      A:\Skyrim Creation Kit Mods\mods\test plugin\skse\plugins\
构建产物      build2\Release\FractureFramework.dll
日志          B:\My documents\My Games\Skyrim.INI\SKSE\FractureFramework.log   （Documents 被重定向）
测试 NIF      A:\Skyrim Creation Kit Mods\mods\Test Objects\meshes\Test Objects\Test Objects.nif
石墙 NIF/JSON A:\Skyrim Creation Kit Mods\mods\Test Objects\meshes\architecture\farmhouse\stonewall\stonewallendl01ivy.{nif,json}
v0.4.3 备份   A:\Skyrim Modding\CPP BACKUP\物理破坏\deepseek\1.5 修复法术碰撞和decal问题\
```

---

## 2. 现在能做什么、什么问题

### 2.1 已能工作（2026-11-22 实测）

> **最新状态（2026-11-22 17:14，用户确认）**：`_i`/`_f` + 普通模型（`otherparts`）混在一个 NIF 里的塔，
> 打碎 → 存档 → 读档后**完全回到初始形态**，且**不需要走近/不需要动**（详见 2.22）。

- **命中断裂**：`TESHit`（近战/箭/直接命中的法术）→ 切碎块态 → 按**接触点**选块 → 逐块释放。
- **NPC 也能触发**：攻击者从 `TESHitEvent::cause` 取，玩家和 NPC 走同一条逻辑。
- **准星不再必须对着目标**：接触点来自"攻击者武器位置 → 模型碰撞面"的射线。
- **法术按"力"决定是否触发**：
  - 有力 → 触发：火球（爆炸 force=1.0）、不卸之力龙吼（force=85）、冰锥/闪电链（投射物 force）。
  - 无力/持续施法 → 不触发：火舌、霜噬、闪电术（`castingType == kConcentration` 一律拦掉）。
- **龙吼按冲击波速度延迟**：施法瞬间排期，`距离 / 3000` 秒后才碎（≤0.6s）。
- **爆炸引用触发**：`FormType::Explosion` 的运行时引用，`BGSExplosion::data.force > 0` 时按爆点触发。
- **支撑链**：JSON `supported_by` 连锁 + 悬空检测，和攻击者无关。
- **分帧释放**：同一击第一块立刻放，其余每 120ms 一块。
- **碎块状态机**：`Attached / Detaching / Detached / Destroyed`，**Detached 不参与破坏判定**。
- **碎块变动态后不再穿模**（v0.4.13 的前提：NIF 里 quality=MOVING）：释放后能正常落地、停在地形上。
- 完整模型 decal：`_i` 用三角网 MOPP 碰撞（脚本 `intact_mesh_collision`）。

### 2.2 已解决：碎块切动态后穿地（v0.4.12 → v0.4.13）

**现象**：碎块变动态后约 25% 不与地面碰撞、直接掉到地下（2.5s 时 z 已经到 -23 ~ -26 Havok 单位）。

**根因**：碎块的碰撞质量类型是 `DEBRIS(3)`。它是 Havok 的"廉价碰撞"档，允许穿透固定几何体；
地形是一张**单面三角网（没有内部）**，一旦凸包整体越过这张网，场景里就没有能产生接触的几何体了，
碎块就一路自由落体。

**谁把它设成 DEBRIS 的**：`ReleasePiece` 里那段"干净重注册"（`RepairPiece`）无条件把
`quality` 从静态档改写成 `3`。它之所以每次都触发，是因为它在 `SetMotionType` **之前**读
quality，读到的是冻结态的 `0`，而 NIF 里写的是 `MOVING(4)`（引擎在切换后才还原）——于是
4 被 3 覆盖。

**修复（v0.4.13）**：

1. 删掉 `RepairPiece()`、`bRepairPieces`、`RemoveFromCurrentWorld` / `MoveToWorld`（这套从来没生效过：
   这些子刚体的 `bhkWorldObject::world` 一直是空）。
2. `ReleasePiece` 只剩一条路径：`SetMotionType(kDynamic)` → **之后**读 quality →
   只有还在静态档（0/1/2）时才兜底写 `MOVING(4)` 并打一行 warn。
3. `TickProbes` 0.7s 复核里原来的"再重注册一次"改成只告警，不再在模拟中途动物理状态。
4. 碎块 NIF 导出成 `qualityType = MO_QUAL_MOVING(4)`。

**日志证据（同一面墙、同一套代码，只有 quality 不同）**：

```text
# quality=DEBRIS(3)（05:51~05:53 那两场）
[释放后] motion=dynamic-sphere(2) quality=DEBRIS(3) ... inWorld=是
[复核 2.5s] f_09: bodyZ=-1204 游戏单位（自由落体，vel=-17）   ← 穿地

# quality=MOVING(4)（07:15 那场，NIF 直接写 4、不做运行期改写）
[释放后] motion=dynamic-sphere(2) quality=MOVING(4) ... inWorld=是
[复核 2.5s] 11 块全部停住（vel≈0），距地面 +5.7 ~ +84.8         ← 正常落地

# v0.4.13 部署后（10:59 那场，34 块 NIF + 兜底路径）
释放碎块 'StoneWall_f_11': motion 5 -> 2 quality=4(MOVING)（ok）
[复核 2.5s] 34 块里所有落地的块 vel≈0、没有一块在地面以下      ← 结案
```

**几何背景（为什么"一变动态就出事"）**：碎块凸包是墙体的分块，最底下那一排的凸包底面
全部对齐在墙底（局部 z=0），而墙底在地形面以下 18~27 游戏单位（`tools/piece_hull_dump.py`
可以逐块算出来）。所以贴地的碎块一出生就有一截埋在地形里；在 DEBRIS 档下这截"埋进去"很容易
变成"穿过去"，在 MOVING 档下它会正常被推出来。**这条不是主因，但解释了为什么问题集中在
贴地那几块、并且是"有时"。**

### 2.3 已解决：打已分离的碎块会放别的块（v0.4.12）

现象：打一块已经滚远的碎块，原始石墙上另一块却碎了。

根因（两条叠加）：

1. `PickNearestToPoint` 会跳过已释放的块，于是打击点被算到"最近的还没释放的块"上；
2. 旧代码在算不出接触点时有两级"猜"的兜底（"眼睛→模型中心"和"按准星找"），
   玩家朝地上的碎块打时，射线被地形挡住 → 猜一个墙上的点 → 放墙上的块。

修复：

- 新增显式状态 `PieceStage`；`Break()` 里**打击点最近的块（包含已分离的）必须是 `kAttached`**，否则直接返回；
- **算不出接触点就不触发**（删掉两条猜测兜底，也删掉 `PickAlongRay` 兜底）；
- 实测日志：`打中的是已经分离的碎块 '…'（阶段=2）`、`算不出接触点… 本次不触发`。

### 2.4 遗留：MOVING 档下"弹射被夹住"（次要，手感问题）

**现象**：quality 改成 MOVING 之后，碎块变成动态时**不再飞出来**，只是原地塌下来。

**不是弹射代码坏了**（日志证明速度写进去了，而且有些块确实飞了）：

```text
弹射 'StoneWall_f_09': 速度=(-1.42,-9.79,3.47)          ← 10.5 Havok 单位/秒，写入成功
[释放后] ... vel=(-1.42,-9.79,3.47)
[复核 0.7s] body=(271.6,-663.6,-0.4) vel=(0.02,0.10,0.10)  ← 0.7s 内只动了 0.1 Havok 单位
```

同一击里 `f_07` 拿到 11.6 的初速度，0.7s 位移 (2.2,-2.7,3.1) Havok（≈330 游戏单位）——它朝外有自由面。

**原因**：碎块是被一堆还没释放的 **fixed 邻居**（那场是 11 块，现在的 NIF 是 33 块）夹在墙里的"拼图块"。
以前 DEBRIS 档允许它从邻居中间穿出去，所以看起来"被打飞了"；现在碰撞是真实的，10 m/s 的冲量被墙吸收。
**旧的弹射手感是建立在一个穿透 bug 上的。**

**可选方案（还没做，见第 11 节）**：

| 方案 | 做法 | 代价 |
|---|---|---|
| A. 凸包内缩（推荐） | Blender 里把每块碰撞凸包沿法线**内缩 1~2 游戏单位**，块与块之间留缝 | 需要重新导出 NIF；1~2 单位 ≈ 3cm，看不出来 |
| B. 放大释放半径 | `fReleaseRadius=120~200`，一次放一片，块之间能互相让开 | 改一个 INI 数字，零风险，但墙里几块仍会被外围挡住 |
| C. 释放前小幅位移 | 在 `SetMotionType` **之前**沿发射方向挪 4~6 单位，把块从槽里顶出来 | 有一点点瞬移感 |
| D. 接受现状 | `bEnableLaunch=0`，碎块只塌不飞 | 手感变化 |

### 2.5 其他已知限制

0. **`_i`/`_f` 之外的"其他刚体"只能是例外**（2026-11-22，见 2.22）：
   引擎会在读档后把它们激活成动态；插件现在只对"**三角网**且已偏离模板"的做钉回，
   凸包类动态装饰和 KEYFRAMED 动画体一律不碰。想彻底没有这类问题：并进 `_i` 或删掉刚体。
1. **法术命中碎块不稳定**：箭能打中碎块，高速法术经常"穿过去"（凸包薄片 + 引擎无 CCD）。
   已试过在 Blender 里加厚凸包，**无效**，那套补丁已经删掉（见第 8 节）。
2. **弹射方向仍是玩家中心**：`GetAttackDirection` 没改，NPC/爆炸触发的碎块仍按"玩家眼睛→命中点"飞。
3. **Pump 驱动**：延迟释放（分帧/冲击波）挂在输入心跳上；玩家完全不动时可能延后。
   （v0.4.49 起另有 500ms 定时投递跑完整 `Pump`，所以这条已大幅缓解。）
4. **`Test Objects` 没有关系图**（JSON 里 site 写的是 `StoneWall`），只会基础碎裂。
5. **石墙现在是 34 块，NIF 和 JSON 一致**（2026-11-21 10:58 重导）。旧文档里的"11 块 NIF / 12 块 JSON"
   已经过时，别再按那个数。
6. 日志噪声：`'X' 一直等不到 3D，放弃`（约 4600 行/场）是正常的全场景通知。
7. `colFlags` 日志里会出现 `0x20b700a1`、`0x288a00a1` 这种高位垃圾值（低 16 位是对的），
   只是 NIF/引擎把 flags 的 32 位整体读出来了，不影响行为。

### 2.6 特效四件事（v0.4.14 首修 → v0.4.15 收尾 → v0.4.16 修生成点，等待实测）

2026-11-21 下午到 22 日凌晨的实测把问题收敛成四件独立的事。v0.4.14 改了三件但只对了一半，
v0.4.15 按实测日志重新定位：

| # | 现象 | 根因 | 现在的改法 |
|---|---|---|---|
| 1 | **到点突然消失，没有任何过渡** | 见 4.9。v0.4.15~v0.4.19 一直想"在到点前的最后 0.5s 把粒子变淡"，但对 smoke.nif 这种手搓粒子，材质 alpha / `NiPSysData::color,sizes` / `SetActiveVertexCount` 这些 CPU 写入在画面上都看不出过渡（粒子数据每帧被引擎重算/重传）。真正的硬切来自"到寿命就 `DetachChild`" | **v0.4.20（按用户要求）：到寿命不再删除，只停发射，让剩下的粒子自然死完。** ① `lifetime` 改名为语义上的"停止发射时刻"；② 到点 `NiPSysModifier(kEmitter)::SetActive(false)` + 摘掉 `NiPSysEmitterCtlr` 的 `kActive`；③ 每帧数 `NiPSysData::numVertices`，全为 0 才回收；④ 网格仍按 `fVfxFadeSeconds` 淡出；⑤ `fVfxDrainMaxSeconds` 兜底。`bVfxNaturalDrain=0` 退回 v0.4.19 的整体淡出 |
| 2 | **打新的碎块，特效却出现在已经分离、躺在地上的碎块身上**（impact/attach 都有） | **根因：`releaseOrder` 里混进了已经分离的块。** 关系图（JSON `supported_by`）是静态的，连锁展开时只查名字集合、没查运行时状态：上一击已释放的块仍然会满足"支撑者都没了"，于是被 `releaseOrder.push_back`。后续 `ReleasePiece` 因为 `piece.released == true` 拒绝重复释放（日志里没有"释放碎块"行），但**特效循环照样遍历 `releaseOrder`** → 在旧碎块身上生成特效。02:50 日志：f_28 在 02:49:54 已释放，02:50:00 又作为"本击第 4/4 块（阶段=2）"出现；f_16/f_17 同理 | ① 连锁展开加运行时过滤：`PieceStageOf(index) == kAttached && !IsReleased(index)` 才收进 `releaseOrder`；② 特效循环再加兜底：`index != *picked && 阶段 != kAttached` 直接跳过并打 debug；③ 生成点保持 v0.4.16 的"包围球贴面 + margin"（用中心会埋在石头里看不见） |
| 3 | **fireballexp01 当 impact 只有一片黄光，当 attach 就完整** | 挂到 `cell3D` 上的特效**不会被引擎每帧 Update**（Skyrim 是逐个引用更新 3D 的，不是遍历 cell3D），所以序列永远停在第一帧；attach 挂在碎块节点上（在引用子树里）所以正常 | impact 的父节点改成**引用自己的 3D 根节点**（`a_ref->Get3D()`，引擎一定更新），`cell3D` 只在引用根不可用时兜底；命中点再沿表面法线外移 `max(12, margin*2)`，避免爆炸一半埋在墙里；另加 0.5s 的"序列时钟有没有推进"诊断 |
| 4 | **impact 只给被打中的那一块**，连锁下来的块没有 | `Break` 里 impact 只对 `*picked` 生成 | 现在对 `releaseOrder` 里**每一块**都生成 impact：被击中的那块用命中点（外移），连锁块用自己外侧点 |

**日志证据（02:49–02:50 那场，`attach_vfx = smoke.nif`）**：

```text
02:49:54.025  释放碎块 'StoneWall_f_16' ...
02:49:54.142  释放碎块 'StoneWall_f_17' ...
02:49:54.259  释放碎块 'StoneWall_f_28' ...          ← 这一击已经把这三块释放了
...
02:50:00.125  （新的一击，打的是 f_25）
特效归属：attach 碎块 'StoneWall_f_28'（本击第 4/4 块，阶段=2，离碎块中心 30.0）
              ↑ f_28 是上一击释放、已经掉在地上的块；阶段=2 就是 Detached
02:50:07.125  （再下一击）
特效归属：attach 碎块 'StoneWall_f_16'（本击第 3/4 块，阶段=2，...）
特效归属：attach 碎块 'StoneWall_f_17'（本击第 4/4 块，阶段=2，...）
              ↑ 同样：本击根本没有释放它们（日志里没有对应的"释放碎块"行）
```

这三行就是"特效跑到已分离碎块身上"的全部原因：**名单（`releaseOrder`）里有它，特效循环就给了它特效**。

**资产事实**（`A:\Skyrim Creation Kit Mods\mods\Test Objects\meshes\effects\smoke.nif`，2,824 字节，pyNifly 生成）：

- 根 `DestructionRoot`（BSFadeNode，BSXFlags=0x1），子节点只有 `smoke02-Emitter`。
- 块：`NiParticleSystem` + `NiPSysData` + `NiPSysCylinderEmitter` + `NiPSysEmitterCtlr` +
  `NiPSysUpdateCtlr` + `NiPSysAgeDeath*` + 一堆 `NiPSys*Modifier` + `BSEffectShaderProperty`；
  **没有任何 `NiTriShape` / `BSTriShape`**，唯一的可渲染物就是粒子系统。
- 贴图路径是 **`textures\effects\Smoke.dds`**（旧文档写的 `SmokeParticles01.dds` 是错的）。
  模组里有 `textures\effects\smoke.dds`（53,876 字节），Windows 不区分大小写，能解析到。
- 它**没有 `NiControllerManager` / `NiControllerSequence`**，`GetSequenceDuration()` 返回 0
  → impact 用 3s 兜底，attach 用 JSON 的 lifetime。
- fireballexp01：28,912 字节，`BSTriShape` + 2 个粒子系统 + 1 段序列
  `SpecialIdle_AreaEffect`（0~2s）；**有 `NiPSysAgeDeathModifier`/颜色/尺寸修改器**，
  所以 v0.4.20 的"停发射后自然消散"对它的粒子也成立（网格部分单独 alpha 淡出）。

**v0.4.16 的排查顺序（下一场按这个看日志）**：

1. `VFX 资产 '...'`：`几何体 N 个（其中粒子系统 M）、序列 K 段（X.XXs）、贴图 ...`。
   - 几何体 0 → 这个 NIF 根本画不出东西；
   - 粒子系统 >0 但"贴图 <无>" → 粒子贴图路径缺失。
2. `VFX[NIF]: 模型 '...'（对象=...，已挂父节点=...），自身序列时长 X，本次停止发射 Y、网格淡出 Z、自然消散上限 W`。
   - 停止发射：有序列 = `min(JSON lifetime, 序列时长)`（JSON 比序列长时压到序列时长，避免冻在最后一帧）；
     无序列 = JSON lifetime（`lifetime <= 0` 时用 3s 兜底）。
   - 总存活 ≈ 停止发射时刻 + 粒子自己的剩余寿命（≤ W），不是 `Y + Z`。
3. `VFX: 父节点 ...` + `VFX[NIF]: '...' 挂到 <引用根节点/碎块> ...`：
   - impact 应该挂 **引用根节点**，不是 `cell3D`；
   - 如果出现 `'FireBallExp01' 挂到 'StoneWall_f_xx' 的下标 N，纠正 parent（原=…）` → 就是 2.6 #2 的 bug 被纠正了；
  如果出现 `AttachChild 后没有出现在 … 的 children 里` → 挂载失败，把日志发我。
4. **归属核对（问题 1 的关键）**：
   - ` 特效归属：impact/attach 碎块 'X'（本击第 k/N 块，阶段=…，离碎块中心 D）`
   - `VFX 归属：特效 #N '…' → 碎块 'X'（世界=(…)，离碎块中心 D，follow=…）`
   - `D` 现在应该 ≤ ~40；碎块名必须是**本击 releaseOrder 里的块**。如果旧碎块名字出现在这里 → 真挂错了，把日志发我。
5. 收尾（v0.4.20）：`VFX: #N 挂了 T 个淡出控制器（根 1 + 粒子系统 P）`，到点后：
   `VFX: #N '…'（碎块 'X'）到寿命 5.00s：停发射器 M 个/控制器 K 个，进入自然消散（活粒子 A/B、最长剩余寿命 R、上限 W）`，
   之后每 0.5s 一行 `自然消散中：粒子 A/B、最长剩余寿命 R`，最后
   `自然消散完成：用时 X.XXs，粒子 0/B`。
   - `停发射器 0 个` → 这个 NIF 的发射器已经是 inactive（或没有 kEmitter 修改器）；
   - `活粒子 A/B` 一直不降 → 停发射没生效/粒子不会死，会走 `改用 … 淡出收尾` 的兜底；
   - `粒子 0` 但画面上还有东西 → 那东西是网格，不是粒子（去看 shader 日志）。
6. 序列类看 0.5s 诊断：`已推进 …（引擎在驱动，ok）`；若出现"没有推进"或"跳了 2s"再按 2.6 #3 查父节点/时间基。

**如果还是不显示/不消散，按下面顺序排除**：

| 测什么 | 怎么改（只改 INI/JSON） | 说明 |
|---|---|---|
| 是不是"看不见"还是"没收尾" | 看屏幕 + 日志里 `到寿命 … 进入自然消散` | 有这行但画面在 5s 一帧没 → 停发射没生效，看 `自然消散中` 的粒子数 |
| 生成点是否贴太远/太近 | `fVfxSpawnMargin=8`（0~12 之间试） | 基础距离 = 半径×0.6（最多 32），再加这个余量；一般 8 足够 |
| 想完全无偏移 | `bVfxSpawnAtCenter=1` | 直接放在碎块中心（`worldBound.center`），忽略余量和基础偏移；碎块中心在石头内部，很可能被挡住 |
| 是不是 NIF 自己画不出来 | 把 `impact_vfx` / `attach_vfx` 换成 `effects\fireballexp01.nif` | 能看见 ⇒ 插件链路没问题，换资产 |
| 粒子死得太慢/太久 | `fVfxDrainMaxSeconds=3~8` 之间调 | 从"停止发射"算起；超时后自动改用 `fVfxFadeSeconds` 淡出 |
| 想回到旧的整体淡出 | `bVfxNaturalDrain=0` | v0.4.19 行为（最后 0.5s 压粒子颜色/数量） |
| 引擎临时特效 | `bVfxUseTempEffect=1` 再打一次 | 本机实测它返回非空但 `particleObject` 为空，所以默认 0；当对照即可 |
| 最终正解 | CK 里建 `BGSArtObject`（ART type = Magic Hit Effect），model 指向效果 NIF，JSON 写同一个 model 路径 | 走 `ApplyArtObject`，引擎原生粒子路径；`follow && scale≈1 && lifetime>0` 时自动匹配 |

**两条已知限制（v0.4.20 仍然存在）**：

- `UpdateVfx()` 仍挂在 `Pump()`（输入心跳）上，但只负责**回收**；停发射/自然消散完全由引擎每帧 tick 驱动，
  玩家站着不动也会正常跑。若 Pump 长时间不跑，特效会停在"已经 0 粒子、但节点还没摘"的状态直到下一次 Pump（看不见）。
- `bVfxSelfTest=1` 仍然要求 `impact_vfx` 非空才会跑。

### 2.7 已解决：attach VFX 还挂着时，其他静态碎块打不碎（v0.4.23）

**现象**：打中一块碎块并生成 attach VFX 后，在 VFX 完全消失之前，去打其他**还没分离的静态碎块**，
会一直提示“打中的是已经分离的碎块 'X'（阶段=2），不触发新的破坏”；VFX 一回收就立刻恢复正常。
只有 impact VFX 时没有这个问题（impact 挂在引用根节点上，不是碎块的子节点）。

**三份日志证据（2026-11-22 06:53–07:00，v0.4.22）**：

| 配置 | 命中 | 真的碎 | 被挡 | 规律 |
|---|---|---|---|---|
| 只有 impact（10s） | 8 | 5 | 0 | 完全正常 |
| 只有 attach（1s） | 32 | 7 | 23 | VFX 存活期间每次都被那块挡；VFX 回收后立刻能碎 |
| 只有 attach（5s） | 56 | 7 | 48 | 同上，窗口更长 |

1s 那场的精确时间线：

```text
06:56:02.319  给 f_11/f_16/f_17/f_18 挂 attach smoke.nif
06:56:04.998 ~ 06:56:10.682  连续 5 次命中：全部“打中的是已经分离的碎块 f_16”（f_16 挂着 VFX）
06:56:11.849  VFX #1~#4 回收（DetachChild）
06:56:12.099  再打 → 立刻正常碎裂（释放 f_19/f_28/f_30/f_23）
06:56:12.100  给这 4 块挂 attach VFX
06:56:15 ~ 06:56:22  又全部被 f_19/f_08/f_13 挡住
06:56:23.466  VFX #9~#12 回收 → 06:56:24.232 再次正常碎裂
```

**根因**：attach VFX 是**碎块节点的子节点**。粒子系统扩散后，引擎会把父节点的 `worldBound`
重算成“包含特效”的联合包围球，半径被撑到很大。选块用的是**包围球表面距离**：

```cpp
distance = |hitPoint - bound.center| - bound.radius;
```

半径越大，`distance` 越小（甚至变负数），于是这块“有 VFX 的已分离块”永远是最邻居，
`NearestPieceIncludingReleased` 每次都返回它 → `阶段=2` → 不触发。VFX 一摘，bound 缩回去，恢复正常。
只有 impact 时特效挂在引用根节点，不改碎块 bound，所以没问题。

**修复（v0.4.23）**：扫描碎块时（任何特效挂上去之前）强制 `UpdateWorldBound()`，记一份
“干净包围球”到 `PieceState`：

```cpp
cleanBoundLocalCenter = node->world.Invert() * node->worldBound.center;
cleanBoundRadius      = node->worldBound.radius;
```

选块/距离判定全部改用 `PieceBoundCenter()`（`node->world * cleanBoundLocalCenter`）和
`PieceBoundRadius()`，**不再读会变的 `node->worldBound`**。涉及：
`PickNearestToPoint` / `NearestPieceIncludingReleased` / `PickAlongRay` / `ReleaseAlongRay`。

注意：不能把抓取放到 `ReleasePiece`——`Break` 的特效循环会**先给排队块挂 attach VFX**，
之后才轮到它们释放；那时 bound 已经被撑大。必须在扫描时就抓。

**回归验证**：attach VFX（1s/5s/20s 都行）开着，连续打不同的静态碎块，应该每一下都能碎；
日志里如果出现 `VFX 把碎块 'X' 的包围球撑大了：live=…，判定改用原始 …`（debug），
说明 live bound 确实被撑大了，但选块已经用原始值。

### 2.8 新功能：NIF 运动系统为静态的碎块永久静止（v0.4.24）

**需求**：NIF 里 Motion System 不是 1/2/3 的碎块，即使被攻击也不变成动态；不连带别人，
也不被别人连带。

**数字含义**（`hkpMotion::MotionType`）：1 DYNAMIC / 2 SPHERE_INERTIA / 3 BOX_INERTIA 才算动态；
4 KEYFRAMED / 5 FIXED / 6 THIN_BOX / 7 CHARACTER 一律锁定。

**数据从哪来**：JSON 每块的 `"motion_system": N`（Blender v3.17 写入；只给锁定块写）。
- 旧 JSON 没这个字段 → 默认 1（动态），行为完全不变。
- **插件不读 NIF 文件本身**：只在 NifSkope 改运动系统、不重导 JSON，插件不会知道。

**Blender v3.17**：
- 读每块碰撞对象（`bhkConvexVerticesShape_<碎块名>`）的 Motion System；
- 非 1/2/3 的块从 `neighbors` / `supported_by` / `supports` 全部移除（关系网里当它不存在）；
- 在 JSON 里写 `motion_system`；导出日志会打
  `[FractureLab] site 'X': N 块运动系统为静态（非 1/2/3），已移出关系网`。

**插件**：
- `Break` 开头按 JSON 刷新 `PieceState::locked / motionSystem`；
- 锁定的块：不进 `releaseOrder`、不参与支撑链/悬空检测、`ReleasePiece` 直接拒绝；
- 打中锁定块本身：`打中的是固定碎块 'X'（NIF 运动系统=N，非动态），保持静止、不触发破坏`；
- `AllReleased()` 忽略锁定块（否则整组永远不算“全部释放”）。

**验证**：把一块（或几块）的 Motion System 设成 4/5 → Blender 重新导出 JSON → 进游戏：
- 打这些块：不碎、不弹、日志是“固定碎块…”；
- 打旁边的动态块：正常碎，连锁列表里不会出现锁定块；
- 日志：`'StoneWall': N 块的运动系统不是动态（4/5/…），锁定为永久静止、不参与连锁`。

**与旧行为的关系**：完全不写 `motion_system` 的 JSON = 全部动态 = 和 v0.4.23 完全一样。

### 2.9 诊断：锁定块看门狗（v0.4.25）

2026-11-22 08:2x 那场日志里，`f_01` **一次都没被释放**（没有 `[释放前]/释放碎块/运动切换 5->2`，
四次快照世界坐标完全不变），但用户确实看到有块掉下去。为排除“是不是锁定块被某条没打日志的路径
切了动态”，v0.4.25 加了看门狗：

- `FractureSystem::Pump` 每 **0.5s** 对所有 `locked` 块跑一次 `TickLockedWatchdog()`；
- 基准：第一次检查（或每次 `ShowIntact/ShowFractured` 重置后）记下刚体位置（Havok 单位）；
- 报警条件：
  - `motion` 变成动态（1/2/3/6）；
  - 或位置位移 > **0.5 Havok**（≈35 游戏单位）。
- 每个块只报一次，回到原位（<0.05）后允许再报。

日志：

```text
⚠ 锁定碎块 'StoneWall_f_01' 动了！motion=2（dynamic-sphere(2)）位移=3.42 Havok（≈239 游戏单位）body=(…) 基准=(…)
⚠ 锁定碎块 'StoneWall_f_01' 的基准状态就是动态：motion=2（dynamic-sphere(2)）——它不该被释放
⚠ 锁定碎块 'StoneWall_f_01' 冻结失败：motion=2（dynamic-sphere(2)），预期 5(FIXED)
```

- 前两条来自看门狗；第三条来自 `ShowIntact/ShowFractured` 冻结后复核 `GetMotionType`。
- 如果下次测试看到这些行 → 锁定块确实被动过，把日志发回来；
- 如果没有这些行、但你还是看到“某块掉落” → 掉的是别的块（对照 `[释放前]` 的名字）。

### 2.10 已修复：读档/重进 cell 后石墙位移错乱（v0.4.26）

**现象（2026-11-22 07:55 视频 / 用户描述）**：

1. 载入一个**装过 mod 的存档** → 石墙模型位置/朝向直接不对（视频里 22~24s 墙像一堆倒下来的石头）；
   击打后碎块的位移也很怪；
2. 载入**装 mod 之前**的存档 → 走到墙边打，一切正常；
3. 打碎过墙后，载入到别处再回来 → 表面看起来是完整的墙，但一打就“突然变成一地碎块”。

**根因**：

- 游戏存档会把碎块**节点/刚体的当前变换**一起存下来（物理模拟过的位置/旋转）。
- 插件 `ShowIntact` 只改可见性、碰撞层、运动类型，**从来不重置节点 local / 刚体变换**。
  所以读档后 `_i` 看起来正常，但 `_f` 和刚体还停在上次散落的位置；一 `ShowFractured`
  就把这些“存档里的歪碎块”原样露出来。
- 同一个 3D 再次附着（重进 cell）时，`OnReferenceLoaded` 原来直接 return，连 `ShowIntact` 都不跑。

**修复（v0.4.26）**：

1. `Discover` 时从 **NIF 模板**（`BSModelDB::Demand`，不是被存档污染的实例）按节点名收集
   `_i` / `_f` / 每块碎块的原始 `local`，存到 `PieceState::originalLocal`、
   `FractureSite::intactOriginalLocal/piecesOriginalLocal`。
2. `ShowIntact` / `ShowFractured` 开头调用 `ResetTransformsToOriginal()`：
   - 节点 `local = originalLocal`，`world = parent->world * local`；
   - 刚体 `SetPositionAndRotation` 同步到同一 world（Havok 单位 + 四元数）；
   - 重算 `cleanBound`（否则选块用的包围球还是歪的）。
3. `ResetRefRootToData()`：3D 根节点和引用 `data.location/angle` 差 >5 游戏单位 / 0.02 矩阵差时，
   按 `data` 重置根节点（只对带 `_i` 的引用做）。
4. 同一个 3D 再次附着时不再直接 return：重新应用模板 local + `ShowIntact()`，
   清掉存档里的碎块位移。

**日志（v0.4.26）**：

```text
'StoneWall': 已把 33 块碎块的节点/刚体重置回 NIF 原始变换            ← debug，每次 ShowIntact/Fractured
'? [0001F215] @Riverwood' 的 3D 根节点和引用数据不一致（位移 89.3、旋转差 0.914），已按引用位置重置  ← warn
```

**已知限制**：

- 如果存档把**引用本身**的 `data.location/angle` 也写坏了（不是 3D 节点，而是引用数据），
  插件没有“原始摆放值”可恢复；只能读一次**装 mod 之前的存档**拿到干净坐标，
  或者用 console 把墙重新摆回去。warn 行能帮你区分是“根节点被拖走”还是“引用数据坏了”。
- 如果 NIF 模板加载失败（路径/BSA 问题），日志会 warn
  `读不到 NIF 模板 '…'，读档后无法把碎块重置回原位`，此时退回实例 local（可能仍是坏值）。

**验证**：

1. 载入那个“墙位移错乱”的 mod 存档 → 墙应该回到正确位置/朝向；
2. 打碎 → 载入别处 → 回来 → 墙看起来完整，再打应该正常从原位碎裂，而不是瞬间一地歪碎块；
3. 如果还有位移，把 `3D 根节点和引用数据不一致` / `读不到 NIF 模板` 那几行发回来。

### 2.11 v0.4.27：为什么“完全回到初始形态”要做这四步

用户的问题原话是：“有没有办法只要载入出去再载入回来，就完全让模型回到初始形态？”
先说结论：**姿态可以 100% 复原，但“初始形态”不止姿态**；v0.4.26 只复原了姿态的一部分，
而且复位的时序本身是错的。下面四件事是这次补上的，也是以后改这段代码的前提。

**① 复位必须发生在“冻结之后”，不能发生在“冻结之前”。**

`ShowIntact` / `ShowFractured` 原来的顺序是：

```text
ResetTransformsToOriginal()   ← 写 node.local + bhkRigidBody::SetPositionAndRotation
SetVisible(...)
SetLayer(kNonCollidable)
SetNodeMotion(kFixed)          ← 到这里才冻结
```

问题在于读档/重进 cell 时碎块**正好是动态的**。日志证据（09:11:35 → 09:11:40）：

```text
09:11:35.238  详细：碎块 'StoneWall_f_02' … 运动类型 = 5        ← 引擎刚建好 3D，是冻结的
09:11:40.031  运动切换 'StoneWall_f_02': 2 -> 5（目标 5，调用结果 成功）  ← 中间被引擎改成了 2
```

也就是说：引擎在 3D 建好之后会把 NIF 里 DYNAMIC 的刚体**重新激活**（`_i` 也一样，它 NIF 里写的
FIXED 也被激活成 2 了）。动态刚体的位姿由 Havok 每帧写回，这时候调 `SetPositionAndRotation`
是在跟模拟抢同一个字段——**写进去的值随时可能被覆盖**。v0.4.27 的 `ResetBodyFromNode`
在自己内部先 `SetNodeMotion(kFixed)` 再写位姿，并在 `ShowIntact/ShowFractured` 冻结完之后
用 `RepairAttachedPose()` 再核对一次（偏 >1 单位就补），日志：

```text
'StoneWall': 冻结后有 N 块碎块的刚体不在原始位姿上（复位被物理覆盖过），已补位   ← warn
  补位：碎块 'StoneWall_f_05' 的刚体原本偏离节点 26.8 游戏单位，已按原始变换摆回  ← debug
```

**② 冻结不会清速度，复位要自己清。**

`SetMotionType(kFixed)` 只改运动类型。上一场模拟留下的线速度/角速度会跟着这块一起“冻结”，
下一次 `SetMotionType(kDynamic)` 一放开就带着它出生（这正好是“第二次碎裂位移怪”的典型症状）。
`ResetBodyFromNode` 结束时调 `ZeroBodyVelocity()`（线速度 + 角速度都清）。

**③ 旋转从来没有被核对过——这是这次最关键的发现。**

日志里能对比的只有位置（`body=` 和 `nodeDelta=`）。09:11 与 09:13 两场碎裂**位置完全一致**
（例如 f_14 两次都是 `body=(262.6,-668.9,-1.5)`、`nodeDelta=0.0`），所以“看起来歪”只可能来自
**旋转**，而旋转从来没进过日志。而 `QuatFromMatrix` 是手写的、跨了两套约定：

| 东西 | 布局 |
|---|---|
| `RE::NiMatrix3`（`NiTransform.rotate`） | 行主序，`entry[row][col]`，`v' = M·v` |
| `RE::hkRotation`（`hkTransform.rotation`） | **列向量**：`col0/col1/col2` 就是三个基向量 |
| `RE::hkQuaternion` | 4 个 float，代码里按 `(x,y,z,w)` 写 |

只要有一处转置/共轭搞反，33 块碎块的朝向就会整体歪掉，而位置日志一个数都不会变。
v0.4.27 的做法不是“赌一个公式”，而是**写完读回来核对**：

```cpp
(void)apply(rotation);                    // 先按现有公式写
ReadBodyRotation(node, body);             // bhkRigidBody::GetTransform
if (RotationDiff(body, node->world.rotate) > 0.05f) {
    apply(conjugate);                     // 差得多就试共轭
    if (共轭更接近) logger::debug("  旋转约定：用共轭四元数才对（差 {:.3f} -> {:.3f}）");
    else           apply(rotation);       // 两个都不对就退回去，只把差值留给日志
}
```

所以：**两种约定都不会比 v0.4.26 更差**；而且下一次日志会直接告诉我们约定到底对不对。
`DescribePhysics` 现在带 `rotDelta=`（刚体旋转 vs 节点世界旋转的最大元素差，正常 `0.00`），
`[释放前] [释放后] [复核 0.7s] [复核 2.5s]` 四种行都会带它。

**④ `bFreezeIntact=0` 时不要顺手把 `_i` 冻上。**

`ResetBodyFromNode` 的“先冻结”是有意为之，但 `_i` 的运动类型归 `bFreezeIntact` 管：
调用时把 `freezeFirst` 传成 `Settings::Get().freezeIntact`，所以关掉冻结的引用仍然按 NIF 走。

**这套改法能保证什么、不能保证什么**：

| 能 | 不能 |
|---|---|
| 姿态（位置 + 旋转）在每次 `ShowIntact/ShowFractured` 后都与 NIF 模板一致，并且**有日志可核对** | Havok 内部的接触/穿透缓存、broadphase 条目无法重置（引擎没暴露） |
| 复位不再被“动态态”吞掉（先冻结再写 + 冻结后补位） | 复位只能发生在**插件拿到控制权的那一刻**——`Pump` 挂在输入事件上，玩家完全不动时不会跑 |
| 残留速度不会带进下一次释放 | 如果存档把**引用本身**的 `data.location/angle` 写坏了，仍然没有原始值可恢复（见 2.10） |

**如果这套之后第二次仍然“怪”**，只剩两条路（见 11.0 的 3/4）：

1. 换掉“补姿势”的思路，让引擎重建 3D（`TESObjectREFR::Set3D(nullptr)` + `Load3D(false)`），
   拿到的是一份全新 NIF 实例——这才是字面意义上的“完全回到初始形态”；代价是
   引用上挂着的其它 3D 子节点（脚本特效、灯光）会一起没掉，而且必须在任务队列里做，
   风险高，**没有实测前不要默认打开**。
2. 让碎块**从一开始就不会动**：把碎块刚体的 Motion System 在 NIF 里写成 FIXED。
   但实测表明引擎在 3D 建好后会**无视** NIF 的运动系统把刚体激活成动态
   （`_i` 的 NIF 就是 FIXED，照样被写成 2），所以这条**单独用不管用**，
   仍要配合 `RepairAttachedPose` / 周期性补位。

### 2.12 v0.4.28：卡在原位的已分离碎块会把整面墙锁死（"打不动"的真根因）

**现象（2026-11-22 09:45:56–09:46:23 实测，用户原话"打了很多下都没变成碎块，被打的碎块也没有动"）**：

- 传送回来打第一下：正常（释放 f_16/f_02/f_03/f_09，画面自然）；
- 继续打：**连续 19 次命中全部不触发**，日志一律是
  `打中的是已经分离的碎块 'StoneWall_f_16' / 'StoneWall_f_31'（阶段=2），不触发新的破坏`。

**这不是 f_01，不是复位，也不是"第二次"特有的。** 链条是这样的：

```text
① 碎块被释放 → motion 5->2、quality=MOVING（日志 ok）
② 但它被还没释放的邻居夹在槽里：0.7s 内速度就被吸收成 0，位置几乎没动
   f_16: 释放时 body=(261.8,-668.8,-0.9) vel=(-4.06,3.75,10.34)
         0.7s   body=(261.9,-668.8,-0.9) vel=(0.01,0.00,0.00)      ← 位移 0.1 Havok（≈7 游戏单位）
   f_31: 0.7s (258.7,-668.3,0.9) → 2.5s (259.4,-667.8,-1.8)         ← 飞出去又弹回来
   （这就是 2.4「MOVING 档下弹射被夹住」，以前只当成手感问题，其实它会卡死整面墙）
③ 这个"卡在原地的已分离块"仍然是离接触点**最近**的一块（`NearestPieceIncludingReleased`）
④ `Break` 1.9) 的闸门：最近那块不是 Attached → 直接 return，**这一击不触发**
⑤ 下一击还打在同一个地方 → 还是它最近 → 还是不触发 …… 直到玩家挪开瞄准
```

**为什么"第一次好、第二次怪"**：跟第几次无关，跟**卡住的那块正好在不在接触点上**有关。

- 第一次打进的是 f_16，它卡在墙中央；但那时墙上有 33 块，你换着角度砍，接触点经常落在
  别的块上（09:44:46、09:44:52、09:45:02 也都有被 f_27/f_12 挡掉的记录）；
- 第二次你在同一块墙面上连续砍，前排被打掉之后，卡住的 f_16/f_31 正好挡在接触点位置上，
  于是**每一击**都被判成"打在已分离块上"——看起来就像墙突然变得打不碎。

**修法（只动 `FractureSystem::Break` 的闸门 + 两个新的 `FractureSite` 方法）**：

1. `FractureSite::PieceSurfaceDistance(index, point)`：接触点到某块包围球表面的距离（负 = 在球内）。
2. 闸门里加例外：最近那块是已分离的，**但接触点旁边还有 Attached 的块**
   （表面距离 ≤ `kStuckPieceOverrideDistance = 64` 游戏单位 ≈ 0.9m）→ 说明玩家打的是墙，
   **不再 return**，继续走选块/连锁/释放。
3. `FractureSite::NudgeReleasedPiece(index, dir, speed)`：给卡住那块**补推一记速度**
   （600 游戏单位/秒 + 上抬 0.25，方向用这一击的 `launchDir`，即"攻击方向 + 表面法线"）。
   **只写线速度/角速度**——硬规则第 4 条允许"动态块只能写速度"，不碰运动类型/位置/quality。
4. 只有当"最近的可碎块"也离得很远（>64）时，才仍旧判"打的是地上的碎块、不触发"，
   也就是 2.3 的保护还在。

**日志（新）**：

```text
'… [0001F217] @Riverwood' 被攻击命中：最近的是已分离的碎块 'StoneWall_f_16'，但墙上 'StoneWall_f_02'
    离接触点只有 12.3，按“打墙”处理（并补推卡住那块）              ← debug，说明例外生效
  补推卡住的碎块 'StoneWall_f_16': 速度=(4.10,-2.30,3.60)（Havok，方向=(0.35,-0.20,0.10)）  ← info
'…' 被攻击命中：打中的是已经分离的碎块 'StoneWall_f_16'（阶段=2，最近的可碎块距离 138.4），不触发新的破坏
                                                                    ← 距离 >64，仍旧按 2.3 拦
```

**已知限制 / 下一步**：

- 补推用的是固定的 600 游戏单位/秒，没走 JSON 的 `launchSpeed`（那是按块配置的）。
  如果实测发现"推了还是卡"，先把这个常量调大（或在 `makeLaunch` 里复用同一份力度）。
- 如果被推的那块已经把接触点让开了，但下一次命中的接触点仍然落在它上面，说明它卡得比
  `fReleaseRadius` 还死——这时可以试 `fReleaseRadius=120~200`（一次放一片，邻居不会把它夹住），见 2.4 方案 B。
- **彻底解决"夹住"仍是 2.4 方案 A**（Blender 里把碎块凸包内缩 1~2 游戏单位），
  那才是让碎块第一次就能飞出去的办法；v0.4.28 只保证"夹住了也不会锁死整面墙"。

### 2.13 v0.4.29：把"为什么总选中角落那块"变成可读的数据

**现象（09:57:52 起的第二场，v0.4.28）**：传送回来后，**每一次命中都返回 `StoneWall_f_01`**：

```text
09:57:58.431  contact=(18237.7,-46857.0,-60.1)  打中的是固定碎块 'StoneWall_f_01'
09:57:59.982  contact=(18270.8,-46837.6,-19.3)  打中的是固定碎块 'StoneWall_f_01'
09:58:20.348  contact=(18250.3,-46838.9,-14.7)  打中的是固定碎块 'StoneWall_f_01'
09:58:32.148  contact=(18339.7,-46786.5,-47.0)  打中的是固定碎块 'StoneWall_f_01'
…
```

接触点遍布整面墙（z 从 -7 到 -92），f_01 只是一个角落块（`world=(18255.0,-46870.8,-138.9)`）。
**第二场里它一次都没被真正打中过，却次次都是"最近的一块"。**
第一场（09:56:45–09:57:17）33 次命中里 f_01 一次都没当过最近块 —— 所以这是**第二次特有**的。

**已排除的（有数据）**：

| 嫌疑 | 数据 | 结论 |
|---|---|---|
| 旧 `FractureSite` / 旧节点指针 | 第二场是**全新扫描**（`延迟重试: 已接管`，33 块全部重新发现、`inWorld=是`） | 排除 |
| 复位不准 | `[状态快照]` 里 f_01 在 **09:56:52 / 09:57:52 / 10:00:04 / 10:02:55** 四次访问中 `local=(84.0,46.5,29.7) world=(18255.0,-46870.8,-138.9) 刚体=(260.8,-669.7,-2.0)` **完全一致**；`rotDelta` 全 0.00 | 排除 |
| 坐标空间混用 | 接触点、`PieceBoundCenter`、`world` 全是世界坐标（游戏单位）；`nodeDelta=0.0` | 未发现问题 |
| 锁定块挡住 | 是它挡的，但"为什么每次都是它"才是问题 | 现象，不是根因 |

**剩下的唯一嫌疑：选块用的 `cleanBound`（`cleanBoundLocalCenter / cleanBoundRadius`）在第二场被算坏。**
`RecaptureCleanBounds()` 在每次 `ResetTransformsToOriginal()` 末尾对 33 块重抓一遍
（`node->UpdateWorldBound()` → 存 `worldBound.center/radius`）。只要其中一次抓到了**被撑大/错位**的
`worldBound`，这块的"表面距离"就会永远最小 —— 表现就是"不管打哪儿都选中它"。
f_01 是唯一**永远不释放**的块，也是唯一在第二场里必定还挂在 `_f` 上的旧状态块，所以它最可疑。

**v0.4.29 加了两张诊断表（只写日志，不改行为）：**

1. `LogPieceTable(tag)`：每次 `ShowIntact()` / `ShowFractured()` 之后打 33 行，每块两行：
   ```text
   #1 'StoneWall_f_01' stage=0 locked=1 released=0 motion=5 quality=1 inWorld=是 hasClean=1
       local=(84.0,46.5,29.7) world=(18255.0,-46870.8,-138.9) liveBoundC=(…) liveR=…
       cleanLocalC=(…) cleanR=… cleanR=… 判定用 center=(…) R=…
       body=(260.8,-669.7,-2.0) nodeDelta=0.0 rotDelta=0.00
   ```
   两张表（第一次 `ShowIntact 后` vs 传送回来 `ShowIntact 后`）逐块对比即可定性。
2. `LogPickCandidates(contact)`：每次命中前打 5 行，按"包围球表面距离"排序：
   ```text
   选块候选（接触点 world=(…)，按包围球表面距离，共 33 块，前 5 名）：
     1. 'StoneWall_f_01' distance=-80.3 stage=0 locked=1 center=(…) R=…   ← 半径/中心离谱会在这里暴露
     2. 'StoneWall_f_22' distance=12.4 …
   ```
   判读：**第 1 名的 `R` 如果是几百（正常几十）、或者 `center` 落在墙中心而不是角落 —— 就是 `cleanBound` 坏了。**

**行为上的一处改动（顺带）：锁定块不再堵墙。**
v0.4.28 的 64 单位例外原来只对"已分离块"生效；v0.4.29 把**锁定块**也纳入同一规则：
接触点 64 单位内还有可碎块 → 按"打墙"处理（锁定块本身仍然不动、也不补推）。
所以即使 `cleanBound` 还没修好，**打墙也能继续碎**，不会卡死。

**下一步**：等实测的 `碎块表` + `选块候选`。
- 如果第二场 `f_01` 的 `cleanR` 明显大于第一场 → 直接改 `RecaptureCleanBounds`：
  只对"位姿刚被重置过"的块重抓，或者干脆**只在 `Discover` 时抓一次**，`ResetTransformsToOriginal`
  里不要重抓（用重置后的 `world` 反推中心即可，半径保持不变）。
- 如果 `cleanR` 两场一样，但 `center` 不同 → 问题在 `UpdateWorldBound()` 到 `worldBound.center` 的链路，
  下一步就打印 `worldBound` 和 `UpdateWorldBound` 前后的原始值。

### 2.14 v0.4.30：选块用的包围球"中心"是垃圾（"总选中 f_01"的真根因）

**结论（2026-11-22 10:20–10:22 实测，v0.4.29 的碎块表直接给出）：**

同一块 `StoneWall_f_09`，两次访问的同一行：

```text
第一次   10:20:55  local=(56.5,3.5,126.4) world=(18268.6,-46820.7,-42.8)
                   liveR=42.0  liveBoundC=(18269.5,-46814.0,-52.8)   ← 正确
传送回来 10:21:57  local=(56.5,3.5,126.4) world=(18268.6,-46820.7,-42.8)   ← 逐字节一致
                   liveR=42.0  liveBoundC=(16689.8,-45067.7,-316.4)  ← 偏了 2085 单位
```

**32/33 块都这样**，只有 f_01（唯一的锁定块、永远不释放）两次都对。差异幅度 75 ~ 1783 单位。

`cleanBoundLocalCenter = world.Invert() * liveBoundC`，所以第一场算出来是对的、第二场是垃圾；
`PieceBoundCenter = world * cleanBoundLocalCenter` 于是把垃圾中心当成"碎块在哪"。

后果链：

```text
所有 33 块的"表面距离"都变成 100+（正常应该是 0 左右，甚至负数）
  → NearestPieceIncludingReleased 里最小的那个 = 垃圾中心恰好最近的块（常常是 f_01）
  → 闸门判"打中的是固定碎块 f_01" → 这一击不触发
  → 下一击还是它 → 整面墙再也打不碎
```

对照数据（同一场第二场）：

| 接触点 | 第 1 名距离 | 第 2 名距离 | 应然 |
|---|---|---|---|
| (18331.8,-46825.5,-42.8) | f_01 84.6 | f_06 128.5 | 应该有块 ≈0 |

而第一场同样位置：`1. f_04 -12.5 / 2. f_23 -6.2 / 3. f_22 -3.9`（负数 = 接触点就在球的边缘/内部）。

**为什么会这样**：碎块节点的 `worldBound.center` 在"3D 重建 + 冻结 + 复位"之后**没有被重算**，
里面是旧值/未初始化值；`worldBound.radius` 是引擎按几何算的，所以半径一直是对的。
`UpdateWorldBound()` 也没有把它修正（v0.4.29 的 `RecaptureCleanBounds` 就是调它之后抓的，
抓到的仍然是垃圾）。**这不是复位、不是 3D 缓存、不是坐标空间换算，也不是旋转。**

**修法（v0.4.30，一行数据来源）**：

```cpp
RE::NiPoint3 PieceBoundCenter(const PieceState& a_piece)
{
    // 刚体位姿是权威的（nodeDelta 一直是 0.0），而且它不依赖 worldBound
    float body[3]{};
    if (a_piece.body.hasRigidBody && GetBodyWorldPosition(a_piece.node.get(), body)) {
        const float inverse = WorldScaleInverse();      // Havok -> 游戏单位（≈70）
        return RE::NiPoint3{ body[0]*inverse, body[1]*inverse, body[2]*inverse };
    }
    ...  // 没有刚体才退回 cleanBound / world.translate
}
```

- 半径仍用 `cleanBoundRadius`（两次访问完全一致，是对的）；
  v0.4.23 的"VFX 撑大包围球"问题对**半径**仍然成立，所以 cleanRadius 保留。
- 中心的语义变成"刚体原点"而不是"几何中心"，两者对碎块通常差 <20~30 游戏单位
  （小于半径），对选块没有影响；实测第一场 f_09 两者差 19。
- 碎块表新增 `boundCenterDelta=`：`worldBound.center` 和刚体中心的偏差，
  **>200 会标 `← worldBound 中心不可信`**，下次一眼就能看出这个问题有没有回来。

**回归验证（下一次进游戏）**：

1. 打墙 → 传送出去 → 回来 → 再打。两场的 `选块候选` 第 1 名距离都应该是 **0 左右**（甚至是负数）；
2. 碎块表里 `boundCenterDelta` 第二场仍然会很大（说明引擎确实没修），
   但 `判定用 center=` 两场应该一致；
3. 第二场不再出现"打中的是固定碎块 f_01"（除非真的瞄准 f_01 且旁边 64 单位内没有可碎块）。

### 2.15 v0.4.31：存档安全审计结论（含两处修复）

按"这个 mod 会不会坏存档 / 会不会崩"做了一次全量审计。结论先放这里：

> **它不可能写坏存档。** 插件从不写 `TESObjectREFR::data`（位置/角度/缩放）、
> 从不改 Form 记录、**没有任何序列化**（没有 SerializationInterface、没有 co-save），
> 所以存档文件里根本不含本插件的数据。
> 真正的风险只在**运行期对象生命周期**（崩溃 / 泄漏），不在存档格式。

**核实过的事实（逐条有代码依据）**：

| 项 | 结论 |
|---|---|
| 线程 | 全部在**主线程**：事件回调 + `SKSE::GetTaskInterface()->AddTask`。没有 `std::thread`/`std::async`/自建线程 → **保存期间不会有并发改状态** |
| 写引用数据 | 无。只写 `NiAVObject::local/world`、`bhkRigidBody` 位姿/速度/quality/层 |
| Havok 重注册 | 无 `MoveToWorld` / `RemoveFromCurrentWorld` 调用（只有一条注释） |
| 延迟队列 | `_pendingReleases/_pendingForces/_resets/_retries` 全部只存 **FormID + RefHandle**，到点用 `LookupByHandle` 现查 + 校验 FormID → 不会悬空 |
| 特效控制器 | `FadeTickController` 只持 **int token**；`g_active` 是 vector，但查表按 id 线性扫描 → 不存在"vector 扩容导致悬空指针" |
| 特效模型路径 | `InternModelPath` 用 `static std::unordered_set<std::string>`（节点式容器，`c_str()` 稳定）→ `BSTempEffectParticle::modelName` 不会悬空 |
| map key | `_entries` 的 key 是 `TESObjectREFR*`，**所有遍历都已确认不解引用 key**（唯一一处 `BreakAlongForce` 已在本版改掉） |
| 卸载 | `OnReferenceUnloaded(formID)` 按 formID 清全部 5 个容器（比较的是 entry 里存的 formID，不解引用 key） |

**本版修掉的两处（都是"条件性"问题，不是必现）**：

1. **读档前没有清状态**（此前 `main.cpp` 只注册事件、没有 SKSE 消息监听）。
   后果：读档时旧世界的 `Entry` 还在，里面 `NiPointer<NiAVObject>` 会把旧 3D 子树
   （连同 Havok 刚体）一直留在内存里；旧 `TESObjectREFR*` 在新世界可能已失效。
   修法：注册 `SKSE::MessagingInterface` 的 `kPreLoadGame` / `kNewGame` →
   `FractureSystem::ResetAllState()`（清 entries + 4 个队列 + 施法瞄准 + 挥动缓存 + 全部特效）。
   **只丢内存缓存，不冻结碎块、不禁用保存、不写盘。**
2. **`BreakAlongForce` 解引用 map key**（龙吼冲击波那条路）。
   后果：如果某个引用的 unload 事件没到，key 悬空 → 拿它去发射线 = use-after-free。
   修法：改用 `LookupByID(entry.formID)` 现查，并校验 `Get3D() == entry.root`。

**没修、只记录（都是理论风险或影响极小）**：

| 风险 | 位置 | 等级 | 说明 |
|---|---|---|---|
| 卸载事件缺失时 `_entries` 残留 | `FractureSystem::OnReferenceUnloaded` | 中 | 读档已兜住；单纯 cell 卸载若漏事件，会残留 1 份 3D（内存），不会崩 |
| 特效最长可多活 30s | `Vfx::UpdateVfx` 硬上限 | 低 | `g_active` 的 parent NiPointer 会保活 ref 根节点；上限 30s，读档时已清 |
| `cellWorld` 缓存裸 `bhkWorld*` | `FractureSite::cellWorld` | 低 | 只有 `ReleaseAlongRay()` 用，而**该函数没有任何调用点**（死代码，建议删） |
| 多单元 NIF 的 site 选择用 `_i.worldBound` | `FractureSystem::Break` 1) | 中 | 和 2.14 同一类问题（bounds 可能不可信）；石墙只有 1 个 site，暂无影响 |
| 排队释放用 `siteIndex/pieceIndex` | `_pendingReleases` | 低 | 120ms 窗口内若重新 `Discover`，索引可能指向别的块；有 `Find(ref)` + 边界检查，不会越界 |
| 挥动节点 2 秒复验 | `FractureSystem::SampleAttackSwing` | 低 | 玩家 3D 重建后、同一地址复用 + 2s 内，理论上会读一次旧节点 |

**压测方案（建议按顺序）**：

1. **保存/读档循环** ×10：打碎 → 立刻保存（碎块还在飞就保存）→ 读档 → 传送走再回来；
   观察日志有无 `读档前: 已丢弃 N 个引用记录`，以及有没有 CTD。
2. **传送循环** ×20：`coc Riverwood` ↔ `coc Whiterun`，每次回来打两下；
   观察进程工作集（任务管理器）是否单调上涨。
3. **长时间破坏**：同一面墙打碎 → `Restore`（等 `resetDelaySeconds`）→ 再打，循环 200 次；
   看 `VFX: 回收 #N` 是否每次都有对应，`g_active` 不应持续增长。
4. **特效满场**：`attach_vfx` 配 20s 寿命，一次释放 8 块，然后立刻传送走；回来确认没有残留烟雾。
5. 全程开 `bVerboseLog=1`，结束后 grep `强制回收|超过寿命 5s|清空|异常`。

**Havok 物理安全（逐条核对，2026-11-22）**：

| 检查项 | 结论 | 依据 / 位置 |
|---|---|---|
| 动态刚体离开 Cell 是否注销 | **引擎负责，插件不碰**；v0.4.32 起在 `TESCellAttachDetach(attached=false)` 里丢掉入口，避免我们保活旧 3D | `Events.cpp CellAttachEventSink::ProcessEvent` |
| 物理对象销毁前是否从 World 移除 | **插件从不销毁物理对象**（只摘特效节点；特效 NIF 没有刚体）。世界销毁由引擎做 | `Vfx::ClearAll` / `UpdateVfx` 只做 `DetachChild` |
| 刚体销毁但队列仍留指针 | **不存在**：全项目没有任何成员保存 `bhkRigidBody*` / `hkpRigidBody*`；队列只存 FormID+Handle，`Entry` 存 `NiPointer<NiAVObject>` | `FractureSystem.h` 全部 struct |
| 是否重复添加到 World | **没有**：`MoveToWorld` / `RemoveFromCurrentWorld` 零调用 | 全项目 grep |
| 传送回来是否新建物理对象 | **是**：引擎建新 3D → 入口已被卸载事件丢弃 → 重新 `Discover`（日志 `延迟重试: 已接管` + 新碎块表） | `OnReferenceLoaded` |
| 异步物理回调访问已销毁对象 | **没有异步回调**：未注册任何 `hkpWorld` 监听/接触回调；全部同步在主线程 | `hl` 无 `addEntityListener` 等 |

**唯一残留的 Havok 相关裸指针**：`FractureSite::cellWorld`（`bhkWorld*`），
只被**死代码** `ReleaseAlongRay()` 使用（无调用点）→ 建议下次直接删掉这两块。
另：**不要把带碰撞的 NIF 当特效模型**（`impact_vfx`/`attach_vfx`）—— 特效节点是靠引用计数
销毁的，带 `bhkRigidBody` 的节点可能在销毁时仍挂在 Havok 世界里。

### 2.16 v0.4.33：完整模型消失 / 打一下就没了（可见性快照取自碎块态）

**用户报告（2026-11-22 12:0x）**：

1. 把墙打成碎块态 → **存档 → 读档**：那面墙的 NIF **整个不见了**；同样 NIF 的其他墙看起来正常，
   但一打它们就**直接消失**（不是变碎块）。
2. 打碎后**进旁边室内再出来**：同样的现象。
3. 传送到很远再回来（或等cell真正重新加载）→ 一切恢复。

**根因：`Discover` 把"当前实例的可见性"当成了"作者的出厂可见性"。**

```cpp
void CollectNodeVisibility(...) {
    a_out.push_back(NodeVisibility{ node, node->GetAppCulled() });   // ← 快照来源是"实例当前状态"
}
...
ShowIntact()   → SetVisible(intactNodes, true)  → SetAppCulled(originalHidden)
ShowFractured()→ SetVisible(pieceNodes,  true)  → SetAppCulled(originalHidden)
```

正常情况下 Discover 跑在"刚建好的 3D"上（`_i` 可见、`_f` 被 NIF 作者设为可见但被插件隐藏），快照是对的。
但下面两种情况 Discover 会跑在**已经处于碎块态**的实例上：

- 读档 / 进出邻近 cell 时，**同一份 3D 实例被复用**（cell 没被卸载，只是 3D detach→attach）；
  入口在卸载事件里被丢掉了（v0.4.31/32），回来时走 `Discover` 而不是"复用旧入口"；
- 此时 `_i` 是 culled（碎块态），`_f` 是可见的。

于是快照记成"`_i` 隐藏 / `_f` 可见"，之后：

| 后续动作 | 结果 |
|---|---|
| `ShowIntact` | 按快照把 `_i` 继续藏起来 → **整面墙消失** |
| 命中 → `ShowFractured` | 把 `_i` 藏起来、`_f` 按快照**也藏起来** → **打一下就没了** |

传送很远之后引擎真正重建 3D，快照重新来自干净实例 → 恢复正常。

**修法（三条，互相兜底）**：

1. **可见性以 NIF 模板为准**（和 2.10 的变换一样）：
   `CollectTemplateNodes` 现在同时收集 `local` + `GetAppCulled()`，
   `FractureSite::SetOriginalVisibilityFromMap()` 在用模板 local 覆盖的同时覆盖
   `NodeVisibility::originalHidden`。模板是 `BSModelDB::Demand` 的只读缓存，永远是出厂状态。
2. **`ShowIntact` 自愈**：如果 `_i` 仍然是 culled，强制显示 + warn：
   `完整模型在 ShowIntact 后仍是隐藏的，已强制显示（可见性快照可能取自碎块态）`。
3. **`ShowFractured` 自愈**：如果 `_f` **一个可见节点都没有**，强制全部显示 + warn：
   `碎块态没有任何可见节点，已强制显示全部 N 个（可见性快照可能取自完整态）`。
   这就是"打一下墙没了"的直接补丁。
4. **新增 INI 键 `bForceIntactOnLoad`（默认 1）** + `kPostLoadGame` / `kNewGame` →
   `FractureSystem::ForceAllIntact()`：读档 / 新游戏之后，把所有已接管的单元
   **强制恢复成完整模型**（用户明确要的这个功能）。日志：
   `读档后: 已把 N 个可破坏单元强制恢复成完整模型（其中 N 个确认可见）`。
   只改可见性 + 冻结，**不写存档、不禁用保存、不动物理世界**。

**INI 现在 34 个键**（新增 `bForceIntactOnLoad=1`，部署副本 `2A04540F`）。

**验证**：

1. 打碎 → 立刻存档 → 读档：墙应该是**完整**的（不是消失），日志有 `读档前: 已丢弃…` 和 `读档后: 已把 N 个…恢复成完整模型`。
2. 打碎 → 进旁边屋子 → 出来：同样应是完整模型；若出现自愈 warn，说明可见性快照仍然不对，把那行发回来。
3. 正常情况下**不该**再出现 `ShowIntact 后仍是隐藏` / `碎块态没有任何可见节点` 这两条 warn。

### 2.17 v0.4.34：视觉恢复了，但没有碰撞（碰撞层也是"实例快照"）

**用户报告（2026-11-22 12:3x，v0.4.33 之后）**：

1. 读档后，被打过的墙**看起来**是完整模型，但**没有碰撞**（打不到、走不过去？实际是打上去不触发）。
2. 旁边同样 NIF 的墙：**第一次攻击能检测到**，然后**立刻也失去碰撞**。

**根因：和 2.16 是同一个病，只是这次错的是"碰撞层"。**

`Discover` 里两处快照都取自**实例当前状态**：

```cpp
site->intactBody.originalLayer = node->GetCollisionLayer();          // 碎块态时 = 15
state.body.originalLayer       = a_piece->GetCollisionLayer();       // 隐藏时   = 15
```

而 v0.4.33 之后（入口在 cell detach / 读档时被清掉），`Discover` 会跑在**已处于某状态**的实例上：

| 实例当时的形态 | `_i` 的层 | 碎块的层 | 快照结果 | 后果 |
|---|---|---|---|---|
| 碎块态（被打过的墙） | 15 | 1（可见） | `_i` 原层=15 | `ShowIntact` → 墙**看得见、没碰撞** |
| 完整态（没打过的墙） | 1 | 15（隐藏） | 碎块原层=15 | 第一次命中→`ShowFractured`：`_i`→15，碎块→15 → **整面墙没有碰撞** |

这正好对上两条报告（"恢复完整但没碰撞" / "第一次能打，然后失去碰撞"）。

**修法（和 2.16 同一套思路：以 NIF 模板为准 + 自愈）**：

1. `TemplateNode` 增加 `layer`：`CollectTemplateNodes` 用 `TemplateCollisionLayer()` 读模板节点的层，
   只接受 `1..63` 且 `!= 15`（`kNonCollidable` 一定是插件自己设的，不可能是出厂值）。
2. `FractureSite::SetOriginalLayersFromMap()`：用模板层覆盖 `intactBody.originalLayer` 与
   `piece.body.originalLayer`（`ApplyTemplateLocals` 里和 local/可见性一起调用）。
3. **`ShowIntact` 自愈**：如果 `intactBody.originalLayer == kNonCollidable` → 按 `kStatic(1)` 恢复 + warn。
4. **`ShowFractured` 自愈**：每块如果 `originalLayer == kNonCollidable` → 按 `kStatic(1)` 恢复，
   最后一条 warn：`N 块碎块的"原始碰撞层"是 kNonCollidable（多半是碎块态快照），已按 kStatic(1) 恢复`。

> 为什么强制 1（kStatic）是安全的：按第 0 节的结论，碎块/完整模型的层 1 本来就能和地形、
> 静态世界正常碰撞；层 15 是插件为了"隐藏时不挡路"临时设的，永远不该被当成出厂值。

**验证**：

1. 打碎 → 存档 → 读档：墙是完整的，**而且能打到**（`碰撞射线诊断: 'StoneWall' -> 命中完整模型`，不是"未命中"）。
2. 打碎 → 进旁边屋子 → 出来：同上。
3. 打一面没动过的墙：正常碎、碎片有碰撞（能落地不会穿过地面）。
4. 日志里**不该**再出现那两条 `原始碰撞层是 kNonCollidable` warn；
   如果出现，说明模板的层读不到（把该行 + 上一行 `从 NIF 模板取到 … 个带层` 发回来）。

### 2.18 v0.4.35：闸门距离变成 INI 键 `fStuckPieceOverrideDistance`

原来 `FractureSystem::Break` 里是函数内常量：

```cpp
constexpr float kStuckPieceOverrideDistance = 64.0f;  // 游戏单位（≈0.9m）
```

现在：

```ini
[Fracture]
; 命中闸门的"按打墙处理"距离（游戏单位，70 ≈ 1 米）。0 = 只在接触点落在可碎块包围球内才放行。
fStuckPieceOverrideDistance=64
```

- 默认值不变（64），旧 INI 不写这个键也照旧工作；
- 解析时 clamp 到 `0 .. 4096`；
- 作用：最近那块是**锁定块 / 已分离块**时，如果接触点在这个距离内还有"未锁定且 Attached"的块，
  就按"打墙"处理继续碎裂；否则判"打中固定块"直接返回。

**什么时候需要调**：

| 场景 | 建议值 |
|---|---|
| 整栋房子只有一小块可碎，不想"砍左边、右边掉" | `32`（甚至 `0`，只认包围球内部） |
| 大型建筑，可碎块离表面比较远（厚墙/门廊） | `96 ~ 160` |
| 默认石墙 | `64` 不用动 |

日志里现在会带阈值，方便对照：

```text
'…' 被攻击命中：最近的是固定碎块 'House_f_01'，但墙上 'House_f_02' 离接触点只有 41.2（阈值 64），按“打墙”处理
```

---

### 2.19 v0.4.36：改名 FractureFramework（DLL / INI / 日志）

| 东西 | 旧 | 新 |
|---|---|---|
| 插件 DLL | `SkyrimNativeLab.dll` | **`FractureFramework.dll`** |
| 配置 | `SkyrimNativeLab.ini`（33-35 键） | **`FractureFramework.ini`**（内容不变） |
| 日志 | `B:\My documents\My Games\Skyrim.INI\SKSE\SkyrimNativeLab.log` | **`...\SKSE\FractureFramework.log`** |
| 日志首行 | `==== SkyrimNativeLab 0.4.35 ====` | `==== FractureFramework 0.4.36 ====` |
| 工程 | `project(SkyrimNativeLab)` / target `SkyrimNativeLab` | `project(FractureFramework)` / target `FractureFramework`（产物名跟 target） |

**做了什么**：

1. `CMakeLists.txt`：`project()` 和 `add_commonlibsse_plugin()` 的 target/NAME 都改成 `FractureFramework`
   → 产物变成 `build2\Release\FractureFramework.dll`（旧的 `SkyrimNativeLab.dll` 被 `--clean-first` 清掉）。
2. `main.cpp`：日志文件 `FractureFramework.log`，首行版本横幅同步改名。
3. `Config.cpp`：`ResolvePath()` 优先找 `FractureFramework.ini`；
   **找不到时回退到旧的 `SkyrimNativeLab.ini`**（并在日志里 warn 一行），
   所以老安装不会突然"配置全丢、全部走默认值"。
4. 部署目录：旧的两个文件**已删除**（两个 DLL 同时存在会被 SKSE 各加载一次 = 双重事件、双重破坏）。
5. 现有日志文件已从 `SkyrimNativeLab.log` 改名为 `FractureFramework.log`（内容保留，下次启动照常截断）。

**注意**：

- 如果 MO2 里还留着旧 `SkyrimNativeLab.dll`（比如另一个 mod 文件夹），**必须删掉**，否则两套一起跑；
- `_rollback_keep\` 里 v0.4.35 及更早的快照文件仍叫 `SkyrimNativeLab_0.4.xx.dll`，那是历史产物，不用改名；
- 文档里 v0.4.36 之前提到的 `SkyrimNativeLab.*` 都是当时真实的文件名。

**验证**：进游戏看日志第一行是 `==== FractureFramework 0.4.36 ====`，
`Config: 已读取 …\FractureFramework.ini` 且**没有** `用的是旧文件名` 的 warn。

### 2.20 v0.4.37 + 脚本 v3.18：完整模型（`_i`）多形状 → 单碰撞体

**背景**：以前所有资产都是"`_i` 下面只有一个 `BSTriShape`"。如果完整模型是**多个**
`BSTriShape`（比如整栋房子拆成好几块网格），有两处会出问题：

1. **插件只管理 `_i` 节点自己那颗刚体**（`HasRigidBody(intactRoot)`）。
   子节点各自带的 `bhkCollisionObject` 既不会被换层、也不会被冻结 →
   隐藏完整模型后它们仍然可碰撞（隐形墙），而且 `OwnsBody()` 不认识它们
   （射线打上去会被当成"别人的碰撞体"，反复穿透重试，甚至 `算不出接触点`）。
2. **Blender 脚本的 `4b` 只取第一个子形状**生成 MOPP → 碰撞只有"半个房子"。

**结论（用户拍的板）**：走 **`_i` 单碰撞体** 路线 —— 完整模型本来就是一个整体，
碎块才需要细粒度；多碰撞体在玩法上没有任何收益（切碎块态时反正是一次性整组关掉）。

**改了什么**：

- **插件 v0.4.37（只加诊断，不改行为）**：`Discover` 时扫 `_i` 的子树，
  如果发现带刚体的子节点就 warn：
  ```text
  'StoneWall': 完整模型 'House_i' 的子树里有 3 个带碰撞体的子节点（'Mesh_A', 'Mesh_B', 'Mesh_C'）——
  插件只管理 'House_i' 自己那颗刚体，隐藏完整模型后这些碰撞体仍然存在（会变成隐形墙）；
  建议把它们的碰撞合并成 'House_i' 上的单颗刚体
  'StoneWall': 完整模型 'House_i' 自己没有碰撞体、只有子节点有 —— 隐藏后无法退出碰撞，
  碎块会被关在看不见的实心壳里；请给 'House_i' 加一颗覆盖全部形状的碰撞体
  ```
- **Blender 脚本 v3.18**：
  - 新增 `_intact_mesh_nodes()`（收集 `_i` 子树里**所有**网格，支持中间夹 `NiNode`）；
  - 新增 `_mesh_verts_in_root_space()`（逐级乘父节点变换，把顶点换算到 `_i` 的局部空间）；
  - `_swap_intact_collisions()` 现在把所有形状的顶点/三角形**合并**成一份 MOPP，
    日志变成 `'House_i' 的碰撞换成三角网：3 个形状 / 1520 顶点 / 3040 三角形，材质 0x…`；
  - 旧函数 `_intact_mesh_node()` 保留（返回第一个），避免其它调用点报错。
- **Blender 脚本 v3.19（2026-11-22 14:0x，用户实测反馈）**：v3.18 只改了 `4b`（事后转换），
  **`1. 生成完整模块` 那条路径还是"每个网格一个碰撞体"** —— 用户多选网格点第 1 步，
  得到 N 个 `bhkConvexVerticesShape_<name>_i`。v3.19 改为：
  - `_world_bbox_center()`：多网格的 `_i` 原点用**世界 AABB 并集中心**（以前会被放到最后一个网格的中心）；
  - `_make_merged_collision_mesh()`：把所有选中网格的顶点/三角形并进**一份**碰撞网格（世界空间、中心归零）；
  - 一个 `_i` 只生成**一个** `bhkConvexVerticesShape_<name>_i`；
  - 重复点按钮时先删掉同名/`.001` 这类旧碰撞体与 `CollisionLink` 约束（幂等，不会越点越多）；
  - 单个网格的行为保持不变。

**正确的资产结构**：

```text
House_i (NiNode)   ← 只在这里挂 1 个 bhkCollisionObject（合并后的 MOPP / 压缩网格）
├── Mesh_0 (BSTriShape)
├── Mesh_1 (BSTriShape)
└── Mesh_2 (BSTriShape)
```

注意 MOPP 要覆盖**全部**形状的三角形（不要用简化盒体代替，接触点是从这个面取的）；
MOPP 是单面碰撞，屋里往外打要确认三角形朝向。

**部署状态（2026-11-22 13:5x）**：`FractureFramework.dll` 被某个进程占着没能覆盖，
新文件已放在部署目录下的 `FractureFramework.0.4.37.new`。等游戏/MO2 关掉后执行：

```powershell
$dst = "A:\Skyrim Creation Kit Mods\mods\test plugin\skse\plugins"
Move-Item "$dst\FractureFramework.dll" "$dst\FractureFramework.old.dll" -Force
Move-Item "$dst\FractureFramework.0.4.37.new" "$dst\FractureFramework.dll" -Force
Remove-Item "$dst\FractureFramework.old.dll" -Force
```

（**历史记录：那次换 DLL 当时被占用，后来已经部署成功** —— 2026-11-22 15:06 的日志首行是
`==== FractureFramework 0.4.37 ====`，部署目录哈希 `FB6A8426`。当前部署的是 v0.4.51 `AFB51A67`。
脚本 v3.18 早已同步；当前 addons 里是 v3.24。）

### 2.21 v3.20：每个碰撞体可选"凸包 / 三角网(MOPP)"，以及"锁定块能不能用 MOPP"

**功能**：刚体面板新增 `碰撞形状 Collision Shape`（和 Motion System / Quality 一样，**每个碰撞体各自一份**）：

| 值 | 生成的形状 | 用在哪 |
|---|---|---|
| `CONVEX`（默认） | `bhkConvexVerticesShape` | **会变成动态刚体的碎块**（Havok 不支持动态三角网） |
| `MOPP` | `bhkMoppBvTreeShape`（三角网） | **永久静态的块**：完整模型 `_i`、锁定碎块（motion system 4-7） |

导出后由 `_apply_requested_mopp()` 处理：
- 只转换"运动系统不是 DYNAMIC/SPHERE/BOX/THIN_BOX"的节点；
- 动态的会被**跳过并打印原因**（绝不为了"能转"而改运动系统）；
- 转换时用该节点**子树下所有网格合并**成一份三角网（和 `4b` 同一套 `_mopp_from_node()`）；
- 面板上能看到每个节点自己的选择，导出时日志会写 `逐节点 MOPP：转换 N 个，…`。

**"锁定碎块能不能用 MOPP"——能，而且正是它最合适的场景：**

- 锁定块在 JSON 里是 `"motion_system": 5`，插件 `locked=true` → `ReleasePiece` 直接拒绝，
  **永远不会被切成动态**；`ShowFractured` 只会给它换层 + 冻结。静态刚体用三角网完全合法。
- 所以"一直静态的碎块"用 MOPP 没有副作用，还能拿到 `_i` 同款的三个好处：
  ① 不会因为薄凸包被法术/箭穿过；② 命中判定更准（每三角形）；③ 每三角形带材质 → 有 impact decal。
- **前提（三件事必须一致）**：
  1. 面板 `Motion System = FIXED`（或 KEYFRAMED），`Quality Type = FIXED`；
  2. 重新导出 **JSON**，确认该块有 `"motion_system": 5`（脚本 v3.17 起会写，并从关系网里移除）；
  3. 插件只读 JSON —— 只改 NIF 不重导 JSON，插件会当它是动态块，试图 `SetMotionType(kDynamic)`
     → **动态 + 三角网是 Havok 不支持的组合**，表现会很不确定。

**一个需要实测确认的风险**：引擎在 cell 加载完成后会把 NIF 里的刚体重新激活成动态
（v0.4.27 实测连 FIXED 的 `_i` 都被设成 2 过一次）。`_i` 本来就是 MOPP 而且没出过事，
但"一堆 MOPP 锁定块同时被短暂激活"值得打一场看日志/看现象。如果发现卡住或乱飞，
先把那几块改回 `CONVEX` 对照。

### 2.22 v0.4.38 → v0.4.51：一个 NIF 里"普通模型部分"（`otherparts`）读档后消失 / 掉走 / 不修 —— **已解决（2026-11-22 17:14 实测通过）**

> **结论速览（先看这段就够）：**
>
> 1. **引擎行为**：读档 / cell 激活后，Skyrim 会把 NIF 里的刚体（包括作者写成 FIXED 的）
>    重新激活成动态。**不是 mod 干的**（插件在这条线之前从不对 `otherparts` 调 `SetMotionType`）。
> 2. **为什么偏偏它掉走**：插件只冻结 `_i` 和碎块，`otherparts` 是"兄弟节点"、没人管 →
>    它带着一颗巨大的 **MOPP（三角网）** 刚体变成动态 → 瞬间被挪到一两千单位外 / 滚到旁边。
>    "动态 + 三角网"本来就是 Havok 不支持的组合。
> 3. **修法**：每次 `ShowIntact`（3D 附着）+ 每 500ms 定时 `Pump` 里做**兄弟节点体检**
>    （`RepairSiblings`）：重算子树 world/bound，把"**三角网**刚体且已偏离模板位置"的节点
>    拉回模板 local、冻结、刚体对齐、清速度、恢复碰撞层。
>    **凸包类动态装饰不碰、KEYFRAMED(4) 动画体不碰。**
> 4. **"必须走近才修"的真正原因不是修复，而是发现**：引用在**相邻 cell** 里、肉眼可见、
>    但 `ForEachReference` / `ForEachReferenceInRange` 都只枚举"玩家所在的那一个 cell" →
>    跨 cell 覆盖率是 0，`fSweepRadius` 调到 40000 也没用。
>    现在遍历 `RE::TES::singleton->gridCells`（`GridCellArray`，5×5=25 个已加载 cell）。
> 5. **资产层面的建议**：这类"`_i`/`_f` 之外的刚体"永远只是插件"尽力钉住"的例外。
>    想彻底没有：把 `otherparts` 的网格并进 `_i`（删掉它的空物体），或删掉它的刚体只留视觉。
>
> 下面按时间顺序记录每一步的实测证据与被推翻的猜测 —— 这些都是"别再重复踩"的材料。

**现象（用户 2026-11-22 15:0x）**：塔的 NIF 里有三块东西：

```text
DestructionRoot (BSFadeNode, BSXFlags=0x4A)
├── WRScafGuardTowerLarge01:3_i   ← 完整模型（MOPP, FIXED）
├── WRScafGuardTowerLarge01:3_f   ← 17 块碎块（凸包, DYNAMIC/MOVING）
└── otherparts                   ← 普通静态模型（MOPP, FIXED，名字不带 _i/_f）
```

打成碎块态后读档 / 重新加载：`_i` 复原了，**`otherparts` 不见了**，
截图里只剩几根悬空的横梁（看起来像 `_f` 的碎块仍可见）。

**代码层面先排除一件事：插件不可能隐藏 `otherparts`。**

```cpp
CollectNodeVisibility(node, site->intactNodes);        // 只收 _i 子树
CollectNodeVisibility(piecesRoot, site->pieceNodes);   // 只收 _f 子树
SetVisible(intactNodes, ...);                          // 只动 _i 子树
SetVisible(pieceNodes, ...);                           // 只动 _f 子树
```

插件**没有任何路径**去 cull/移动 `_i`、`_f` 以外的东西（`SetLayer`/`SetNodeMotion`/复位也同理）。
所以 `otherparts` 消失要么是**引擎侧**（fade/cull/刚体注册），要么是**资产侧**，
要么是"其实没消失，只是`_i`和它都被遮住了"。

**v0.4.38 加的诊断**：`FractureSite::LogRootChildren()` —— 每次 `ShowIntact()` 之后，
把"引用根节点"的**每个直接子节点**打出来（名字 / 是否本单元的 `_i`/`_f` / culled / 有无刚体 / motion）：

```text
--- 引用根 'DestructionRoot' 的直接子节点 [ShowIntact 后]：3 个（本单元 _i='…:3_i' _f='…:3_f'）---
    [0] '…:3_i' _i（本单元） culled=否 有刚体=是 motion=5
    [1] '…:3_f' _f（本单元） culled=是 有刚体=否 motion=-1
    [2] 'otherparts' 普通模型 culled=是 有刚体=是 motion=5
```

判读：
- **列表里没有 `otherparts`** → 引擎根本没把它建出来（NIF/加载问题，不是 culling）；
- **有、但 `culled=是`** → 被谁 culled，结合时间点看（插件只在 ShowIntact/ShowFractured 里动 `_i`/`_f`）；
- **有、`culled=否`** → 它在渲染，只是看不见（位置/材质/包围盒问题）。

**排查时先看**：本单元 `_f` 在 `ShowIntact 后` 必须是 `culled=是`；
如果它是 `culled=否`，说明 `ShowIntact` 根本没把碎块藏起来（这才是"读档没回到初始状态"的直接原因）。

**更省事的资产改法（推荐）**：既然 `otherparts` 是"塔的另一半几何"，直接**并进 `_i`**
（4 个网格挂到 `…_i` 下、删掉 `otherparts` 空物体）再点 `4b` —— 一个 NIF 只有一个可破坏单元、
一套 MOPP，就不存在"另一套几何读档后怎样"的问题了。

**v0.4.39 的两个修正（2026-11-22 15:32，实测后）**：

1. **诊断之前定位错了**：`LogRootChildren` 原来是"从 `_i` 往上爬到没有 parent 的节点"，
   结果爬到了 `WorldRoot Node`（世界里只有 CameraNode/shadow scene node），完全没用。
   现在改为按 `FractureSite::ownerFormID` 反查引用 → `ref->Get3D()` 当根，
   并按下面的格式打印**子节点的世界坐标**：
   ```text
   --- 引用根 'DestructionRoot' 的直接子节点 [ShowIntact 后]：3 个；引用位置=(…) 根节点world=(…) ---
       [0] '…:3_i' _i（本单元） culled=否 有刚体=是 motion=5 world=(…)
       [1] '…:3_f' _f（本单元） culled=是 有刚体=否 motion=-1 world=(…)
       [2] 'otherparts' 普通模型 culled=否 有刚体=是 motion=5 world=(…)
   ```
2. **"读档强制复原"其实一直没生效**：实测日志 `读档后: 已把 0 个可破坏单元强制恢复成完整模型`
   —— `kPostLoadGame` 触发时引用的 3D 还没建好，`_entries` 是空的。
   现在 `ScheduleIntactPasses()` 会排 **+2s / +6s** 两次补做（由 `Pump` 执行），
   日志 `读档后补做: 已把 N 个可破坏单元强制恢复成完整模型`。
   **（这段已被 v0.4.45 取代：定时补做会撤销玩家刚造成的破坏，已改成"只体检兄弟节点"的周期清扫，
   见本节后面 v0.4.45。）**

**v0.4.41（2026-11-22 15:40）：读完 v0.4.39 的日志后定位到"节点在、但不渲染"**

日志实测（重新读档后、`ShowIntact` 之后）：

```text
--- 引用根 'DestructionRoot' 的直接子节点 [ShowIntact 后]：3 个；引用位置=(27008,-8400,-2976) ---
    [0] 'otherparts'  普通模型     culled=否 有刚体=是 motion=5 world=(27034.7,-8394.9,-2770.9)
    [1] '…:3_f'       _f（本单元） culled=是 有刚体=否 motion=-1
    [2] '…:3_i'       _i（本单元） culled=否 有刚体=是 motion=5 world=(27027.3,-8396.9,-2656.9)
```

也就是说 **`otherparts` 节点在场景图里、没被 culled、位置也对**（和引用位置只差它自己的 local 偏移），
但画面上就是不见 —— 那剩下的可能只有"**渲染用的包围球坏了**"：
引擎按 `worldBound` 做视锥剔除，bound 一坏整块就不画，`appCulled` 却仍是"否"。
这和 2.14 发现的问题同源（读档后 `worldBound.center` 可能是垃圾），
区别是 `_i`/碎块每帧都被我们 `UpdateWorldBound()` 过，**兄弟节点从来没人管**。

所以 v0.4.41：

1. `FractureSite::RepairSiblingBounds()`：`ShowIntact` 里对"引用根下面、不属于本单元"的
   **每个普通节点无条件 `UpdateWorldBound()`**（1~3 个节点，开销可忽略）；
   旧 bound 看起来坏（半径≤0 / 非有限 / 中心离节点过远）时额外 warn：
   `普通模型节点 'otherparts' 的包围球不可信（R=…，中心离节点 …），已重算为 R=…`。
2. 诊断升级：每个子节点再打印 `boundC / boundR`，并递归打印它的**直接子网格**
   （名字 / 类型 / culled / world），用来区分"网格被 culled"还是"网格没了"。

> 如果 v0.4.41 之后 `otherparts` 回来了 → 就是这个 bound 问题，以后所有普通模型兄弟节点
> 都会在每次 `ShowIntact` 时被重算，不需要资产改动。
> 如果还是不见，就看新日志里 `otherparts` 下面那 4 个 `…_Mesh_N` 行：`culled=是` 或干脆没有行，
> 那是另一类问题（引擎没建/被 cull），再对症下药。

**v0.4.42（2026-11-22 15:52）：v0.4.41 的日志给出了真正的原因 —— 子网格的 world 矩阵是错的**

v0.4.41 的日志原文（同一个引用）：

```text
[0] 'otherparts' 普通模型 culled=否 有刚体=是 motion=5 world=(17794.8,-8379.0,-3346.9) boundR=402.8 直接子=4 可见=4
    - 'otherparts_i_Mesh_1' BSTriShape culled=否 world=(17792.0,-8352.0,-3552.0)
    - 'otherparts_i_Mesh_2' BSTriShape culled=否 world=(17792.0,-8352.0,-3552.0)
    - 'otherparts_i_Mesh_3' BSTriShape culled=否 world=(17792.0,-8352.0,-3552.0)
    - 'otherparts_i_Mesh_4' BSTriShape culled=否 world=(17792.0,-8352.0,-3552.0)
```

`otherparts` 自己的 world 是对的（17794.8,-8379,-3346.9），
但 4 个子网格的 world **全部等于引用根节点的 world**（17792,-8352,-3552）——
说明它们的 `world = parent->world * local` **从来没算过**。
渲染用的是 `world`，所以这 4 个网格被画在引用原点附近（大概率埋在地形里）→ 看起来"消失"。
`appCulled=否`、网格也都还在，只是**画错地方了**。

这跟 2.14 是同一个家族的毛病：读档/重载之后，**我们没碰过的那些节点的缓存 world/bound 不保证有效**。

**v0.4.42 的修法**：`RepairSiblingBounds()` 改成对"引用根下面、不属于本单元"的每个普通节点
**递归**执行：

```cpp
child->world = child->parent->world * child->local;
child->UpdateWorldBound();
（然后对它的所有子节点递归）
```

- 只在 `ShowIntact()` 里做（读档 / 重进 cell / 复原时都会走到），1~3 棵子树，开销可忽略；
- 只动 `world` 和 `worldBound`，**不改 local、不改可见性、不改刚体**；
- 子节点 world 和引用根重合（= 没更新过）时会 warn：
  `普通模型节点 'otherparts' 的变换/包围球不可信（…，子节点世界矩阵未更新），已连子树一起重算`。

**v0.4.43（2026-11-22 16:00）：真正的主因 —— 兄弟节点的刚体没人冻结，读档后被引擎激活成动态，自己掉到旁边去了**

用户实测（15:42 截图）：读档后 `otherparts` **不是消失，而是躺在旁边的空地上，还变成了动态刚体**。

结合 v0.4.27 早就知道的事实：**引擎在 cell 加载完成后会把 NIF 里的刚体重新激活成动态**
（连 FIXED 的 `_i` 都被设成 2 过）。插件一直只冻结 `_i` 和碎块，**兄弟节点的刚体从来没管**
→ `otherparts`（NIF 里 FIXED + MOPP）被引擎设成动态 → 它有一颗巨大的 MOPP 刚体，
在物理世界里直接倒下/滚走 → 画面上就是"跑到旁边空地上躺着"。
（MOPP + 动态本来还是 Havok 不支持的组合，能掉走已经算运气好。）

**v0.4.43 的修法**：`FractureSite::PinSiblingBodies()`，在每次 `ShowIntact()` 里、`RepairSiblingBounds()`
之后执行：

1. 遍历"引用根下面、不属于本单元"的**整棵子树**；
2. 只处理**模板里有登记**（NIF 里本来带刚体）的节点，别的完全不碰；
3. 当前是动态 → `ResetNodeLocal(模板 local)` 拉回原位 → `SetMotionType(kFixed)` 冻结
   → `ResetBodyFromNode` 让刚体跟节点对齐 → `ZeroBodyVelocity` → 恢复模板碰撞层；
4. 打一条 warn：`引用下有 N 个不属于本单元的静态刚体被引擎激活成了动态（'otherparts'），已按 NIF 模板拉回原位并冻结`。

配套：`SetSiblingTemplatesFromMap(locals, layers)` 在 `ApplyTemplateLocals` 里把**模板里所有带刚体节点**
的 local/layer 存进 `FractureSite::siblingTemplates`（`layers` 的键就是"带 body 的节点"）。

> 这说明了一件事：这种"一个 NIF 里除了 `_i`/`_f` 还有别的刚体"的结构，本质上不被插件的状态机覆盖。
> 插件现在会尽力把它钉回原位（可见性/变换/冻结都会修），但它仍然**不参与碎裂**。
> 想彻底避免这一类问题，还是把 `otherparts` 并进 `_i`。

**v0.4.44（2026-11-22 16:05）：收窄规则 —— 只冻结"三角网"MOPP 刚体**

v0.4.43 的规则是"兄弟节点里**任何**被激活成动态的刚体都钉回去"，副作用是**合法的动态装饰**
（会滚的木桶、会晃的牌子）也会被冻住。现在收窄为：

```cpp
if (IsDynamicMotionType(current) && HasTriMeshShape(a_node)) {   // 只钉三角网
```

`HasTriMeshShape()` 读 `hkpCollidable::GetShape()->type`，判定
`kMOPP / kMOPPEmbedded / kBVTree / kCompressedMesh / kExtendedMesh`。

理由不是"想少管"，而是**"动态 + 三角网"本身就是 Havok 不支持的组合**：
引擎真把它激活成动态，它必然掉走/乱飞；而凸包类的动态物体是合法物理，插件不该插手。
warn 文案也改成了 `…的**三角网**静态刚体被引擎激活成了动态…（凸包类的动态装饰不受影响）`。

**v0.4.45（2026-11-22 16:32）：用"周期兄弟节点清扫"替代两次无差别的读档补做**

v0.4.39 加的两轮补做（+2s/+6s `ForceAllIntact`）有两个毛病，实测都踩到了：

1. **会撤销玩家的破坏**：读档后 6 秒内把墙打碎，补做照样 `ShowIntact()` → 碎块收回去（"我刚打碎的墙又被复原"）；
2. **会漏掉晚来的激活**：引擎把静态刚体激活成动态的时机跟"引用进入附近/可见范围"有关，
   6 秒之后才第一次看到某个塔时，它的 `otherparts` 还是会掉走，要等下一次 3D 重附着才修。

改成**周期清扫**：

| | 旧（v0.4.39） | 新（v0.4.45） |
|---|---|---|
| 触发 | 读档后固定 +2s / +6s 两次 | 每 2 秒一次（`Pump` 里，跟输入事件密度走） |
| 动作 | `ForceAllIntact`：**改 `_i`/`_f` 可见性 + 冻结** | `SweepSiblings`：只做 `RepairSiblingBounds(false)` + `PinSiblingBodies()` |
| 会撤销破坏吗 | **会** | **不会**（完全不碰可见性） |
| 晚来的激活 | 漏 | 2 秒内抓到 |

细节：

- `FractureSite::RepairSiblings(bool a_force)`：`a_force=true` 时无条件整棵子树重算 world/bound（3D 附着时一次）；
  `a_force=false`（清扫）时**只在包围球/子节点 world 明显坏掉时才写**，避免每 2 秒去改别人的 world（动画节点也不会被反复碰）。
- `SweepSiblings()` 只遍历 `siblingTemplates` 非空的单元，开销是"几个节点 × 几个单元"，微秒级。
- `ScheduleIntactPasses()` / `_pendingIntact` 已删除；`kPostLoadGame` 仍保留 `ForceAllIntact`（那一刻 `_entries` 是空的，实际是 no-op，保留只为语义完整）。
- 已知限制：清扫是 `Pump` 驱动的，玩家**完全静止不动**时不会跑；动一下（或战斗）就会在 2 秒内补上。

**v0.4.46（2026-11-22 16:44）：清扫改成 750ms 定时投递，彻底不依赖输入**

实测反馈："石墙不会自动复原了，但 `otherparts` 还是要**先看它一眼**才被修位置。"
原因就是上面那条"已知限制"：清扫挂在 `Pump` 上，玩家不动/不输入时它不跑，
而引擎把刚体激活成动态的时机又常常在"对象进入激活/可见范围"之后 → 天然变成"看到才修"。

改法：

```cpp
_sweepThread = std::jthread([](std::stop_token a_stop) {
    while (!a_stop.stop_requested()) {
        for (int i = 0; i < 8 && !a_stop.stop_requested(); ++i)
            std::this_thread::sleep_for(100ms);          // 8 × 100ms = 750ms
        if (auto* tasks = SKSE::GetTaskInterface())
            tasks->AddTask([] { FractureSystem::GetSingleton().SweepSiblings(); });
    }
});
```

- 线程**只做 sleep + AddTask**，不碰任何游戏对象；
- 真正的场景图/物理操作仍然**全部在主线程**（`AddTask` 的语义），"all work on main thread" 这条约束不变；
- `StartSweepThread()` 在 `SKSEPlugin_Load` 里、`RegisterEventSinks()` 之后调用；重复调用安全（`joinable()` 检查）；
- 停机时 `std::jthread` 析构会请求停止并 join（最多等 100ms），不会挂住进程；
- `SweepSiblings()` 在 `_entries` 为空时不做任何事，所以菜单/主界面期间是空转。

效果：引擎什么时候把 `otherparts` 弄坏，最迟 750ms 后就被拉回原位 —— 不需要你先看它一眼。

**v0.4.47（2026-11-22 16:50）：v0.4.46 的日志证明"钉回"是有效的，但我在"是否坏了"的判断上误报刷屏**

v0.4.46 实测日志（16:38–16:41）：

```text
16:38:43.185  引用下有 1 个不属于本单元的**三角网**静态刚体被引擎激活成了动态（'otherparts'），已按 NIF 模板拉回原位并冻结
16:40:27.093  同上
16:40:55.487  同上
16:41:30.991  同上
```

也就是说：**引擎在 3 分钟里把 `otherparts` 激活成动态 4 次**，每次清扫都在 ~16ms 内把它钉回去了。
钉回那一刻的网格世界坐标是 `(16902,-9564,-4286)`，16ms 后回到 `(17792,-8352,-3552)` ——
每次被激活，它都会**瞬间被挪到一两千单位外**，然后被我们拉回来。

所以"必须先看到才复原"的真相是：**它一直在被修，只是修之前的那一下瞬移你只有在看着它的时候才看得见。**

同一次日志里还有个我的 bug：`otherparts` 这种"网格 local 带补偿偏移、world 恰好落在引用原点"
的正常结构，被旧的 `HasStaleChildWorld()` 判成"永远没更新"，于是**每 500~750ms 刷一条警告**。

v0.4.47 的两处调整：

1. `HasStaleChildWorld()` 改成精确公式：`child->world` 应当等于 `parent->world * child->local`，
   偏差 >0.5 才算"没更新"。不再误报，警告只在真的坏掉时出现。
2. 定时投递 750ms → **500ms**，缩短"引擎激活 → 我们钉回"之间肉眼可见的抖动窗口。

> 想彻底没有那一下瞬移，只能让引擎没有东西可激活：把 `otherparts` 并进 `_i`
> （或删掉它的刚体）。插件能做的上限是"激活后 500ms 内拉回来"。

**v0.4.48（2026-11-22 16:56）：真正的漏网条件 —— "引擎把刚体改回 FIXED 了，但节点还停在坏姿态"**

用户实测："不是看到才修，是**靠近**才修；而且我画面里清楚地看到它就在那。"

这一句把前几版的条件漏洞暴露出来了。v0.4.43 起的钉回条件是：

```cpp
if (IsDynamicMotionType(current) && HasTriMeshShape(node))   // ← 只有"当前是动态"才修
```

而实际发生的是：

```text
引擎把 otherparts 激活成动态 → 它瞬间被挪到一两千单位外、节点 local 被写坏
   ↓
引擎在远处又把它改回 FIXED（静态引用不参与模拟时）
   ↓
此时 current == 5（不是动态）→ 我们的条件不成立 → 不修
   ↓
节点姿态一直停在坏的地方（但是 FIXED、不动，肉眼就是"躺在那里"）
   ↓
玩家靠近 → 引擎再次激活 → 这时才满足"动态"条件 → 我们把它拉回原位
```

所以"靠近才修"的真正原因不是距离，而是**"只有它再次被激活时我们才满足条件"**，而"再次激活"恰好发生在靠近时。

v0.4.48 的判定：

```cpp
// KEYFRAMED 视为动画驱动，一律不碰
const bool displaced = IsSiblingDisplaced(node, 模板 local, 1.0f);   // 位置差 >1 或旋转差 >0.02
if (HasTriMeshShape(node) && current != 4 && (IsDynamicMotionType(current) || displaced)) {
    拉回 local → 冻结 → 刚体对齐 → 清速度 → 恢复层
}
```

- 新增 `IsSiblingDisplaced()`：比较 `node->local` 与模板 local 的平移（>1 单位）和旋转（逐元素 >0.02）；
- **三角网**这个收窄条件保留：凸包类的合法动态装饰即使"被挪走"也不会被拉回；
- **KEYFRAMED(4) 一律跳过**：动画驱动的刚体不碰，避免和动画抢 `local`；
- 这样即使引擎在远处把刚体改回 FIXED，只要节点姿态是坏的，500ms 内就会被修 —— 不需要靠"再次激活"。

**v0.4.49（2026-11-22 17:02）：真正的原因 —— "靠近"= 走动 = 输入事件 = `Pump` = 附近扫描**

v0.4.46–48 我一直在修"怎么钉回去"，但日志里的时间线说明**问题根本不在钉**：

```text
16:54:00.264  延迟重试: 已接管 '? [000684EC]'     ← 读档时发现了 5 个塔
16:54:03.459  三角网静态刚体被引擎激活成了动态…已拉回    ← 已经修过一次
16:54:11.782  被攻击命中                           ← 玩家打它
16:54:16.333  读档前: 已丢弃 5 个引用记录           ← 又读档
16:54:41.470  附近扫描: 已接管 '? [000684EC]'       ← 25 秒后"附近扫描"才发现它
```

关键在于最后一行是 **`附近扫描`**，而不是 `3D附着`。而 `SweepNearPlayer()`（附近扫描）挂在 `Pump` 里，
`Pump` 又是**输入驱动**的 —— 玩家走动/转视角才有输入：

- 站在远处不动 → `Pump` 不跑 → `SweepNearPlayer()` 不跑 → 这个引用**根本没被接管**（不在 `_entries` 里）；
- 走过去 → 有输入 → `Pump` → `SweepNearPlayer()` → `Discover` + `ShowIntact` → 立刻修好。

所以"靠近才修"的真实含义是：**"走动才被发现"**。v0.4.46 加的 500ms 定时任务只调了 `SweepSiblings()`，
而它只遍历**已接管**的单元 —— 对"还没被发现的引用"完全无效，所以那几版都没修到点子上。

v0.4.49：

```cpp
tasks->AddTask([] { FractureSystem::GetSingleton().Pump(); });   // 以前是 SweepSiblings()
```

- 定时任务改成跑**完整的 `Pump`**：附近扫描（引用发现）、碎块释放队列、VFX 回收、兄弟节点体检全部照跑；
- `Pump` 自带 200ms 节流，500ms 一次的投递不会放大开销；
- 副作用（正向）：读档后**不需要任何输入**，2 秒内附近所有可破坏引用都会被接管并修好。

**v0.4.50（2026-11-22 17:05）：`tfc` 测试定案 —— 只扫"玩家周围 4000 单位"，远处的引用要等玩家走近**

用户用控制台 `tfc` 做了决定性实验：

| 操作 | 结果 |
|---|---|
| 读档后**只让摄像机**靠近（玩家不动） | **不复原** |
| **玩家本人**靠近 | 复原 |

所以既不是"看到"，也不是"输入"，而是**玩家位置与 `fSweepRadius`（默认 4000）**：

```cpp
cell->ForEachReferenceInRange(player->GetPosition(), settings.sweepRadius, take);   // 旧逻辑
```

读档时塔离玩家 >4000 单位 → 那次扫描覆盖不到它 → 引用根本没被接管（`_entries` 里没有），
`SweepSiblings()` 也就无从下手。玩家走近到 4000 以内 → 扫描发现 → `Discover` + `ShowIntact` → 立刻修好。
"摄像机靠近不算"正是因为 `ForEachReferenceInRange` 用的是**玩家坐标**，不是相机。

v0.4.50：

```cpp
if (_fullScanPending) {              // 读档 / 新游戏后第一次扫描
    _fullScanPending = false;
    cell->ForEachReference(take);    // 整个 cell 全量枚举，不受半径限制
    return;
}
cell->ForEachReferenceInRange(origin, radius, take);   // 之后仍走半径扫描（省开销）
```

- `_fullScanPending` 在 `ResetAllState` 里置 true（读档/新游戏），初次构造也是 true；
- 全量枚举的开销可控：已接管的引用第一行就 `return`，只有新引用才会走 `Discover`；
- 仍然需要 `Get3D()` 非空（3D 没建的引用直接跳过），所以不会把整张地图扫一遍。
- **INI 不需要改**；如果你只想临时验证，也可以把 `fSweepRadius` 调到 40000 试试（但那会每 2 秒扫更远）。

**v0.4.51（2026-11-22 17:14）：`fSweepRadius=40000` 也没用 —— 因为塔根本不在"玩家那个 cell"里**

用户把 `fSweepRadius` 调到 40000 仍然要靠近，日志给出了答案：

```text
17:07:18  读档后
（全量扫描跑过了，但一个都没接管 —— 远处塔的 3D 当时还没建）
17:07:35  附近扫描: 已接管 '? [000684EC] @WhiterunExterior01'   ← 玩家走进 Exterior01 才发现
```

关键点：

1. **`ForEachReferenceInRange` 和 `cell->ForEachReference` 都只枚举"玩家所在的那一个 cell"**；
   Whiterun 外景是**分格 cell**（Exterior01/02/03/04/07/13/14/16/17…）。
   玩家站在 Exterior04 时，Exterior01 里那座塔**肉眼看得见（3D 已建好）**，但两个 API 都枚举不到它；
2. 所以 `fSweepRadius` 再大也没用 —— 半径只决定"同一个 cell 里扫多远"，跨 cell 是 0 覆盖；
3. 玩家走进 Exterior01 → 那个 cell 突然成为"玩家 cell" → 下一次扫描（≤2 秒）立刻接管并修复。

v0.4.51 改成遍历**整个已加载的 cell 网格**：

```cpp
if (cell->IsInteriorCell()) {
    cell->ForEachReference(take);
} else if (auto* grid = RE::TES::GetSingleton()->gridCells) {
    for (y in 0..length) for (x in 0..length)
        if (auto* each = grid->GetCell(x, y)) each->ForEachReference(take);
}
```

- `RE::TES::gridCells` 是 `GridCellArray`，`length` 就是 `uGridsToLoad`（默认 5）→ 25 个 cell 全覆盖；
- 也就是**所有 3D 已经建好、肉眼能看到的 cell** 都会扫到；
- 已接管的引用第一行 `return`，开销主要是几千次 hash 查找 + `Get3D()`，2 秒一次可以接受；
- 室内直接扫当前 cell。

### 2.23 v0.4.52 + 脚本 v3.25/v3.26：碎块表面的特效发射点（`emit_points`）

**目标**：让"碎块冒特效"落在**碎块表面的具体位置**，而不是包围球外的一个点。这样树皮、
木梁这种长条或带棱角的碎块，可以从断口/棱线冒灰，而不是"整块中心喷一下"。

#### 数据：Blender 脚本导出（v3.25，见第 8 节）

每个碎块的 JSON 条目多一个数组，坐标是**碎块节点局部空间**、游戏单位：

```json
"emit_points": [
  { "p": [  9.48,  13.0,  13.54], "w": 1.0, "s": 2.0 },
  { "p": [-25.62, -13.0,  32.74], "w": 1.0, "s": 2.0 }
]
```

- `p` 位置、`w` 权重（手动顶点组权重；自动点恒 1）、`s` 建议缩放（按面尺寸）；
- **手动优先**：碎块网格上有 `fx_emit` 顶点组就用那些顶点；没有就自动采点
  （法线主轴分桶 → 名额按面积分配、大面保底 → 桶内最远点 → 朝外加权）；
- 实测（7 块 Cube，21 点）：**全部落在网格表面上**，到最近三角形最大距离 **0.005**；
  同块两点最小间距 59~145 单位（块尺寸 165~400 的 15%~50%）。

#### 运行时：插件读取并多点生成（v0.4.52）

```cpp
struct EmitPoint { RE::NiPoint3 position; float weight{1}; float scale{1}; };
struct FragmentInfo { ...; std::vector<EmitPoint> emitPoints; };
struct VfxSpec { ...; int points{ 0 }; };   // JSON: "points": N
```

`FractureSystem::Break` 里的 `spawnEmitVfx`：

1. 这块**没有** `emit_points` → 保持旧行为（单点，`AttachSpawnPoint`/命中点）；
2. 有 → 先筛"朝向命中方向"那一侧的点（`dot(normalize(p), outward) > 0.1`），
   筛空了就退回全部点；
3. 用 `hash(节点名)` 做种子**确定性打乱**后取 N 个（同一块每次一样的点，不会闪）；
4. 每个点世界坐标 = `node->world * p`，`SpawnVfx(..., scaleMul = 点.s)`；
   `SpawnVfx` 里 `finalScale = spec.scale × 点.s`（新增参数，默认 1.0，旧调用不变）；
5. **点数**：`"points": N` 显式指定；**JSON 没写时用这块导出的全部点**（v0.4.53 起；
   脚本采 4 个就生成 4 个、手动标 5 个就 5 个，自动适配）。

日志：

```text
已加载关系图: …\Destruction.json
  单元 'Cube'：7 块里有 7 块带 emit_points（共 21 个点；VFX 规则没写 "points" 时每块用全部点）
  特效[emit_points] 'Cube_f_03' 点 1/3：local=(46.3,-45.7,66.5) world=(…) scale×2.00
```

#### 脚本侧（v3.26）：每条 VFX 规则可以指定点数

特效规则文本支持 `@N` 后缀（`&` 分隔的多条互不影响）：

```text
impact: "fx\\dust.nif@3 & fx\\spark.nif"     ← dust 取 3 个点，spark 用全部点（或单点）
attach: "fx\\smoke.nif@2"
```

不带 `@N` 时不写 `points`，由插件默认值（3）决定。

#### 注意

- **没有上限**（按用户要求）：写多少就生成多少。想观察开销就看日志里
  `特效[emit_points]` 的行数，或 `g_active` 的登记条数。
- `s` 现在是 `clamp(面最长边/64, 0.6, 2.0)`；大块会顶到 2.0，觉得不够大改这一行即可。
- 坐标空间：`emit_points` 是**碎块节点空间**，`center`/`bounds` 是**`_f` 组空间**，别混用。
- **v0.4.54：emit 路径必须跳过 ARTO**。`TESObjectREFR::ApplyArtObject(..., a_target, ...)`
  把特效挂在 **target 节点**上，**完全不看 `a_worldPos`**；而 ARTO 分支的进入条件是
  `follow && |finalScale-1| < 0.01`。手动点的 `s` 正好是 1.0 → 会走 ARTO → 特效跑到碎块原点。
  现在 `SpawnVfx(..., a_forceManual=true)` 直接跳过 ARTO，强制走"手挂 NIF + 指定世界坐标"。

**实测确认（2026-11-24 02:03，`Test Objects`）**：日志里 `特效[emit_points]` 的
`local` 与 JSON 完全一致，`world = 碎块 world + local` 逐位吻合
（例：`Cube_f_03` 碎块 world=(5269.2,-8348.5,-4406.8)，local=(46.3,-45.7,66.5)
→ world=(5315.5,-8394.2,-4340.3)，日志正是这个值）；用 NIF 网格三角形重算
点面距离，21 个点最大 **0.0046**。所以"看起来不在顶点"是**效果本身**的问题：
`smoke.nif` 的粒子会上升 + `scale=2.0` 放大了整个特效，肉眼定位不到发射源。

**v0.4.55（2026-11-24 02:3x）：朝向筛选用错中心 —— 碎块的几何中心不在节点原点**

`spawnEmitVfx` 原来用 `normalize(p)` 当"这个点的朝外方向"，即**以碎块节点原点为球心**。
但实测碎块几何中心离节点原点很远：`Cube_f_01` 的 `local=(51,99,0)`、
`cleanLocalC=(0,96.8,0)`，也就是说**几何中心偏了 ~97 单位**。
用原点算方向 → 选中"背对命中点"那侧的点 → 特效从碎块内部/背面冒出来，
看起来就是"不在顶点/位置不对"（位置其实没算错，是**选错了点**）。

修法：

```cpp
[[nodiscard]] bool FractureSite::PieceGeometryLocalCenter(std::size_t a_index, RE::NiPoint3& a_out) const;
// 优先 cleanBoundLocalCenter（复位时从包围球捕获的那份），没有就用实时 bound 反算

const auto rel = point.position - a_localCenter;     // 相对几何中心，而不是原点
const float dot = dot(normalize(rel), a_outward);    // > 0.1 才算"朝外"
```

日志里也补了 `离几何中心 N.N`，方便核对：

```text
特效[emit_points] 'Cube_f_03' 点 1/2：local=(46.3,-45.7,66.5) 离几何中心 104.5 world=(…) scale×2.00
```

> 如果换成手动画的点还是看着偏，下一步就在 `AttachEffect` 里打"特效 bound 中心相对节点的偏移"，
> 那能区分"位置错"还是"特效自身几何偏心"。

**v0.4.56（2026-11-24 02:4x）：两件事**

**v0.5.0（2026-12-14 07:4x）：去掉 fmt.dll / spdlog.dll 运行时依赖（改成静态链接）**

用户反馈：mod 需要把 `spdlog.dll`、`fmt.dll` 放进**游戏根目录**才能进游戏。

根因：vcpkg 用的三元组是 `x64-windows`，它把 `fmt` / `spdlog` 编成**动态库**，
于是 `FractureFramework.dll` 的导入表里出现这两个 DLL：

```text
dumpbin /dependents FractureFramework.dll
  spdlog.dll
  fmt.dll
  ...
```

修法：改用 **`x64-windows-static-md`** 三元组（静态第三方库 + 动态 VC 运行时）：

```powershell
cmake -S . -B build_static -G "Visual Studio 18 2026" -A x64 `
  -DCMAKE_TOOLCHAIN_FILE="<vcpkg>/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static-md
cmake --build build_static --config Release
```

新的依赖表（只剩系统 DLL）：

```text
VERSION.dll / KERNEL32.dll / USER32.dll / SHELL32.dll / ole32.dll
MSVCP140.dll / VCRUNTIME140.dll / VCRUNTIME140_1.dll / api-ms-win-crt-*
```

（`MSVCP140/VCRUNTIME140` 是 SKSE 本身也要求的 VC++ 运行时，玩家正常装过 VC++ 2015-2022 就有。）

**顺带清掉了 `vcpkg\buildtrees`（6.3 GB） —— 当时 A 盘只剩 0.1 GB，静态链接因磁盘不足失败（LNK1180）。**

**编译部署 `D12E9D86`（816,128 字节，比动态版大 188 KB 属于正常）。**
**游戏根目录里的 `spdlog.dll` / `fmt.dll` 现在可以删掉（不再需要）。**
**Blender v3.45（2026-12-02 10:0x）：新增按钮「清除选择物体顶点色」**

放在「面编辑工具」框里、**「选择 Cell Fracture 内部面」按钮下面**。

```python
class MOD_OT_clear_vertex_colors(bpy.types.Operator):
    bl_idname = "mod.clear_vertex_colors"
    bl_label = "清除选择物体顶点色"
    bl_options = {'REGISTER', 'UNDO'}
    # poll: 至少选中一个 MESH
    # execute: 对每个选中网格 mesh.color_attributes 从 0 删到空
```

日志/状态栏会报"已清除 N 个物体的顶点色（共 M 个图层）"。

无头验证（`out\_diag_v345.py`）：

```text
[CHK] 建好后 color_attributes = ['Col1', 'Col2']
[CHK] operator -> {'FINISHED'}
[CHK] 清除后 color_attributes = []
[CHK] 空选择被 poll 拦住（context is incorrect）
[CHK] 面板 operator 顺序: ['mod.uv_normalize_selected', 'mod.select_interior_faces',
                          'mod.clear_vertex_colors', ...]   ← 位置正确
```

**addon v3.45（项目 `out\` 与 addons 目录一致）。**
**v0.4.98 / v0.4.99（2026-11-30 22:3x）：`bChainLaunch=0` + `bChainPopOut=1` 时连锁块没有脱槽**

用户配置：`bChainLaunch=0`、`bChainPopOut=1`、`fLaunchPopOutDistance=700`，
期望"连锁块只脱槽、不弹射"，实测连锁块连脱槽也没有。

**根因**：脱槽写在 `ReleasePiece` 里，条件要求 `a_launch && a_launch->valid`；
而 `bChainLaunch=0` 时 `makeLaunch()` 直接返回 false，调用点传的是 `nullptr`
→ 脱槽被一起跳过。日志佐证：整个会话 18 条 `[脱槽]`，**全部是被打中的那一块**，
连锁块一条都没有。

**修法（v0.4.98）**：把"要不要脱槽"从 `ReleasePiece` 内部移到调用点，
`ReleasePiece` 只认一个显式方向参数 `a_popDir`（非空才脱槽）：

- `Break` 循环里逐块决定：
  ```cpp
  const bool isPicked = (index == *picked);
  if (settings.launchPopOut && (isPicked || settings.chainPopOut)) {
      // 有发射方向就用它，否则用"接触点 → 这一块"的方向
      popDir = hasLaunch ? spec.velocity : (nodeCenter - contact);
  }
  ```
- `BreakBlast`（爆炸/龙吼）一律传径向方向；
- 排队释放的 `PendingRelease` 也记录 `hasPopDir / popDir`。

**顺带（v0.4.99）**：`fLaunchPopOutDistance` 的 clamp 原来是 **0~64**，
用户设 700 会被砍成 64 → 放宽到 **0~2000**。

**编译部署 `4FB15C5B`（630,272 字节，v0.4.99）。**
**v0.4.97（2026-11-30 22:2x）：连锁碎块的两个独立开关（弹射 / 脱槽）**

用户反馈：近战打一块，**连带分离的碎块**也会弹射 + 脱槽，看起来不自然。
要求分别控制这两件事。

新增 INI：

```ini
; v0.4.97：连锁/悬空释放的碎块（不是被打中的那一块）两个独立开关。
; 1 = 保持现在行为（也会弹射 / 也会脱槽）；0 = 连锁块只自然掉落，看起来更自然。
bChainLaunch=1
bChainPopOut=1
```

实现：

1. `LaunchSpec` 增加 `bool chained`（v0.4.97），`makeLaunch` 里 `chainedPiece = (a_index != *picked)` 时打标记；
2. `if (!settings.chainLaunch && chainedPiece) return false;` —— 连锁块不再给任何初速度/自旋（只自然掉落）；
3. `ReleasePiece` 的脱槽条件加 `popOutAllowed = !(chained && !settings.chainPopOut)`；
4. 启动日志补 `bChainLaunch=/bChainPopOut=`。

**编译部署 `94F2F47D`（628,224 字节）。INI 新增两个键（默认 1，行为不变）。**
**v0.4.96（2026-11-30 22:1x）：龙吼把"静态布景块"也吹飞 —— 锁定同步只在 Break() 里做**

日志（22:02 会话，v0.4.95）：

```text
22:02:05.363 释放碎块 'ImpExtTowerShellDoor03_f_01': motion 5 -> 2   ← f_01 本该永久静止
22:02:05.365 释放碎块 'ImpExtTowerShellDoor03_f_02': motion 5 -> 2
22:02:05.365 释放碎块 'ImpExtTowerShellDoor03_f_03': motion 5 -> 2
22:02:05.365 释放碎块 'ImpExtTowerShellDoor03_f_04': motion 5 -> 2
22:02:05.368 冲击释放：半径 512 内 8 块，实际释放 8 块
（而"锁定为永久静止"的日志一次都没出现）
```

JSON 本身是对的（`impexttowershelldoor03.json`：f_01~f_04 都是 `"motion_system": 5`）。

**根因**：`SetPieceLocked()`（把 JSON 的 motion_system 同步成"永久锁定"标记）
**只写在 `Break()` 里**（近战/弓箭/法术直接命中那条路）。
`BreakBlast()`（爆炸 / 龙吼 / 冰风暴）从来没同步过这个标记，
所以只要**读档后第一个命中是龙吼**，`piece.locked` 还是默认 `false`
→ `BreakBlast` 的 `if (IsPieceLocked(i)) continue;` 形同虚设 → 8 块全被释放。

修法：抽出 `FractureSystem::SyncPieceLocks(site, graph)`，
在 **`Break()` 和 `BreakBlast()` 两个入口**都调用（BreakBlast 里放在取到 siteGraph 之后、
"有没有可碎块"判断之前）。

另外头文件补了 `struct SiteGraph;` 前置声明（之前只在 .cpp 里可见）。

**编译部署 `C367031F`（628,224 字节）。INI 不变。**
**Blender v3.44（2026-11-30 22:1x）：每条特效可单独指定 点数 / 缩放 / 时长（方案 A）**

之前 `_vfx_entries()` 只解析 `@N`（发射点数），`lifetime` 和 `scale` 全条共用面板值。
插件侧（`Vfx.cpp`）本来就按**每条 entry** 读 `lifetime`/`scale`，所以只改 Blender 端。

新语法（`&` 分隔多条）：

```text
model[@点数][*缩放][*时长]

fx\dust.nif                  → 全用面板默认
fx\dust.nif@3                → 3 个发射点
fx\dust.nif@3*1.5            → 3 个点 + 缩放 1.5（时长用面板默认）
fx\dust.nif*2.0*3.0          → 缩放 2.0 + 时长 3.0（跳过点数）
fx\dust.nif@1*2.5*4.0 & fx\spark.nif   → 第一条自定义，第二条用默认
```

省略的部分回落到面板的「持续时间 / 缩放」，所以**旧资产行为完全不变**。

无头验证（`out\_diag_v344.py`）：

```text
[VFX] 'fx\dust.nif@3*1.5'  → lifetime=0.70 scale=1.50 points=3
[VFX] 'fx\dust.nif*2.0*3.0' → lifetime=3.00 scale=2.00 points=-
[VFX] 'fx\dust.nif@1*2.5*4.0 & fx\spark.nif'
        fx\dust.nif  lifetime=4.00 scale=2.50 points=1
        fx\spark.nif lifetime=0.70 scale=1.00 points=-
```

导出 JSON 实测：

```json
"impact_vfx": [
  {"model": "effects\\smokeimpact.nif", "lifetime": 4.0, "scale": 2.5, "follow": false, "points": 2},
  {"model": "effects\\fxdust.nif", "lifetime": 0.7, "scale": 1.0, "follow": false}
]
```

**addon v3.44（项目 `out\` 与 addons 目录一致）。插件无需改动。**
**Blender v3.43（2026-11-30 22:0x）：面板 draw 崩溃（ValueError）→ 导出按钮全消失**

用户点「应用给选中碎块」后报：

```text
File "...\blender_fracture_builder.py", line 3536, in draw
    em.label(text="{}：数量={}  s={}  采样={}  力={:.2f}  自旋={}".format(
ValueError: Unknown format code 'f' for object of type 'str'
```

**根因**：v3.42 我用逐行替换改这行汇总时，把 `piece.name,` 那个实参行吃掉了 ——
6 个占位符只剩 5 个实参，`{:.2f}` 拿到的是字符串 `"自动(按面)"` → 抛异常。
**面板 draw 一抛异常，后面所有内容（包括「6. 只导出 JSON」等按钮）都不会再绘制**，
所以看起来"导出选项都没了"。文件本身没坏（18 个 operator 全在，3664 行）。

修法（v3.43）：

1. 把汇总行格式化抽成**模块级函数**，可以在无头 Blender 里直接测：
   ```python
   def _emit_summary_text(name, count_text, scale_text, mode_text, force_text, spin_text):
       return "{}：数量={}  s={}  采样={}  力={:.2f}  自旋={}".format(
           name, count_text, scale_text, mode_text, float(force_text), spin_text)
   ```
2. 面板改成 `em.label(text=_emit_summary_text(...))`，不再在 draw 里内联长格式化。

**无头验证（可复跑）**：`blender -b --factory-startup --python out\_diag_v343.py`

```text
[CHK] summary(设了自旋) = Cube_f_01：数量=默认(3)  s=自动(按面)  采样=默认(全局=VERTEX)  力=10.00  自旋=300°/s
[CHK] summary(跟随INI) = Cube_f_02：…  力=1.00  自旋=跟随INI
[CHK] Cube_f_01: force=50.0 blast_spin=300.0
[CHK] Cube_f_02: force=None blast_spin='<缺>'
[CHK] panel draw OK，28 个 label        ← 面板不再中断
```

**addon `...`（v3.43，项目 `out\` 与 addons 目录一致）。**
**Blender v3.42（2026-11-30 21:5x）：`blast_spin` 导出丢失的真凶 —— `_build_site_json` 的白名单**

用户报告：面板里设了「法术/龙吼自旋」>0，导出的 JSON 里却没有。

**根因**：导出链是
`_collect_site_fragments()`（第一层字典，我最初把 `"blast_spin"` 加在这里）
→ `_build_site_json()`（**第二层，按白名单逐键复制**）→ 写文件。
第二层只复制 `id/center/bounds/neighbors/supported_by/supports/impact_vfx/attach_vfx`
+ 条件性的 `motion_system / emit_points / launch / force`，
所以 `blast_spin` 在第一层就被丢掉了 —— 这是 v3.40 的真实 bug（不是面板问题）。

**修法（v3.42）**：在 `_build_site_json` 的 `force` 之后加：

```python
blast_spin = float(f.get("blast_spin", -1.0))
if blast_spin >= 0.0:
    entry["blast_spin"] = round(blast_spin, 1)
```

同时面板的"按碎块汇总"行也补上 `自旋=…`（`-1` 显示「跟随INI」）。

**验证方式（headless，可复跑）**：
`B:\blender-5.2.2-windows-x64\blender.exe -b --factory-startup --python out\_diag_export.py`
输出：

```text
[E2E] Cube_f_01: force=50.0 blast_spin=300.0
[E2E] Cube_f_02: force=None blast_spin='<缺>'
[E2E] 第一块的所有键: [... 'force', 'blast_spin']
```

**addon `19E7CB69`（157,4xx 字节，v3.42）。**
**v0.4.95 / Blender v3.41（2026-11-30 21:4x）：解除力的 10 倍上限**

- Blender：`emit_piece_force` 的 `max` 10 → **1000**；`_piece_force_scale()` 的 clamp 10 → **1000**；
  版本号 v3.41。
- 插件：新增 INI **`fMaxForceScale`**（默认 100，范围 1~1000），替换原来 5 处硬编码
  `std::clamp(forceScale, 0.0f, 20.0f)`。实际速度仍受 `kMaxBlastSpeed=12000` 约束。

> 关于"面板看不到法术/龙吼自旋、JSON 里也没有"：字段本身已经加在
> 「特效发射点（按碎块）」面板框里（`ecol.prop(s, "emit_piece_blast_spin")`），
> 但 **Blender 需要重新加载插件**才会出现新字段（偏好设置里取消勾选再勾选，或重启 Blender）。
> JSON 里没有 `blast_spin` 是因为该值为 -1（跟随 INI），按设计不写。

**部署 `030E3422`（628,224 字节）/ addon `9E498AD4`（157,382 字节）。**
**Blender v3.40（2026-11-30 21:2x）：每块碎块的「法术/龙吼自旋」`fracture_blast_spin` → JSON `blast_spin`**

配合插件 v0.4.94：`BreakBlast`（爆炸/龙吼/冰风暴）现在读每块的 `blast_spin`，
没写就用 INI 的 `fBlastSpin`。Blender 侧补齐导出端：

| 改动 | 说明 |
|---|---|
| 面板字段 `emit_piece_blast_spin` | 「法术/龙吼自旋」，默认 **-1 = 跟随 INI**；0 = 不转；建议 120~500 |
| 碎块自定义属性 `fracture_blast_spin` | 与应用发射点参数同一个按钮写入（-1 时删除属性，保持 .blend 干净） |
| JSON 输出 `"blast_spin"` | 只在 ≥0 时写；-1 直接不写该字段 |
| 读取器 `_piece_blast_spin()` | 没设置返回 -1 |
| 「读取选中碎块的设置到面板」 | 两处（按钮 + depsgraph 自动同步）都会读回这个值 |

**已同步到 addons 目录：`C414E987`，157,378 字节，v3.40。**
**v0.4.94（2026-11-30 21:1x）：法术/龙吼独立自旋 `fBlastSpin`（与弹射 spin 完全分开）**

之前 `BreakBlast`（爆炸 / 龙吼 / 冰风暴）里自旋是写死的：

```cpp
spec.angular = RandomUnitVector() * (90.0f * 0.017453292f * RandFloat(0.4f, 1.0f));
//                                              固定 90°/s → 实际 36~90 °/s
```

JSON 的 `spin`、INI 的 `fMaxLaunchSpin` 对这条路径**都不生效**（只有近战/弓箭/冰矛走的
`makeLaunch` 才读它们）。用户要求"法术和龙吼单独一个自旋值、不要跟弹射共用"。

改法：

1. 新增 INI `fBlastSpin`（度/秒，默认 **180**，范围 0~5000，0 = 不转）；
2. JSON 每块可选 `"blast_spin": <度/秒>` 覆盖该全局值（不写 = 用 INI）；
3. `BreakBlast` 里：
   ```cpp
   const float blastSpinDeg = (info && info->blastSpin >= 0.0f) ? info->blastSpin : Settings::Get().blastSpin;
   spec.angular = RandomUnitVector() * (min(blastSpinDeg,5000) * DegToRad * RandFloat(0.85f, 1.0f));
   ```

现在两条路彻底分开：

| 路径 | 自旋来源 |
|---|---|
| 近战 / 弓箭 / 冰矛（`Break`） | JSON `spin` × `fMaxLaunchSpin` |
| **爆炸 / 龙吼 / 冰风暴（`BreakBlast`）** | **`fBlastSpin`**，或 JSON `blast_spin` 覆盖 |

**编译部署 `1D4AC843`（627,200 字节）。INI 新增 `fBlastSpin=180.0`。**
**v0.4.93（2026-11-30 21:0x）：B1 脱槽 —— 释放瞬间沿发射方向平移，避开重叠体积**

问题（用户实测 + 日志）：碎块分离后**卡在原地**，飞不出去。

```text
[复核 0.7s] 'StoneWall_f_04': 位移 0.3 单位      ← 给了 350 单位/秒，0.7 秒应走 245
[复核 2.5s] 'StoneWall_f_11': vel=(0.00,0.00,0.00)  ← 直接休眠
[地面探测] 脚下没打到任何碰撞体（射线起点可能已经在碰撞体里面）
```

成因：cell fracture 出来的凸包**互相共面/轻微穿插**；某块变动态时邻居还是 FIXED，
Havok 解穿透把它按回去 → 速度和自旋 0.1 秒内被吃光。

改法（B1）：`ReleasePiece` 里"切成动态 → 给速度"之间插一步**脱槽**：
按发射方向把刚体平移 `fLaunchPopOutDistance` 游戏单位（默认 4.0），先离开邻居体积再给速度。

新增 INI：

```ini
bLaunchPopOut=1              ; 1 = 开启（推荐），0 = 旧行为
fLaunchPopOutDistance=4.0    ; 游戏单位，70 ≈ 1 米；建议 3~8
```

日志：`[脱槽] 'StoneWall_f_04': 沿 (0.12,-0.95,0.19) 平移 4.0 游戏单位`

**编译部署 `B74AF1C4`（626,688 字节）。**
**v0.4.92（2026-11-30 20:5x）：龙吼只吹动一块 —— v0.4.81 把范围冲击换成了 Break()**

用户实测：龙吼打石墙，原来范围内碎块全变动态，现在只有一块。

根因是 v0.4.81 的"为了特效"改动：

```cpp
// v0.4.81（回归）
const bool broke = Break(ref.get(), "法术冲击", &it->point, nullptr, &blast, nullptr);
if (!broke) BreakBlast(ref.get(), blast);
```

`Break()` 只释放"被打中的那一块 + max_hop 连锁"，**不是范围**；
`BreakBlast()` 才是"半径内所有可碎块一起释放"。当时因为特效只在 Break 里生成才这么改，
而 v0.4.81 同时给 `BreakBlast` 补了特效生成 —— 所以这个妥协已经没有必要。

改法：龙吼/冲击法术直接 `BreakBlast`：

```cpp
(void)BreakBlast(ref.get(), blast);   // 范围释放 + 特效（BreakBlast 内部生成）
```

**编译部署 `13DD5975`（624,128 字节）。INI 不变。**
**v0.4.91（2026-11-30 20:5x）：爆炸路径也加"全静态就不切碎块态"闸门**

v0.4.90 只修了"命中"路径（`Break`）。`BreakBlast`（爆炸/龙吼/冰风暴）里还有一处
`site->ShowFractured()` 是无条件的：如果某个单元 8 块全是锁定块（全是静态布景），
炸到它会切到碎块态却一块也放不出来 → 闪一下空碎块组。

改法：先数一遍有没有"未锁定且未释放"的块，没有就跳过 `ShowFractured()`。

**编译部署 `357AB56F`（624,128 字节）。INI 不变。**
**v0.4.90（2026-11-30 20:4x）：打到"静态布景块"不该切碎块态 —— 用射线命中的刚体判定**

用户需求：打到**该是静止的**碎块位置 → 什么都不发生（连 `_i`→`_f` 的切换都不要）；
只有打到"可分离的碎块"才触发破坏、开始切碎块态。

v0.4.89 之后的行为是：跳过锁定块 → 挑到旁边一块可碎的 → 仍然 `ShowFractured()` + 释放，
所以"打静态块也会切成碎块模型"。

改法（v0.4.90）：

1. `tryContactRay` 命中的刚体用 `site->FindPieceByBody(body)` 反查出**具体是哪一块**
   （`contactPiece`），这是引擎给的真实命中对象，不是包围球猜的；
2. 在 `ShowFractured()` **之前**加闸门：
   ```cpp
   if (contactPiece && site->IsPieceLocked(*contactPiece)) {
       logger::info("…打中的是静态布景块 '…'（NIF 运动系统=…），不切碎块态、不触发破坏");
       return false;
   }
   ```
3. 选块也优先用 `contactPiece`（射线命中块），拿不到才退回"包围球最近块"。

这样：
- 打静态布景 → 提前 return，`_i` 保持显示、碎块组不出现、没有任何释放或特效；
- 打可碎块 → 精确命中那一块（不再靠包围球），并开始碎块态。

**编译部署 `FD59F5A4`（624,128 字节）。INI 不变。**
**v0.4.89（2026-11-30 20:3x）：火球打门总判成"打中固定碎块 f_01" —— 大包围球的静态块永远排第一**

日志（20:20 会话）：

```text
选块候选（接触点 world=(239.2,-14353.8,-4686.4)，共 8 块）：
1. 'f_01' distance=-241.2 locked=true  center=(498.7,-14399.8,-4675.6) R=505.0
2. 'f_02' distance=-241.2 locked=true  center=(498.7,-14399.8,-4675.6) R=505.0
3. 'f_04' distance=-216.9 locked=true  R=411.9
4. 'f_03' distance=-193.1 locked=true  R=395.3
5. 'f_07' distance= -23.4 locked=false R=109.0     ← 真正被打中的那块排第 5
```

`NearestPieceIncludingReleased` 按"包围球表面距离"排序：
`√(距离²) - R`。f_01~f_04 是**静态块**（NIF motion=5，被锁定），
它们的包围球半径有 **505 / 412 / 395**（整扇门那么大），
接触点在球内 → 距离变成 -241 这类**很负**的值，永远排第一。

于是每次命中都判成"打中的是固定碎块 f_01" → `return false`，什么都不发生。
（代码注释里 2026-11-22 已经踩过一次同样的坑，当时只加了 `fStuckPieceOverrideDistance`，
但那条兜底要先 `PickNearestToPoint` 拿到"最近一块"，拿到的还是 f_01，被 locked 过滤后为空 → 依然拒绝。）

修法（v0.4.89）：**锁定块不再参与挑块**

- `NearestPieceIncludingReleased(point, skipLocked)` / `PickNearestToPoint(point, radius, skipLocked)` 新增参数；
- `Break()`、`BreakProjectileHit()` 全部传 `true`；
- 锁定块（NIF motion system 4-7）只作为静态布景存在，永远不会被"挑中"，也不会挡住真正的目标。

结果：同一位置再打，最近块会变成 f_07（-23.4）→ 正常释放/破坏。

**编译部署 `175D27C3`（623,616 字节）。INI 不变。**
**v0.4.88（2026-11-30 20:0x）：门模型读档后不恢复 —— persistent ref 不在 gridCells 里**

实测模型 `impexttowershelldoor03.nif`：

| 节点 | motion | quality | 碰撞形状 |
|---|---|---|---|
| `_i` | 5 FIXED | 1 | bhkMoppBvTreeShape |
| `_f_01`…`_f_04` | 5 FIXED | 1 | bhkMoppBvTreeShape |
| `_f_05`…`_f_08` | 1 DYNAMIC | 4 MOVING | **bhkConvexVerticesShape** |

日志（19:50 会话）证明读档后插件**从未接管过这扇门**：

```text
19:50:34.637 延迟重试: 已接管 '? [000D3FB0] @荒野'      ← 打碎前靠 TESObjectLoaded 事件
19:50:43.735 进入碎块态：8 块（8/8 已固定）
19:50:57.473 读档前: 已丢弃 2 个引用记录                ← 存档/读档
19:51:07.364 附近扫描: 已接管 'Test Objects [10005901]' ← 读档后只找到 Cube
19:51:07.364 读档后: 全量扫描完成（0 → 1 个引用）        ← 不是 2 个
（之后没有任何 [000D3FB0] 的行）
```

**根因**：`SweepNearPlayer` 只枚举 `TES::gridCells`。门 / 传送点 / 任务道具这类
**persistent ref 住在 `worldspace->persistentCell`，不在 gridCells 里**；
`TESObjectLoaded` 又只在它流式载入那一刻触发过一次（读档不重发）。
→ 读档后这扇门永远进不了插件视野：没人隐藏 `_f`、没人冻结碎块、没人恢复 `_i`，
于是 NIF 默认状态生效（`_f` 可见 + `_f_05..08` 是 DYNAMIC）→ "碎块全出现且都在动"。

与碰撞形状无关（不是 MOPP 的锅）：恢复流程里没有任何按形状分支的代码，
而且打碎前同样是 MOPP 也能正常接管。

修法（v0.4.88）：

1. `SweepNearPlayer` 末尾补扫 `cell->GetRuntimeData().worldSpace->persistentCell`，
   日志单独一行：`persistent 扫描：新接管 N 个模型（门/传送点这类引用）`；
2. 新增 `FractureSystem::RescanNow()`（公开）：
   补扫 + `ForceAllIntact()`，日志 `手动重扫完成（引用 A → B）`；
3. 新增 INI `iRescanKey`（DirectX 扫描码，0=关闭）：按下即执行 `RescanNow`
   —— 读档后若还有漏网模型，按一下就能立刻恢复，不用再存读档。

**编译部署 `8ED59F20`（623,104 字节）。INI 新增 `iRescanKey=0`。**
**v0.4.87（2026-11-30 12:3x）：自旋写入已验证正确，改为追踪"落地前还在不在转"**

12:11 会话（v0.4.86）的 `[DEBUG-spin]` 证明 **SetAngularVelocity 完全生效**：

```text
[DEBUG-spin] 'StoneWall_f_09': 设定=(6.66,15.08,7.15) rad/s，读回 |w|=17.97 rad/s = 1030 度/秒
[DEBUG-spin] 'StoneWall_f_10': 设定=(15.82,2.03,11.57) rad/s，读回 |w|=19.70 rad/s = 1129 度/秒
```

读回模长与设定**完全一致**（17.97 vs 17.97），说明引擎按我们给的值转，JSON `spin=1140`
→ 实际 **985~1129 度/秒**（约 2.7~3.1 圈/秒）。

但同一批日志里 0.7s / 2.5s 复核显示：

```text
[复核 2.5s] 'StoneWall_f_11': … vel=(0.00,0.00,0.00)
[复核 0.7s] 'StoneWall_f_18': body=(267.5,-670.4,5.1)  ← 0.7s 只移动了约 8 单位
```

也就是说：**初速度/初自旋都对，但碎块在 0.1~0.3 秒内就被挡住/被摩擦停住**，
所以"看起来没有高速自旋"。下一步要分辨是"自旋被引擎吃掉"还是"碎块根本没飞起来"。

v0.4.87：把角速度模长加进 `DescribePhysics`（释放前/后、0.7s、2.5s 四个阶段都会打）：

```text
… vel=(2.56,-0.54,4.26) |w|=10.41rad/s(596度/秒)
```

**编译部署 `F6B48A14`（621,056 字节）。**

> 用户明确：`fLaunchDefaultSpeed=70` 是**故意**设置的，不要改回 700。
**v0.4.86（2026-11-30 12:2x）：自旋"设了 1140 却看不出来" —— 被硬编码 720 上限 + 0.4 随机下调吃掉**

排查结论（三条独立证据）：

| 环节 | 证据 | 结论 |
|---|---|---|
| JSON 解析 | 日志 `力度 'StoneWall_f_11': JSON速度=1000` | ✅ 读到了 |
| 应用 | 日志 `弹射 '…': 自旋=(7.00,-4.16,0.82)`（模长约 8.2 rad/s） | ✅ 写进刚体了 |
| NIF 限制 | `maxAngularVelocity=31.57`、`angularDamping=0.05`、惯性=单位矩阵 | ✅ 不是 NIF 卡的 |

真正的损耗在插件自己：

```cpp
constexpr float kMaxLaunchSpin = 720.0f;                                   // JSON 1140 → 720
a_spec.angular = RandomUnitVector() * (spin * DegToRad * RandFloat(0.4f, 1.0f));  // 再乘 0.4~1.0
```

→ 实际只有 **288~720 度/秒**（约 0.8~2 圈/秒），而且碎块落地后摩擦很快把自旋吃掉。

改法（v0.4.86）：

1. 新增 INI `fMaxLaunchSpin`（默认 **1500**，范围 0~5000），替换硬编码 720；
2. 随机下调从 `0.4~1.0` 改成 `0.85~1.0`（JSON 写多少基本就是多少）；
3. 力度日志补上 `JSON自旋=… 实际自旋上限=…`；
4. **临时诊断** `[DEBUG-spin]`：释放时读回刚体真实角速度
   （`hkpMotion::angularVelocity.Length3()`），打印"设定 vs 读回"。

**编译部署 `4524126F`（621,056 字节）。INI 新增 `fMaxLaunchSpin=1500`。**

> `[DEBUG-spin]` 是临时探针，确认后再删（grep 该前缀即可清干净）。
**v0.4.85（2026-11-30 11:5x）：JSON 的 launch.speed/spin 设得很高却没效果 —— 被 `bOverrideLaunchSpeed=1` 静默吃掉了**

日志（11:44 会话，v0.4.84）：

```text
弹射 'StoneWall_f_09': 方向来源=攻击方向+法线 速度=(0.16,-0.45,0.88) 自旋=(4.99,-1.64,5.12)
```

速度只有 0.05~0.9 Havok 单位/秒（约 4~63 游戏单位/秒），几乎等于不动。

JSON 里实际写的是：

```json
"launch": { "speed": 1000.0, "up": 0.25, "spread": 8.0, "spin": 1140.0 }
```

断点不在解析（`FractureGraph::ReadLaunch` 正确读到 speed/spin），而在 INI：

```ini
fLaunchDefaultSpeed=70      ; 只有 70（1 Havok/秒）
bOverrideLaunchSpeed=1      ; 这个开关让 JSON 的 speed 全部失效
```

`makeLaunch` 里：

```cpp
if (settings.overrideLaunchSpeed) { speed = settings.launchDefaultSpeed; }   // 70
else { speed = info->launchSpeed … }                                          // 1000
```

所以自旋其实生效（`spin` 不受覆盖影响，被 clamp 到 `kMaxLaunchSpin=720`），
但位移速度只有 1 Havok/秒 → 看起来"完全没效果"。

修法：

1. 两份 INI：`bOverrideLaunchSpeed=1` → **0**，`fLaunchDefaultSpeed=70` → **700**；
2. 新增警告日志（`Config.cpp`）：这个开关打开时明确打印
   "**JSON 里每块的 launch.speed 会被忽略**，全部改用 fLaunchDefaultSpeed=…"；
3. 每块碎块释放时打 `力度 '…': JSON=1000 覆盖=0 倍率=1.00 → 最终=1000（14.3 Havok/秒）`；
4. "弹射 N 块" 汇总行补上 `覆盖JSON力度=否(用JSON)`。

**编译部署 `2A95E522`（620,032 字节）。**

> 注意：`build2` / `vcpkg_installed` / `.tmp` 在这次会话前被删掉了，
> 已用 VS18 生成器 + `A:/Skyrim Modding/SkyrimDev/vcpkg` 工具链重新配置并全量重建。
**v3.39（2026-11-25 16:1x）：Blender 插件新增「面编辑工具」面板（模块设置上方）**

两个脚本变成两个按钮，都只在**编辑模式 · 面模式**下生效：

1. **对选中面执行 UV 展开和独立缩放**（`mod.uv_normalize_selected`）
   - `bpy.ops.uv.unwrap(ANGLE_BASED, margin=0.001)`
   - 按 UV 连续性（`UV_TOLERANCE=1e-5`）找 UV 岛，每个岛各自归一化到 0~1（保留宽高比）
2. **选择 Cell Fracture 内部面**（`mod.select_interior_faces`）
   - 多对象两两建 BVH，每个面按"三角形采样密度"采点，
     在 `DISTANCE_TOLERANCE` 内找最近表面，法线点积 ≤ `NORMAL_THRESHOLD`（必须是**相反**法线）就算命中
   - 命中数 ≥ `MIN_HITS` 且命中比例 ≥ `MIN_COVERAGE` → 选中该面

6 个参数做成了面板字段（默认值 = 原脚本常量），存在 `scene.mod_settings`：

| 属性 | 面板名 | 默认 |
|---|---|---|
| `interior_dist_tolerance` | 距离容差 | 0.005 |
| `interior_normal_threshold` | 法线阈值 | -0.90 |
| `interior_min_coverage` | 命中比例 | 0.30 |
| `interior_min_hits` | 最少命中点 | 3 |
| `interior_max_samples` | 最大采样点 | 120 |
| `interior_subdivision` | 三角形采样密度 | 5 |

面板位置：`MOD_PT_panel.draw()` **最前面**（在“模块设置”box 之前），
新增 import：`from mathutils import Vector`、`from mathutils.bvhtree import BVHTree`。

**已同步到** `C:\Users\Chipachipy\AppData\Roaming\Blender Foundation\Blender\5.2\scripts\addons\`
（`65FB09FD`，155,592 字节，v3.39）。

**v0.4.84（2026-11-25 16:0x）：删掉废弃配置项 `fProjectileHitRadius`**

这个键从 v0.4.83 起就没有任何代码在读（v0.4.74 改单块逻辑时先失去用途，
v0.4.83 去掉 `BreakProjectileHit` 的调用后彻底变成死配置）。已删除：

- `src/Config.h`：成员 `projectileHitRadius`
- `src/Config.cpp`：`fprojectilehitradius` 解析分支
- 项目 INI 与部署 INI：`fProjectileHitRadius=160.0` 及其注释行

现在代码解析 44 个键，两份 INI 各 42 / 40 个有效键（差异是用户本地改过的 section），
没有未知键。

**编译部署 `7DC5BBDE`（617,984 字节）。**

**v0.4.83（2026-11-25 15:3x）：打地上的碎块，墙上另一块莫名变动态 —— 是我的"兜底释放"干的**

3.1 稳定版的命中处理只有这一句，没有任何兜底：

```cpp
FractureSystem::GetSingleton().Break(target, "攻击", hasHitPoint ? &hitPoint : nullptr, attacker);
```

我加了一个"Break 拒绝就回退"的分支：

```cpp
if (!broke) { BreakProjectileHit(target, point, dir, impactBody); }   // ← 罪魁祸首
```

而 `BreakProjectileHit` 的逻辑是"**优先挑墙上最近的一块**并释放它"。
于是：玩家打地上已分离的碎块 → `Break` 正确拒绝 → 兜底却**把墙上的一块放了出来**。
用户看到的"打地上的块，墙上另一块自己变动态"就是这个。

改法：**删掉兜底，完全等同 3.1** —— 投射物命中只调一次 `Break`，不管成功与否都直接返回；
`Break` 拒绝时什么都不做（日志里是"打中的是已经分离的碎块…不触发新的破坏"）。

> `BreakProjectileHit` 函数保留但不再从命中处理里调用（避免误用）。

**编译部署 `D5ED3E88`（617,984 字节）。INI 不变。**

**v0.4.82（2026-11-25 15:0x）：弓箭判定 —— 挑块完全回到 3.1 那一句**

3.1 的命中处理只有一句：

```cpp
Break(target, "攻击", hasHitPoint ? &hitPoint : nullptr, attacker);
```

关键不是"调 Break"，而是**命中点传什么**：
`hitPoint` 为空时传 `nullptr`，`Break` 会用**攻击者的射线**（`AttackOrigin`）去打碰撞体来定块 ——
弓箭就是靠这个才准。

我之前的写法是"把投射物的旧位置 / impact 点塞进去当命中点"，
那个点本身就带 100ms 的时间差（冰矛/箭矢一次能移动 200~300 单位），
`Break` 拿到这个错点再挑最近块 → 必然挑错。

v0.4.82 改成和 3.1 一致：

```cpp
const bool broke = Break(target, "投射物冲击",
                         hasHitPoint ? &hitPoint : nullptr, attacker,
                         nullptr, haveDir ? &dir : nullptr);
```

- **挑块逻辑 = 3.1**（命中点优先用事件给的，没有就 nullptr 让引擎自己的射线定）；
- 方向仍然传投射物速度（只影响碎块飞的方向，不影响挑哪块）；
- `Break` 拒绝（最近块已分离）时才走 `BreakProjectileHit` 纯推动兜底。

**编译部署 `77F7EE1F`（632,320 字节）。INI 不变。**

**v0.4.81（2026-11-25 14:5x）：法术/龙吼/弓箭打到碎块没特效 —— 我把特效唯一来源绕过去了**

对比 3.1 备份（`3.1修复龙吼不起作用`）的 `Events.cpp`：

```cpp
// 3.1（一切正常）
FractureSystem::GetSingleton().Break(target, "攻击", hasHitPoint ? &hitPoint : nullptr, attacker);
```

**3.1 里所有命中都走 `Break()`**，而 `impactVfx` / `attachVfx` 的生成代码**只存在于 `Break()` 内部**。
我后来为了"精确判块"新增了 `BreakProjectileHit()`（自己 `ReleasePiece`）并让投射物命中走它，
于是：

- 弓箭 / 冰矛 / 法术命中 → 走 `BreakProjectileHit` → **没有特效**；
- 龙吼 → 走 `BreakBlast`（也只 `ReleasePiece`）→ **没有特效**；
- 近战 → 仍走 `Break` → 有特效。

这就是"只有近战有特效"的原因；判定不准则是另一个副作用（那条路径用旧位置反推）。

改法（v0.4.81）：

1. **投射物命中改回 `Break(target, "投射物冲击", &point, attacker, nullptr, &dir)`** ——
   特效回来了，方向仍由投射物速度决定（碎块顺着法术飞）；
   `Break` 拒绝（最近块已分离）时才调 `BreakProjectileHit` 做纯推动兜底。
2. **龙吼改回 `Break(..., &blast)`** —— 带 blast 时 `Break` 内部仍按径向/前向给每块算力度；
   失败才退 `BreakBlast`。
3. **`BreakBlast` 内部补上特效生成**（爆炸/冰风暴走这条路）：
   每块释放后按"碎块中心 + 径向外推"生成 `impactVfx` 与 `attachVfx`。

**编译部署 `B49E00A4`（632,320 字节）。INI 不变。**

**v0.4.80（2026-11-25 13:0x）：方案 A 失败（impacts 在命中事件时已空）→ 改钩 `AddImpact`**

日志证据（v0.4.79，10:55 会话）：

```text
投射物精确匹配：基对象=0010FBEE … 命中碰撞体=无      ← 13 次全是"无"
投射物冲击：挑飞墙上的 'StoneWall_f_15'（距离 324）   ← 距离 300+，因为位置旧了 100ms
```

也就是说：**方案 A（读 `runtime.impacts`）在命中事件触发时列表已经空了**，
所以永远走不到"碰撞体匹配"，还是退回"最近的块"，只是位置旧了 300+ 单位 → 挑错块。

方案 B：钩 `Projectile::AddImpact`（vtable **0xBD**）—— 这是引擎在**撞击那一刻**调用的函数：

```cpp
void AddImpact(TESObjectREFR* a_ref, const NiPoint3& a_targetLoc, const NiPoint3& a_velocity,
               hkpCollidable* a_collidable, std::int32_t a_arg6, std::uint32_t a_arg7);
```

- `a_targetLoc` = **真实接触点**；
- `a_collidable->GetOwner<hkpRigidBody>()` = **被撞的刚体**。

钩子里把 `(基对象 FormID, 接触点, 速度, 刚体)` 存进 `_impacts`（最多 16 条、2 秒）。
命中事件里 `RecentProjectileImpact(基对象FormID)` 取最近一条 →
用 `FractureSite::FindPieceByBody(刚体)` 精确到块，并且用**真实接触点**。

日志：
```text
投射物撞击钩子：已挂 Projectile::AddImpact（vtable 0xBD）
投射物撞击记录：基对象=0010FBEE 接触点=(…) 刚体=有 目标='? [0001F215] @Riverwood'
  用 AddImpact 记录：接触点=(…) 刚体=有
  投射物刚体匹配：'StoneWall_f_07'（AddImpact 记录）
  投射物冲击(精确)：挑飞 'StoneWall_f_07' … 释放=1
```

**编译部署 `B4844BE1`（631,808 字节）。INI 不变。**

> 风险提示：`AddImpact` 是新增的第 3 个 vtable 钩子（0xA2 / 0xAD / 0xBD）。
> 若游戏直接崩在启动/第一次施法，用 `_rollback_keep\v0.4.79_20261125\` 回退。

**v0.4.79（2026-11-25 12:5x）：方案 A —— 用引擎自己的 impact 记录精确判块**

背景：`TESHitEvent` 只给"整个引用 + 投射物基对象"，**从不告诉我们是哪一块**；
v0.4.76 用"最近块"反推会错，v0.4.77 用射线更错（起点就是陈旧位置）。

方案 A：投射物的运行数据里有**引擎自己的命中记录**：

```cpp
auto& runtime = a_proj->GetProjectileRuntimeData();   // 必须非 const（BSSimpleList 的 const_iterator 在此版本不可用）
for (auto& impact : runtime.impacts) {
    if (impact && impact->colObj) {
        tracked.lastImpactObject.reset(static_cast<RE::NiCollisionObject*>(impact->colObj.get()));
        break;
    }
}
```

`ImpactData::colObj` 就是"打中的那个碰撞体"。命中事件里：

1. `ProjectileForHit(基对象FormID)` 找出那一个投射物，同时带出 `lastImpactObject`；
2. `FractureSite::FindPieceByCollisionObject()` 用**指针比对**（碎块节点的 `collisionObject`）定位到块；
3. 拿到就**只处理那一块**（该释放就释放、已分离就推），完全不看距离；
4. 拿不到才退回原来的"最近块"启发式。

日志：
```text
投射物精确匹配：基对象=0010FBEE … 命中碰撞体=有
  投射物碰撞体匹配：'StoneWall_f_07'（引擎 impacts 记录）
  投射物冲击(精确)：挑飞 'StoneWall_f_07'，方向 (…) force=20.0 速度=12000 释放=1
```

**编译部署 `B1797C6F`（627,200 字节）。INI 不变。**

**v0.4.78（2026-11-25 12:4x，基于回退后的 v0.4.76）：冰矛的力"完全不生效" —— 它这条路根本没乘 force**

日志（10:33 会话，v0.4.76）铁证：

```text
推块 'StoneWall_f_17': 方向=(0.98,0.04,-0.17) 速度=900 质量=5.00 结果=OK
推块 'StoneWall_f_11': … 速度=900 …
```

冰矛这条路的速度**永远是 900**（`fProjectileBlastSpeed`，写死），
而爆炸/龙吼/冰风暴走 `BreakBlast`，速度是：

```cpp
speed = min(blast.speed × 距离衰减 × clamp(force, 0, 20), kMaxBlastSpeed)
```

force=100 → ×20 → 最高 12000。**900 vs 12000 ≈ 13 倍差距** —— 就是你看到的"三者都对了，就冰矛不飞"。

改法：`BreakProjectileHit` 里也读该块的 `forceScale`：

```cpp
const auto* graph = LoadNifGraph(GetReferenceModelPath(a_ref));
const auto* info = siteGraph ? siteGraph->Find(pieceName) : nullptr;
const float forceScale = std::clamp(info ? info->forceScale : 1.0f, 0.0f, 20.0f);
const float speed = std::min(fProjectileBlastSpeed * forceScale, kMaxBlastSpeed);
```

"挑飞"和"推走已分离块"两个分支都改，日志补上 `force=… 速度=…`。

**编译部署 `19AD5B9A`（623,616 字节）。INI 不变。**

**v0.4.77（2026-11-25 12:3x，**已回退**）：冰矛不是范围法术，为什么还会"打 A 动 B" —— 因为我们拿不到"打到哪一块"**

> ⚠️ **v0.4.77 已被回退**：用户实测"射线判定还不如上一版"。
> 部署与源码都已回到 **v0.4.76**（`71557568`）；本段只作记录，代码不再保留。

用户提问很到位：冰矛是精确法术，为什么会有判定错误？

**答案是：冰矛本身很精确，问题在我们的"反推"。** 引擎给我们的 `TESHitEvent` 只有：

| 字段 | 内容 |
|---|---|
| `target` | **整个石墙引用**（不是哪一块） |
| `cause` | 施法者 |
| `source` | 法术/爆炸表单 |
| `projectile` | 投射物**基对象**（不是飞行实例） |

**没有任何"命中了哪个子节点/哪一块"的信息**，也没有命中坐标（日志里 `有命中点=false`）。
所以"打到哪一块"只能靠我们自己反推 —— v0.4.76 用的是
"离投射物最后位置最近的块"，误差来自两处：

1. **时间差**：Tick 100ms 扫一次，冰矛约 2500 单位/秒 → 一次扫描之间能移动 **250 单位**，
   位置已经很旧；
2. **包围球重叠**：`PieceSurfaceDistance` 按球面距离排序，相邻块的球互相重叠时会选错。

改法：**不再猜，直接问 Havok** —— 从命中点往回 300、往前 300 打一条射线
（`PickBodyAlongRay`），命中的那个**刚体**就是被打中的碎块，
再用 `FractureSite::FindPieceByBody` 反查它是第几块：

```text
投射物射线：命中碎块 'StoneWall_f_07'（接触点 (…)）      ← 确切的那一块
投射物冲击：挑飞射线命中的 'StoneWall_f_07'，释放=1
```

射线拿不到（比如打在地形上）才退回原来的"最近块"逻辑。

**编译部署 `2D6A9CE3`（624,640 字节）。INI 不变。**

**v0.4.77（已回退，2026-11-25 12:3x）：射线判定反而更差 —— 用户要求回退到 v0.4.76**

v0.4.77 用 Havok 射线（`PickBodyAlongRay`，命中点前后各 300）确定"打在哪一块"，
实测**比 v0.4.76 的"基对象 FormID 匹配 + 最近块"更差**（用户反馈"还不如上一版"）。已回退：

- 部署 DLL 换回 `71557568`（v0.4.76 快照）；
- 项目源码 / CMakeLists 一起回退到 v0.4.76 快照状态；
- `v0.4.77` 的射线代码不再保留（`投射物射线` 已从源码中消失，`ProjectileForHit` 仍在）。

**教训**：命中点本身是投射物的旧位置（Tick 100ms，冰矛一次能移动 200+ 单位），
从这个点 ±300 打射线，起点/方向误差大时反而更容易被相邻块或地形挡住。


**v0.4.76（2026-11-25 12:0x）：瞄准 A 块却打到 B 块 —— "最近的活投射物"会拿错人**

日志（10:12 会话，v0.4.75）里的关键：

```text
投射物命中：有命中点=false 有方向=true 用点=(18957,-46446,-100)
投射物冲击：推走已分离的 'StoneWall_f_01'（距离 37）   ← 同一行在 3 次命中里点了 3 个不同的块
投射物冲击：推走已分离的 'StoneWall_f_05'（距离 82）
投射物冲击：推走已分离的 'StoneWall_f_10'（距离 95）
```

问题的本质：v0.4.73/75 用 `ProjectileNear(target位置, 2048)` 找"离目标最近的活投射物"。
这个搜索半径 **2048 单位**，只要附近还有别的法术在飞（或者目标引用（ref）的根节点位置
离命中点很远），拿到的就是**别的投射物**的位置/速度 → 方向错、命中点错、挑错块。

改法：**按基对象 FormID 精确匹配**：
- `TrackedProjectile` 新增 `baseFormID` / `lastPos` / `lastSeen`；
- `ProjectileForHit(baseFormID)`：只认 **FormID 相同、且 500ms 内还在更新** 的那个投射物，
  取它最后的 `lastPos` 当命中点、`velocity` 当方向；
- 扫描时顺便清理 2 秒没更新的旧记录，避免匹配到"上一发的残影"；
- 匹配不到才退回"命中点/目标 − 施法者位置"，再不行就回退普通 `Break`。

日志新行（能直接验证匹配对不对）：
```text
投射物精确匹配：基对象=0010FBEE 位置=(…) 方向=(…)
投射物冲击：挑飞墙上的 '…'（距离 …）／推走已分离的 '…'
```

**编译部署 `71557568`（622,592 字节）。INI 不变。**

**v0.4.75（2026-11-25 11:4x）：冰矛"完全不飞 + 很难触发分离" —— 一直打在已分离的块上，且失败后没有回退**

日志（10:04 会话，v0.4.74）把两件事都摆出来了：

```text
投射物命中：有命中点=false 有方向=true 用点=(18957,-46541,-106)
投射物冲击：推走已分离的一块 'StoneWall_f_14'（距离 -31），方向 (…)，推动=0
（重复 4 次，都是同一块 f_14，每次 推动=0）
```

两个 bug：

1. **每次都挑到"已经分离"的那一块**：`NearestPieceIncludingReleased` 返回的最近块是地上躺着的，
   于是走"推它"分支；而 `PushPieces(中心, 半径 1.0)` 一直返回 0（说明 `PushPieces` 里某个 continue
   提前跳过了 —— 多半是运动类型不是动态/拿不到刚体）。
2. **失败后没有回退**：`BreakProjectileHit` 返回 0，但事件处理里直接 `return`，
   普通 `Break` 永远不会跑 → 墙再也不会分离。

改法：

- 新增 `FractureSite::PushPieceByIndex(index, dir, speed)`：
  **单块**推；会把每一种跳过原因打成日志（没节点/没刚体/锁定/还是 Attached/拿不到 bhk）；
  如果运动类型不是动态，**先切回动态**再施加质量补偿的冲量，冲量失败再退回写速度。
- `BreakProjectileHit` 改为：
  1. 先在所有块里找**最近的一块"还在墙上"的**（`IsReleased=false && !locked`），优先挑飞它；
  2. 墙上确实没有可释放的块了，才推最近的那一块（`PushPieceByIndex`）；
  3. 都失败 → 返回 0。
- `Events.cpp`：`handled > 0` 才算处理完，否则**回退到普通 `Break`**（日志 `投射物冲击未生效，回退到普通命中`）。

**编译部署 `779E45FE`（620,544 字节）。INI 不变。**

**v0.4.74（2026-11-25 11:1x）：冰矛打一块，整面墙都飞了 —— 投射物命中不该走范围释放**

v0.4.73 让冰矛终于走对了路径，但用的是 `BreakBlast`（**范围内所有碎块一起释放**），
半径 `fProjectileHitRadius=160` 足以把整面墙的碎块全掀掉 —— 用户要的是"只挑飞打中的那一块"。

改法：`BreakProjectileHit` 重写为**单块**逻辑：

1. 在入口的所有单元里，用 `NearestPieceIncludingReleased(hitPoint)` 找**最近的一块**；
2. 如果它还没分离 → `ShowFractured`（需要时）+ `ReleasePiece`，初速度 = `fProjectileBlastSpeed × 方向`；
3. 如果它已经分离 → 只对这一块用冲量推走（`PushPieces(该块中心, 1.0, 速度)`，唤醒休眠刚体）；
4. 不再调用 `BreakBlast`，也不会波及旁边的块。

日志：

```text
投射物冲击：只挑飞最近的一块 'StoneWall_f_07'（距离 37），方向 (0.12,-0.95,0.19)，释放=1
投射物冲击：推走已分离的一块 '…'（距离 …），方向 (…)，推动=1
```

**编译部署 `F4FF95E2`（613,888 字节）。INI 不变（`fProjectileHitRadius` 现在不再用于释放，只留作兼容）。**

**v0.4.73（2026-11-25 11:0x）：冰矛命中事件**没有命中点**，AOE 范围只有 15 —— 两条断点都补上**

日志（09:51 会话，v0.4.72）暴露了真正的断点：

```text
命中事件: 目标='' 攻击者='Prisoner' 武器=0x10f7ec 投射物=0x10fbee      ← projectile 非 0（判定 OK）
（但是没有任何"有命中点"）                                            ← hasHitPoint = false
投射物 '' 范围=15（来源=效果area）速度=(-495,108,-25)                  ← 冰风暴范围真的只有 15
```

所以：

1. `looksLikeProjectile` 为真，但代码里 `if (hasHitPoint)` 挡住了方向解析 → 又退回普通 `Break`；
2. 冰风暴的 `avEffect->data.spellmakingArea` **本来就是 15**（不是读错），15 游戏单位 ≈ 0.2 米。

改法：

- 新增 `FractureSystem::ProjectileNear(point, maxDist, dirOut, posOut)`：
  返回"最近活投射物"的**速度**和**当前位置**；
- 命中事件里：`looksLikeProjectile` 时，
  1. 先用 `ProjectileNear(target 位置, 2048)` 拿方向 + 位置（没有命中点就用投射物位置当命中点）；
  2. 退路：`点 − 施法者位置`；
  然后走 `BreakProjectileHit`。
- AOE 半径：`area = max(tracked.area, fProjectileBlastMinRadius) × fProjectileBlastRadiusScale`
  新增 INI `fProjectileBlastMinRadius=200`（冰风暴 15 → 200，再乘倍率）。

**编译部署 `F5E604CA`（612,864 字节）；INI 追加 `fProjectileBlastMinRadius=200`。**

**v0.4.72（2026-11-25 10:5x）：冰矛飞不远 / 冰风暴半径 15 / force=10 与 100 没区别 —— 三个独立原因**

### ① 冰矛：命中事件里 `projectile = 0`，投射物路径被整段跳过

日志（09:40）：

```text
命中事件: 目标='' 攻击者='Prisoner [00000014]' 武器=0x439c0 投射物=0x0
```

`a_event->projectile` 是 0（`0x439c0` 的类型是 57 = Explosion），于是 v0.4.71 的
`if (a_event->projectile != 0)` 直接为假 → 走普通 `Break` → 吃不到 `force`（v0.4.70 起弹射不再乘 force）。

改法：判定放宽为「有命中点 + 满足任一」：
1. `a_event->projectile != 0`；
2. `source` 是法术类表单（Spell / Enchantment / Scroll / LeveledSpell）；
3. 附近 256 单位内能找到我们跟踪过的活投射物。

命中后走 `BreakProjectileHit`（纯前向 + `fProjectileBlastSpeed` + `fProjectileHitRadius`）。

### ② force 的差异被两件事吃掉：平方根 + 速度上限

```text
force=10  → sqrt(10)=3.16 → 900×0.9×3.16 = 2559
force=100 → sqrt(100)=10  → 900×0.9×10   = 8100 → 夹到 3200
```

2559 vs 3200 只差 25%，所以"10 和 100 看起来一样"。改法：
- **force 改成线性**（`clamp(force, 0, 20)`）：10 就是 10 倍、100 夹到 20 倍；
- **`kMaxBlastSpeed` 从 3200 提到 12000**（约 171 m/s），不再把差异压平。

### ③ 冰风暴：其实触发了，但范围只有 15

日志：

```text
投射物 '' 范围=15 速度=(-2305,-913,-324)
范围法术冲击：投射物 '' 半径 15，处理 2 块
```

15 游戏单位 ≈ 0.2 米，只碰到 2 块 —— 看着就像"没触发"。
现在日志会打出**范围来源**，方便判断是哪条兜底：

```text
投射物 'IceStormProjectile' 范围=NNN（来源=效果area/法术最大area/运行爆炸半径/基对象爆炸半径）速度=(…)
```

若来源是后两者且值很小，就把 `fProjectileBlastRadiusScale` 调大（1 → 10~20）即可。

**编译部署 `499DC122`（611,328 字节）。INI 不变。**

**v0.4.71（2026-11-25 10:2x）：`Projectile::UpdateImpl` 钩子根本不触发 —— 改用引擎的全局投射物列表**

日志证实：v0.4.70 的钩子**注册成功但一次都没被调用**（没有任何 `投射物` 日志），
所以 `_projectiles` 始终为空 → `ProjectileDirectionNear` 永远失败 → 冰矛还是走"攻击方向+法线"；
冰风暴也当然没反应。

改用引擎自己的列表：`RE::Projectile::Manager`（`unlimited` / `limited` / `pending`，
元素是 `ProjectileHandle = BSPointerHandle<Projectile>`，`handle.get()` 拿 `NiPointer`）：

```cpp
void FractureSystem::ProcessProjectiles()
{
    auto* manager = RE::Projectile::Manager::GetSingleton();
    for (auto* array : { &manager->unlimited, &manager->limited, &manager->pending })
        for (const auto& handle : *array)
            if (auto ptr = handle.get()) OnProjectileUpdate(ptr.get());
}
```

由**主线程 Tick**（`PlayerCharacter::Update` 钩子，100ms）调用 —— 不依赖任何不可靠的钩子。

### 顺带改：投射物命中走"前向冲击"

新增 `FractureSystem::BreakProjectileHit(ref, hitPoint, direction)`：
- 方向**纯前向**（`BlastInfo::directionWeight = 1.0`），就是投射物飞来的方向；
- 力度用 `fProjectileBlastSpeed`（900），半径用新键 `fProjectileHitRadius`（160）；
- 走 `BreakBlast`（范围内所有碎块一起释放）+ `PushPieces`（推走已分离的）。

命中事件里的方向优先级：
1. 飞行时记录的速度（`ProjectileDirectionNear`，现在由 Manager 扫描填充）；
2. 命中点 − 施法者位置；
3. 玩家眼睛 → 命中点。

日志：
```text
投射物命中：方向来源=飞行记录/施法者 有方向=1
  投射物冲击：命中点 (…) 方向 (…) ，释放 N 块
投射物 '…' 范围=NNN 速度=(…)          ← 冰风暴这类有范围的投射物
范围法术冲击：投射物 '…' 半径 NNN，处理 M 块
```

**编译部署 `6B7FCD22`（610,816 字节）；INI 追加 `fProjectileHitRadius=160`。**

**v0.4.70（2026-11-25 09:4x）：冰矛方向 / 冰风暴移动 AOE / 彻底取消上抬 / force 不影响弹射**

### ① 投射物钩子（`Projectile::UpdateImpl`，vtable 0xAB）

之前一直失败的原因找到了：`TESHitEvent::projectile` 给的是**投射物基对象（BGSProjectile）的
FormID**，不是飞行中的 `RE::Projectile` 引用 —— 所以 `LookupByID<Projectile>` 永远失败。

现在挂 `Projectile::UpdateImpl`，跟踪所有活着的投射物（`_projectiles`）：
位置、速度（`PROJECTILE_RUNTIME_DATA::linearVelocity`）、范围。

- **冰矛方向**：命中事件里用 `ProjectileDirectionNear(命中点, 512)` 找最近的那个投射物，
  用**它飞行时记录的速度**当方向（来源 `投射物速度`），不再靠法线/准星。
- **冰风暴这类移动 AOE**：运行时数据里 `avEffect->data.spellmakingArea`（或
  `spell->GetLargestArea()`、`runtime.explosion->data.radius`、基对象爆炸半径）拿到范围；
  每帧（同一投射物限流 150ms）用**上一帧→当前帧的线段**做扫掠，
  范围内的单元走 `BreakBlast`，方向 = **径向 0.75 + 前进 0.25**（`BlastInfo::direction/Weight`）。

新增 INI：`fProjectileBlastSpeed=900`、`fProjectileBlastRadiusScale=1.0`。

### ② 彻底取消"强制向上"

`dir.z = clamp(..., 0.18, ...)` 和 `velocity.z += speed*up` 全部删除；
`launchUp` 不再参与计算。方向只由几何/作者数据决定。

### ③ force 不再影响"弹射"

用户要求：JSON 的 `force` 只用于爆炸/龙吼/移动 AOE。
`makeLaunch` 里 v0.4.65 加的 `speed *= sqrt(force)` 已删除 ——
普通弹射（`bEnableLaunch`）完全按 JSON `launch` / INI `fLaunchDefaultSpeed`。

**编译部署 `261E7656`（607,232 字节）；INI 追加 2 个键。**

**v0.4.68（2026-11-25 09:0x）：冰矛方向仍不对、冰风暴仍不触发，以及"强制向上"确实违背直觉**

### ① 冰矛（投射物）方向：改用投射物自己的速度矢量

v0.4.67 用"命中点 − 施法者位置"估方向，实测还是侧着飞（说明命中点信息不可靠，
或者 `TESHitEvent` 没给命中点时走了准星+法线）。这次直接读投射物：

```cpp
if (a_event->projectile != 0) {
    if (auto* projectile = RE::TESForm::LookupByID<RE::Projectile>(a_event->projectile)) {
        RE::NiPoint3 velocity{};
        projectile->GetLinearVelocity(velocity);       // Projectile 的虚函数
        …normalize → 作为 Break 的显式方向（来源"投射物速度"）
    }
}
```

`Break(..., const RE::NiPoint3* a_direction)` 新增参数，优先级最高（高于准星/法线/攻击者位置）。

### ② 爆炸的"强制向上"是错的，已移除

用户指出：碎块在墙中间、火球打在**上方**时，碎块不该往上飞。
v0.4.65 为了让近战不"往地里打"，把方向统一夹成 `z ≥ 0.18` —— 那对**径向冲击**是错的。

现在：

| 路径 | 方向 |
|---|---|
| **爆炸/龙吼（`BreakBlast`）** | **纯径向**（爆心 → 碎块），不加上抬 |
| **近战/命中（`Break`）** | 保留 `z ≥ 0.18` 的上抬（防法线朝下把碎块插进地里） |

### ③ 冰风暴（持续施法）保底力度

v0.4.67 允许持续施法参与，但仍要求 `force > 0`；冰风暴的 `force` 在法术数据里是 0，
所以还是被丢弃。现在持续施法一律给 `force = max(force, 1.0)`，
实际强度由 `fBlastBaseSpeed` 决定（400ms 限流不变）。

**编译部署 `1E055150`（600,576 字节）。INI 不变。**

**v0.4.67（2026-11-25 08:4x）：爆炸/龙吼只有一块飞、冰锥方向不对、冰风暴完全不触发**

用户三个反馈，根因各不相同：

### ① 一炸只有一块飞，其余只是"分离"

日志抓到了现场：

```text
爆炸冲击：3 个可破坏单元在范围内
'? [0001F217] @Riverwood' 被爆炸冲击命中：打中的是已经分离的碎块 'StoneWall_f_11'（阶段=2…），不触发新的破坏
```

`OnExplosionRef` 走的是 `Break()`：它只挑"离接触点最近的一块"释放，其余靠**支撑链连锁**；
而且最近那块如果已经分离，整下就直接放弃。近战单点这样没问题，**范围冲击完全不该这么走**。

改法：新增 `FractureSystem::BreakBlast(ref, blast)`：
- 直接把单元的 `_i` 切到碎块态；
- 遍历**所有**还没释放、没锁定的碎块，**逐个**算径向方向 + 衰减 + `force` 倍率，逐块 `ReleasePiece`；
- 已分离的不再判断"最近块"，也不再受 `max_hop` 限制。

爆炸与龙吼（`_pendingForces` 到点）现在都走 `BreakBlast`。
日志：`冲击释放：半径 X 内 N 块，实际释放 M 块（'引用'）`。

### ② 冰锥打中碎块，碎块从侧面飞上天

`Break()` 的方向是"准星/攻击方向 + 命中面法线"混合。冰锥是**斜着飞过来**的，
法线一混，方向就变成"垂直于墙面往上"，于是碎块从侧面飞。

改法：投射物命中时（有 `hitPoint` + `attacker`），方向改成
**命中点 − 施法者位置**（= 投射物真实飞行方向），来源标记 `投射物飞行方向`。

### ③ 冰风暴完全不触发

冰风暴是**持续施法法术**，而施法事件处理里第一行就是
`if (force <= 0.0f || isConcentration) { …忽略… }` —— 持续施法一律被丢掉。

改法：允许持续施法参与，但**限流**（同一施法者 400ms 一次），
避免每帧一次把周围瞬间全炸掉。

**编译部署 `7F75E969`（599,552 字节）。INI 不变。**

**v0.4.65（2026-11-25 08:1x）：力已经很强但碎块还是"不飞" —— 弹射方向指着地心**

用户实测：v0.4.64 之后能看到力起作用，但还是不够明显（JSON/INI 都调得很高）。

日志里找到了决定性的一行：

```text
弹射 'StoneWall_f_01': 方向来源=攻击方向+法线 速度=(5.14,-0.80,-6.54)
弹射 1 块：方向来源=攻击方向+法线，方向=(0.12,-0.02,-0.99)     ← 方向 z = -0.99
```

也就是说：**命中面的法线朝下**（贴着墙砍时射线打到墙的上沿/内侧，法线朝地），
`launchDir` 就被混成"往下"，碎块是被**射进地里**的 —— 速度再大也只看到"抖一下"。
旧代码只把 `dir.z` 夹到 `-0.2`（允许向下），所以这个问题一直被放大速度掩盖着。

改法（v0.4.65）：

1. 方向强制**带上抬**，命中路径和爆炸路径都改：

   ```cpp
   dir.z = std::clamp(dir.z, 0.18f, 1.0f);      // 绝不往地里打
   velocity.z += useSpeed * std::max(0.15f, up); // 额外的上抛
   ```

2. **命中触发的第一次分离也吃 `force` 倍率**（平方根），不再只有爆炸才生效：

   ```cpp
   const float pieceForce = std::sqrt(std::clamp(info->forceScale, 0.0f, 100.0f));
   speed = std::min(speed * pieceForce, kMaxBlastSpeed);
   ```

3. 爆炸的径向方向同样保证 `z ≥ 0.18`，日志补上方向三元组，方便核对。

**编译部署 `BF87A200`（591,360 字节）。INI 不变。**

> 验证：日志里 `弹射 'X' … 速度=(...)` 的 **z 分量现在应该是正的**；
> `冲击弹射 'X' … 方向=(0.xx,0.yy,0.zz)` 的 zz 也 ≥ 0.18。

**v0.4.64（2026-11-25 08:0x）：能碎了但碎块几乎不飞 —— 原版爆炸 force 只有 1.0 + 休眠刚体忽略速度写入**

用户实测：火球在墙边**能触发破坏**了（说明 v0.4.63 的爆炸钩子生效），但碎块几乎不飞；
法术/龙吼打已经分离的碎块也没反应。用户已经把 JSON 和 INI 都调得很高。

日志给出的两个铁证：

```text
爆炸 '': force=1.0 radius=320.0 → 生效半径 2560、基准速度 100
冲击弹射 'StoneWall_f_19': 距离=43 衰减=0.92 force=10.00 速度=3200
[释放后] 'StoneWall_f_19': ... vel=(29.52,27.08,31.18)     ← 这一块确实被弹飞了
[释放后] 'StoneWall_f_01': ... vel=(2.23,-2.69,0.88)       ← 但其它块只有 ~1/10
冲击推走碎块 'StoneWall_f_10': 距离=65 衰减=0.87 速度=1675  ← 写了速度，但地上没动
```

**原因一：原版爆炸的 `data.force` 小得离谱。**
实测火球爆炸是 `force=1.0 radius=320`（Skyrim 的 force 不是"牛顿"，很多爆炸就写 1）。
`1.0 × fBlastForceScale` 换算出来的基准速度只有 100 游戏单位/秒 ≈ 1.4 Havok，
而近战弹射是 250~600 → 看起来"几乎不动"。

改法：新增 INI `fBlastBaseSpeed`（默认 **700** 游戏单位/秒）作为**保底**：

```cpp
blast.speed = std::max(settings.blastBaseSpeed, force * settings.blastForceScale);
```

**原因二：对休眠刚体写速度无效。**
地上躺着的碎块早已被 Havok 休眠，`SetLinearVelocity` 对休眠刚体是**不生效**的
（这就是"推了没反应"）。改用**冲量** `SetLinearImpulse`（会唤醒刚体），
冲量 = 质量 × Δ速度，质量从 `hkpMotion::GetMass()` 读：

```cpp
const float impulseScale = speed * worldScale * mass;   // 质量补偿，保证 Δv 精确
bhk->SetLinearImpulse(RE::hkVector4{ rel.x*impulseScale, rel.y*impulseScale, (rel.z+0.35f)*impulseScale, 0 });
```

日志也补了质量：`冲击推走碎块 'X': 距离=… 衰减=… 速度=… 质量=…`。

**编译部署 `169C712C`（590,848 字节）；部署 INI 已追加 `fBlastBaseSpeed=700.0`。**

> 调法：想让爆炸更强 → 调大 `fBlastBaseSpeed`（700 → 1200 就是接近 2 倍）；
> 想更弱 → 300。`fBlastForceScale` 只在爆炸 force 大于 1 时才起作用（例如龙吼 85）。

**v0.4.63（2026-11-25 07:5x）：外力冲击完全没反应 / force 改 10 和 100 没区别 —— 两个都是真 bug**

用户实测：火球在墙边炸仍然没反应；把 JSON 的 `force` 从 10 改成 100 也没区别。

**原因一：爆炸处理从来没被调用过。**
查日志里 `爆炸` / `外力冲击` / `冲击弹射` 全是 0 条 —— 说明 `OnExplosionRef` 一次都没进。
它原来挂在 `TESCellAttachDetach`（判断 base 是 `Explosion`），而**引擎生成的爆炸引用不会触发这个事件**。

改法：挂 `Explosion::Initialize`（`RE::VTABLE_Explosion[0]` 的 **0xA2** 槽）：

```cpp
struct ExplosionInitializeHook {
    static void thunk(RE::Explosion* a_this) {
        func(a_this);
        if (a_this) { FractureSystem::GetSingleton().OnExplosionRef(a_this); }
    }
    static inline REL::Relocation<decltype(thunk)> func;
};
REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_Explosion[0] };
ExplosionInitializeHook::func = vtbl.write_vfunc(0xA2, ExplosionInitializeHook::thunk);
```

同一个爆炸可能从两条路径进来（钩子 + 旧的 cell attach），`OnExplosionRef` 里加了
「同 FormID 500ms 内只处理一次」的去重。

**原因二：`force` 被速度上限吃掉。**
`blastSpeed = min(force × 12 × 衰减 × forceScale, 3000)` —— 火球 force≈50、衰减 0.5 时
已经有 `300 × forceScale`，**forceScale≥10 就顶到 3000 上限**，所以 10 和 100 看起来一样。

改法：

- `forceScale` 参与计算前先开**平方根**（0.25→0.5×、1→1×、4→2×、100→10×），
  这样面板/JSON 里的小数值也有明显区别；
- 冲击弹射单独用更高的上限 `kMaxBlastSpeed = 3200`（普通近战弹射仍是 3000）；
- 龙吼/冲击法术现在**用法术自己的 force**（日志实测「冷酷之力」`法术力=85`），
  而不是写死的 900：`speed = force × fBlastForceScale`。

**编译部署 `7FC74FC3`（590,336 字节）。INI 不变。**

> 验证方式：日志里现在应该能看到
> `爆炸钩子：已挂 Explosion::Initialize（vtable 0xA2）`，火球炸开后出现
> `爆炸 '...': force=... radius=... → 生效半径 ...、基准速度 ...` 和
> `  爆炸冲击：N 个可破坏单元在范围内`。

**v0.4.62（2026-11-25 07:3x）：新功能 —— 外力冲击（爆炸 / 龙吼 / 冲击法术）把整块墙震碎，碎块沿径向飞出去**

用户要的效果：火球在墙**右边**炸，就算没直接打到墙，墙也要碎，而且碎块往**左边**（远离爆心）飞；
龙吼、冰锥、冰风暴同理。并且 Blender 要能给每块碎块单独定义"力的影响倍率"。

### 上古卷轴的力系统（读引擎数据得到的结论）

| 来源 | 数据 | 表现 |
|---|---|---|
| **爆炸** `BGSExplosion` | `data.force`、`data.radius`、`data.innerRadius`、`flags.kIgnoreLOSCheck`、`flags.kKnockDown_*` | 引擎按**径向**推：从爆心指向物体，距离越近越强。火球/火墙/冰风暴的爆炸段都是这个 |
| **投射物** `BGSProjectile` | `data.force`、`data.speed`、`data.explosionType`（命中时生成的爆炸）、`data.explosionProximity` | 冰锥/箭矢沿**飞行方向**推；带 `explosionType` 的（火球）命中后转成爆炸 → 径向 |
| **龙吼（不卸之力）** | 没有可直接读的 `BGSExplosion`（是 spell + 冲击效果） | 沿**施法方向**推 |

引擎推物体用的是 `bhkWorld` 里的冲量作用（Havok action），**不是**给节点写速度；
所以我们不能"读它推了多少"，只能自己按同样的规则算一遍：**径向 + 距离衰减 × force**。

### 插件侧改动

1. `BlastInfo { center, radius, speed, cause }`：一次冲击的几何与强度。
2. `Break(..., const BlastInfo* a_blast)`：带 blast 时**每块各自**算
   `dir = normalize(碎块世界中心 - 爆心)`、`speed = 基准速度 × 衰减(1-d/r) × 该块 force 倍率`，
   连锁块不再打折（爆炸本来就该把整面墙掀开）。
3. `FractureSite::PushPieces(center, radius, speed)`：**已经分离的动态碎块**也被推一把
   （只写速度，符合硬规则）。
4. `OnExplosionRef`（爆炸引用）：
   - `blast.radius = explosion.radius × fBlastRadiusScale`（默认 1.5 → 没直接命中也会碎）；
   - `blast.speed = explosion.force × fBlastForceScale`（默认 12 → force 50 ≈ 600 单位/秒）；
   - 范围内单元 `Break(..., &blast)` + `PushPieces`。
5. 龙吼/冲击法术：`_pendingForces` 到点后同样走 `BlastInfo`（半径 512、基准 900）+ `PushPieces`。
6. 新 INI 键：`fBlastForceScale=12.0`、`fBlastRadiusScale=1.5`、`bBlastPushDebris=1`
   （项目 INI 与**部署 INI** 都已追加，保留用户原有设置）。

### Blender 侧改动（脚本 v3.38）

- 新自定义属性 `fracture_force`（面板「力的影响倍率」，0~10，默认 1.0）；
- `应用给选中碎块` 写入 / `清除` 删除 / `读取活动碎块` 回填；
- 导出 JSON 时每块多一个 `"force": 1.25`（=1.0 时不写，保持文件精简）；
- 面板列表显示：`Cube_f_03：数量=3  s=自动(按面)  采样=默认(全局=VERTEX)  力=1.50`。

### 可以这样调

```ini
; 觉得炸得太远/太近 → 改 speed 系数
fBlastForceScale=12.0
; 觉得"没打到的墙也碎"范围太大 → 调小
fBlastRadiusScale=1.5
; 不想要碎块被推飞，只要墙碎
bBlastPushDebris=0
```

**编译部署 `372ED9D8`（589,824 字节）；脚本 `4AD49510`（141,015 字节）已同步 addons。**

**v0.4.61（2026-11-25 07:0x）：龙吼还是不动，但"按 T 等待一小时后碎块突然掉下来" —— PositionPlayerEvent 不是每帧**

v0.4.60 用 `PositionPlayerEvent` 当每帧心跳。用户实测：喊龙吼没反应，**按 T 等待一小时、等待结束碎块才掉下来**。
这条现象说明：**力已经排进 `_pendingForces` 了，只是没有 tick 去处理它**；
"等待结束"会关闭菜单 → 产生输入事件 → 才驱动了一次 `Pump`。
也就是说 `PositionPlayerEvent` **只在玩家位置更新/换 cell 时发**（它的注释就是 "related to cell transitions"），不是每帧。

改法（v0.4.61）：

1. 挂 `PlayerCharacter::Update`（`Actor::Update(float)`，vtable **0xAD**，主线程每帧调用）：

   ```cpp
   struct PlayerUpdateHook {
       static void thunk(RE::PlayerCharacter* a_this, float a_delta) {
           func(a_this, a_delta);                                   // 原函数
           FractureLab::FractureSystem::GetSingleton().Tick();       // 100ms 节流
       }
       static inline REL::Relocation<decltype(thunk)> func;
   };
   REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_PlayerCharacter[0] };
   PlayerUpdateHook::func = vtbl.write_vfunc(0xAD, PlayerUpdateHook::thunk);
   ```

   `write_vfunc` 只改 vtable 槽，不 patch 代码，不需要 trampoline；仍然是**纯主线程**，
   不排任务、不起线程 —— v0.4.58 的崩溃修复和 v0.4.59 的读档恢复都原样保留。
2. `PositionPlayerEvent` 的 sink 保留（无害，当作补充触发）。

日志新增：`主线程心跳：已挂 PlayerCharacter::Update（每帧 Tick，100ms 节流）`。

**编译部署 `3728BE6B`（583,168 字节）。INI 不变。**

**v0.4.60（2026-11-25 07:0x）：不卸之力龙吼打不碎石墙 —— 延迟任务没人驱动**

用户反馈：v0.4.59 用龙吼（不卸之力）对着石墙喊，墙不碎；2.9 能碎。

对比 2.9 → v0.4.59 的全部差异只有三处（`Events.cpp` -5、`FractureSystem.cpp` -54、`main.cpp` -6），
**全是删掉 AddTask / 后台线程**，龙吼本身的代码没动过。所以问题在"驱动"上：

```text
BreakAlongForce（SpellCast 事件里调用）
  if (_entries.empty()) return false;          ← 只认"已经接管"的引用
  …射线找目标 → _pendingForces 排队（延迟 0~0.6s，模拟冲击波飞行）
Pump() 里才处理 _pendingForces              ← 而 Pump 以前是 500ms 定时驱动的
```

两个断点：

1. **读档后第一次喊时墙可能还没被接管** → 直接 `return false`。
   （近战没事，因为 `Break()` 里有"命中时补建"。）
2. **即使排进 `_pendingForces`，也没有主线程定时器去处理它** —— 只能等输入事件。

改法（v0.4.60，**不碰崩溃修复、不碰读档恢复**）：

1. **主线程 per-frame tick**：`PlayerCharacter` 本身就是 `BSTEventSource<PositionPlayerEvent>`，
   通过 `player->AsPositionPlayerEventSource()` 注册一个 sink；玩家位置每帧更新时回调
   → `FractureSystem::Tick()`（100ms 节流）→ `Pump()`。
   全程主线程，**不排任务、不起线程**（v0.4.58 的崩溃就是后台线程投递任务引起的）。
   `Pump` 里"到点的力/错峰释放/VFX"都在 200ms 总节流之前处理，所以 100ms tick 足够及时。
2. **`BreakAlongForce` 自己补发现**：`_entries` 为空时先 `SweepNearPlayer()`（主线程），
   再找目标；仍然为空才 `return false`，并打日志。

日志新增：

```text
主线程心跳已注册（PositionPlayerEvent → 每帧 tick）
瞬时力法术：还没有接管任何引用，先做一次全 cell 扫描     ← 需要时才会出现
```

**编译部署 `E86E8409`（582,144 字节）。INI 不变。**

**v0.4.59（2026-11-25 06:4x）：读档后第一次打墙会"碎块先变完整模型、再掉下来" —— 恢复时机挪到读档那一刻**

v0.4.58 修掉崩溃后，用户反馈：载入存档、再打石墙时，**所有碎片突然变回完整模型，然后碎块又掉下来**。

原因：v0.4.58 删掉了 500ms 后台投递，`Pump` 重新变成"输入驱动"。
于是**引用发现**（`OnReferenceLoaded` → `ApplyTemplateLocals` + `ShowIntact`）也变成输入驱动 ——
读档后石墙还没被发现，玩家第一次点击攻击时：

```text
输入事件 → Pump → SweepNearPlayer 发现石墙 → ApplyTemplateLocals + ShowIntact（墙“复原”一下）
        → 命中 → Break → ShowFractured（碎块出现）→ 逐块释放（碎块掉下来）
```

两件事挤在同一瞬间，观感就是"先复原、再碎一次"。

改法（v0.4.59，**保留 v0.4.58 的崩溃修复**）：

1. `main.cpp` 的 kPostLoadGame / kNewGame 改成调 `FractureSystem::OnLoadFinished(reason)`。
2. `OnLoadFinished`（主线程同步，不排任何任务）：
   - 解除 `_suspend`、清空 `_rechecks`；
   - **立刻** `SweepNearPlayer()` 做一次全 cell 网格扫描 → 每个引用都走 `OnReferenceLoaded`
     （= `ApplyTemplateLocals` + `ShowIntact`，也就是"恢复到未被破坏的样子"）；
   - 再 `ForceAllIntact()` 兜一遍已接管的单元。
3. 日志会打出：`读档后: 全量扫描完成（0 → N 个引用，用时 xx ms）`。

于是：**读档那一刻墙就是完整的**，第一次攻击不再有"复原"闪变，只看到正常碎裂。

**编译部署 `349D39F1`（580,608 字节）。INI 不变。**

**v0.4.58（2026-11-25 06:1x）：修"打石墙时随机闪退"（5 次内必崩）—— 根因是后台任务投递**

用户给的对照：`2.7`（v0.4.37）从不崩、`2.8`（v0.4.51）开始崩，两版之间新增的东西只有
「同 NIF 非物理节点（otherparts）读档恢复」这一整块。逐文件 diff（2.7 → 2.8）：

```text
Fracture.cpp        +440   兄弟节点模板/包围球重算/三角网刚体钉回
FractureSystem.cpp   +98   SweepSiblings / StartSweepThread / jthread / 全网格扫描
Config.cpp           +24   新 INI 键
```

**CrashLogger 的证据**（`crash-2026-11-25-05-31-27 / 05-40-03`）：

```text
[ 0][P] VCRUNTIME140.dll+001DE10   vmovdqu ymm1,[rdx]      ← memcpy 读越界（堆被踩坏的受害者）
[ 1][P] FractureFramework.dll+0040183                        ← 我们
[ 2][P] skse64_1_6_1170.dll+00199AF                          ← SKSE（任务派发）
[ 3][P] SkyrimSE.exe+0647A01  FUN_1406479e0_647A01
[ 4][P] SkyrimSE.exe+06D356F  Job_Post_process_6D356F        ← 工作线程（job）
[ 5..8] BSJobs::JobThread::ProcessNextJob / ThreadProc       ← 线程入口
POSSIBLE RELEVANT OBJECTS:
    RDI: (TESObjectREFR*) [0x0001F215] ("Skyrim.esm")        ← 那面石墙
    RSP+10: (SKSE::TaskInterface::Task*)                     ← 是个 SKSE 任务
    RSP+1F0: (BSJobs::JobThread*)
```

结论：**`SKSE::GetTaskInterface()->AddTask([]{ Pump(); })` 实际跑在 job 线程上**，
和主线程（输入驱动的 `Pump`）同时改 `_entries` / 场景图 / Havok / spdlog，
把堆和 `std::string` 踩烂，之后随便一次 `memcpy`（打日志格式化字符串）就崩。
2.7 之所以稳，是因为它只有"3D 附着"时偶尔投一次任务；2.8 起变成**每 500ms 一次**，必崩。

改法（v0.4.58）：

1. **删掉 `_sweepThread` / 定时投递**：`StartSweepThread()` 保留名字但只打一行日志，
   周期清扫回到 2.7 的行为（输入/命中/3D 附着事件驱动）。
2. **全项目不再有任何 `AddTask`**：3D 刚附着后的"下一帧复核"改成
   `QueueRecheck(ref)` → `_rechecks`（`NiPointer`）→ 主线程 `Pump` 里 `ProcessRechecks()` 消费。
3. **主线程守门**：`IsMainThread()`（初始化时记下 `std::this_thread::get_id()`），
   `Pump()` 开头非主线程直接丢弃并 `error` 一次。
4. **读档挂起**：`ResetAllState`（kPreLoadGame）置 `_suspended=true`，
   `ForceAllIntact`（kPostLoadGame / kNewGame）清掉；挂起期间 `Pump` 直接返回 ——
   这条针对另一类崩溃 `crash-2026-11-25-05-48`（`GMemoryHeapPT::DestroyItself` /
   `GSysAllocPaged::shutdownHeapEngine`，即 Havok 世界销毁时被我们碰了）。

**编译部署 `280C9D0D`（579,584 字节）。INI 不变。**

> 副作用：不再有"站着不动也自动修 otherparts"的 500ms 兜底，改回"动一下/打一下才修"（= 2.7 行为）。
> 如果之后还崩，日志里会出现 `Pump() 在非主线程被调用` 或能在 crash log 里直接看到新栈。

**v0.4.57（2026-11-24 04:0x）：设了 3 个点，游戏里只冒 1~2 个 —— 是"朝向筛选"把背面的点删了**

用户实测：每块都设成 3 个自动采点，但游戏里只有 1~2 个位置冒粒子。

原因（老日志也能对上：`Cube_f_03 点 1/2`、`Cube_f_07 点 1/1`）：
`spawnEmitVfx` 只保留 `dot(点相对几何中心, 朝外方向) > 0.1` 的点，且**只有全被筛掉时才回退**。
一块 3 个点里如果 1~2 个在背面，就只剩 1~2 个。

改法（v0.4.57）：

```cpp
// 不再丢弃：按 dot 从大到小排序，取前 wanted 个（朝外的优先，数量一定够）
std::stable_sort(ranked...);
const std::size_t wanted = std::min(usable.size(), wantedCount);
std::shuffle(usable.begin(), usable.begin() + wanted, rng);   // 只打乱被选中的这些
logger::debug("  特效[emit_points] '{}'：导出 {} 点，朝外 {} 点，本次生成 {} 点", ...);
```

- 现在只要这块导出了 N 个点、规则写 `points: N`，就一定生成 N 个（除非导出点本身就少于 N）；
- 背面的点也会生成（可能被碎块挡住看不见），但**数量不再打折**；
- 日志多一行 `导出 X 点，朝外 Y 点，本次生成 Z 点`，可核对。

1. **`max_hop` 语义改了**：以前它是"连锁块数"（`1` = 再连锁 1 块），所以设 1 会出现"打一块、
   额外掉一块"。现在改成**"一次命中最多释放几块（含被打中的那块）"**：
   | `max_hop` | 行为 |
   |---|---|
   | `1` | **只碎被打中的那一块，完全无连锁**（这就是你要的效果） |
   | `2` | 被打中的 + 1 块连锁 |
   | `3`（默认） | 被打中的 + 2 块 |
   | `0` | 不限（整条支撑链塌到底） |

   实现：`chainBudget = maxHop > 0 ? maxHop - 1 : 0`，另加 `unlimited = (maxHop == 0)` 标志
   （因为 0 原本就表示"不限"，不能直接参与减法）。**悬空检测**那段用的是同一口径。
   Blender 面板的标签/说明也同步改了（脚本 v3.30）。
   ⚠️ 旧 JSON 的 `max_hop: 3` 现在会少掉一块（以前是 3 块连锁，现在是 2 块）。想要原来的效果就写 4。

2. **特效位置诊断**：`AttachEffect` 里新增两条 debug 日志（`bVerboseLog=1` 才有）：

   ```text
   VFX 包围球：'effects\smoke.nif' boundC 相对生成点=(0.0,0.0,0.0) boundR=48.0
     子节点 'smoke-Emitter' local=(0.0,0.0,0.0) scale=1.00 boundR=48.0
   ```

   - `boundC 相对生成点` **≈0** → 我们把特效放对了，位置偏移来自特效自身（粒子半径/上升/尺寸）；
   - 明显不为 0（几十单位）→ 特效模型自己的几何偏心，或者我们算错了，再看子节点 `local`。

---

## 3. 代码地图（v0.4.52）

```text
src/main.cpp               SKSE 入口、日志（FractureFramework.log）、版本号（0.4.52）、注册事件、
                           SKSE 消息监听（读档前清状态 / 读档后强制完整模型）、
                           启动 500ms 定时投递线程（v0.4.46→49，跑完整 Pump）
src/Config.{h,cpp}         INI 读取（35 个字段，INI 里 35 个键）
src/Fracture.{h,cpp}       场景图扫描、_i/_f 状态切换、逐块释放、quality 兜底、
                           地面探测（ProbeGround/LogGroundProbe/LiftAboveGround）、
                           状态机辅助（PieceStageOf）、射线拾取（PickBodyInWorld/PickBodyAlongRay）、
                           碎块原始包围球（cleanBound，v0.4.23）、
                           运动系统锁定（locked，v0.4.24）、
                           读档重置节点/刚体变换（v0.4.26）、
                           兄弟节点体检（RepairSiblingBounds/RepairSiblings/PinSiblingBodies、
                           HasTriMeshShape、IsSiblingDisplaced、FixSubtreeTransforms，v0.4.41→48）、
                           引用根子节点诊断（LogRootChildren，v0.4.38→39）
src/FractureSystem.{h,cpp} 按引用管理、命中/连锁/Pump、爆炸引用、施法事件桥接、
                           接触点解析、分帧释放队列、离屏延迟队列、弹射（LaunchSpec）、
                           按 JSON motion_system 刷新锁定标记（v0.4.24）、
                           锁定块看门狗（WatchLockedPieces，v0.4.25）、
                           周期兄弟节点清扫（SweepSiblings，v0.4.45）、
                           整个已加载 cell 网格的接管扫描（SweepNearPlayer，v0.4.51）
src/FractureGraph.{h,cpp}  JSON 关系图 / VFX 配置 / motion_system /
                           v0.4.52：emit_points（EmitPoint）+ VfxSpec.points + 加载时统计日志
src/Vfx.{h,cpp}            impact/attach 特效：ARTO → 手挂 NIF（默认）→ 引擎临时特效（实验）；
                           生成点（包围球贴面）、parent 纠正、归属日志、资产诊断、
                           到寿命"停发射 + 自然消散"（FadeTickController）/回收
src/Events.{h,cpp}         TESHit / TESObjectLoaded（含爆炸引用）/ TESCellAttachDetach /
                           TESSpellCast / 输入心跳
src/Json.{h,cpp}           极简 JSON 解析
out/blender_fracture_builder.py  Blender 生成器 v3.25（特效发射点 emit_points / 每节点 凸包/MOPP / `_i` 多形状合并）
tools/                     诊断脚本（见下）
```

**新增/改动过的关键函数**（改之前一定要读）：

| 位置 | 作用 |
|---|---|
| `Events.cpp HitEventSink::ProcessEvent` | 命中入口：解析 `source`/`projectile` 表单、算"力"、拦持续施法、转给 `Break` |
| `Events.cpp SpellCastEventSink::ProcessEvent` | 施法入口：读法术力、记施法朝向、龙吼/无投射物瞬间触发 |
| `Events.cpp ObjectLoadedEventSink` | 分出 `FormType::Explosion` → `OnExplosionRef` |
| `FractureSystem::Break` | 一次命中的全部流程（接触点 → 状态校验 → 选块 → 连锁 → 释放 → 弹射） |
| `FractureSystem::makeLaunch` | 组 `LaunchSpec`：力度（JSON/INI/倍率，上限 `kMaxLaunchSpeed=3000`）+ 方向 + up/spread/spin |
| `FractureSystem::OnExplosionRef` | 有力爆炸按爆点触发范围内的可破坏单元 |
| `FractureSystem::BreakAlongForce` | 沿朝向找最近可破坏单元（龙吼），按波速延迟 |
| `FractureSystem::RememberCastAim / GetCastAim` | 施法瞬间朝向（3s 有效、用后即清） |
| `FractureSystem::Pump` | 200ms 节流；**节流之前**处理冲击波延迟队列与分帧释放队列 |
| `FractureSite::PickNearestToPoint` | 只从 Attached 里按“包围球表面距离”取最近块。**v0.4.23 起用 `PieceBoundCenter/PieceBoundRadius`（扫描时抓的干净 bound），不读 live `worldBound`** |
| `FractureSite::NearestPieceIncludingReleased` | 包含已分离块，用于“打中的是不是已分离块”判定。**同样用干净 bound**；live 被撑大时打一行 debug |
| `PieceBoundCenter / PieceBoundRadius / CaptureCleanBound` | v0.4.23：碎块原始包围球（节点局部中心 + 半径）。扫描时 `UpdateWorldBound()` 后抓一次；attach VFX 挂在碎块上会把 live bound 撑大，选块一律用这份 |
| `FractureSite::ReleasePiece` | 单块释放（状态 → 地面修正 → 切动态 → **quality 兜底** → 写速度 → 探针）；**v0.4.24 起先查 `piece.locked`，锁定块直接拒绝** |
| `FractureSite::TickLockedWatchdog` | v0.4.25：锁定块看门狗。基准刚体位置 + 0.5s 比较；变动态或位移 >0.5 Havok 就 warn。由 `FractureSystem::WatchLockedPieces` 每 0.5s 调 |
| `FractureSite::SetOriginalLocalsFromMap / ResetTransformsToOriginal / RecaptureCleanBounds` | v0.4.26：用 NIF 模板的节点 local 覆盖原始变换；`ShowIntact/ShowFractured` 开头把节点 + 刚体拉回原始值并重算 cleanBound |
| `ResetBodyFromNode` | v0.4.27：**先冻结 → 写位姿 → 读回 `bhkRigidBody::GetTransform` 核对旋转（不对就试共轭）→ 清线速度/角速度**。`freezeFirst` 参数给 `bFreezeIntact=0` 的 `_i` 用 |
| `ReadBodyRotation / RotationDiff / BodyRotationDelta / ZeroBodyVelocity` | v0.4.27：`hkRotation` 是列向量布局，转成 `NiMatrix3` 行主序再比；`BodyRotationDelta` 就是日志里的 `rotDelta` |
| `FractureSite::RepairAttachedPose` | v0.4.27：冻结完再核对一遍位置，偏 >1 游戏单位的补一次（日志 `冻结后有 N 块碎块的刚体不在原始位姿上…已补位`）。只碰 `kAttached` 未释放的块 |
| `FractureSite::PieceSurfaceDistance / NudgeReleasedPiece` | v0.4.28：前者算接触点到碎块包围球表面的距离（闸门用）；后者给"卡在原位的已分离块"补一记速度（只写线速度/角速度），见 2.12 |
| `FractureSystem::Break` 1.9) 闸门 | v0.4.28：最近那块是已分离的、但 **64 游戏单位内还有 Attached 的块** → 按"打墙"继续（并补推卡住那块）；否则仍旧不触发 |
| `ResetRefRootToData` | v0.4.26：3D 根节点和引用 `data.location/angle` 不一致时按 data 重置（读档后被物理拖走的兜底） |
| `FractureSite::ProbeGround / LogGroundProbe` | 向下射线找地面（跳过自己/`_i`/未释放邻居），日志诊断 |
| `FractureSite::LiftAboveGround` | 切动态前把"刚体中心"抬到地面之上（**只按中心算，不可靠**，见 4.7） |
| `FractureSite::TickProbes` | 0.7s / 2.5s 复核：只打印 + 告警，**不改物理状态** |
| `FractureSystem::Break` 里的特效块 | `impact_vfx` 对 `releaseOrder` 里**每一块**生成（被打中的那块用命中点沿法线外移，连锁块用自己外侧点）；**impact 的 lifetime 来自 JSON（`hasLifetime`）；没写才回退成 -1**；`attach_vfx` 对每个 releaseOrder 块用 `AttachSpawnPoint` 生成；只在 `Settings::Get().enableVfx` 且 cell 有效时跑 |
| `Vfx::SpawnVfx` | 特效总入口：先试同模型 ARTO（`ApplyArtObject`）→ 手挂 NIF（默认）→ 开关打开时试 `BSTempEffectParticle::Spawn`；按"NIF 序列时长 / JSON lifetime"算出**停止发射时刻** `expireAfter`，网格淡出 `fade`，以及 `fVfxDrainMaxSeconds`。impact 和 attach 现在共用这一套（区别只在 `FractureSystem` 传入的 lifetime） |
| `Vfx::SpawnEngineEffect` | 引擎临时特效封装：路径剥掉 `meshes\`、字符串驻留（`modelName` 是裸 `const char*`）、单位朝向、`flags=0`、follow 时把碎块节点当 spawnNode；它只能整体回收，所以传 `expireAfter + fade` |
| `Vfx::AttachSpawnPoint` | 生成点：碎块中心 + 朝外方向 × (`min(包围球半径×0.6, 32)` + `fVfxSpawnMargin`)；**不用** `GetAabbWorldspace`（返回旋转后的世界 AABB，比碎块大 1.5~2 倍）；朝外方向优先命中面法线，其次"中心→接触点"，再其次"玩家相机→中心"。**v0.4.22：`bVfxSpawnAtCenter=1` 时直接返回 `worldBound.center`** |
| `Vfx::AttachEffect` | 手挂：清掉旧 `parent` → 折算局部变换 → `AttachChild` → **校验/纠正 parent** → `StartAnimations` → `ActivateSequences` → 强制可见。**不传时间、不手工 Update**（4.9） |
| `Vfx::StopEmitters` | 到寿命时真正"停发射"：遍历 `NiParticleSystem::modifierList` 把 `order == kEmitter` 的修改器 `SetActive(false)`，并把 `NiPSysEmitterCtlr`/`BSPSysMultiTargetEmitterCtlr` 的 `kActive` 摘掉（否则 Emitter Active 插值器会把它写回来）。**不动** `NiPSysUpdateCtlr`，否则剩下的粒子不会老化。 |
| `Vfx::BeginEnd` | 收尾起点（每个特效只跑一次）：停发射器、抓网格 shader 快照、按 `bVfxNaturalDrain` 决定进"自然消散"还是"整体淡出"，并打 `到寿命 …` 日志 |
| `Vfx::CollectParticleStats` | 数活粒子：累加 `NiPSysData::numVertices`（死掉会被 AgeDeath 移除）和 `particleInfo` 里的"最长剩余寿命"，用于判断消散是否结束 |
| `Vfx::FadeTickController` | 自定义 `NiTimeController`，只重写 `Update(float)`；挂在根/粒子系统控制器链末尾。`kind=0`（根）跑状态机，`kind=1`（粒子系统）在 `NiPSysUpdateCtlr` 之后写粒子数据，是唯一能"写进最终渲染值"的位置 |
| `Vfx::TickFade` | 每帧状态机：**自然消散**（不动粒子，只数数，归零才 `readyRemove`）/ **兜底淡出**（超 `fVfxDrainMaxSeconds` 或 `bVfxNaturalDrain=0`）/ **纯网格**（alpha 淡出后回收） |
| `Vfx::StartFallbackFade` | 自然消散超时：抓当前粒子颜色/尺寸快照、重置淡出计时、打 warn |
| `Vfx::ApplyShaderFade / ApplyParticleFade / ApplyRootFade` | **只在淡出模式**用：按 `mul` 写材质 alpha + baseColor/baseColorScale、粒子 color/sizes、`SetActiveVertexCount`、根节点缩放。自然消散模式**不写**这些值 |
| `Vfx::UpdateVfx` | 只做回收（`readyRemove` → 摘控制器 + DetachChild），以及"5s 没 tick 告警 / 30s+上限 强制回收"的兜底；不做任何淡出/停发射 |

**诊断工具**：

| 工具 | 用途 |
|---|---|
| `tools/piece_hull_dump.py` | 读 NIF 里每块 `bhkConvexVerticesShape` 的顶点，算凸包 AABB（半高/偏心），用来判断"凸包埋进地形多少" |
| `tools/esm_coll_dump.py` | 解 `Skyrim.esm` 的 55 条 `COLL` 记录，打印碰撞层矩阵（谁和谁碰） |
| `tools/dump_bodies.py` | 读 NIF 里每个 `bhkRigidBody` 的全部字段（motion/quality/mass/filter/…） |
| `tools/log_physics.py` | 按碎块汇总日志里的 quality/世界/速度/阶段 |
| `tools/nif_collision_dump.py` | 逐字节对比两个 NIF 的碰撞字段 |

---

## 4. 关键机制（改之前必须知道）

### 4.1 触发链路总览

```text
TESHitEvent ──> 解析 source(武器/法术/爆炸) + projectile(投射物表单)
             ──> 算"力"：投射物 force / 投射物爆炸 force / 法术效果爆炸 force / 爆炸 force
             ──> 持续施法(kConcentration) → 直接拦掉
             ──> 非物理来源且无 force → 拦掉
             ──> Break(target, cause, hitPoint, attacker)

TESSpellCastEvent ──> 读法术力 + 记施法朝向（供命中定位）
                  ──> 龙吼(kVoicePower) 或无投射物 → BreakAlongForce（按波速延迟）

Explosion 引用 ──> force>0 才处理 ──> 半径内已接管单元 → Break(爆点)
```

### 4.2 接触点解析顺序（`Break` 内）

| 顺序 | 来源 | 说明 |
|---|---|---|
| 1 | `命中点(投射物/爆炸)` | `a_hitPoint` 非空（投射物落点 / 爆点）——最准 |
| 2 | `施法瞄准` | `GetCastAim(attacker)`：施法瞬间记录的朝向（3s、用后即清） |
| 3 | `攻击者武器` | 攻击者武器/魔法挂点 → 模型中心，射线穿透非本单元碰撞体（最多 4 次） |
| 4 | `攻击者武器(后撤)` | 起点陷在碰撞体里时，沿远离模型中心方向退 96 再打 |
| 5 | `攻击者方向(球面)` | 从"朝攻击者一侧的包围球表面"打向中心 |
| 6 | `玩家瞄准` | 玩家准星射线（仅玩家自己） |

**拿不到任何一个 → 本次不触发**（重要，不要再加"猜"的兜底）。

单位：日志里 `point=(…)` 是游戏单位；`body=(…)`（探针）是 Havok 单位。**Havok = 游戏 / 70**。

### 4.3 各类攻击怎么触发

| 来源 | 判定 | 接触点 |
|---|---|---|
| 近战/箭（玩家或 NPC） | `source` 是 Weapon/Armor/Ammo → 直接放行 | 攻击者武器射线 |
| 投射物法术（火球/冰锥/闪电链） | 读投射物/法术的 force > 0 | 施法瞬间朝向 |
| 持续施法（火舌/霜噬/闪电） | `castingType == kConcentration` → 拦住 | — |
| 龙吼（不卸之力） | `SpellType::kVoicePower` → 一律瞬时路径 | 沿朝向射线，按 `距离/3000` 延迟 |
| 爆炸引用 | `BGSExplosion::data.force > 0` | 爆点本身，`radius + 128` 内所有已接管单元 |
| 无力法术 / 纯伤害爆炸 | force == 0 → 拦住 | — |

### 4.4 碎块状态机

```text
Attached  ──ReleasePiece 开始──> Detaching ──成功变动态──> Detached
   ^                                   └──失败──> Attached
ShowIntact() / ShowFractured() 会把所有块复位成 Attached
```

- 只有 `Attached` 参与原始物体的破坏判定（选块 + "是不是已分离块"的校验都用它）。
- **不要用距离判断块属不属于原始物体**——用状态。

### 4.5 分帧释放

`Break` 里第一块立刻 `ReleasePiece`，其余进 `_pendingReleases`（每块间隔 120ms），
由 `Pump` 在**节流之前**逐块执行。日志：`立即释放 N 块、排队 M 块`。
顺序是"离接触点最近的先放"，所以先放的那块被邻居夹得最死（见 2.4）。

### 4.6 释放路径（v0.4.13，**改这里前先读第 0 节**）

`FractureSite::ReleasePiece()`，严格按这个顺序：

```text
1. 标记状态（released / kDetaching / releasedAt / probePending）
2. LiftAboveGround()                     ← 必须在 SetMotionType 之前（只按刚体中心算，见 4.7）
3. SetNodeMotion(kDynamic)
   └ 如果 motion 没变化，WakeNode() 后再切一次
4. ★ quality = GetQualityType()          ← 必须在 SetMotionType 之后读（之前读到的是冻结态的 0）
   └ 如果 quality ∈ [0,2]（静态档）：SetQualityType(MOVING=4) + logger::warn
5. WakeNode()
6. 日志：motion X -> Y quality=MOVING(4)（ok）
7. 写弹射速度（SetLinearVelocity / SetAngularVelocity），只在"静态→动态"这一刻
8. [释放后] + LogGroundProbe("释放时")
9. stage = ok ? kDetached : kAttached
```

- **quality 的语义是"NIF 说了算"**：NIF 写 3/4/5 就不动它，只有写了静态档才兜底。
- 第 3 步之后**只允许写速度**，不能再改运动类型/位置/quality。
- 弹射速度在 `Break` 里组好（`LaunchSpec`），`ReleasePiece` 只负责写。

### 4.7 地面探测与抬升（诊断用，**不可靠**）

- `ProbeGround(index, world, groundZ, bodyZ)`：从刚体位置上方 96（游戏单位）向下打 256，
  跳过自己/`_i`/未释放邻居，取第一个"别人的碰撞体"作为"地面"。
  **它跳不过别的引用**——打到隔壁墙的碎块、石头、玩家都算"地面"。
- `LiftAboveGround`：`SetPosition` 把**刚体中心**抬到"地面 +2"。问题：
  1. 用的是刚体中心，不是凸包底面；碎块半高 20~84，抬 2 单位等于没抬（见 2.2 的几何背景）；
  2. "地面"可能是随便什么东西：实测出现过把块抬高 **69 游戏单位**（按一个假地面）的情况；
  3. 它只挪刚体、不挪节点（`nodeDelta` 会等于抬升量），下一帧才被同步纠正。
- 结论：`LiftAboveGround` 现在既不能解决埋深、又可能把块弹到半空，**建议删除或改成按凸包世界 AABB 底面抬**。
- **2026-11-22 09:13 复现（v0.4.26）**：`[地面修正] 'f_05': 刚体 z=-165.6 在地面 z=-140.8 之下，抬升 26.8`
  → `[释放后] … nodeDelta=26.8`。但**第一次碎裂（09:11:46.966）也完全一样**，
  所以它只解释“单块跳 26.8”的视觉偏移，**不能解释“传送回来才怪”**（见 11.0 / 11.5）。
- `LogGroundProbe` 在三个时刻打印：`释放时` / `复核 0.7s` / `复核 2.5s`。

### 4.8 没有改动的物理路径（别以为改了）

`ShowIntact` / `ShowFractured` 的层与冻结逻辑、`WakeNode`、`SetNodeMotion` 的"两个都试"写法、
`fReleaseRadius`/支撑链/分帧——**全部保持原样**。v0.4.13 只删了 `RepairPiece` 和它带来的 quality 改写。

### 4.9 特效（VFX）路径（v0.4.21，调试看 2.6）

**JSON 两个键**（都在 fragment 条目里，`VfxSpec{model, lifetime, scale, follow, hasLifetime}`）：

| 键 | 生成时机 | 位置 | 备注 |
|---|---|---|---|
| `impact_vfx` | 命中时就生成（`Break` 里，需要 `hitInfo`） | 被击中的块：命中点沿表面法线外移 `max(12, margin*2)`；连锁块：`AttachSpawnPoint`。**`bVfxSpawnAtCenter=1` 时两种都直接用碎块中心** | `follow` 时跟碎块；**v0.4.21 起 `lifetime` 由 JSON 控制**：`>0` = 到点停发射（之后走 4.9 的自然消散）；`<=0` 或没写 = 由 NIF 决定（序列时长 / 3s 兜底）；**对 releaseOrder 里每一块都生成** |
| `attach_vfx` | 每块**被释放**时生成（按 `releaseOrder`） | `AttachSpawnPoint(piece, 朝外方向, fVfxSpawnMargin)`（包围球贴面 + margin；`bVfxSpawnAtCenter=1` 时用碎块中心） | 跟着块走（`follow`），JSON lifetime 超过序列时长时压到序列时长 |

> 注意：**ARTO 快路只对 `follow && lifetime>0` 的 attach 生效**（impact 一般 `follow=false`，
> 所以即使写了 lifetime 也不走 ARTO）。
> 没有同模型 ARTO 时走手挂 NIF（默认），`bVfxUseTempEffect=1` 时才先试引擎临时特效
> （本机实测它返回非空但 `particleObject` 为空 → 回退手挂，等于白调用一次）。

**`SpawnVfx` 的三条路**（`Vfx.cpp`）：

1. **ARTO 快路**：`follow && scale≈1 && lifetime>0` 且**能在 335 个原版 ARTO 里按 model 路径匹配到**
   一个 `artType == kMagicHitEffect` 的 —— 走 `TESObjectREFR::ApplyArtObject`（引擎原生，粒子由
   `BGSParticleObjectCloneTask` 驱动，最可靠）。日志：`VFX[ARTO]: … 挂到碎块 '…'`。
2. **手挂 NIF（v0.4.16 默认）**：`BSModelDB::Demand(model)` 加载（先试 `effects\x.nif`，再试
   `meshes\effects\x.nif`，拿到的是**缓存模板**，只用来读时长/诊断）→ **每一份都 `Clone()`**
   → 清空 `parent`/`parentIndex` → `AttachChild` 到**碎块节点 / 引用根节点** → 按 children 下标
   对齐 `parent`/`parentIndex` → `StartAnimations` → 对 Inactive 的序列
   `Activate(0,false,1,0,nullptr,false)` → `ForceEffectVisible`。
   日志：`VFX[NIF]: 模型 '…' 由 BSModelDB 加载为 '…'` / `'…' 挂到 <锚点> '…'`。
3. **引擎临时特效（实验性，`bVfxUseTempEffect=1` 才走）**：
   `BSTempEffectParticle::Spawn(cell, lifetime, model, 单位朝向, 世界点, scale, flags=0, spawnNode?)`
   - 引擎自己加载模型、用克隆任务复制粒子系统、按游戏时间推进序列/粒子、到寿命自己回收；
   - `follow=true` 时把**碎块节点**当 `spawnNode`，引擎按 `spawnNodeTransform` 让它跟着碎块走；
   - 前提是 `cell3D` 已挂上（`GetCellRoot(cell)` 非空），否则自动退回手挂；
   - **模型路径字符串必须驻留**：`BSTempEffectParticle::modelName` 是裸 `const char*`，
     传 `std::string::c_str()` 会悬空（代码里用 `InternModelPath`）。
   - 本机 1.6.1170 实测：`Spawn` 返回非空，但 `particleObject` 为空（不渲染）→ 默认关闭。

**父节点选择（v0.4.15 起，关键）**：

```text
follow=true  → 碎块节点（一定在引用子树里，引擎会每帧 Update）
follow=false → 引用自己的 3D 根节点（a_ref->Get3D()）
               只有它不可用时才退回 cell3D
```

**为什么不能挂 cell3D**：Skyrim 是**逐个引用**更新 3D 的，不是遍历整个 cell3D。挂在 `cell3D` 上的
特效不会收到每帧的 `UpdateDownwardPass` → `NiControllerSequence` 永远停在第一帧。表现就是
"同一个 fireballexp01，当 impact（挂 cell3D）只有一片黄光，当 attach（挂碎块）完整播放"。

**另一个坑：`parent` 字段**。`BSModelDB::Demand` 返回同一个缓存实例，`Clone()` 出来的节点可能
还带着旧父节点的 `parent` 指针；引擎每帧用 `child->parent->world` 算世界变换 → 特效会跟着
**上一个碎块**跑（实测：打新碎块，掉的旧碎块身上冒特效）。所以 `AttachEffect` 里：
挂之前 `parent != 新父节点` 就清空；`AttachChild` 之后在父节点 `children` 里找到实际下标，
把 `parent` 和 `parentIndex` 一起写对（`DetachChild` 会用到下标，不能只改 `parent`）。

**名单过滤（v0.4.17，问题 1 的关键）**：

`releaseOrder` 必须只包含"**当前仍然 Attached 且没释放过**"的块。JSON 关系图是静态的，
连锁展开时上一击已分离的块仍然满足"支撑者都没了"，所以**必须**在 `push_back` 前查
`PieceStageOf(index) == kAttached && !IsReleased(index)`（v0.4.17 修的就是这个）。
特效循环再兜一层：`index != *picked && 阶段 != kAttached` 直接跳过。
被击中的那块在"立即释放"之后本来就是 Detached，所以用 `*picked` 单独放行。

**硬规则：不要再手工推进控制器。**
`NiControllerManager` / `NiParticleSystem` 都挂在场景图里，引擎每帧的 `UpdateDownwardPass`
会用**游戏自己的时间**推进它们。插件再调 `manager->Update(elapsed)` / `manager->Start(0)` /
`node->Update(时间)`，等于给同一棵树塞第二套时间基：序列会在两个时间点之间来回跳
（v0.4.13 的"只有一片黄光"根因之一）。`StartAnimations` 和 `Sequence::Activate`
（第一个参数是插值器下标）本身不传绝对时间，可以用。

**收尾：到寿命"停发射 → 自然消散"（v0.4.20，按用户要求）**：

- **语义变了**：`expire` 不再是"删除时刻"，而是"停止发射时刻"。有序列的 NIF 用
  `min(JSON lifetime, 序列时长)`（JSON 更长时压到序列时长，避免冻在最后一帧），
  无序列的用 JSON lifetime（`lifetime <= 0` 时 3s 兜底）。总存活 ≈ `expire + 粒子自己的剩余寿命`
  （≤ `fVfxDrainMaxSeconds`），**会比 JSON lifetime 长**，这是预期行为。
- 到点（`Vfx::BeginEnd`）：`StopEmitters` 把 `order == kEmitter` 的 `NiPSysModifier::SetActive(false)`，
  并摘掉 `NiPSysEmitterCtlr` / `BSPSysMultiTargetEmitterCtlr` 的 `kActive`。
  **不能只设修改器**：NIF 的 "Emitter Active" 插值器每帧可能把 active 写回 true（smoke.nif 就有
  `NiPSysEmitterCtlr`）。**也不要动 `NiPSysUpdateCtlr`**，否则剩下的粒子不会老化/死亡。
- 已有粒子一个都不碰：引擎每帧照常更新它们，`NiPSysAgeDeathModifier` 到寿就移除。
  `Vfx::CollectParticleStats` 每帧数 `NiPSysData::numVertices`（活粒子数），累加为 0 才置
  `readyRemove`。**这就是"过渡自然"的全部秘密：不做任何视觉写入。**
- 网格（`BSTriShape` 等）没有"自然死亡"：从到点开始按 `fVfxFadeSeconds` 做材质 alpha
  （`BSEffectShaderMaterial` 连 `baseColor`/`baseColorScale` 一起压）+ 根节点缩到 ~2%；
  只对**不含粒子系统**的特效缩根（混合特效缩根会把还活着的粒子一起缩掉）。
- 兜底：超过 `fVfxDrainMaxSeconds`（默认 8s）还有粒子活着（NIF 没配 AgeDeath），
  就抓当前粒子快照、退回 `fVfxFadeSeconds` 的淡出收尾（`StartFallbackFade`）。
- 关闭自然消散：`bVfxNaturalDrain=0` → 回到 v0.4.19 的整体淡出（粒子 `color/sizes` +
  `SetActiveVertexCount` 按比例降、网格 alpha、根缩放）。这一路**实测在 smoke.nif 上看不出过渡**，
  只作为对照/回退。
- 驱动方式（v0.4.18 起，保留）：`RegisterEffect` 给**根节点**和**每个粒子系统节点**各挂一个
  `FadeTickController`（自定义 `NiTimeController`，只重写 `Update(float)`），追加在控制器链**末尾**。
  根 tick 跑状态机；粒子系统 tick 在 `NiPSysUpdateCtlr` 之后跑，只有淡出模式才在那里写粒子数据。
- 回收：`readyRemove` 由根 tick 置位，`Pump` 里只负责 `RemoveFadeControllers()` + `DetachChild`。
  **没有任何收尾逻辑放在 Pump 里**。
- 安全开关：`bVfxTickFade=0` → 不挂控制器，到寿命直接回收（旧行为）。
- 兜底：如果 5s 后还没收到引擎 tick，打 warn；`30s + drain 上限` 仍没有就强制回收（避免永久残留）。
- **不要**再在 `Pump` 里写材质/粒子数据：输入事件在帧首，写完马上被引擎更新覆盖
  （这就是 v0.4.15~v0.4.17"有淡出代码但看不到过渡"的原因）。
- **不要**指望单纯 `SetMaterialAlpha` / `NiPSysData::color` / `SetActiveVertexCount` 给粒子做过渡：
  在 smoke.nif 上都看不出（v0.4.19 实测）。要过渡就"停发射 + 等自然死亡"。

**已知限制**：

- `NiParticleSystem` 本身是 `BSGeometry`；`ForceEffectVisible` 的"关 culling/fade + 拉 alpha=1"
  对它是生效的，但**粒子会不会发射**完全由 NIF 的发射器/修改器数据决定。
- 特效 NIF 里引用的贴图必须真的存在（缺贴图/路径不对 → 什么都看不见）。
- 如果 NIF 没有 `NiPSysAgeDeathModifier`，粒子永远不会死 → 会走 `fVfxDrainMaxSeconds` 的淡出兜底。
  测试时看日志 `自然消散中：粒子 A/B` 的 A 有没有下降，就能判断。
- `UpdateVfx()` 仍挂在 `Pump()` 上，但只负责**回收**；停发射/自然消散完全由引擎每帧 tick 驱动，
  玩家站着不动也会正常跑。如果 Pump 很久不跑，特效会停在"0 粒子但节点还没摘"（看不见）直到下一次 Pump。
- `bVfxSelfTest=1` 需要 `impact_vfx` 非空才会跑。

---

## 5. 配置（`FractureFramework.ini`）

5 个段 `[General] [Physics] [Launch] [Debug] [Fracture]`，**35 个键**，字段定义见 `Config.h`。
v0.4.13 删掉了 `bRepairPieces`（旧 INI 里留着也无害：解析器只会打一行
`Config: 忽略未知键 [Physics] brepairpieces`）。v0.4.20 新增了 `bVfxNaturalDrain` /
`fVfxDrainMaxSeconds`（旧的 30 键 INI 直接用也没问题，缺的键走默认值）。

调参提示（和以前一样）：

- `bOverrideLaunchSpeed=1` + `fLaunchDefaultSpeed=700` → 所有碎块统一 700 力度；
- `fLaunchMultiplier` → 整体倍率，**上限 `kMaxLaunchSpeed=3000` 游戏单位/秒（≈43 Havok 单位/秒）**，
  再乘 `up` 分量后实测能到 44~50；调到 5/10 会让碎块像炮弹一样飞出观察范围（别用它来"补手感"）；
- `fReleaseRadius=0` → 只挑最近一块；120~200 → 一次放一片（2.4 方案 B）；
- `iSupportMode=1` → 任一支撑者没了就掉；
- `bEnableVfx=1` → 特效总开关。**设成 0 时整个特效块被跳过**（impact/attach 都不生成，
  日志里连 `特效生成点：…` 都不会有——这一行在 `SpawnVfx` 之前打）。
  排查"特效完全不出现"时**第一件事就是看这个键**：2026-11-22 06:00 为了做 A/B 测试把它改成 0，
  06:16 的 v0.4.20 实测因此一个特效都没有（不是代码问题）。改回 1 后要**重进游戏**才生效。
- impact VFX 的持续时间（v0.4.21）：**不在 INI 里**，在 JSON 的 `impact_vfx[].lifetime`。
  `>0` = 到点停发射（秒）；`<=0` 或没写 = 由 NIF 决定（序列时长 / 3s 兜底）。
  Blender 面板的“impact 持续时间”写的就是这个值；旧 JSON 里写 `-1.0` 的行为不变。
- NIF 运动系统锁定（v0.4.24）：**不在 INI 里**，在 JSON 每块的 `"motion_system"`。
  `1/2/3`（DYNAMIC/SPHERE/BOX）可释放；`4/5/6/7` = 永久静止、不释放、不连锁。
  旧 JSON 没写 = 1（动态）；Blender v3.17 会自动写锁定块并把它移出关系网。
- `bVfxUseTempEffect=0` → 手挂 NIF（默认）；`1` → 实验性引擎临时特效（本机实测不渲染，见 4.9）；
- `fVfxSpawnMargin=8` → 生成点在"半径×0.6（最多 32）"之外再加多少（游戏单位，一般 8 够）；
  **设 0 不等于回到中心**，基础偏移仍然存在；
- `bVfxSpawnAtCenter=0` → 旧行为；`1` → 特效直接生成在碎块中心（完全无偏移，
  忽略 `fVfxSpawnMargin` 和基础偏移；impact 命中块也不再沿法线外移）。
  碎块中心在石头内部，打开后特效很可能被石头挡住看不见；
- `fVfxFadeSeconds=0.5` → **网格/兜底**淡出时长：网格用"材质 alpha + 缩小"；
  粒子只在 `bVfxNaturalDrain=0` 或自然消散超时时才用它。`0` = 网格直接消失；
- `bVfxTickFade=1` → 收尾由引擎每帧 tick（挂在节点控制器链末尾）驱动；`0` = 不挂 tick，到寿命直接回收（安全开关）；
- `bVfxNaturalDrain=1` → **v0.4.20 默认**：到寿命只"停发射"，剩下的粒子自然死亡完才回收
  （JSON 写 5s = 5s 后不再冒新烟，旧烟自然散掉；总时长会超过 5s）；
  `0` = 回到 v0.4.19 的整体淡出（smoke.nif 上实测看不出过渡，只作对照）；
- `fVfxDrainMaxSeconds=8` → 自然消散上限（秒，从"停止发射"算起）；超过它还有粒子活着就改用淡出收尾。
  想更快收干净就调 3~5；NIF 粒子寿命很长时可以调大；
- `bVfxSelfTest=1` → 命中时额外生成 3 个固定点 + 1 个跟随，**但要求 `impact_vfx` 非空**；
- `bVerboseLog=1` → 出 debug 日志（新功能的诊断全靠它，**测试时保持 1**）。

---

## 6. 构建 / 部署 / 回滚

```powershell
cd "A:\Skyrim Modding\SkyrimDev\Projects\SkyrimNativeLab"
cmake --build build2 --config Release                 # 常规
cmake --build build2 --config Release --clean-first   # 换过文件/回滚之后必须用它
```

部署（目录在工作区外，需要一次 `danger-full-access` 授权）：

```powershell
$dst = "A:\Skyrim Creation Kit Mods\mods\test plugin\skse\plugins"
Copy-Item "build2\Release\FractureFramework.dll" "$dst\FractureFramework.dll" -Force
Copy-Item "FractureFramework.ini" "$dst\FractureFramework.ini" -Force
(Get-FileHash "$dst\FractureFramework.dll" -Algorithm SHA256).Hash.Substring(0,8)
(Get-FileHash "$dst\FractureFramework.ini" -Algorithm SHA256).Hash.Substring(0,8)
# 改名前留下的旧文件必须删掉，否则 SKSE 会把两个 DLL 各加载一次：
# Remove-Item "$dst\SkyrimNativeLab.dll","$dst\SkyrimNativeLab.ini" -Force
```

当前应当看到：`991DC213`（`FractureFramework.dll`，540,672 字节）、INI `5F26A487`（7,447 字节）。
（2026-11-22 12:37 已按这个 hash 部署；**v0.4.36 尚未进游戏实测**。上一版 `5113511C`（537,600 字节，
文件名还是 SkyrimNativeLab.dll）在 `_rollback_keep\v0.4.36_20261122\SkyrimNativeLab_0.4.35_prev.dll`。
注意：**v0.4.36 起产物名是 `FractureFramework.dll` / `FractureFramework.ini` / 日志 `FractureFramework.log`**；
更早的快照里仍然是 `SkyrimNativeLab_*.dll`，回滚时要按部署目录的实际文件名复制。）

注意：

- **改过源码就必须 `--clean-first`**（MSBuild 只看时间戳）；
- 部署后先看日志第一行的版本号，再核对 hash；
- 部署 INI 时别整份覆盖：部署副本里的 `[Launch]` 可能和项目副本不同（调参时改过）；
- DSH 沙箱：`src\*.cpp/.h` 和 `A:\Skyrim Creation Kit Mods\...` 用 shell 写会被拒绝，
  用编辑工具/`write` 工具写没问题；
- Blender 脚本改完**必须重启 Blender**，并把 `out\` 同步到 addons 目录（两处 hash 必须一致）。

回滚：

```text
回滚到 v0.4.36 之前（文件名/日志名还是 SkyrimNativeLab）：把
                _rollback_keep\v0.4.36_20261122\SkyrimNativeLab_0.4.35_prev.dll（5113511C）
                复制成部署目录的 FractureFramework.dll 即可（DLL 内部不依赖文件名）；
                INI 沿用 FractureFramework.ini（内容向后兼容，旧键都还在）。
回滚到 v0.4.29 之前（诊断+锁定块放行，不用换 DLL）：把
                _rollback_keep\v0.4.29_20261122\SkyrimNativeLab_0.4.28_prev.dll（3AFC7FE0）
                复制成部署目录的 FractureFramework.dll。
回滚到 v0.4.29 源码：把 _rollback_keep\v0.4.29_20261122\src\*（+ CMakeLists.txt）复制回项目，--clean-first 重编。
回滚到 v0.4.28 源码：把 _rollback_keep\v0.4.28_20261122\src\*（+ CMakeLists.txt）复制回项目，--clean-first 重编。
回滚到 v0.4.27 源码：把 _rollback_keep\v0.4.27_20261122\src\* 复制回 src\，--clean-first 重编
                （注意 CMakeLists 的版本号要一起改回 0.4.27）。
回滚到 v0.4.20 的行为开关（不用换 DLL）：INI 改 bVfxNaturalDrain=0（v0.4.19 式整体淡出）
                或 bVfxTickFade=0（最旧的"到寿命直接回收"）。
回滚到 v0.4.20 源码：把 _rollback_keep\v0.4.20_20261122_unverified\src\* 复制回 src\，
                --clean-first 重编（DLL 在那份快照里也有：B450AD96）。
回滚到 v0.4.13：把 _rollback_keep\v0.4.13_20261121\src\* 复制回 src\，--clean-first 重编，
                并把 SkyrimNativeLab_0.4.13.dll（46EF403A）和 4,271 字节的旧 INI 复制回部署目录。
                （注意：v0.4.13 的特效是"碎块中心生成 + 插件手工推进控制器"，attach 看不见、
                  爆炸只剩黄光、到点硬消失会全部回来。）
回滚到 v0.4.12：把 _rollback_keep\v0.4.12_20261121\src\* 复制回 src\，--clean-first 重编
                （注意 v0.4.12 会重新引入 RepairPiece 和 DEBRIS 覆盖，穿地会回来）。
回滚到 v0.4.3 ：_rollback_keep\v0.4.3_before_collision_trigger_20261120\src\（+ CMakeLists 的 0.4.3、
                main.cpp 的版本号）。
```

---

## 7. 测试与读日志

标准流程：MO2 + SKSE → 进 Riverwood 石墙 → 打碎。

**关键日志行（v0.4.20）**

```text
==== SkyrimNativeLab 0.4.20 ====                     ← 版本对了再往下看
命中事件: 目标='…' [FormID] 攻击者='…' 武器=0x… 投射物=0x…
  来源 '火球术' [0001C789] 类型=22 / 投射物 '…': 持续施法=false 投射物力=1.5 …
  持续喷射类法术（火舌/霜噬/闪电），不触发破坏          ← 无力法术被拦
  发射方向来源=攻击方向+法线 dir=(…)（法线=有，bias=0.55）
接触点来源=攻击者武器 point=(…) 攻击者=…
  特效生成点：impact 碎块 '…' 中心=(…) 半径=… 命中点=(…) 跟随点=(…)
  特效生成点：attach 碎块 '…' 中心=(…) 半径=… → (…)      ← 和中心差 radius+8，朝墙外
'…' 被攻击命中：单元 'StoneWall' 立即释放 1 块、排队 3 块（…）
[释放前] 'StoneWall_f_02': motion=fixed(5) quality=INVALID(0) … inWorld=是
  释放碎块 'StoneWall_f_02': motion 5 -> 2 quality=4(MOVING)（ok）   ← 关键：quality 是 MOVING
  弹射 'StoneWall_f_02': 方向来源=… 速度=(…) 自旋=(…)
[释放后] 'StoneWall_f_02': motion=dynamic-sphere(2) quality=MOVING(4) … vel=(…)
[复核 0.7s] / [复核 2.5s] '…': motion=… quality=… inWorld=… body=(…) vel=(…)
[地面探测 释放时] '…': bodyZ=… 地面Z=… 距地面=…
```

> 注意两种 quality 写法：`释放碎块 … quality=4(MOVING)`（`ReleasePiece` 的日志，值在前）
> 和 `[释放后] … quality=MOVING(4)`（`DescribePhysics`，名字在前）。数值一样，别以为是两个不同的东西。

**要警惕的两行**：

```text
碎块 'X' 的 NIF quality 是静态档(0=INVALID)，运行期兜底补成 MOVING(4)
    → 这份 NIF 没导出 MOVING，去 Blender 面板把碎块的 Quality Type 改成 MOVING(4) 重导
碎块 'X' 复核不合格（inWorld=否 quality=…）：这块的碰撞可能没生效
    → 只告警不改，说明这块释放后状态就不对（quality/realm 问题），要查 NIF 或释放路径
```

**看特效**（2.6 排障用，v0.4.21）：

```text
VFX: 已索引 N 个带模型的 BGSArtObject
VFX 资产 '…': 几何体 N 个（其中粒子系统 M）、序列 K 段（X.XXs）、贴图 …   ← 资产诊断，每个模型只打一次
VFX[ARTO]: '…' [FormID] 挂到碎块 '…'（5s）              ← 走了引擎原生 ARTO 路
VFX[TEMP]: '…' Spawn 返回了对象但 particleObject 为空，回退手挂 NIF  ← 本机实测就是这样（默认关）
VFX[NIF]: 模型 '…' 由 BSModelDB 加载为 '…'（对象=…，已挂父节点=…），自身序列时长 X.XXs，本次停止发射 Y、网格淡出 Z、自然消散上限 W
VFX: '…' 从模型库模板克隆一份再挂（模板=…，克隆=…）                  ← 模板永远不直接挂
VFX: 父节点 '…' world=(…) scale=…，目标世界=(…) scale=…
VFX[NIF]: '…' 挂到 <碎块/引用根节点/cell3D> '…'，world=(…) scale=…
VFX: '…' 挂到 'StoneWall_f_xx' 的下标 N，纠正 parent（原=…，原下标=…）  ← parent/parentIndex 对齐
VFX: '…' AttachChild 后没有出现在 '…' 的 children 里（特效可能不显示）  ← 真挂载失败才会出现
 连锁跳过 'StoneWall_f_xx'：已经分离（阶段=2），不属于本击                 ← 问题 1 的过滤在工作
 特效归属：impact/attach 碎块 '…'（本击第 k/N 块，阶段=…，离碎块中心 D）
VFX 归属：特效 #N '…' → 碎块 'StoneWall_f_xx'（世界=(…)，离碎块中心 D，follow=…）
 特效生成点：impact/attach 碎块 '…' 中心=(…) 半径=R → (…)
VFX: '…' 的序列 0.50s 推进了 0.50s（引擎在驱动，ok）       ← 0.5s 诊断（期望）
VFX: '…' 的序列 0.50s 内跳了 2.00s（预期约 0.50s）—— 时间基不对  ← 还是"黄光"
VFX: '…' 的序列 0.50s 后时间仍是 0（没有推进）              ← 引擎没 Update 它（检查父节点）
VFX: 登记特效 #N '…'（手挂/引擎，碎块 '…'，停止发射 …，网格淡出 …，自然消散=开）
VFX: #N 挂了 T 个淡出控制器（根 1 + 粒子系统 P）                ← 每帧 tick 装好了
VFX: #N '…'（碎块 '…'）到寿命 5.00s：停发射器 M 个/控制器 K 个，进入自然消散（活粒子 A/B、最长剩余寿命 R、上限 W）
VFX: #N 自然消散中：粒子 A/B、最长剩余寿命 R（已 X.XXs / 上限 W）   ← A 应该越来越小（每 0.5s 一行）
VFX: #N '…'（碎块 '…'）自然消散完成：用时 X.XXs，粒子 0/B        ← 然后才回收
VFX: #N '…'（碎块 '…'）超过 fVfxDrainMaxSeconds 还有粒子活着…，改用 0.50s 淡出收尾  ← 兜底路径（warn）
VFX: #N '…'（碎块 '…'）到寿命 …：改走淡出模式…                  ← 只有 bVfxNaturalDrain=0 才会出现
VFX: #N 淡出结束：粒子 active X/Y、根 scale=…                     ← 淡出模式的诊断
VFX: 回收 #N '…'（手挂/引擎，碎块 '…'，存活 X.XXs）        ← 存活 ≈ 停止发射时刻 + 自然消散用时
VFX[NIF]: 模型 '…' 加载失败（Data\meshes 下不存在，或 NIF 无法解析）  ← 路径/文件问题
```

> 如果 `资产` 那行显示"几何体 0"或"贴图 <无>"，先换资产；如果 `[TEMP]` 生成成功、
> 生成点也在墙外，却还是什么都看不到 → 问题在这个 NIF 能不能被画出来，不在插件（2.6 的排查表）。

**看"停发射 + 自然消散"（v0.4.20 问题 2 专用）**：

```powershell
$log = "B:\My documents\My Games\Skyrim.INI\SKSE\FractureFramework.log"
Get-Content $log -Encoding UTF8 | Select-String "到寿命|自然消散|改走淡出|淡出收尾|回收 #"
```

> 判读：`到寿命 … 活粒子 A/B` 的 A 必须随着 `自然消散中` 的后续行下降，最后出现
> `自然消散完成 … 粒子 0/B`，之后才是 `回收 #N`。如果 A 不掉，看 `停发射器 M 个`：
> M=0（没有 kEmitter 修改器）或 A 反而上涨（EmitterCtlr 又打开了）→ 把这段日志发回来。
>
> **impact 的 lifetime（v0.4.21）**看 `VFX[NIF]: … 本次停止发射 X` 这一行：
> 它应该等于 JSON 里 `impact_vfx[].lifetime`；如果日志里还是 `3.00s` 且 `自身序列时长 0.00s`，
> 说明 JSON 里没写 lifetime（或写的是 `<=0`），走的是旧的 NIF/3s 兜底。

**看穿地**：

```powershell
$log = "B:\My documents\My Games\Skyrim.INI\SKSE\FractureFramework.log"
Get-Content $log -Encoding UTF8 | Select-String "地面探测 复核 2.5s"
# 距地面 出现 -20 以下 = 这块穿地了；再看同一块的 vel 是不是还在自由落体
```

> PowerShell 读这个日志**必须带 `-Encoding UTF8`**，否则中文是乱码、`Select-String` 匹配不到。

> 判读注意：`fLaunchMultiplier` 一旦调到 ≥5（`700×5` 就会顶到 `kMaxLaunchSpeed=3000` 的上限），
> 碎块会以 ~43 Havok 单位/秒飞出去，2.5s 时可能还在半空（`bodyZ` 几百），
> 这时"距地面"没有意义，别拿它判断穿地。**测穿地时倍率保持 1.0。**

**看复位准不准（v0.4.27，测"传送回来再打"专用）**：

```powershell
$log = "B:\My documents\My Games\Skyrim.INI\SKSE\FractureFramework.log"
Get-Content $log -Encoding UTF8 | Select-String "已把 33 块|补位|旋转约定|rotDelta"
# [释放前]/[释放后]/[复核] 里每一行现在都带 rotDelta=
#   0.00            = 刚体旋转和节点世界旋转完全一致（复位正确）
#   明显 >0.05      = 旋转没复位（这才是"碎块朝向怪"的实锤）
# "旋转约定：用共轭四元数才对" 出现 = QuatFromMatrix 的约定本来反了，v0.4.27 已自动纠正
# "冻结后有 N 块碎块的刚体不在原始位姿上…已补位" = 复位被物理覆盖过，v0.4.27 补回来了
```

> 只看 `rotDelta` 就能判断这次"怪"到底是不是复位的问题，不需要再猜。

**看"打不动"是谁挡的（v0.4.28）**：

```powershell
$log = "B:\My documents\My Games\Skyrim.INI\SKSE\FractureFramework.log"
Get-Content $log -Encoding UTF8 | Select-String "已经分离|补推|按“打墙”处理"
# 1) 连续多行 "打中的是已经分离的碎块 'X'（阶段=2，最近的可碎块距离 N）"
#       N <= 64   → v0.4.28 应该已经放行（应该看到“按打墙处理”而看不到这一行）
#       N 很大    → 接触点确实不在墙上（地上的碎块/别的东西挡了射线）
# 2) "最近的是已分离的碎块 'X'，但墙上 'Y' 离接触点只有 N，按“打墙”处理（并补推卡住那块）"
#       → 例外生效了，这一击会正常释放
# 3) "补推卡住的碎块 'X': 速度=(…)"  → 卡住那块被重新推了一次（只写速度）
```

### 7.x 读档/兄弟节点这条线的日志速查（v0.4.38→v0.4.51，见 2.22）

```powershell
$log = "B:\My Documents\My Games\Skyrim.INI\SKSE\FractureFramework.log"
Get-Content $log -Encoding UTF8 |
  Select-String "附近扫描：新接管|三角网.*激活成了动态|兄弟节点|直接子节点|引用根|子节点世界矩阵"

# 「附近扫描：新接管 N 个模型（已加载网格）」        → 整个已加载网格的接管扫描生效（v0.4.51）
# 「引用下有 N 个不属于本单元的**三角网**静态刚体被引擎激活成了动态（'otherparts'），已…钉回」
#                                                   → 引擎把它激活成动态了，插件已按模板拉回并冻结
# 「普通模型节点 'X' 的变换/包围球不可信（…，子节点世界矩阵未更新），已连子树一起重算」
#                                                   → 只有真的坏了才会出现（v0.4.47 起不再误报刷屏）
# 「--- 引用根 'DestructionRoot' 的直接子节点 [ShowIntact 后] …」
#                                                   → physicsProbe=1 时每次 ShowIntact 的完整快照
# 排查"必须靠近才修"：看接管那一行是「3D附着」还是「附近扫描」；后者=发现阶段的覆盖问题
```

---

## 8. Blender 脚本（v3.25）

- 安装位置：`%APPDATA%\Blender Foundation\Blender\5.2\scripts\addons\blender_fracture_builder.py`
  （项目里 `out\blender_fracture_builder.py` 必须一致，当前 `16FC6350`，116,482 字节）。
  改完脚本**必须重启 Blender**，否则面板/导出逻辑还是旧的。
- **v3.25：特效发射点 `emit_points`（导出 JSON 用；插件侧还没实现读取）**
  - 面板「碎块关系图（JSON）」里只有两个键：`导出特效发射点`（默认开）、`手动发射点顶点组`
    （默认 `fx_emit`）。**数量与 `s` 不在这里**——它们在「特效发射点（按碎块）」里按碎块设置
    （v3.31 删掉了原来的全局 `自动发射点数量` / `手动点缩放 s`；没设过的碎块默认 3 个点、`s` 按面自动）。
  - 每个碎块的 JSON 条目会多出一个数组，坐标是**碎块节点局部空间**、单位是游戏单位：
    ```json
    "emit_points": [
      { "p": [9.48, 13.0, 13.54], "w": 1.0, "s": 2.0 },
      { "p": [-25.62, -13.0, 32.74], "w": 1.0, "s": 2.0 }
    ]
    ```
    `p` = 位置，`w` = 权重（手动点的顶点组权重，自动点恒为 1），`s` = 建议的特效缩放。
  - **手动优先**：碎块网格上有顶点组 `fx_emit`（名字可改）且里面有顶点 → 用这些顶点当前的位置；
    没有（或组是空的）→ 走自动采点。
    - **手动点的 `s`**（v3.28）：面板 `手动点缩放 s` 默认 `-1` = 按该顶点所在**最大的面**自动算
      （和自动采点同一套 `clamp(面最长边/64, 0.6, 2.0)`）；填 `>0` 则**所有手动点都用这个固定值**。
    - **手动点的 `w`**：直接就是顶点组权重（1.0 正常、0.5 更低）；插件目前只读入、还没用于筛选。
    - **按碎块单独覆盖（v3.29）**：碎块节点上的两个自定义属性
      `fracture_emit_count`（-1/缺省 = 用全局 `自动发射点数量`）和
      `fracture_emit_scale`（-1/缺省 = 自动按面；>0 = 这块所有点都用这个 `s`）。
      面板「特效发射点（按碎块）」里：`这块的发射点数量` / `这块的缩放 s` 两个框 +
      `应用给选中碎块` / `清除` / `读取选中碎块的值到上面两个框` 三个按钮；
      选中碎块后，面板下方会**逐个列出**它们当前的值（例如
      `Cube_f_03：数量=5  s=1.50`，没设过就显示 `数量=全局(3)  s=自动(按面)`）。
      优先级：`碎块自己的 s` > `全局手动点缩放 s` > `按面自动算`；数量同理（碎块 > 全局）。
  - **自动采点**（`_emit_points_from_tris`，纯数学、可离线单测）：
    1. 按法线主轴分桶（长方体 = 6 个面），**名额按面积比例分配**，大面先各保底 1 个；
    2. 桶内**最远点采样**：同一大面上的点会尽量分开（长条块沿长轴分布）；
    3. **朝外优先**：法线与"碎块中心→点"同向的候选权重高（避免只从背面/底面冒）；
    4. `s` 按该面尺寸给：`clamp(面最长边/64, 0.6, 2.0)`，大面单个特效铺得更开。
  - 确定性：种子 = 碎块名 + 数量，同一块每次导出结果相同（方便对比、不会闪）。
  - 导出日志（`mod.export_json` 之后）：
    `[FractureLab] 特效发射点：34 块共 102 个点（手动 2 块 / 自动 32 块）`。
  - **插件当前会忽略 `emit_points`**（JSON 解析只读已知键，不会报错）。要让它生效还需要
    插件侧改动：`FragmentInfo::emitPoints` + `VfxSpec` 的取点逻辑（见第 11 节的下一步）。
  - 离线单测：`python tools\test_emit_points.py`（覆盖大面优先、面内分散、边界、确定性、scale）。
  - **实测验证（2026-11-24，`Desktop\Destruction.{json,nif}`，7 块 Cube 碎块）**：
    - 21 个点**全部落在网格表面上**：到最近三角形的最大距离 **0.005** 单位（工具：
      逐点算 point-to-triangle 距离）；全部在各自碎块的包围盒内。
    - 分散度：同一块内两点最小间距 59~145 单位，而块尺寸 165~400 → 相当于块尺寸的 15%~50%。
    - `s` 全部是 2.0（这些块 200~400 单位，`extent/64` 都超过上限 2.0 被截断）。
    - 这些 "Cube" 碎块是不规则多面体，所以"落在 ±X/±Y/±Z 面上"的检查大多对不上号 ——
      **这是正常的**，表面距离检查才是准的。
  - **坐标空间别混**：JSON 里原有的 `center` / `bounds` 是**`_f` 组空间**（`_collect_site_fragments`
    用的是 `group_obj.matrix_world.inverted()`），而 `emit_points` 是**碎块节点空间**
    （插件要用 `piece->world * p`）。插件目前**不读** `center`/`bounds`（只在 Blender 侧算相邻关系用），
    所以不冲突；但以后谁要用它们，必须记住两者的空间不同。
  - `s` 的上限是 2.0（`clamp(extent/64, 0.6, 2.0)`）。如果觉得超大碎块的特效应更大，
    改这个上限或分母即可（例如 `extent/120, cap 3.0`）。
- **v3.24（重要修复）**：
  1. **修 v3.22 引入的 `name 'swapped' is not defined`**：删 `intact_mesh_collision` 时漏了
     导出末尾日志里的 `{swapped}`。它抛在 `nif.save()` **之后**，所以 NIF 本身是好的，
     但操作符会提前 `return`，**跳过紧随其后的 JSON 导出** —— 遇到这提示就重新导出一次。
  2. **刚体参数与碰撞形状改用同一份"每节点"来源**（`_strict_props_for_node`）。
     以前两处用的查找方式不同：写刚体参数只认 `bhkConvexVerticesShape_<节点>`（找不到就用场景默认值），
     而形状转换用宽查找 → 会出现 **MOPP + DYNAMIC** 这种非法组合。
  3. `_apply_requested_mopp` 现在以**已经写进 NIF 的 `motionSystem`** 为准（1/2/3/6 = 动态类），
     动态的绝不转三角网，并打印 `写入motion=N` 方便核对。
- **v3.22：删掉了"完整模型（_i）碰撞体"里的三个站点级开关** —— 它们以前会在导出时
  **覆盖每个 `_i` 碰撞体自己的参数**（这正是"每节点自定义"对 `_i` 不生效的原因）：
  | 删掉的 | 原来做什么 | 现在 |
  |---|---|---|
  | `完整模型碰撞层` | 导出时把所有 `_i` 的 layer 强制写成它 | 用 `_i` 碰撞体自己的 `碰撞层 Layer`（默认 STATIC，和已知能用的石墙一致） |
  | `完整模型 Flags(Filter)` | 同上，覆盖 filter flags | 用 `_i` 自己的 `Flags(Filter)`（默认 0，石墙的 `_i` 就是 0） |
  | `完整模型用三角网碰撞` | 导出时把所有 `_i` 凸包批量换成 MOPP | 用 `_i` 自己的 `碰撞形状 Collision Shape`（**新建 `_i` 时默认就是 MOPP**） |
  保留 `新建 _i 碰撞体设为静态`（只影响新建：Motion=FIXED / Quality=FIXED / Shape=MOPP）。
- **v3.22 的新提示**：如果某个 `_i` 最后还是以凸包导出，导出时会打印
  `注意：'xxx_i' 是用【凸包】导出的 —— 原版法术/血迹 decal 拿不到`，按提示改成 MOPP 或点 `4b`。
- **v3.21：每次导出都会为每个碰撞体打一行诊断**，面板设置没生效时一眼看出原因：
  ```text
  [FractureLab] 碰撞体 'otherparts': 当前=bhkConvexVerticesShape 面板=CONVEX 来源=默认值（没找到这个节点的碰撞体对象） motion=DYNAMIC
  [FractureLab] 碰撞体 'WRScafGuardTowerLarge01:3_i': 当前=bhkMoppBvTreeShape 面板=MOPP 来源=bhkConvexVerticesShape_WRScafGuardTowerLarge01:3_i motion=FIXED
  ```
  - `来源=默认值` = 场景里找不到这个节点对应的碰撞体对象（名字被改过）→ 面板值被忽略；
    以前这种情况是**静默**退回默认值的，所以"设了 MOPP 却没生效"。
  - 现在查找顺序：`bhkConvexVerticesShape_<节点>` / `bhkMoppBvTreeShape_<节点>` →
    **父对象名 == 节点名**的碰撞体 → 名字以 `_<节点>` 结尾的碰撞体 → 最后才用场景默认值。
- 面板流程：`1. 生成完整模块` / `2. 生成碎块模块` / `3. 导出 NIF` / `4b. 只改已有 NIF：_i 换三角网碰撞`。
- **v3.20：刚体面板新增 `碰撞形状 Collision Shape`（每个碰撞体各自一份）：**
  - `CONVEX`（默认）= `bhkConvexVerticesShape`，**会变成动态刚体的碎块只能用这个**；
  - `MOPP` = `bhkMoppBvTreeShape`（三角网），**只能用于永久静态的块**（完整模型 `_i`、锁定碎块）；
    好处：不穿模、箭/法术命中判定准、每三角形带材质 → **有 impact decal**。
  - 导出后由 `_apply_requested_mopp()` 统一处理：`MOPP` 且运动系统是静态 → 用该节点子树下
    所有网格合并成一份三角网；**运动系统是动态的会被跳过并打印原因**（Havok 不支持动态三角网），
    绝不为了"能转"而偷偷改运动系统。
  - 日志：`[FractureLab] 逐节点 MOPP：转换 N 个，因运动系统是动态跳过 M 个`。
- **v3.19：`1. 生成完整模块` 多选网格时只生成【一个】碰撞体**（合并所有选中网格的几何，
  位置用世界 AABB 并集中心）。以前是每个选中的网格各生成一个 `bhkConvexVerticesShape_<name>_i`，
  一个 `_i` 上会挂 N 颗刚体 —— 插件只管理 `_i` 自己那颗，其余的会变成隐形墙。
  重复点这个按钮时，会先删掉上一次生成的同名碰撞体与 `CollisionLink` 约束（幂等）。
  单个网格的行为不变（仍然对齐它自己的中心）。
- **v3.18 的 `4b`（`_i` 换三角网碰撞）现在会把 `_i` 下所有 `BSTriShape` 合并成一份 MOPP**
  （`_intact_mesh_nodes` + `_mesh_verts_in_root_space`，支持中间夹 NiNode）。
  以前只取第一个形状，多形状模型会只生成"半个"碰撞。
- **完整模型必须是"单碰撞体"**：一个 `bhkCollisionObject` 挂在 `_i` 节点上，覆盖全部形状。
  插件只管理 `_i` 自己那颗刚体；子节点各自带碰撞体时，插件会在日志里 warn（见 2.20），
  并且隐藏完整模型后那些子碰撞体会变成隐形墙。
- **碎块的 `Quality Type` 必须选 `MOVING(4)`**（每块碰撞对象的 Rigid Props 里）。
  写 `FIXED(1)`/`INVALID(0)`/`DEBRIS(3)` 都会出问题（见第 0 节）。
- `piece_hull_inflate`（碎块凸包加厚）+ 按钮 `4c` 已整段删除（那个补丁对"法术穿过碎块"无效，
  而且加厚只会让碎块之间互相嵌入得更深）。如果以后要留缝，方向是**内缩（deflate）1~2 单位**，不是加厚。

**v3.17 的静态运动系统处理**（2026-11-22）：

- 每块碎块的 Rigid Props 里 **`Motion System`** 决定它能不能被破坏：
  `1 DYNAMIC / 2 SPHERE_INERTIA / 3 BOX_INERTIA` = 动态（正常碎）；
  `4 KEYFRAMED / 5 FIXED / 6 THIN_BOX / 7 CHARACTER` = 静态（永久不动）。
- 导出 JSON 时：
  - 静态块从 `neighbors` / `supported_by` / `supports` **全部移除**（不会连带别人，也不会被别人连带）；
  - 静态块的 fragment 里写 `"motion_system": N`（动态块不写，插件默认 1）；
  - 导出日志会打 `[FractureLab] site 'X': N 块运动系统为静态（非 1/2/3），已移出关系网`。
- **插件不读 NIF 文件**，只认 JSON 的 `motion_system`。所以：
  - 在 Blender 面板改 Motion System → 重新导出 NIF + JSON；
  - 只在 NifSkope 里改、没有重导 JSON → 插件不会知道（JSON 还是旧的 motion_system）。

**v3.16 的 impact 持续时间**（2026-11-22）：

- 面板“特效指定（按碎块）”里新增 **`impact 持续时间`**（默认 `-1`）：
  `-1` = 由特效 NIF 自己决定（旧行为）；`>0` = 到点停发射，已有粒子自然死亡（秒）。
- 点“指定 impact 给选中碎块”时，除了 `fracture_impact` / `fracture_impact_scale`，还会写
  `fracture_impact_dur`；导出 JSON 时写进 `impact_vfx[].lifetime`。
- 规则文本（`_parse_vfx_rules`）新格式：
  ```text
  impact SmokeBurst = cube_f_01                  # 旧格式：时长 -1，由 NIF 决定
  impact SmokeBurst 2.0 = cube_f_01              # 旧格式：2.0 是缩放
  impact SmokeBurst 10.0 2.0 = cube_f_01         # 新格式：10.0 时长，2.0 缩放
  attach EmberTrail 5.0 2.0 = cube_f_01          # attach 不变：时长 / 缩放
  ```
  只写一个数字时**仍然按旧格式当缩放**，不会把老规则改义。
- 离线测试：`tools/test_fracture_graph.py`（假 bpy，不需要开 Blender）已覆盖
  `fracture_impact_dur` → JSON lifetime 和两种规则格式。

pyNifly 三个坑（照旧）：

1. 只能 `from pyn.pynifly import NifFile`；
2. 改刚体字段后必须 `body.properties.xxx = …` 再 `body.write_properties()`；
3. 取 MOPP 类只能走 `pynifly` 命名空间。

**不要**自动生成 BSXFlags / 强制 BSFadeNode / 跨 NIF 粘贴压缩网格块。

---

## 9. 这轮新用到的引擎数据与实验结论（1.6.1170）

```cpp
RE::TESHitEvent // target, cause(NiPointer<TESObjectREFR> 攻击者), source(FormID 武器/法术),
                // projectile(FormID 投射物表单，**不是引用**), flags(kPowerAttack…)
RE::TESSpellCastEvent // object(施法者), spell(FormID)
RE::BGSExplosion::data // force(0x30), radius(0x38), flags
RE::BGSProjectile::data // types(bit flags), force(0x48), explosionType(0x30)
RE::EffectSetting::data // archetype, projectileBase(0x60), explosion(0x68), castingType(0x70)
RE::SpellItem::GetSpellType() == RE::MagicSystem::SpellType::kVoicePower  // 龙吼（=11）
RE::MagicSystem::CastingType::kConcentration  // 持续施法
RE::bhkCollisionFilter::GetSingleton()->layerBitfields[64] / layerCollisionGroups[64]  // 碰撞层矩阵（可从内存读）
```

**quality / 冻结 / 恢复（这轮最重要的实验结论）**：

- 碎块加载后是 `motion=fixed(5)`、`quality=INVALID(0)`（NIF 里写的是 DYNAMIC + MOVING）。
- `NiAVObject::SetMotionType(kDynamic, true, true, activate)` 之后，**quality 变成 NIF 里写的值**
  （`MOVING(4)`）——引擎会还原，不需要插件写。
- 所以 `quality` 只有三种情况要处理：NIF 写静态档（0/1/2）→ 运行期兜底成 4；写 3/4/5 → 不管。
- `bhkWorldObject::world`（`bhkRigidBody` 偏移 0x20）对这些子刚体**一直是空**
  （`_i` 上甚至读到 `0x10` 这种垃圾值），所以 `RemoveFromCurrentWorld` / `MoveToWorld` 永远不能调。
- NIF 里碎块的刚体参数：mass=5、friction=0.9、restitution=0.1、linearDamping=0.1、
  angularDamping=0.05、maxLinearVelocity=104.4、deactivator=NEVER、solver=OFF、
  penetrationDepth=0.15（=10.5 游戏单位）、layer=1(STATIC)/group=0、NIF filter flags=129。
- 运行时 colFlags：冻结态 `0x81`/`0xa1`，切动态后 `0x89`/`0xa9`（低 16 位有效，高位可能是垃圾）。

**碰撞层矩阵（`Skyrim.esm` 的 55 条 `COLL`，`tools/esm_coll_dump.py`）**：

```text
L_STATIC(1)  -> 和 35 层互碰，包含 L_TERRAIN(13) / L_GROUND(17)
L_DEBRIS_SMALL(19) / L_DEBRIS_LARGE(20) -> 同样包含 13/17
```

**所以 layer=1 从来不是穿地的原因。** 下次再怀疑"层不兼容"，先跑这个工具。

踩过的坑：

- `TESHitEvent::source/projectile` 是**表单 ID**，不是引用；用 `LookupByID<TESObjectREFR>` 会静默失败；
- `FormType` 数值：`Spell=0x16(22)`、`Explosion=0x57(87)`、`Weapon=0x29`、`Armor=0x1A`、`Ammo=0x2A`；
- `BGSExplosion` 的 force/radius 在 `data` 子结构里；
- `INVALID(0)` 和 `FIXED(1)` 在 Havok 里是同一档（静态），`KEYFRAMED(2)` 也算静态档。

---

## 10. 硬规则（踩过的坑，别重复）

**A. quality / 物理（这轮新增，最重要）**

1. **碎块 quality 必须是 `MOVING(4)`**：`DEBRIS(3)` 会穿模，`FIXED/INVALID` 完全没碰撞。
   在 NIF 里写；运行期只在读到静态档时兜底。
2. **quality 必须在 `SetMotionType` 之后读**，之前读到的是冻结态的 0。
3. 不要再引入 `RepairPiece` / `RemoveFromCurrentWorld` / `MoveToWorld`（包装字段恒空，从没生效过）。
4. 碎块变成动态之后，**只允许写速度**；禁止再动运动类型/位置/quality/层/flags。
5. 唯一允许的位置改动是 `LiftAboveGround`（**必须在 SetMotionType 之前**），且它目前不可靠（4.7）。
6. quality 静态档（0/1）不是装饰字段：留在静态档会和地形跳过碰撞。
7. 不要用 `worldBound` 当地面高度（实测比刚体低 60+ 单位）；刚体中心也不等于凸包底面。
8. 引擎没有暴露 CCD；别指望把速度调高还不穿。
8b. **复位（读档/重进 cell）必须在冻结之后做，并且要核对旋转**（v0.4.27）：引擎会在 3D 建好后
    把碎块从 FIXED **重新激活成动态**（连 NIF 写 FIXED 的 `_i` 也逃不掉），动态态下
    `SetPositionAndRotation` 会被物理写回覆盖；所以顺序是"冻结 → 写位姿 → 读回核对 → 清速度"。
    只对着 `nodeDelta`（位置）判断"复位好了"是不够的：旋转差一次转置时位置一个数都不会变。
    核对用 `BodyRotationDelta`（`rotDelta`），公式见 2.11。

**B. 触发层（v0.4.12 新增）**

9. **不要重新引入"猜接触点"的兜底**（眼睛→模型中心、按准星找、按单元中心）。
10. **Detached 碎块绝不参与破坏判定**：选块和校验都走 `PieceStage`，不要用距离。
10b. **但"已分离的块"不能把整面墙锁死**（v0.4.28）：碎块切动态后经常被邻居夹住、
    0.7s 内速度归零、位置几乎没动，于是它永远是"最近的一块"。如果闸门一律
    "最近那块不是 Attached 就 return"，整面墙就再也打不碎（实测连续 19 次命中全被挡）。
    因此闸门必须带这个例外：**接触点 64 游戏单位内还有 Attached 块 → 按"打墙"继续**，
    并给卡住那块补推一记速度（`NudgeReleasedPiece`，只写线速度/角速度）。
    没有这个例外，"打不动"会以"某一块已经分离"的形式反复出现。
11. 没有接触点 = 不触发。宁可少打一次，不要乱放一块。
12. 无力法术（`kConcentration`）永远不触发；不要用 `force > 0` 单独判断持续法术（火舌 force=5.0）。

**C. NIF / Blender**

13. 不要自动生成 BSXFlags / 强制 BSFadeNode / 跨 NIF 粘贴压缩网格块。
14. 动态刚体**不能用三角网碰撞**（Havok 只支持静态/keyframed）。
15. 碎块 NIF 的 `Quality Type` 选 MOVING；`Motion System` 保持 DYNAMIC（引擎加载时会自己冻结成 fixed）。

**D. 工程**

16. 一次只改一件事；改完单独编译、单独进游戏；不行就整目录回滚。
17. 特效/探针/延迟队列都挂在 `Pump`（输入心跳）上，**不要**用"任务里再排任务"做每帧 tick。
18. 已删除且不要再加：`bSwitchCollisionLayer` / `iDynamicCollisionLayer` / `ToCollisionLayer()`。
19. 调试"穿地"先看三样：`[释放后] quality=`、`[复核] vel=`、`fLaunchMultiplier` 有没有被调大。

**E. 特效（VFX）**

20. 路线顺序：**ARTO（`BGSArtObject` + `ApplyArtObject`）→ 手挂 NIF（默认）→
    引擎临时特效（`BSTempEffectParticle::Spawn`，实验性开关）**。
    有同模型 ARTO 才有第一条；临时特效在本机 1.6.1170 实测 `particleObject` 为空，
    不要把它当默认，也不要在没进游戏验证前认为它能替代手挂。
21. **绝对不要用插件时间手工推进 `NiControllerManager` / `NiParticleSystem`**
    （`manager->Update`、`manager->Start(0)`、`node->Update(时间)`）。引擎每帧用游戏自己的时间
    推进场景图；再塞一套时间基 = 序列乱跳。v0.4.13 的"爆炸只有一片黄光"就是这么来的。
    `StartAnimations` / `Sequence::Activate`（第一个参数是插值器下标）不传绝对时间，可以用。
22. **`follow=false` 的特效不要挂 `cell3D`**：Skyrim 逐个引用更新 3D，cell3D 上的对象不会被
    每帧 Update，序列会停在第一帧。挂 `a_ref->Get3D()`（引用根节点）；cell3D 只做最后兜底。
23. **挂载前后都要管 `NiAVObject::parent`**：`BSModelDB` 返回缓存实例，`Clone()` 出来的节点
    可能还带着旧父节点；引擎用 `child->parent->world` 算世界变换。挂之前清空，挂之后校验。
24. `BSTempEffectParticle::Spawn` 的 `modelName` 是裸 `const char*`，**必须传生命周期稳定的字符串**
    （代码里 `InternModelPath` 把路径驻留）；传局部 `std::string::c_str()` 会悬空。
25. 特效 NIF 里引用的贴图必须真的存在（缺贴图/路径不对 → 什么都看不见）。
    先看日志 `VFX 资产 '…': 几何体 … / 贴图 …` 那行。
26. 生成点用 `AttachSpawnPoint`（包围球贴面：`min(半径×0.6, 32)` + `fVfxSpawnMargin`）。**默认不要**用碎块中心：
    中心在石头内部，整块特效会被挡住（2026-11-21 实测）。只有显式打开 `bVfxSpawnAtCenter=1`
    （用户明确要求"完全无偏移"）时才允许中心模式。也**不要**用 `bhkRigidBody::GetAabbWorldspace()`
    （旋转后的世界 AABB 比碎块大 1.5~2 倍，会把特效推到 80+ 单位外）。
    `fVfxSpawnMargin=0` **不等于**中心：基础偏移 `min(半径×0.6, 32)` 仍然存在。
26b. **`releaseOrder` 只能收"当前 Attached 且未释放"的块**：JSON 关系图是静态的，连锁展开
    必须查 `PieceStageOf == kAttached && !IsReleased`；特效循环再兜底跳过
    `index != *picked && 阶段 != kAttached`。**旧碎块混进名单 = 特效跑到它身上**（问题 1 根因）。
26c. **选块 / “打中的是不是已分离块”的判定不要读 live `node->worldBound`**：attach VFX 是碎块节点的
    子节点，粒子扩散会把父节点包围球撑大；选块按“包围球表面距离”算，被撑大的那块会**永远最近**，
    导致它挡住所有其他块的碎裂（v0.4.23 修的就是这个，见 2.7）。
    一律用 `PieceState::cleanBoundLocalCenter / cleanBoundRadius`（`PieceBoundCenter()` /
    `PieceBoundRadius()`）。抓取必须在扫描时（`UpdateWorldBound()` 之后、任何特效挂上去之前），
    **不能**放到 `ReleasePiece`：特效循环会先给排队块挂 attach VFX，再轮到它们释放。
26d. **NIF 运动系统不是 1/2/3 的碎块永久静止（v0.4.24）**：由 JSON 的 `"motion_system"` 决定，
    插件**不读 NIF 文件**。1/2/3=可释放；4/5/6/7=锁定。锁定块不进 `releaseOrder`、
    不参与支撑链/悬空检测、`ReleasePiece` 直接拒绝、`AllReleased()` 忽略它。
    Blender v3.17 负责把它从 `neighbors/supported_by/supports` 全部移除并写 `motion_system`。
    只改 NifSkope 而不重导 JSON → 插件不会知道，这是已知限制（见 2.8）。
27. **收尾默认是"停发射 + 自然消散"，不是"整体淡出"**（v0.4.20）：到寿命只
    `NiPSysModifier(kEmitter)::SetActive(false)` + 摘 `NiPSysEmitterCtlr` 的 `kActive`，
    然后**每帧数 `NiPSysData::numVertices`，归零才允许 `DetachChild`**。
    网格才走 `ApplyShaderFade`（材质 alpha + baseColor/baseColorScale）+ `ApplyRootFade`（缩小），
    粒子只在 `bVfxNaturalDrain=0` / 超时兜底时才走 `ApplyParticleFade`。
    全部由挂在控制器链末尾的 `FadeTickController` 每帧驱动；**不要**在 `Pump` 里写这些值（会被引擎更新覆盖）；
    也不要"到点就 DetachChild"（那就是问题 2 的硬切）。
27b. 摘 `NiPSysEmitterCtlr` 的 `kActive` 是必须的：NIF 的 "Emitter Active" 插值器每个 tick
    可能把修改器的 active 写回 true。**但绝对不能动 `NiPSysUpdateCtlr`**，否则粒子不再老化/死亡，
    自然消散永远等不到 0。
28. 排查顺序永远是：先换一个**已知能显示**的效果 NIF，确认插件链路；再查特效资产本身。
29. `bVfxSelfTest=1` 只在 `impact_vfx` 非空时才会跑。

---

## 11. 下一步（按优先级）

### 11.0 【已结案】"传送回来再打"这一串问题（v0.4.28 修闸门 → v0.4.30 修选块中心 → 实测通过）

> **状态：已结案（2026-11-22 前）。** 最终结论：
> **① 复位是准的（`rotDelta` 两次都 0.00）→ 不是复位的问题；**
> **② "打不动"是"卡在原位的已分离块"把闸门堵死（v0.4.28，见 2.12）；**
> **③ "总是选中角落那块"是 `worldBound.center` 读档后变垃圾（v0.4.30 改用刚体位姿，见 2.14）；**
> **④ f_01 打不动是设计（`motion_system: 5`），不是 bug。**
> 下面保留 09:11–09:13 那场的原始记录，供对照。

**09:11–09:13（v0.4.26）实测**：

- ✅ 读"装过 mod 的存档"**不再位移错乱**（`已把 33 块…重置` 生效）。
- ❌ 打一次 → 传送走 → 传回来 → 再打：碎块碎裂位置怪，而且"某一块打不动"。

**09:44–09:46（v0.4.27）实测——结论已改**：

| 观察 | 数据 | 结论 |
|---|---|---|
| 复位准不准 | `[释放前]/[释放后]` 的 `rotDelta=0.00`（f_16/f_02/f_14… 全部 0.00） | **复位（位置+旋转）没问题**，不用再改公式 |
| "打不动"是谁挡的 | 09:45:56–09:46:20 **19 次命中**全被 `f_16`/`f_31`（阶段=2）挡掉 | **不是 f_01**，是卡在原位的已分离块（2.12） |
| 为什么卡住 | `[复核 0.7s]` f_16 `body=(261.9,-668.8,-0.9) vel=(0.01,0,0)` | 弹射被邻居吃光（2.4），位移 0.1 Havok |
| f_01 | 09:13 那场 11 次；这次 0 次（没有被挡） | 锁定块是**设计**，`motion_system: 5` |
| `LiftAboveGround` | f_05 两次都抬 26.8（09:44:40.565 也是这样） | 只影响单块视觉，不是本次问题 |

**v0.4.28 改了什么**：闸门允许"贴着墙的已分离块"不再拦；并给卡住那块补推一记速度（只写速度）。
详见 2.12。

**下一次测试（重启游戏后）怎么做**：

1. 打一面完整的墙 → 传送出去 → 回来 → **在同一个位置连续砍**（这次故意反复砍同一点）。
   预期：不再出现"连续十几下都不碎"；日志里会出现
   `最近的是已分离的碎块 'f_xx'，但墙上 'f_yy' 离接触点只有 N，按“打墙”处理（并补推卡住那块）`
   和 `补推卡住的碎块 …`。
2. 如果还是一直不碎：把那条 `最近的可碎块距离` 的数值发回来。
   - 距离经常在 64~120 之间 → 把 `kStuckPieceOverrideDistance` 从 64 调到 120；
   - 距离 >200 → 说明接触点根本没打在墙上（射线打到别的东西），要换思路查接触点。
3. 如果"补推"之后那块还是不动：把 `NudgeReleasedPiece` 的 600 调大（1200~2000），
   或试 `fReleaseRadius=120~200`（一次放一片，邻居夹不住，2.4 方案 B）。
4. **想彻底不卡**：2.4 方案 A —— Blender 里把碎块凸包内缩 1~2 游戏单位（要重导 NIF）。

> **f_01 是有意设成静态的**，所以它是设计行为；要它碎就改 Motion System 重导 JSON。
> 但它**不能**解释"第一次好第二次怪"——09:44–09:46 那场它一次都没参与。

> **如果目标是字面意义的"完全回到初始形态"**，唯一干净的办法是让引擎重建 3D
> （`TESObjectREFR::Set3D(nullptr)` + `Load3D(false)`），而不是逐块补姿势。
> 但引用上挂着的其它 3D 子节点会一起丢失、而且必须在任务队列里做，**没有实测前不要默认打开**；
> 见 2.11 结尾。

> **设计说明**：插件目前**没有持久化破碎状态**。传送/读档回来时 `ShowIntact` 会把整面墙
> 重新组装（这是"表面恢复完整"的原因）。如果你希望"回来仍然是碎的"，那是另一个功能
> （用 SKSE co-save 保存每块的 stage/位置），不要和这个 bug 混在一起。

### 11.1 【当前】实测 v0.4.21：impact lifetime + v0.4.20 的自然消散

v0.4.21 已部署（`5ACBDEDC`）。两件事一起看：

**A. impact lifetime（本次新增）**

1. 把 JSON 的 `impact_vfx[].lifetime` 写成 `10.0`（Blender 面板“impact 持续时间”=10，
   重新导出；或直接改 JSON）。旧值 `-1.0` 保持旧行为。
2. 打墙，预期：0~10 秒持续发射；10 秒后**不再产生新粒子**，剩下的按各自 lifespan 自然消失。
3. 日志确认：
   - `VFX[NIF]: … 自身序列时长 0.00s，本次停止发射 10.00s、网格淡出 0.50s、自然消散上限 8.00s`
   - `VFX: #N … 到寿命 10.00s：停发射器 M 个/控制器 K 个，进入自然消散（活粒子 A/B…）`
   - 之后同下面的 `自然消散中` / `自然消散完成`。
4. 如果日志里仍是 `本次停止发射 3.00s`：
   - JSON 没写 lifetime（`hasLifetime=false` → 回退 -1）或值 `<=0`；
   - 或者 NIF 有 3 秒序列（有序列时会被压到序列时长，日志会打 `NIF 序列只有 …`）。
5. Blender 侧：**重启 Blender** → 面板出现“impact 持续时间”；指定后碎块节点上应有
   `fracture_impact_dur`；重新导出 JSON 后对应 `lifetime` 变成该值。
   规则文本也可以写 `impact 名字 10.0 1.0 = 碎块`。

**B. 自然消散（v0.4.20 已实测 attach，回归用）**

1. 到点后**不再出现新粒子**；已有粒子继续飘/变大，然后一团团自己淡掉，而不是整帧消失。
   网格（`fireballexp01` 的外壳）在停发后 0.5s 内变暗/缩小。
2. 日志里确认“停发射 → 粒子数下降 → 归零回收”：
   - `VFX: #N 挂了 T 个淡出控制器（根 1 + 粒子系统 P）`
   - `VFX: #N … 到寿命 X.XXs：停发射器 M 个/控制器 K 个，进入自然消散（活粒子 A/B、最长剩余寿命 R、上限 8.00s）`
   - `VFX: #N 自然消散中：粒子 A/B、最长剩余寿命 R（已 …）` ← 每 0.5s 一行，**A 必须下降**
   - `VFX: #N … 自然消散完成：用时 X.XXs，粒子 0/B` ← 然后才 `VFX: 回收 #N …`
3. 常见异常：
   - **A 完全不降** → 停发射没生效或粒子不会死。看 `停发射器 M 个`：`M=0` 说明没有
     `order == kEmitter` 的修改器；`M>0` 但粒子还在涨 → `NiPSysEmitterCtlr` 又打开了。
   - **一直只看到 `改走淡出模式`** → `bVfxNaturalDrain` 不是 1。
   - **`超过 fVfxDrainMaxSeconds…改用 0.50s 淡出收尾`** → 粒子寿命超过 8s；
     把 `fVfxDrainMaxSeconds` 调大（日志里看到约 10s，可以设 12~14）。
   - **没有任何 `到寿命` 行** → 节点没被引擎 tick（看 `超过寿命 5s 还没收到引擎 tick`）。
4. 万一异常（CTD/卡顿/特效不消失）：`bVfxNaturalDrain=0` 退回整体淡出；
   `bVfxTickFade=0` 退回最旧的“到寿命直接回收”。

**C. 完全无偏移（v0.4.22 新增）**

1. INI 设 `bVfxSpawnAtCenter=1`，重进游戏，打墙/砸碎块。
2. 日志里生成点应该和碎块中心完全一样：
   ```text
   特效生成点：attach 碎块 'StoneWall_f_xx' 中心=(a,b,c) 半径=R → (a,b,c)
   ```
   `→` 后面和 `中心=` 完全相同就是生效了（impact 的命中块也一样，不再有 `命中点外移`）。
3. 如果**看不到特效**：
   - 先设回 `bVfxSpawnAtCenter=0` 做对照；
   - 关掉能看见、打开看不见 → 就是碎块中心在石头内部被挡住，不是代码坏了。
   - 想“更靠近中心但又不完全埋进去”，建议保持 0，把 `fVfxSpawnMargin` 调到 `0~4`。

**D. attach VFX 期间打其他静态碎块（v0.4.23 回归，见 2.7）**

1. 只配 `attach_vfx`（例如 smoke，lifetime 1/5 秒都行），不要 impact。
2. 打一下墙，在 attach VFX 还挂在碎块上的那几秒里，连续去打**其他还没分离的静态块**。
3. 预期：每一下都能正常碎裂，不再出现“打中的是已经分离的碎块 'X'（阶段=2），不触发新的破坏”。
4. 日志里如果出现：
   ```text
   VFX 把碎块 'StoneWall_f_xx' 的包围球撑大了：live=…，判定改用原始 …
   ```
   说明 live bound 确实被撑大了，但选块已经改用扫描时的原始值；这是预期诊断，不是错误。
5. 如果仍然被挡：把这几行日志发回来——需要确认 `hasCleanBound` 是否在扫描时抓到了
   （扫描时没有有效包围球会打 `碎块 'X' 扫描时没有有效包围球…`）。

**E. NIF 运动系统锁定的块（v0.4.24，见 2.8）**

1. Blender 里把一两块碎块的 `Motion System` 改成 `5 · FIXED`（或 4 KEYFRAMED），
   **重新导出 NIF + JSON**（插件只认 JSON 的 `motion_system`）。
2. 检查 JSON：锁定块有 `"motion_system": 5`，且 `neighbors/supported_by/supports` 都是空数组；
   其他块的三组关系里也不再出现它。
3. 进游戏：
   - 直接打锁定块 → 日志 `打中的是固定碎块 'X'（NIF 运动系统=5，非动态），保持静止、不触发破坏`，
     块不动、不弹、也不连带别人；
   - 打旁边的动态块 → 正常碎，`releaseOrder` 里不会出现锁定块；
   - 日志 `'StoneWall': N 块的运动系统不是动态（4/5/…），锁定为永久静止、不参与连锁`。
4. 如果锁定块还是被释放：确认 JSON 里真的有 `motion_system`，且是**重新导出**的
   （`LoadNifGraph` 有缓存，改 JSON 后要重进游戏）。

**F. 锁定块看门狗（v0.4.25，见 2.9）**

1. 正常进游戏打墙；看门狗每 0.5s 检查一次锁定块。
2. 如果锁定块**真的**被动过，日志会出现：
   ```text
   ⚠ 锁定碎块 'StoneWall_f_01' 动了！motion=…（…）位移=… Havok（≈… 游戏单位）body=(…) 基准=(…)
   ```
   把这一行 + 前后 20 行发回来。
3. 如果没有这行，但你还是看到“某块掉落”，那掉的是**别的块**：
   在日志里搜 `释放碎块 'StoneWall_f_xx'` / `[释放前]`，看是哪一块；
   也可以把锁定块附近的块名记下来对照。
4. 如果看到 `⚠ 锁定碎块 … 冻结失败`，说明 `SetNodeMotion(kFixed)` 没生效，
   把日志发回来（这会是引擎/资产层面的问题）。

**G. 读档/重进 cell 位移重置（v0.4.26，见 2.10）**

1. 载入那个“墙位移错乱”的 mod 存档：墙应回到正确位置/朝向。
2. 打碎 → 载入到别处 → 回来 → 表面完整，再打应从原位碎裂，而不是瞬间一地歪碎块。
3. 日志确认：
   - `'StoneWall': 已把 33 块碎块的节点/刚体重置回 NIF 原始变换`（debug）
   - 如果出现 `3D 根节点和引用数据不一致（位移 …、旋转差 …），已按引用位置重置`（warn），
     说明 3D 根节点确实被拖走过，已修回；
   - 如果出现 `读不到 NIF 模板 '…'`，把路径发我（模板/BSA 问题，重置会退回实例值）。
4. 如果墙仍然位移：可能存档里的**引用 data** 也被写坏了（不是 3D 节点）。
   读一次装 mod 之前的存档、或用 console `moveto`/重新放置墙，才能拿到干净坐标。

### 11.2 问题 1（特效跑到已分离碎块身上）已结案

v0.4.17 修复并实测通过。回归检查时只需看：
- ` 连锁跳过 'StoneWall_f_xx'：已经分离（阶段=2），不属于本击` 会出现；
- 归属行里的碎块除了被打中那块（立即释放后阶段=2）之外都是阶段=0。

### 11.3 恢复弹射手感（见 2.4）

先做 B（`fReleaseRadius=120~200`，改一个数字零风险），确认"被夹住"这个判断；
再做 A（Blender 里把碎块凸包内缩 1~2 游戏单位）拿最终手感。C 作为备选。

### 11.4 石墙资产

现在 **33 块 NIF / 33 块 JSON**（用户重新编辑模型时删掉了 f_34，不是 bug）。
剩下的是凸包内缩（11.3 方案 A）和 `LiftAboveGround` 的处理（11.5 / 11.0）。

### 11.5 `LiftAboveGround` 处理（待对照，不是“第二次特有”的解释）

它在第一次和第二次都抬 26.8（09:11:46.966 与 09:13:19.872，`nodeDelta` 相同），
所以**不能解释“为什么传送回来才怪”**；它只会造成**单块**跳 26.8 的视觉偏移。
仍建议加 INI `bLiftAboveGround=0` 做一次对照（排除视觉偏移），再决定删掉或改成
`GetAabbWorldspace().min.z` 按凸包底面抬。

### 11.6 法术命中碎块不稳定（次要）

箭能中、法术常穿过。凸包顶点数是够的（石墙碎块 26~266），加厚也无效（补丁已删）。
若以后要处理：考虑"更厚的凸包 + 多个凸包分解"，或接受现状。

### 11.7 弹射方向 NPC 化（低优先级）

`GetAttackDirection` 仍是玩家中心。要做的话：攻击者不是玩家时用攻击者的朝向；
爆炸用"爆点→碎块"径向。**只改方向向量，不要碰运动类型**。

### 11.8 更新本文件 + 存快照

每次完成一个可用状态：更新第 1 节的 hash、第 2 节的问题清单、第 11 节的下一步，
并在 `_rollback_keep\` 存一份 `src + INI + DLL`。
（最新快照：`_rollback_keep\v0.4.51_20261122\`，**已实测通过**，目录名不带 `_unverified`；
里面有一份可回滚的 `FractureFramework_0.4.50_prev.dll`。）

---

## 12. 历史

- v0.4.3 及以前（含 2.9 法术冲击、2.10–2.12 失败记录）全部在 `HANDOVER_history.md`。
- v0.4.4 – v0.4.12 的要点见本文件第 2、4 节；需要逐版细节时按版本号在 history 里找，
  或看 `_rollback_keep\` 下的快照。
- v0.4.4 – v0.4.12 一句话总结：**触发层从"玩家准星"换成了"真实碰撞点 + 游戏自己的力系统"**，
  顺手修掉"打已分离碎块误放别的块"。
- **v0.4.13（2026-11-21）**：删掉 `RepairPiece()` / `bRepairPieces` / `RemoveFromCurrentWorld` /
  `MoveToWorld`；quality 改成"NIF 说了算 + 静态档兜底成 MOVING(4)（在 SetMotionType 之后读）"；
  `TickProbes` 的二次修复改成只告警；Blender 脚本删掉碎块凸包加厚补丁（回到 3.15 纯版）。
  **穿地根因：quality 被写成 DEBRIS(3)；MOVING(4) 不穿模。** 部署后 10:59 那场实测：34 块全部
  `quality=MOVING(4)`、2.5s 没有一块在地面以下。
- **v0.4.14（2026-11-21）**：只改特效层，碰撞/物理代码一行没动。
  1. attach 生成点从碎块中心改到包围球外侧（`Vfx::AttachSpawnPoint`，`fVfxSpawnMargin`）；
  2. 不再手工推进 `NiControllerManager`/`NiParticleSystem`（"爆炸只剩黄光"的根因之一），
     改由引擎每帧推进；手挂 NIF 仍是默认路线；
  3. 新增 `fVfxFadeSeconds` 淡出（**键名拼错没生效**，见 v0.4.15）；
  4. 新增 `VFX 资产 '…'` 诊断行、生成点日志、"0.5s 序列时钟"检查行。
  **实测后暴露：淡出键没读到、粒子不认 alpha、impact 挂 cell3D 不播、克隆节点带旧 parent。**
- **v0.4.15（2026-11-22）**：仍只改特效层。
  1. 修正 `fVfxFadeSeconds` 键名（`fvxffadeseconds` → `fvfxfadeseconds`），INI 值现在真的生效；
  2. 粒子淡出改成**引擎驱动**：停发射器 + 重排 `NiPSysData::particleInfo` 的 age/lifespan 错峰死亡；
     手挂网格再逐 tick 缩小；淡出结束后才回收；
  3. `follow=false` 的特效改挂**引用根节点**（不再挂 cell3D），并给命中点加沿法线的外移；
  4. 挂载前后清理/校验 `NiAVObject::parent`/`parentIndex`（修 v0.4.14 的克隆体带旧父节点）；
  5. 模板永远不直接挂：每份都 `Clone()`（避免淡出修改污染模型库缓存）；
  6. impact 现在对 `releaseOrder` 里**每一块**生成（含连锁块）；
  7. 寿命布局：有序列 = 序列时长 + 淡出（淡出排在序列后）；无序列 = JSON lifetime（淡出在最后一段）。
  **部署 `CB7155EF`。实测后仍报"特效跑到已分离碎块身上"（问题 1）→ 见 v0.4.16。**
- **v0.4.16（2026-11-22）**：尝试修问题 1，但只修了"生成点太远"这一层。
  1. 发现 v0.4.15 的 `AttachSpawnPoint` 用 `bhkRigidBody::GetAabbWorldspace()` 返回**旋转后的
     世界 AABB**，比碎块大 1.5~2 倍（f_20 半径 49、出射 71，凸包只有 ~36），生成点离碎块 80~85；
  2. 改为：碎块中心 + 朝外方向 × (`min(包围球半径×0.6, 32)` + `fVfxSpawnMargin`)，离碎块 ≤ ~40；
  3. 新增**归属日志**（`特效归属：… 碎块 'X'（阶段=…）`、`VFX 归属：特效 #N …`），
     回收日志带 `#N/碎块/存活时间`。
  **部署 `1808FBF0`，实测后问题 1 仍在 → 归属日志直接暴露了真根因（见 v0.4.17）。**
- **v0.4.17（2026-11-22）**：问题 1 的真根因 + 修复，只动 `FractureSystem.cpp` 的名单构造。
  1. 真根因：链条展开 `releaseOrder.push_back(*index)` 没查运行时状态。JSON 关系图是静态的，
     上一击已分离的旧块仍满足"支撑者都没了"，于是被算进本击；`ReleasePiece` 拒绝重复释放
     （所以没有释放日志），但**特效循环照样遍历 `releaseOrder`** → 旧碎块身上生成特效。
     02:50 日志：f_28/f_16/f_17 以"本击第 k 块，阶段=2"再次出现。
  2. 修法：连锁展开加 `PieceStageOf(index) == kAttached && !IsReleased(index)`；
     特效循环再加兜底 `index != *picked && 阶段 != kAttached → 跳过`（被击中那块立即释放后是 Detached，单独放行）。
  3. 生成点保持 v0.4.16 的贴面公式（中心会埋在石头里看不见）。
  **部署 `8CE46280`，问题 1 实测通过。**
- **v0.4.18（2026-11-22）**：修问题 2（特效突然消失/没有过渡），只动特效层。
  1. 根因：淡出写入全在 `Pump`（输入事件）里做；输入事件在帧首，之后引擎的
     `NiControllerManager`/`NiPSysUpdateCtlr` 更新会覆盖材质 alpha、粒子颜色/尺寸，
     所以"有淡出代码但看不到过渡"。粒子错峰死亡也挡不住引擎每帧重算颜色/尺寸。
  2. 修法：给特效根节点 + 每个粒子系统节点挂自定义 `NiTimeController`（`FadeTickController`），
     追加到控制器链**末尾**；引擎每帧更新完动画/粒子后回调，在渲染前最后写：
     - 根：材质 alpha + `BSEffectShaderMaterial::baseColor/baseColorScale` + `local.scale`；
     - 粒子：按淡出开始快照把 `NiPSysData::color[i]`(RGBA) / `sizes[i]` 乘比例；
     - 淡出开始停发射器。
  3. `UpdateVfx` 只负责回收；`bVfxTickFade=0` 是安全开关（不挂 tick，到寿命直接回收）。
     另加"5s 没 tick"warn / "30s 没 tick"强制回收的兜底。
  **部署 `60626505`。实测：tick 正常、淡出按 5s/0.5s 跑完，但烟雾画面上仍无过渡。**
- **v0.4.19（2026-11-22）**：问题 2 第二轮，只动特效层。
  1. 判断：v0.4.18 的写入（material alpha / `NiPSysData::color,sizes` / 根节点缩放）对
     这个 smoke.nif 在渲染上不可见（粒子不认 material alpha；颜色/尺寸可能被引擎重算；
     `isWorldspace` 可能忽略父节点缩放）。
  2. 新杠杆：每帧 `NiParticlesData::SetActiveVertexCount(round(baseCount*mul))`，
     直接降低"参与渲染的粒子数"——`BSPSysLODModifier` 用同一个接口（smoke.nif 里就有），
     所以一定影响渲染；烟雾会越来越稀。
  3. 新增诊断 `淡出结束：粒子 active X/Y、根 scale=…`，用来确认引擎是否接受降粒子数。
  **已编译部署（`00EA3466`），等待进游戏实测。**
- **v0.4.20（2026-11-22）**：问题 2 第三轮，按用户要求改成"停发射 + 自然死亡"，只动特效层。
  1. 语义：JSON `lifetime` 只表示**停止发射**的时刻；总时长 = lifetime + 粒子自己的剩余寿命
     （≤ `fVfxDrainMaxSeconds`），会比 lifetime 长，这是预期。
  2. `NiPSysModifier(kEmitter)::SetActive(false)` **+** 摘 `NiPSysEmitterCtlr` 的 `kActive`
     （否则 Emitter Active 插值器会把它写回来）；**保留 `NiPSysUpdateCtlr`**。
  3. 每帧 `CollectParticleStats` 数 `NiPSysData::numVertices`，全为 0 才 `readyRemove`；
     网格仍按 `fVfxFadeSeconds` 做 alpha 淡出（不缩根，避免缩掉粒子）。
  4. 兜底：`fVfxDrainMaxSeconds`（默认 8s）后仍有粒子 → `StartFallbackFade` 淡出收尾。
  5. `bVfxNaturalDrain=0` 退回 v0.4.19 整体淡出；`bVfxTickFade=0` 退回最旧硬切。新增 2 个 INI 键。
  6. 日志：`到寿命 … 进入自然消散` / `自然消散中：粒子 A/B` / `自然消散完成：用时 …
     粒子 0/B`。
  **编译部署 `B450AD96`（465,920 字节），等待进游戏实测。**
  （上一轮 2026-11-22 04:42 留下的 `src\Vfx.cpp` 是个半成品/不能编译的状态——缺
  `ParticleFade`、`ActiveEffect::fadeSeconds` 等定义；本轮已补齐并重写收尾状态机。）
- **v0.4.21（2026-11-22）**：给 impact VFX 加 JSON lifetime，收尾仍复用 v0.4.20，只动
  `FractureSystem.cpp` / `FractureGraph.{h,cpp}` / Blender 脚本。
  1. `VfxSpec` 新增 `hasLifetime`：只有 JSON 里真的写了 `lifetime` 才置位，
     避免"没写"被默认 1.0 当成 1 秒。
  2. `FractureSystem::Break` 不再无条件 `impact.lifetime = -1.0f`：
     有 `hasLifetime` 就用 JSON 值；没写才回退 -1（旧行为，完全向后兼容）。
  3. `SpawnVfx` 不用加新逻辑：`lifetime > 0` 本来就会算成 `expireAfter`，到点走
     v0.4.20 的 `BeginEnd → StopEmitters → 粒子自然死亡`，没有第二套收尾。
  4. Blender **v3.16**：面板新增“impact 持续时间” → `fracture_impact_dur` → JSON `lifetime`；
     规则文本支持 `impact 名字 时长 缩放 = 碎块`（只写一个数字仍是旧的“缩放”格式）。
  5. `tools/test_fracture_graph.py`（假 bpy）覆盖这两条路径，已跑通 ALL OK。
  **编译部署 `5ACBDEDC`（465,920 字节），等待实测。INI 不变（`C3F5AAA9`）。**
  （06:16 的"impact 完全不显示"是部署 INI 里 `bEnableVfx=0`，不是代码问题；
  已改回 1，见第 5 节。）
- **v0.4.22（2026-11-22）**：新增 `bVfxSpawnAtCenter`（默认 0），只动生成点，不碰收尾。
  1. `Vfx::AttachSpawnPoint` 在开关打开时直接返回 `worldBound.center`（无任何偏移）；
  2. impact 命中块也跳过 `max(12, margin*2)` 的法线外移，直接用碎块中心；
  3. 0 = 旧行为（完全向后兼容）；INI 新增 1 个键（现在 33 个键）。
  **编译部署 `B91DDB26`（465,920 字节），INI `687F76F5`（6,676 字节），等待实测。**
- **v0.4.23（2026-11-22）**：修“attach VFX 还挂着时，其他静态碎块打不碎”（2.7），
  只动选块用的包围球，不碰物理/收尾/生成点。
  1. 根因：attach VFX 是碎块节点的子节点，粒子把父节点 `worldBound` 撑大；
     选块按“包围球表面距离”算，被撑大的那块永远最近 → 每次都被判成“打中已分离块”。
     三份日志完美对应（只有 impact 0 次被挡；只有 attach 23/48 次被挡，VFX 回收即恢复）。
  2. `PieceState` 新增 `cleanBoundLocalCenter / cleanBoundRadius / hasCleanBound`；
     扫描时 `UpdateWorldBound()` 之后抓一次（**不能**在 `ReleasePiece` 抓，特效循环会先挂 VFX）。
  3. `PickNearestToPoint` / `NearestPieceIncludingReleased` / `PickAlongRay` / `ReleaseAlongRay`
     全部改用 `PieceBoundCenter()/PieceBoundRadius()`，不再读 live `node->worldBound`。
  4. 加一行 debug 诊断：live bound 被撑大时打印 live/原始半径。
  **编译部署 `FDB34C50`（468,992 字节），等待实测。项目 INI 不变（`687F76F5`）；
  部署 INI 是 `7DB11935`（用户测试时把 `bVfxSpawnAtCenter` 改成了 1）。**
- **v0.4.24（2026-11-22）**：NIF 运动系统不是 1/2/3 的碎块永久静止（2.8）。
  1. `FragmentInfo` 新增 `motionSystem`（JSON `motion_system`，旧 JSON 默认 1）。
  2. `PieceState` 新增 `locked / motionSystem`；`Break` 开头按 JSON 刷新；
     `ReleasePiece` 拒绝锁定块，连锁/悬空检测跳过，`AllReleased` 忽略。
  3. 打中锁定块本身直接返回（日志“固定碎块”）。
  4. Blender v3.17：读每块 Rigid Props 的 Motion System；非 1/2/3 的块从
     `neighbors/supported_by/supports` 移除，并在 JSON 写 `motion_system`。
  5. 离线测试新增 `test_static_motion_excluded`（假 bpy），已跑通 ALL OK。
  **编译部署 `356F24FF`（471,552 字节）；项目 INI 不变（`687F76F5`），
  部署 INI 仍是 `7DB11935`（`bVfxSpawnAtCenter=1`）。Blender 脚本 v3.17 `53CC3C34`。**
- **v0.4.25（2026-11-22）**：加锁定块看门狗（2.9），只加诊断，不改行为。
  1. `PieceState` 新增 `lockBaselineValid / lockWarned / lockBaselineBody[3]`。
  2. `FractureSite::TickLockedWatchdog`：0.5s 比较刚体位置；变动态或位移 >0.5 Havok → warn。
  3. `ShowIntact/ShowFractured` 重置基准，并在冻结后复核 `GetMotionType`，
     失败打 `⚠ 锁定碎块 … 冻结失败`。
  4. `FractureSystem::WatchLockedPieces` 在 `Pump` 里以 2Hz 调用。
  **编译部署 `F42B652D`（474,624 字节），等待实测。INI 不变（部署副本已回到 `687F76F5`）。**
- **v0.4.26（2026-11-22）**：修读档/重进 cell 后石墙位移错乱（2.10）。
  1. `PieceState` / `FractureSite` 新增原始 `local`（`_i`、`_f`、每块碎块）；
     `Discover` 先用实例值兜底，`OnReferenceLoaded` 再用 **NIF 模板**（BSModelDB）按名字覆盖。
  2. `ResetTransformsToOriginal()`：节点 local 拉回原始值、刚体 `SetPositionAndRotation`
     同步、重算 cleanBound；`ShowIntact/ShowFractured` 开头调用。
  3. `ResetRefRootToData()`：3D 根节点和引用 data 的位置/角度差过大时按 data 重置。
  4. 同一个 3D 再次附着时不再直接 return，而是重新应用模板 + `ShowIntact()`。
  5. 新增 `QuatFromMatrix`、`ResetNodeLocal`、`ResetBodyFromNode` 辅助函数。
  **编译部署 `5A745BDA`（489,984 字节），等待实测。INI 不变（`687F76F5`）。**
  **2026-11-22 09:11–09:13 实测：读 mod 存档的墙位移已修；但“打碎 → 传送走 → 传回来 → 再打”
  仍然碎裂位移怪、经常一块不变动态。用户指出 f_01/LiftAboveGround 都不能解释时间差：
  第一次打的是 f_16、传送回来打的是 f_01；Lift 两次都抬 26.8。下一步先做对照实验
  （解锁 f_01 / 关 Lift / 加旋转诊断），见 11.0。**


- **v0.4.27（2026-11-22）**：把「读档/重进 cell 复位」做成真的复位（2.11），只动复位路径。
  1. 根因（时序）：读档/重进 cell 时，引擎会在 3D 建好之后把碎块从 FIXED **重新激活成动态**
     （日志 09:11:35 读到 5、09:11:40 读到 2；连 NIF 里写 FIXED 的 `_i` 也被激活成 2）。
     v0.4.26 的复位正好跑在这个动态窗口里，`SetPositionAndRotation` 会被物理写回覆盖。
  2. `ResetBodyFromNode(node, usedConj, freezeFirst)`：先冻结 → 再写位姿 → 读回
     `bhkRigidBody::GetTransform` 核对旋转（差 >0.05 就试共轭四元数，留误差小的那个）
     → 清线速度/角速度。`freezeFirst` 对 `_i` 传 `bFreezeIntact`。
  3. `RepairAttachedPose()`：`ShowIntact`/`ShowFractured` 冻结完再核对一次位置，偏 >1 单位补位；
     只碰未释放的 `kAttached` 块。
  4. `ReadBodyRotation`（`hkRotation` 是列向量 → 转成 `NiMatrix3` 行主序）/ `RotationDiff` /
     `BodyRotationDelta` / `ZeroBodyVelocity`；`DescribePhysics` 新增 `rotDelta=`。
  5. 没有新增 INI 键，没改释放/选块/特效/碰撞。
  **编译部署 `2EC1D68D`（497,664 字节），等待实测。INI 不变（`687F76F5`）。**
  **下次进游戏先对比两场碎裂的 `rotDelta`（见 11.0 第 1 步）。**

- **v0.4.28（2026-11-22）**：修"传送回来之后整面墙打不碎、被打的碎块也不动"（2.12）。
  1. 真根因：碎块切动态后 0.7s 内速度被邻居吃成 0、位置几乎没动（2.4 弹射被夹住），
     它仍是"最近的一块"，`Break` 1.9) 的闸门于是把之后**每一击**都判成"打中已分离块"。
     实测 09:45:56–09:46:20 连续 19 次命中全被 f_16/f_31 挡掉。
  2. 排除项（有数据）：`rotDelta` 两次都是 0.00 → 复位（含旋转）是准的；
     f_01 这次没参与 → 不是锁定块；`LiftAboveGround` 两次都抬 26.8 → 不是它。
  3. 修法：闸门加例外——接触点 64 游戏单位内还有 Attached 块就按"打墙"继续；
     同时用 `NudgeReleasedPiece` 给卡住那块补推一记速度（只写线速度/角速度）。
  4. 新增 `FractureSite::PieceSurfaceDistance / NudgeReleasedPiece`；
     `Break` 的闸门日志带上"最近的可碎块距离"，方便下次调阈值。
  5. 没新增 INI 键，没改释放路径/选块/特效/碰撞。
  **编译部署 `3AFC7FE0`（504,832 字节），等待实测。INI 不变（`687F76F5`）。**

- **v0.4.29（2026-11-22）**：诊断 + 锁定块不再堵墙（2.13）。实测 v0.4.28 后确认：
  第一场正常（33→31，卡住块例外生效 6 次），**第二场（传送回来）每次命中都返回 f_01**，
  而接触点遍布整面墙 —— 这是可复现的"第二次才坏"。
  1. 新增 `FractureSite::LogPieceTable(tag)`：`ShowIntact/ShowFractured` 后逐块打印
     local / world / liveBound / cleanBound / 判定用 center+R / body / nodeDelta / rotDelta。
  2. 新增 `FractureSite::LogPickCandidates(contact)`：每次命中前打印按表面距离排序的前 5 名。
  3. 闸门的 64 单位例外扩展到**锁定块**：接触点旁边有可碎块就按"打墙"处理（锁定块不动、不补推）。
  4. 没有新增 INI 键；诊断在 `bPhysicsProbe=1` 时输出。
  **编译部署 `143CCED8`（518,144 字节），等待实测。**
  已排除：旧 3D 缓存、复位不准（f_01 四次访问 local/world/body 完全一致、rotDelta 全 0.00）。
  待验证：第二场 `f_01` 的 `cleanR` / `cleanCenter` 是否变大/错位。

- **v0.4.30（2026-11-22）**：修"传送回来之后每一下都选中角落的 f_01 / 墙打不碎"（2.14）。
  1. 根因（v0.4.29 碎块表实测）：传送回来后 33 块里 32 块的 `node->worldBound.center` 是垃圾
     （f_09 正确值 (18269,-46814,-53)，坏值 (16689,-45067,-316)，偏 2085 单位），
     而同一时刻 `local` / `world` / `worldBound.radius` / 刚体位姿全部正确且与第一次逐字节一致。
     选块用"包围球表面距离"，中心一坏所有距离都变 100+ → 每击挑到垃圾中心最近的块（多为 f_01）。
  2. 修法：`PieceBoundCenter` 不再读 `worldBound.center`，改从刚体
     （`bhkRigidBody::GetTransform().translation × 70`）换算；半径仍用 `cleanBoundRadius`。
  3. 碎块表新增 `boundCenterDelta=`（`worldBound.center` 与刚体中心的偏差，>200 标注不可信）。
  4. 没有新增 INI 键；没改释放路径/闸门/特效。
  **编译部署 `8DEAD499`（518,656 字节），等待实测。**
  回归判据：两场"选块候选"第 1 名距离都应该 ≈0（或负数）。

- **v0.4.31（2026-11-22）**：存档安全审计 + 两处修复（2.15）。审计结论：**不会写坏存档**
  （不写 ref data、不改 Form、没有任何序列化），风险只在运行期对象生命周期。
  1. `main.cpp` 新增 `SKSE::MessagingInterface` 监听：`kPreLoadGame` / `kNewGame` →
     `FractureSystem::ResetAllState()`，清 entries + 4 个延迟队列 + 施法瞄准 + 挥动缓存 + 全部特效。
     避免旧世界的 NiAVObject / bhkRigidBody 活到新世界（此前没有任何读档前清理）。
  2. `BreakAlongForce` 不再解引用 `_entries` 的 `TESObjectREFR*` key（可能是悬空指针），
     改用 `LookupByID(entry.formID)` + `Get3D()` 校验。
  3. `Vfx::ClearAll(reason)`：读档时无条件摘控制器 + DetachChild（不看寿命、不淡出）。
  4. 已确认无 UAF/泄漏的可疑点：延迟队列只存 FormID+Handle；特效控制器只持 int token；
     `InternModelPath` 用 static 节点式容器；`MoveToWorld` 从未调用；全程主线程。
  **编译部署 `19789A3D`（524,800 字节），等待实测。INI 不变（`687F76F5`）。**

- **v0.4.32（2026-11-22）**：补齐"引用离开 cell 时丢弃入口"（2.15 的 Havok 表）。
  1. `Events.cpp` 的 `TESCellAttachDetach` 处理原来 `attached=false` 直接 return —— 现在会调
     `OnReferenceUnloaded(ref->GetFormID())`，丢掉该引用在本插件的全部缓存（entries/队列/特效不动）。
     否则 `Entry` 里的 `NiPointer<NiAVObject>` 会把旧 3D（含 `hkpRigidBody`）一直保活，
     而它所在的 `hkpWorld` 已随 cell 卸载销毁。
  2. 插件仍然**不碰** Havok 世界的注册/注销（`MoveToWorld` 零调用），这条规则不变。
  3. 逐条核对了对方"3. Havok 物理安全"的 6 项，结论见 2.15 末尾的表：
     无成员保存刚体指针、无重复注册、无异步物理回调、传送回来由引擎新建物理对象。
  **编译部署 `510DF952`（524,800 字节），等待实测。INI 不变（`687F76F5`）。**

- **v0.4.33（2026-11-22）**：修"碎块态存档/进出邻近 cell 后完整模型消失、一打就没"（2.16）。
  1. 根因：`Discover` 用**实例当前**的 `appCulled` 当"出厂可见性"。若 Discover 跑在
     已处于碎块态的实例上（cell 未卸载、3D detach→attach 复用），`ShowIntact` 会把 `_i` 藏起来（墙消失），
     `ShowFractured` 会把 `_f` 也藏起来（打一下就没）。传送到远处重建 3D 才恢复。
  2. 修法①：`CollectTemplateNodes` 同时收集 `local` + `appCulled`；
     `SetOriginalVisibilityFromMap` 用 NIF 模板覆盖 `NodeVisibility::originalHidden`。
  3. 修法②③：`ShowIntact` 若 `_i` 仍隐藏 → 强制显示 + warn；`ShowFractured` 若 `_f` 全隐藏 →
     强制全部显示 + warn。
  4. 新增 INI `bForceIntactOnLoad=1` + `kPostLoadGame`/`kNewGame` → `ForceAllIntact()`：
     读档/新游戏后强制所有单元回到完整模型（只改可见性+冻结，不写存档）。
  5. INI 从 33 键变 34 键（部署副本 `2A04540F`，6,898 字节）。
  **编译部署 `3990AA0B`（533,504 字节）+ INI，等待实测。**

- **v0.4.34（2026-11-22）**：修"恢复完整模型后没有碰撞 / 碎块一放就没碰撞"（2.17）。
  和 2.16 同一个病：`Discover` 把**实例当前**的碰撞层当成"原始层"。
  碎块态下 `_i` 是 15、完整态下碎块是 15，于是 ShowIntact 复原出"看得见没碰撞"的墙，
  ShowFractured 把碎块也设成 15 → 第一次命中之后整面墙没有碰撞。
  1. `TemplateNode` 加 `layer`；`TemplateCollisionLayer()` 只接受 1..63 且 != 15。
  2. `FractureSite::SetOriginalLayersFromMap()` 用模板层覆盖 `_i`/碎块的 `originalLayer`。
  3. `ShowIntact` / `ShowFractured` 各自自愈：遇到 `kNonCollidable` 一律按 `kStatic(1)` 恢复并 warn。
  **编译部署 `F5179F21`（537,600 字节），等待实测。INI 不变（`2A04540F`）。**

- **v0.4.35（2026-11-22）**：闸门距离从代码常量改成 INI 键（2.18）。
  1. `kStuckPieceOverrideDistance`（`Break` 内的 `constexpr 64.0f`）→ `Settings::stuckPieceOverrideDistance`。
  2. 新键 `fStuckPieceOverrideDistance=64`，解析时 clamp 到 `0..4096`；不写这个键照旧用 64。
  3. 闸门日志加上 `（阈值 N）`，便于按建筑大小调。
  4. INI 从 34 键变 **35 键**（部署副本 `5F26A487`，7,447 字节）。
  **编译部署 `5113511C`（537,600 字节）+ INI，等待实测。**

- **v0.4.36（2026-11-22）**：改名 FractureFramework（2.19）。
  1. `CMakeLists.txt`：`project()` + `add_commonlibsse_plugin()` target/NAME → `FractureFramework`
     → 产物 `build2\Release\FractureFramework.dll`。
  2. `main.cpp`：日志 `FractureFramework.log`、横幅 `==== FractureFramework 0.4.36 ====`。
  3. `Config.cpp`：优先 `FractureFramework.ini`，找不到回退 `SkyrimNativeLab.ini` 并 warn。
  4. 部署目录删掉旧 DLL/INI（避免 SKSE 同时加载两个插件）；现有日志文件已改名。
  **编译部署 `991DC213`（540,672 字节）+ `FractureFramework.ini`（`5F26A487`，7,447 字节），等待实测。**

- **v0.4.37 + 脚本 v3.18（2026-11-22）**：完整模型（`_i`）多形状 → 单碰撞体路线（2.20）。
  1. 插件：`Discover` 增加诊断 —— `_i` 子树里若有带刚体的子节点就 warn
     （隐藏后会变隐形墙、`OwnsBody` 不认识它们）；`_i` 自己没碰撞体也 warn。
  2. 脚本 v3.18：`_intact_mesh_nodes()` 收集 `_i` 下**所有** `BSTriShape`（支持嵌套），
     `_mesh_verts_in_root_space()` 逐级换算到 `_i` 局部空间，
     `_swap_intact_collisions()` 把它们**合并**成一份 MOPP（以前只取第一个形状 = 半个碰撞）。
  3. 旧的 `_intact_mesh_node()` 保留做兼容。
  **DLL `FB6A8426`（544,768 字节）已编译**，但部署目录里的旧 DLL 被进程占用，
  新文件已放成 `FractureFramework.0.4.37.new`（换法见 2.20）；脚本 `B4DAC3B8`（93,195 字节）已同步 addons。

- **脚本 v3.19（2026-11-22）**：修"1. 生成完整模块"多选网格时**每个网格各生成一个碰撞体**（2.20）。
  用户实测 v3.18：多选 3 个网格 → 3 个 `bhkConvexVerticesShape_*_i`，而插件只管理 `_i` 自己那颗，
  其余会变成隐形墙。v3.19：
  1. 新增 `_world_bbox_center()`：多网格时 `_i` 原点用世界 AABB 并集中心（以前是最后一个网格的中心）；
  2. 新增 `_make_merged_collision_mesh()`：把选中网格的顶点/三角形并成一份碰撞网格；
  3. 一个 `_i` 只生成一个碰撞体；重复点按钮会先清掉旧碰撞体 + `CollisionLink` 约束（幂等）；
  4. 单个网格行为不变。
  **脚本 `1C661FAC`（96,872 字节）已同步 addons，重启 Blender 生效。插件无改动。**

- **脚本 v3.20（2026-11-22）**：每个碰撞体可选 `碰撞形状 Collision Shape`（凸包 / MOPP，2.21）。
  1. `MOD_RigidProps.collision_shape`（`CONVEX` / `MOPP`，默认 CONVEX），加进 `RIGID_PROP_NAMES`，
     面板放在 Motion System 上面一行。
  2. 导出后 `_apply_requested_mopp()`：对 `MOPP` 且运动系统为静态的节点，
     用子树所有网格合并成一份 `bhkMoppBvTreeShape`；动态节点跳过并打印原因。
  3. 抽出 `_mopp_from_node()`，`4b` 和逐节点转换共用同一套合并逻辑。
  4. 结论：**永久静态的碎块（锁定块）可以用 MOPP**，前提是面板 Motion System=FIXED、
     JSON 里 `"motion_system": 5`（插件靠它锁定），并且只改 NIF 不重导 JSON 会导致插件误判。
  **脚本 `97107F5F`（100,493 字节）已同步 addons，重启 Blender 生效。插件无改动。**

- **脚本 v3.22（2026-11-22）**：删掉"完整模型（_i）碰撞体"里会覆盖每节点参数的三个站点级开关。
  1. 删除 `intact_layer` / `intact_collision_filter_flags` 的导出期覆盖 →
     `_i` 的层 / flags 一律用该碰撞体自己的参数（默认 STATIC / 0，与已知能用的石墙一致）。
  2. 删除 `intact_mesh_collision`（导出期批量转 `_i` 为 MOPP）→ 改由每个碰撞体的
     `Collision Shape` 决定；**新建 `_i` 时默认写 MOPP**，`4b` 按钮仍保留。
  3. 保留 `intact_static`（只管新建：Motion=FIXED / Quality=FIXED）。
  4. 新增提示：`_i` 若以凸包导出会打印"法术/血迹 decal 拿不到"。
  **脚本 `2DA279D8`（102,703 字节）已同步 addons，重启 Blender 生效。插件无改动。**

- **脚本 v3.23/v3.24（2026-11-22，用户报错后热修）**：
  1. v3.23 修 `name 'swapped' is not defined`（v3.22 删 `intact_mesh_collision` 时漏删了
     导出末尾日志里的引用）。它抛在 `nif.save()` 之后 → NIF 正常，但 JSON 导出被跳过。
  2. v3.24 让「写刚体参数」和「碰撞形状转换」用同一个 `_strict_props_for_node` 查参数，
     并让 MOPP 转换以**写入后的 `motionSystem`** 为准（1/2/3/6 一律不转）。
     之前 `otherparts` 被转成 MOPP，但 motion 仍是 DYNAMIC（1）—— 非法组合。
  **脚本 `929F0E9D`（103,598 字节）已同步 addons，重启 Blender 生效。插件无改动。**

- **v0.4.38（2026-11-22）**：加"引用根的直接子节点"诊断（2.22）。
  1. `FractureSite::LogRootChildren()`：从 `_i` 往上找到引用根，列出每个直接子节点的
     `名字 / 角色(_i/_f/普通) / culled / 有无刚体 / motion`；`ShowIntact` 之后打印。
  2. 目的：定位"一个 NIF 里非 `_i`/`_f` 的普通模型部分（`otherparts`）读档后消失"。
     插件只对 `_i`/`_f` 子树做 cull/换层/冻结，代码上无法隐藏兄弟节点。
  **编译部署 `766764FA`（548,864 字节），等待实测。INI 不变（`5F26A487`）。**

- **v0.4.39（2026-11-22）**：修 v0.4.38 的诊断定位 + 让"读档强制复原"真的生效（2.22）。
  1. `LogRootChildren` 原来"从 `_i` 往上爬到无 parent 的节点"，实际爬到 `WorldRoot Node`（无用）。
     现在按 `FractureSite::ownerFormID` 反查引用 → `ref->Get3D()`，并打印子节点 world 坐标。
  2. 实测 `读档后: 已把 0 个…恢复成完整模型`：`kPostLoadGame` 时 3D 还没建好。
     新增 `ScheduleIntactPasses()`（+2s / +6s，由 Pump 执行 `ForceAllIntact`）。
  3. `ResetAllState` 一并清空待补做队列。
  **编译部署 `24A05297`（550,400 字节），等待实测。INI 不变（`5F26A487`）。**

- **v0.4.40 / v0.4.41（2026-11-22）**：定位"普通模型部分（`otherparts`）读档后不渲染"（2.22）。
  1. v0.4.39 的日志证明：`otherparts` 节点**在场景图里、`culled=否`、位置正确**，
     但画面上不见 → 只剩"渲染用的包围球坏了"（和 2.14 同源，`worldBound` 不可信）。
  2. v0.4.41 `RepairSiblingBounds()`：`ShowIntact` 里对"引用根下面、不属于本单元"的每个普通节点
     **无条件 `UpdateWorldBound()`**；旧 bound 明显坏时 warn（R≤0/非有限/中心离节点过远）。
  3. 诊断升级：子节点打印 `boundC/boundR`，并递归打印它的直接子网格（名字/类型/culled/world）。
  **编译部署 `4668016E`（555,520 字节），等待实测。INI 不变（`5F26A487`）。**

- **v0.4.42（2026-11-22）**：修"普通模型部分（`otherparts`）读档后画错位置 → 看起来消失"（2.22）。
  1. 实测日志：`otherparts` 自己的 world 正常，但它的 4 个 `otherparts_i_Mesh_N` 的 world
     **全部等于引用根节点的 world** → `world = parent->world * local` 从没算过；
     渲染用 world，所以被画在引用原点（埋进地形）→ 看不见。`culled=否`、网格都在。
  2. `RepairSiblingBounds()` 改为**递归重算**非本单元节点的 `world` + `worldBound`
     （`FixSubtreeTransforms`），在每次 `ShowIntact()` 里执行；只动缓存变换，不动 local/可见性/刚体。
  3. 新增 `HasStaleChildWorld()` 判定，命中时 warn `子节点世界矩阵未更新，已连子树一起重算`。
  **编译部署 `02B6B8C9`（556,032 字节），等待实测。INI 不变（`5F26A487`）。**

- **v0.4.43（2026-11-22）**：修"普通模型部分读档后掉到旁边、变成动态"（2.22）。
  1. 实测：`otherparts` 不是消失，是**变成动态刚体、倒下滚到旁边**。
     根因：引擎加载后会把 NIF 里所有刚体激活成动态，而插件只冻结 `_i`/碎块，**兄弟节点没人管**。
  2. `SetSiblingTemplatesFromMap(locals, layers)`：把模板里所有带刚体节点的 local/layer 存进 site。
  3. `PinSiblingBodies()`：每次 `ShowIntact` 里，对"不属于本单元、模板里有登记、当前是动态"的刚体
     → 拉回模板 local → 冻结 → 刚体对齐 → 清速度 → 恢复模板碰撞层，并打 warn。
  **编译部署 `7E532E17`（562,176 字节），等待实测。INI 不变（`5F26A487`）。**

- **v0.4.44（2026-11-22）**：把兄弟节点冻结规则收窄成"只三角网（MOPP）"（2.22）。
  1. 新增 `HasTriMeshShape()`：读 `hkpCollidable::GetShape()->type`，判
     `kMOPP/kMOPPEmbedded/kBVTree/kCompressedMesh/kExtendedMesh`。
  2. `PinSiblingSubtree` 条件改为 `IsDynamicMotionType(current) && HasTriMeshShape(...)`。
     合法的动态装饰（凸包/球/盒，如木桶、牌子）不再被误冻；三角网动态（非法组合）仍然钉回。
  3. warn 文案更新为"…**三角网**静态刚体被引擎激活成了动态…"。
  **编译部署 `3C4185B2`（562,688 字节）。INI 不变（`5F26A487`）。**

- **v0.4.45（2026-11-22）**：周期兄弟节点清扫，替代 v0.4.39 的无差别读档补做（2.22）。
  1. 删掉 `ScheduleIntactPasses()` / `_pendingIntact`（+2s/+6s 的 `ForceAllIntact` 会撤销玩家刚打碎的墙）。
  2. 新增 `FractureSystem::SweepSiblings()`：`Pump` 里每 2 秒一次，只对 `siblingTemplates` 非空的单元
     做 `RepairSiblingBounds(false)` + `PinSiblingBodies()` —— **完全不碰 `_i`/`_f` 可见性**。
  3. `RepairSiblingBounds(bool a_force)`：附着时强制、清扫时只在"明显坏"才写（避免反复改动画节点的 world）。
  4. 新增 `FractureSite::RepairSiblings(bool)`，`ShowIntact` 里调用 `RepairSiblings(true)`。
  **编译部署 `6571D81C`（561,664 字节）。INI 不变（`5F26A487`）。**

- **v0.4.46（2026-11-22）**：清扫改成 750ms 定时投递，不再依赖玩家输入（2.22）。
  1. 新增 `FractureSystem::StartSweepThread()`：`std::jthread` 每 750ms `AddTask` 一次
     `SweepSiblings()`；线程只 sleep + 投递，场景图/物理操作仍全部在主线程。
  2. `SKSEPlugin_Load` 里在 `RegisterEventSinks()` 之后调用；`joinable()` 检查防重复。
  3. 解决"必须先看到 `otherparts` 才被修"：引擎的晚到激活最迟 750ms 被清掉。
  **编译部署 `44AC5976`（565,248 字节）。INI 不变（`5F26A487`）。**

- **v0.4.47（2026-11-22）**：修"未更新"误判刷屏 + 清扫提到 500ms（2.22）。
  1. 实测：引擎 3 分钟内把 `otherparts` 激活成动态 4 次，每次都被清扫在 ~16ms 内钉回；
     但每次被激活它会瞬间挪到一两千单位外 → "先看到才复原"其实是"瞬移只在你看的时候可见"。
  2. `HasStaleChildWorld()` 改为精确比较 `child->world == parent->world * child->local`（容差 0.5），
     不再对"网格 local 带补偿偏移"的正常结构误报（以前每 500~750ms 刷一条警告）。
  3. 定时投递 750ms → 500ms。
  **编译部署 `4334EC17`（565,248 字节）。INI 不变（`5F26A487`）。**

- **v0.4.48（2026-11-22）**：修"靠近才复原"—— 钉回判定从"当前是动态"改成"节点已偏离模板"（2.22）。
  1. 实测原因：引擎激活 → 节点被挪坏 → 引擎在远处把刚体改回 FIXED → 旧条件（动态）不再成立 → 不修；
     玩家靠近 → 引擎再次激活 → 才修。
  2. 新增 `IsSiblingDisplaced()`（local 平移 >1 或旋转逐元素 >0.02）；
     条件改为 `HasTriMeshShape && current != 4 && (动态 || 偏离)`。
  3. KEYFRAMED(4) 一律跳过（动画驱动），凸包类动态装饰仍然不碰。
  **编译部署 `A8567B44`（565,248 字节）。INI 不变（`5F26A487`）。**

- **v0.4.49（2026-11-22）**：修"必须靠近才复原"的真正原因（2.22）。
  1. 日志证明：读档后该引用不是被 `3D附着` 接管，而是 25 秒后由 **`附近扫描`** 接管。
     而 `SweepNearPlayer()` 在 `Pump` 里、`Pump` 是输入驱动的 → **走动才会被发现**。
  2. v0.4.46 的定时任务只调 `SweepSiblings()`（只遍历已接管单元），对"还没发现"的引用无效。
  3. 改为定时任务跑**完整 `Pump()`**；`Pump` 自带 200ms 节流。
     效果：读档后无需任何输入，2 秒内附近引用全部接管并修复。
  **编译部署 `66D7A89A`（565,248 字节）。INI 不变（`5F26A487`）。**

- **v0.4.50（2026-11-22）**：`tfc` 测试定案 —— 附近扫描只覆盖玩家周围 4000 单位（2.22）。
  1. 用户实验：**只让摄像机靠近**（玩家不动）→ 不复原；**玩家本人**靠近 → 复原。
     说明触发条件是"玩家位置进入 `fSweepRadius`"，而 `ForEachReferenceInRange` 用的是玩家坐标。
  2. 旧逻辑里读档时塔离玩家 >4000 → 引用未被接管 → `SweepSiblings()` 无从下手。
  3. 新增 `_fullScanPending`（`ResetAllState` 置 true）：读档后第一次扫描改用
     `cell->ForEachReference` **全量枚举整个 cell**，之后再回到半径扫描。
  **编译部署 `3C1E2EC1`（566,272 字节）。INI 不变（`5F26A487`）。**

- **v0.4.51（2026-11-22）**：`fSweepRadius=40000` 也无效的真正原因 —— 跨 cell 覆盖为 0（2.22）。
  1. `ForEachReferenceInRange` / `cell->ForEachReference` 都只枚举"玩家所在的那一个 cell"；
     Whiterun 外景是分格 cell，相邻 cell 的塔肉眼可见但枚举不到 → 只能等玩家走进去。
  2. 改为遍历 `RE::TES::GetSingleton()->gridCells`（`GridCellArray`，length = uGridsToLoad）
     的**全部已加载 cell**；室内直接扫当前 cell。
  3. 扫描频率不变（2 秒一次），已接管引用走 hash 快速返回。
  **编译部署 `AFB51A67`（566,272 字节）。INI 无关（`fSweepRadius` 只影响 fallback）。**

-
- **脚本 v3.25（2026-11-24）**：导出"特效发射点" `emit_points`（见第 8 节）。
  1. 新增面板键：`导出特效发射点` / `手动发射点顶点组`（默认 `fx_emit`）/ `自动发射点数量`（默认 3）。
  2. `_emit_points_for_piece()`：有顶点组就用**手动**顶点（权重 → `w`），否则**自动**采点。
  3. `_emit_points_from_tris()`（纯数学）：法线主轴分桶 → 名额按面积分配（大面保底）→
     桶内最远点采样 → 朝外加权 → 按面尺寸给 `s`；种子确定性。
  4. `_collect_site_fragments` 收集、`_build_site_json` 写出（空列表不写），导出后有汇总日志。
  5. 新增离线单测 `tools\test_emit_points.py`（`ALL OK`）；`py_compile` + AST 检查通过。
  **脚本 `16FC6350`（116,482 字节）已同步 addons，重启 Blender 生效。插件本次未改。**

-
- **v0.4.52（2026-11-24）**：碎块表面发射点 `emit_points` 的运行时实现（2.23）。
  1. `FractureGraph`：`EmitPoint{position,weight,scale}`、`FragmentInfo::emitPoints`、
     `VfxSpec::points`；`ReadEmitPoints()` 兼容 `{p,w,s}` 与 `[x,y,z]` 两种写法（老 JSON 无此键 → 空）。
  2. `Vfx.h/.cpp`：`SpawnVfx(..., float a_scaleMul = 1.0f)`，`finalScale = spec.scale × a_scaleMul`；
     三处用 scale 的地方统一走 `finalScale`（ARTO 判定 / 临时特效 / AttachEffect）。
  3. `FractureSystem::Break`：新增 `spawnEmitVfx` lambda —— 无 emit_points 走旧单点；
     有则按朝向过滤、确定性打乱取 N 个（`points` 没写时用全部点）、逐点 `node->world * p` + 点级 scale；
     impact 与 attach 两条路径都接上了（连锁块用**自己那份** emit_points）。
  4. `LoadNifGraph` 加载时打印每个单元的 emit_points 统计。
  **编译部署 `C5BA6000`（576,000 字节）。INI 不变（`5F26A487`）；旧 JSON 行为完全不变。**
- **脚本 v3.26（2026-11-24）**：VFX 规则支持 `@N` 后缀指定发射点数
  （`"fx\\dust.nif@3 & fx\\spark.nif"`），不带就用全部点。
  **脚本 `CDA18795`（117,317 字节）已同步 addons，重启 Blender 生效。**

- **v0.4.53（2026-11-24）**：VFX 默认使用碎块**全部** `emit_points`（自动适配点数）。
  1. `spawnEmitVfx`：`points == 0`（JSON 没写）时 `wantedCount = usable.size()`，
     导 4 个点就生成 4 个、手动标 5 个就 5 个；只有写了 `"points": N` 才限制成 N。
  2. `FractureGraph.h` 注释、`LoadNifGraph` 统计日志同步改口径。
  **编译部署 `27E34799`（576,000 字节）。INI 不变。**
- **脚本 v3.27（2026-11-24）**：面板提示文案改为"不带 @N 时用全部点"。
  **脚本 `9DE97673`（117,353 字节）已同步 addons。**

- **v0.4.54（2026-11-24）**：emit_points 路径跳过 ARTO。
  1. 测得的问题：`ApplyArtObject` 只把特效挂在 target 节点，**忽略世界坐标**；
     ARTO 分支条件是 `follow && |finalScale-1|<0.01`，而**手动点的 `s` 恰好是 1.0** →
     手动点会走 ARTO → 特效错位到碎块原点。
  2. `SpawnVfx(..., a_forceManual)` 新参数；`spawnEmitVfx` 传 `true`，强制手挂 + 精确坐标。
  3. 同时实测确认：`world = 碎块 world + local` 与日志逐位吻合，21 个点离网格表面最大 0.0046，
     所以"看着不在顶点"是 smoke 上升 + `scale=2.0` 的观感问题，不是坐标错误。
  **编译部署 `A6238765`（576,000 字节）。INI 不变。**

- **脚本 v3.28（2026-11-24）**：手动发射点也能指定 `s`。
  1. 新增面板键 `手动点缩放 s`（默认 -1）：-1 = 按标记点所在最大面自动算（同自动采点公式）；
     >0 = 所有手动点用这个固定值；新增 `_face_scale_at_vertex()`。
  2. **脚本 `B929A4CB`（118,819 字节）已同步 addons，重启 Blender 生效。插件未改。**

- **脚本 v3.29（2026-11-24）**：按碎块单独设置发射点数量与 `s`。
  1. 新面板框「特效发射点（按碎块）」：`这块的发射点数量`（-1=全局）、`这块的缩放 s`（-1=自动按面）
     + 三个操作符 `mod.assign_emit` / `mod.clear_emit` / `mod.load_emit`。
  2. 选中碎块后在面板下方**逐个列出当前值**（`Cube_f_03：数量=5  s=1.50`；没设过显示 `全局(3) / 自动(按面)`）。
  3. 自定义属性 `fracture_emit_count` / `fracture_emit_scale` 写进 JSON 导出流程：
     `_emit_points_for_piece` 里优先级 = 碎块 > 全局 > 按面自动。
  4. **脚本 `DC868F32`（125,569 字节）已同步 addons，重启 Blender 生效。插件未改。**

- **v0.4.55（2026-11-24）**：emit_points 朝向筛选用"碎块几何中心"（原来用节点原点）。
  1. 实测：`Cube_f_01` 的 `local=(51,99,0)`、`cleanLocalC=(0,96.8,0)` —— 几何中心离节点原点约 97 单位；
     用原点算 `normalize(p)` 会选到**背面**的点，特效看起来"从内部/背后冒"，位置本身没算错。
  2. 新增 `FractureSite::PieceGeometryLocalCenter()`（优先 `cleanBoundLocalCenter`）；
     `spawnEmitVfx` 增加 `a_localCenter` 参数，朝向判断改成 `normalize(p - center) · outward > 0.1`。
  3. 日志补 `离几何中心 N.N`。
  **编译部署 `274C1ACB`（576,000 字节）。INI 不变。**

- **v0.4.56（2026-11-24）**：`max_hop` 语义 + 特效位置诊断（2.23）。
  1. `max_hop` 改为"一次命中最多释放几块（含被打中的那块）"：`chainBudget = maxHop-1`，
     另加 `unlimited=(maxHop==0)`；主链与悬空检测两处口径一致。`max_hop=1` → 完全无连锁。
     旧 JSON 的 `max_hop=3` 会从"3 块连锁"变成"2 块"，想要旧效果写 4。
  2. `AttachEffect` 新增 debug 日志：特效 `boundC 相对生成点` + 子节点 `local`/`boundR`。
  **编译部署 `B4E7D876`（577,536 字节）；脚本 v3.30（`E8F8789F`）同步改标签。**

- **脚本 v3.31（2026-11-24）**：删掉多余的全局设置，全部按碎块。
  1. 移除面板键 `自动发射点数量`（`emit_points_count`）和 `手动点缩放 s`（`emit_manual_scale`）。
  2. 采点逻辑改为：数量 = 碎块 `fracture_emit_count`（>=0）否则常量 `DEFAULT_EMIT_COUNT = 3`；
     `s` = 碎块 `fracture_emit_scale`（>0）否则按面自动算。
  3. 面板文案同步（"数量 -1 = 默认 3 个"、"数量=默认(3)"）；`tools/test_emit_points.py`
     改为用 `utf-8-sig` 读源码（容忍 BOM）。
  **脚本 `71A8D66D`（125,490 字节）已同步 addons，重启 Blender 生效。插件未改。**

- **脚本 v3.32（2026-11-24）**：手动顶点组为什么没生效 —— 加诊断 + 跨对象查找。
  1. 顶点组可能建在**碎块对象**上，也可能在**它的网格子物体**上；现在两个都找，
     名字**大小写不敏感、忽略首尾空格**；找到后用它自己的矩阵重算到碎块节点的变换。
  2. 三条明确日志（导出 JSON 时打印）：
     - `在 'Cube_f_02_Mesh' 上没找到顶点组 'fx_emit'（该对象上的组：['Group']）` → 名字/对象不对；
     - `顶点组 'fx_emit' 存在但 0 个顶点有权重（编辑模式选中顶点 → Vertex Groups → Assign）`
       → 只建了组没 Assign，或权重被设成 0；
     - `手动 3 个（顶点组 'fx_emit'，网格 'Cube_f_02_Mesh'）` → 手动生效。
  3. 顺手修了自己写的一处 C++ 语法（`++weighted`）。
  **脚本 `2F38E51C`（127,393 字节）已同步 addons，重启 Blender 生效。插件未改。**

- **脚本 v3.33（2026-11-24）**：自动采点新增**顶点模式**（默认），解决"自动点看起来不在顶点"。
  1. 对照实验（`Desktop\新建文件夹 (3)\全为自动点.json` / `全为手动点.json`，同一块、23 个点）：
     **两份点位都在网格表面上（最大偏差 0.01）**，差别只是**位置来源** ——
     手动/顶点模式落在**顶点**，面模式落在**面内部**。用户按"从顶点发出"的预期看，面内部的点就显得"不准"。
  2. 新增面板键 `自动采样方式`：`顶点（从棱角冒）`（默认）/ `面（面内部位）`。
  3. 顶点模式：候选 = 网格顶点（按坐标去重），权重 = `1 + 相邻面面积/最大面积`，
     用同一套最远点采样选 N 个；`s` 按该顶点相邻最大面尺寸算。
  4. 抽出 `_pick_spread_points()` 供面模式与顶点模式共用；新增 `_emit_points_from_vertices()`；
     `tools/test_emit_points.py` 的抽取列表同步（ALL OK）。
  **脚本 `DEE81D48`（130,984 字节）已同步 addons，重启 Blender 生效。插件未改。**

- **脚本 v3.34（2026-11-24）**：采样方式改为按碎块 + 选中碎块时面板自动同步。
  1. 新自定义属性 `fracture_emit_mode`（`VERTEX`/`FACE`，没有 = 跟随全局）；
     面板「特效发射点（按碎块）」新增 `这块的采样方式`（默认/顶点/面），
     `应用给选中碎块` 会一起写，`清除` 会一起删。
  2. 取值链：`碎块 fracture_emit_mode` > 全局 `默认自动采样方式`（原来的下拉框改名为"默认"）。
  3. **选中碎块自动填面板**：用 `bpy.msgbus.subscribe_rna(key=(LayerObjects,"active"))` 监听活动对象变化，
     自动把 `数量/s/采样方式` 填成该碎块的值（带递归保护；`unregister` 里 `clear_by_owner`）。
  4. 面板列表显示：`Cube_f_03：数量=5  s=1.50  采样=顶点`（没设过显示 `默认(VERTEX)`）。
  **脚本 `92A929AB`（134,464 字节）已同步 addons，重启 Blender 生效。插件未改。**

- **脚本 v3.35（2026-11-24）**：修"改一块的采样方式，别的块也变成顶点"。
  1. 原因一：v3.34 的 `msgbus` 同步**不可靠**（部分情况不触发），面板里的值一直是"上一次设过的"，
     看起来就像"所有块都变成了顶点"。
     → 改用 `bpy.app.handlers.depsgraph_update_post`，并且**只在"活动对象换了"时才同步**
     （`_SYNC["name"]` 记录上次同步的对象），不会覆盖用户正在改的值；`unregister` 里移除 handler。
  2. 原因二：显示分不清"本块设置"和"跟随全局" —— 全局默认本来就是 `VERTEX`，
     所以"没设过"也显示成"顶点"。
     → 现在明确写成 `顶点(本块)` / `面(本块)` / `默认(全局=VERTEX)`。
  3. **防止误改整组**：面板显示「面板当前对应：<碎块名>」和
     「「应用给选中碎块」会写入 N 个：a, b, c…」；新增 `只应用给当前活动碎块` 按钮
     （`mod.assign_emit` 的 `active_only=True`）。
  **脚本 `92F0E758`（136,398 字节）已同步 addons，重启 Blender 生效。插件未改。**

- **脚本 v3.36（2026-11-24）**：针对"导出的 NIF 节点没有名字"加防护 + 自检。
  1. 导出前：把 `bpy.data.objects` 里**名字为空**的对象临时命名为 `Unnamed_Node_NN`，
     并 `report` 警告（空名字 = NIF 里出现无节点名的 block，插件按 `_i`/`_f` 后缀就找不到它）。
  2. 导出后（`_postprocess_export` 末尾）：用 pyNifly 重新数一遍并打印
     `节点名检查：N 个节点，空名字 M 个；_i=[...]，_f=[...]`；有空的会额外警告。
  3. 排查记录（2026-11-24 03:27 的导出）：`Test Objects.nif` 18 个节点**全部有名字**，
     游戏日志也正常（`可破坏单元 'Cube'：… 碎块组 'Cube_f'（7 块…）`），
     所以"没名字"要么是另一次导出 / 另存的文件，要么是 NifSkope 里看的是别的 block。
  **脚本 `6BBE63E9`（137,961 字节）已同步 addons。插件未改。**

- **2026-11-24 03:35 的 "NifSkope 里看不到节点名" 排查结论**：
  - `C:\Users\Chipachipy\Desktop\Destruction.nif`（18 节点）**名字全在**：
    `DestructionRoot / Cube_f / Cube_f_01…07 / Cube_i / *_Mesh`，
    `tools\list_nif_names.py` 与 pyNifly 都读得到，游戏日志也正常
    （`可破坏单元 'Cube'：… 碎块组 'Cube_f'（7 块…）`）。
  - 文件头 39–76 字节与**一直在用的老石墙 NIF**（`stonewallendl01ivy.nif`，同样 pyNifly 导出）
    完全同构：`userVersion=12`、`numBlocks` 后面跟 `64 00 00 00`、"Created with pyNifly" 串。
    → **不是最近脚本改动引入的**，也不是导出丢名字。
  - 结论：NifSkope 读 libnifly 写的字符串表时没解析出来（块列表能显示类型、名字显示为空）。
    不影响游戏/插件（他们用名字是按后缀匹配，日志已证明能匹配）。
  - 需要看清名字时的两个办法：① `tools\list_nif_names.py <nif>`；
    ② 在 NifSkope 里 `File → Save As` 另存一次（它会用 NifSkope 自己的格式重写表头，名字就出来了）。

- **v0.4.57（2026-11-24）**：修"设 3 个点只冒 1~2 个"——朝向筛选不再丢点。
  1. 原因：`spawnEmitVfx` 只保留 `dot>0.1` 的点，且**只有全被筛掉才回退**，
     3 个点里 1~2 个在背面时数量就少了。
  2. 改为**按朝向排序后取前 N 个**（不丢弃），只对被选中的 N 个做确定性打乱；
     新增日志 `导出 X 点，朝外 Y 点，本次生成 Z 点`。
  **编译部署 `B1BEA16E`（584,192 字节）。INI 不变。**

- **脚本 v3.37（2026-11-24）**：修"数量设 0 被当成默认 3"，并让 0 表示"这块不导出 emit_points"。
  1. 根因：到处写 `_prop(obj, "fracture_emit_count", -1) or -1` —— **0 是 falsy**，会被吃成 -1（= 默认 3）。
     新增 `_prop_num()`（只有"没有这个属性"才用默认值），替换了 4 处读取 + 面板显示。
  2. `_emit_points_for_piece()` 在读取后**先判断 `piece_count == 0`**：
     直接 `return [], ""`（图省事的手动顶点组也不导出），并打印
     `特效发射点 'X'：数量=0，这块不导出 emit_points（特效会用旧单点）`。
  3. JSON 侧不需要改：`_build_site_json` 里 `if f.get("emit_points")` 本来就不会写空数组。
  4. 面板显示：`数量=0(不导出)`；提示行补 `0 = 不导出这类点`。
  5. 用假对象做了 4 组单测：`0→0 / 5→5 / 缺省→-1 / None→-1` 全部 OK。
  **脚本 `EE11BF20`（139,027 字节）已同步 addons，重启 Blender 生效。插件未改。**

---

## 13. 测试资产（2026-11-22 现状）

```text
A:\Skyrim Creation Kit Mods\mods\Test Objects\meshes\architecture\farmhouse\stonewall\
    stonewallendl01ivy.nif    264,414 B  墙：StoneWall_i + StoneWall_f_01..33（33 块，f_34 已删）
    stonewallendl01ivy.json    25,072 B  33 块、max_hop=3、没有 launch 值（2026-11-22 08:20）；
                                           f_01 有 "motion_system": 5（FIXED，锁定）；
                                           每块配的是
                                             impact_vfx = effects\fireballexp01.nif（lifetime -1.0）
                                             attach_vfx = []（已清空）
A:\Skyrim Creation Kit Mods\mods\Test Objects\meshes\effects\
    smoke.nif                  2,824 B  只有 NiParticleSystem（无三角几何体），pyNifly 手搓的；
                                         没有 NiControllerManager/Sequence
    fireballexp01.nif         28,912 B  原版风格效果：BSTriShape + 粒子 + NiControllerManager
                                         （序列 'SpecialIdle_AreaEffect' 0~2s）；做对照测试用它
A:\Skyrim Creation Kit Mods\mods\Test Objects\textures\effects\
    smoke.dds                 53,876 B  smoke.nif 引用的就是 textures\effects\Smoke.dds（大小写不同但能解析）
A:\Skyrim Creation Kit Mods\mods\Test Objects\meshes\Test Objects\
    Test Objects.nif                   荒野测试物体：Cube_i + Cube_f_01..08
    Test Objects.json                  里面 site 写的是 "StoneWall"，对不上 → 没有关系图
```

NIF 事实（`tools/dump_bodies.py` / `tools/piece_hull_dump.py` 可复现，2026-11-22 08:21 版）：

- `StoneWall_i`：`bhkMoppBvTreeShape`（三角网），motionSystem=5(FIXED)；
- `StoneWall_f_01`：`bhkConvexVerticesShape`，**motionSystem=5(FIXED)、quality=1(FIXED)**（用户设成静态）；
- `StoneWall_f_02..33`：`bhkConvexVerticesShape`（凸包，每块顶点 26~266），motionSystem=1(DYNAMIC)，
  **quality=4(MOVING)**，layer=1，filter flags=129；
- 凸包半高（游戏单位）：z 半高 5.6~51.3，最小的是 f_13 (15.7, 11.2, 5.6)、f_05 (20.5, 15.4, 8.9)，
  最大的 f_04 (26.2, 31.5, 51.3)；贴地那排（f_02/f_04/f_05/f_07/f_10/f_13/f_15/f_22/f_32/f_33）
  的凸包底面仍然全部对齐墙底（局部 z=0）。
- 墙底比地形面低 18~27 游戏单位（1F215：-158.8 vs -140.8；1F217：-168.0 vs -140.7）——
  贴地碎块一出生就有一截在地形里，见 2.2 / 4.7（这正是 `LiftAboveGround` 会抬 26.8 的原因）。

日志里会显示 `A:\Skyrim Special Edition Creation Kit\Data\...` 的路径，那是 MO2 的 USVFS 视图，
**改资产要改上面 mod 里的那份**。

> **测 impact lifetime（v0.4.21）**：把 `stonewallendl01ivy.json` 里 33 处的
> `impact_vfx[].lifetime` 从 `-1.0` 改成比如 `10.0`（或用 Blender 面板“impact 持续时间”=10
> 重新导出），再进游戏。改完不用重编插件，但 JSON 是 `LoadNifGraph` 带缓存的，
> **换档/重进游戏**才会重新读。日志里看 `本次停止发射 10.00s` 和 `到寿命 10.00s`。
>
> 想测 attach 的“5 秒后停发射”，同理改 `attach_vfx[].lifetime`（现在 JSON 里是空数组，
> 需要先把 `effects\smoke.nif` 加回 `attach_vfx`）。
>
> 当前 JSON 是 Blender **v3.17** 导出的：f_01 有 `"motion_system": 5`，且它的
> `neighbors/supported_by/supports` 都是空数组。要改锁定块，用 Blender v3.17 改 Motion System
> 后重新导出 NIF + JSON。

# 截图
<img width="480" height="270" alt="2026-12-17 18-34-23" src="https://github.com/user-attachments/assets/87eb763a-443a-4ada-aa1d-24bd5a805ce1" />
可指定模型的顶点作为特效发射位置

<img width="480" height="270" alt="ezgif com-optimize" src="https://github.com/user-attachments/assets/efb1438e-1f26-4f99-a9c6-7d8336ea0961" />
<img width="480" height="270" alt="2026-12-1718-32-37-ezgif com-optimize" src="https://github.com/user-attachments/assets/89291111-ba44-428d-b45a-693053be19b0" />
<img width="480" height="270" alt="2026-12-1718-40-13-ezgif com-optimize" src="https://github.com/user-attachments/assets/f2e3c088-186c-4b33-b21c-8854dd1384b4" />




# FractureFramework — 上古卷轴 5 运行时物理破坏框架

> 让一份 NIF 里"完整模型 + 碎块模型"在游戏里真正活起来：平时是一整块墙/门/柱，
> 被砍、被射、被炸、被龙吼吹到之后，按**真实的物理**碎成一地，可以再被打飞、被推动、被炸开。

一个 SKSE 插件（C++23 / [CommonLibSSE-NG](https://github.com/CharmedBaryon/CommonLibSSE)）
+ 一个 Blender 插件（建模/导出用）。不需要 Papyrus，不需要在 esp 里写任何特殊记录，
**完全靠节点命名 + 一个同名 JSON 描述碎裂关系**。

* 游戏版本：Skyrim SE/AE **1.6.1170**（`COMPATIBLE_RUNTIMES "1.6.1170.0"`）
* 依赖：SKSE64 2.2.6+、[Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444)
* 当前版本：**插件 v0.4.99 / Blender 插件 v3.45**

---

## 1. 它解决什么问题

原版 Skyrim 的"可破坏物"要么是预碎的静止模型（打一下就整体消失），
要么得靠脚本 + 一堆 esp 记录硬凑，既不能逐块飞散，也不能做"打掉下面、上面塌下来"。

FractureFramework 的做法是：

1. **一个 NIF 里放两套几何**

   | 节点 | 含义 |
   | --- | --- |
   | `<模型名>_i` | 完整模型（intact），平时显示 |
   | `<模型名>_f` | 碎块组（fracture），每个子节点 = 一块碎块，平时隐藏 |

2. **一个同名 JSON 描述"这些碎块怎么相处"**
   相邻关系、谁被谁支撑、一次命中最多碎几块、每块的弹射力度/自旋/对外力的敏感度、
   每块的特效…… 全部数据化，插件运行时读取。

3. **插件在游戏里负责状态切换**
   命中前：`_i` 显示、`_f` 隐藏且物理冻结（不会掉、不会挡路）；
   命中后：`_i` 隐藏、`_f` 显示，被打中的那块（或爆炸范围内的若干块）切成动态刚体飞出去。

---

## 2. 特性

### 命中类型全覆盖

| 来源 | 行为 |
| --- | --- |
| **近战 / 弓箭 / 直接命中的法术**（冰矛、火焰箭…） | 只挑飞**被打中的那一块**，再按支撑链连锁（受 JSON `max_hop` 限制） |
| **爆炸**（火球、符文、火焰风暴…） | 半径内**所有**可碎块一起释放，沿爆心**径向**飞散 |
| **龙吼 / 冲击法术**（不卸之力…） | 同上（范围冲击） |
| **冰风暴 / 暴风雪这类移动 AOE** | 扫过的地方逐段掀翻 |

### 每块碎块都是独立参数

* `launch`：初速度、上抬、扩散角、自旋（度/秒）
* `force`：**对外力（爆炸/龙吼）的敏感度倍率**，0 = 完全不被推动，可以到 100+
* `blast_spin`：**法术/龙吼专用自旋**，与普通弹射的自旋完全分开
* `motion_system`：4~7 的块会被当成"静态布景"，**永远不参与破坏**（门窗框、地面基座等）

### 看起来"对"的物理细节

* **脱槽（pop-out）**：碎块长期嵌在墙里，直接给速度会被邻居按回去（实测 0.7 秒只挪 0.3 单位）。
  插件会在释放瞬间沿发射方向把它**平移一小段**，先脱离重叠体积再给速度。
* **二次碰撞**：爆炸和龙吼会把已经躺在地上的碎块也推走。
* **自旋不丢**：释放时写入角速度，并在日志里读回校验。
* 连锁块可以单独开关"是否弹射 / 是否脱槽"，避免整面墙像被炸开。

### 特效

每个碎块可以配 `impact_vfx`（命中瞬间）和 `attach_vfx`（跟着碎块掉落），
**支持多条特效，每条独立指定**：

```text
effects\smokeimpact.nif@3*2.0*5.0 & effects\fxdust.nif
   ↑模型              ↑点数 ↑缩放 ↑时长(秒)
```

### 存档安全

* 不序列化任何东西、不写 `TESObjectREFR::data`、不 `MoveTo`；
* 读档/新游戏后**强制恢复成完整模型**（含 persistent ref 扫描，门/传送点也能恢复）；
* 所有工作都在主线程（不使用 `SKSE::GetTaskInterface()->AddTask`）。

---

## 3. 安装

1. 装好 SKSE64 + Address Library（对应你的游戏版本）。
2. 把 `FractureFramework.dll` 和 `FractureFramework.ini` 放到
   `Data/SKSE/Plugins/`（MO2/Vortex 里就是 mod 的 `SKSE/Plugins/`）。
3. 模型资源：`<模型名>.nif` + 同名 `<模型名>.json` 放到 `Data/Meshes/...` 的对应路径。

进游戏后日志在 `Documents/My Games/Skyrim Special Edition/SKSE/FractureFramework.log`。

---

## 4. 配置（INI 摘要）

完整键说明见 [`FractureFramework.ini`](FractureFramework.ini) 里的注释。常用的：

| 键 | 默认 | 作用 |
| --- | --- | --- |
| `bFractureOnHit` | 1 | 总开关：被命中时是否碎裂 |
| `bForceIntactOnLoad` | 1 | 读档后强制恢复完整模型 |
| `fLaunchDefaultSpeed` | 700 | JSON 没写 `launch` 时的兜底弹射速度（游戏单位/秒，70 ≈ 1 米） |
| `fLaunchMultiplier` | 1.0 | 所有弹射力度的全局倍率 |
| `fChainLaunchFactor` | 0.35 | 连锁块拿到的力度比例 |
| `bChainLaunch` | 1 | 连锁块是否也弹射（0 = 只自然掉落） |
| `bChainPopOut` | 1 | 连锁块是否也脱槽 |
| `bLaunchPopOut` / `fLaunchPopOutDistance` | 1 / 4.0 | 脱槽开关与距离（游戏单位） |
| `fMaxLaunchSpin` | 1500 | 弹射自旋上限（度/秒） |
| `fBlastSpin` | 180 | **法术/龙吼专用**自旋（度/秒），可被 JSON `blast_spin` 覆盖 |
| `fBlastBaseSpeed` / `fBlastForceScale` | 700 / 12 | 爆炸/龙吼的保底速度与力度倍率 |
| `fBlastRadiusScale` | 1.5 | 爆炸半径倍率 |
| `fMaxForceScale` | 100 | JSON `force` 的上限 |
| `fProjectileBlastSpeed` / `fProjectileBlastMinRadius` | 900 / 200 | 移动型 AOE（冰风暴）的速度与最小半径 |
| `iSupportMode` | 0 | 0 = 支撑者全没了才掉（严格）；1 = 掉一个就塌（凶） |
| `bEnableVfx` | 1 | 是否播放 JSON 里的特效 |
| `bPhysicsProbe` / `bVerboseLog` | 0 | 排查用的详细物理/日志开关 |
| `iRescanKey` | 0 | 手动强制重扫热键（DirectX 扫描码，如 F10 = `0x44`） |

---

## 5. 制作自己的可破坏模型

用本仓库附带的 Blender 插件 **Skyrim Modular Fracture Builder**（v3.45）：

1. 建模：完整模型命名 `<名字>_i`，碎块组命名 `<名字>_f`，每块碎块一个子网格；
2. 打开 Blender 侧栏 `Skyrim Mod` 标签：
   * `1. 生成完整模块 (_i)` / `2. 生成碎块模块 (_f)`
   * 「刚体参数」逐块调质量/摩擦/运动系统（**碎块的 Quality 必须是 MOVING**）
   * 「初始弹射」设置力度/自旋；「特效发射点」设置 impact/attach 特效
   * 「力的影响倍率」「法术/龙吼自旋」按块微调
   * 面编辑工具：UV 展开、选择 Cell Fracture 内部面、清除顶点色
3. `3. 导出 NIF` + `6. 只导出 JSON`；
4. 把 NIF 和 JSON 一起放进 mod 的 `Meshes/` 对应目录。

插件面板里的每个字段都有中文说明，鼠标悬停可看。

### JSON 长什么样

```json
{
  "version": 1,
  "nif": "stonewall.nif",
  "sites": [
    {
      "site": "StoneWall",
      "nif": "stonewall.nif",
      "max_hop": 2,
      "tolerance": 0.5,
      "fragments": [
        {
          "id": "StoneWall_f_01",
          "center": [123.8, 18.6, 141.7],
          "bounds": [7.8, 21.7, 48.4],
          "neighbors": ["StoneWall_f_02"],
          "supported_by": [],
          "supports": [],
          "launch": { "speed": 1000.0, "up": 0.25, "spread": 8.0, "spin": 1140.0 },
          "force": 10.0,
          "blast_spin": 300.0,
          "impact_vfx": [
            { "model": "effects\\smokeimpact.nif", "lifetime": 0.7, "scale": 1.0, "follow": false }
          ]
        }
      ]
    }
  ]
}
```

---

## 6. 编译

需要：**Visual Studio 2022/2026（MSVC）**、**CMake ≥ 3.21**、**vcpkg**（manifest 模式）。

```powershell
# 依赖：vcpkg + CommonLibSSE-NG 端口（vcpkg.json / vcpkg-configuration.json 已配好）
# 注意三元组必须是 **x64-windows-static-md**：
#   x64-windows 会把 fmt/spdlog 编译成动态库 → 发布物会多两个 DLL 依赖；
#   static-md 把 fmt/spdlog 静态链进我们的 DLL，只保留系统自带的 VC++ 运行时。
cmake -S . -B build -G "Visual Studio 18 2026" -A x64 `
  -DCMAKE_TOOLCHAIN_FILE="<你的 vcpkg>/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static-md

cmake --build build --config Release
# 产物：build/Release/FractureFramework.dll（单文件，无第三方 DLL 依赖）
```

验证依赖（可选）：

```powershell
dumpbin /dependents build/Release/FractureFramework.dll
# 只应看到 KERNEL32 / USER32 / ole32 / MSVCP140 / VCRUNTIME140 / api-ms-win-crt-* 等系统 DLL
```

如果 `vcpkg-configuration.json` 里的 overlay 路径与你的机器不同，改成你自己的
`commonlibsse-ng-ae` 端口目录即可。

---

## 7. 目录结构

```text
src/                        插件源码（C++23）
  main.cpp                  入口 / SKSE 消息
  Events.cpp                事件监听、钩子（爆炸、投射物、输入热键）
  FractureSystem.cpp        核心逻辑：命中判定、爆炸冲击、读档恢复、扫描
  Fracture.cpp              碎块单元：释放、脱槽、推挤、物理状态
  FractureGraph.cpp         JSON 关系图解析
  Json.cpp / Vfx.cpp        极简 JSON 解析 / 特效生成
  Config.cpp                INI 配置
out/blender_fracture_builder.py   Blender 插件（v3.45）
tools/                      排查用的小工具（NIF/ESM 检查、日志分析）
FractureFramework.ini       配置模板
HANDOVER.md                 开发交接与变更记录（含每次 bug 的根因分析）
```

---

## 8. 已知限制

* **不处理 Hazard / Cloak / 光束 / 持续喷射类法术**（地面危险区、斗篷、火舌、霜噬等）。
  只有"爆炸""范围投射物""直接命中"三类会被接住。
* 碎块的碰撞体必须是**凸包**；`bhkMoppBvTreeShape` 只适合静态块（会被锁定、不参与破坏）。
* 依赖节点命名约定 `<名>_i` / `<名>_f`，不符合的 NIF 不会接管。
* 目前只声明支持 **1.6.1170**；其它运行时需要重新编译并补地址。

---

## 9. 致谢

* [CommonLibSSE-NG](https://github.com/CharmedBaryon/CommonLibSSE)（CharmedBaryon）
* [SKSE64](https://skse.silverlock.org/)
* Blender 的 pyNifly / Cell Fracture 生态

# 已知的问题
1:在blender里无法根据模型材质分界来生成碎块模型

2:特效的发射方向会跟着碎块模型一起旋转

3:碎块变成动态时,常常因为相邻的碰撞模型卡住导致分离不出来,看起来违和.

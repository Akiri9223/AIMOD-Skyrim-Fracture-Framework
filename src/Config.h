#pragma once

#include "PCH.h"

namespace FractureLab
{
	// Data/SKSE/Plugins/SkyrimNativeLab.ini 里的全部可调参数。
	struct Settings
	{
		// 节点名后缀：<模型名>_i 是完整模型，<模型名>_f 是碎块组。
		std::string intactSuffix{ "_i" };
		std::string fractureSuffix{ "_f" };

		// 加载时把扫描到的节点树写进日志，排错用。
		bool logSceneGraph{ false };

		// 详细日志（debug 级别）：排错时打开。
		bool verboseLog{ true };

		// 受到攻击后是否自动复原，0 表示保持碎裂状态。
		float resetDelaySeconds{ 0.0f };

		// 是否响应 TESHit（近战/箭矢/法术命中）。
		bool fractureOnHit{ true };

		// 完整模型没有碰撞体时，仍然执行视觉切换。
		bool allowVisualOnlyFracture{ true };

		// 附近扫描的间隔（秒），0 = 关闭。作为各种加载事件的兜底。
		float sweepIntervalSeconds{ 2.0f };
		// 附近扫描半径（游戏单位）。
		float sweepRadius{ 4000.0f };

		// 实验性：碎裂时给碎块的碰撞对象打上 kActive|kSyncOnUpdate，
		// 试探引擎是否会因此把刚体变换同步到网格节点上。
		bool setSyncFlag{ false };

		// 实验性：自己把碎块刚体的位移同步到网格节点上（只同步平移）。
		bool manualSync{ false };

		// 诊断：把碎块释放前后的刚体状态写进日志（是否在 Havok 世界、quality、
		// 运动类型、刚体位置与节点位置的偏差、线速度）。
		bool physicsProbe{ true };

		// 1 = 加载时把完整模型（_i）的刚体冻结成 kFixed（默认，避免它自己掉落并拖动整份引用）。
		// 0 = 不碰 _i 的运动类型，完全按 NIF 里作者写的来（例如写成 DYNAMIC 让它自由落体）。
		// 注意：碎裂后 _i 被隐藏时仍然会冻结，否则隐藏刚体会继续下坠、把碎块所在的引用拖走。
		bool freezeIntact{ true };

		// v0.4.33：1 = 读档后（kPostLoadGame / 新游戏）把所有已接管的单元强制恢复成完整模型。
		// 0 = 只按 3D 附着事件走默认流程（通常也是完整态，但不主动兜这一层）。
		// 只是"把 _i 显示出来、_f 藏起来"，不动物理、不禁用保存。
		bool forceIntactOnLoad{ true };

		// ---- 初始弹射（碎块从静态转成动态的那一次） ----
		// 总开关。关掉就完全保持旧行为（碎块只受重力）。
		bool launchEnabled{ true };

		// ---- v0.4.62：爆炸/法术/龙吼的"外力冲击" ----
		// 引擎的 force 数值 → 碎块速度（游戏单位/秒）的换算系数。
		// Skyrim 里火球 force≈50、龙吼 force≈100+，乘这个系数后再被 kMaxLaunchSpeed 限制。
		float blastForceScale{ 12.0f };
		// v0.4.64：爆炸中心的**最低**基准速度（游戏单位/秒）。
		// 原版很多爆炸的 data.force 只有 1.0（实测火球就是 1.0），只按 force 换算会小到看不见，
		// 所以这里给一个保底速度，force 更大时取 force 换算值。
		float blastBaseSpeed{ 700.0f };
		// v0.4.94：**法术/龙吼路径专用的自旋**（度/秒），和弹射的 launchSpin 完全分开。
		// 之前 BreakBlast 里写死 90°/s（实际 36~90），JSON 的 spin 和 fMaxLaunchSpin 都不生效。
		// 0 = 不转；建议 120~360。
		float blastSpin{ 180.0f };
		// v0.4.95：每块 JSON "force" 的上限（原来硬编码 20）。
		// 想用 30/50 这种更猛的倍率就把它调大；实际速度仍受 kMaxBlastSpeed(12000) 限制。
		float maxForceScale{ 100.0f };
		// v0.4.97：**连锁/悬空释放的碎块**（不是被打中的那一块）的两个独立开关。
		// 1 = 保持现在行为；0 = 连锁块只自然掉落（不弹射 / 不脱槽），看起来更自然。
		bool chainLaunch{ true };
		bool chainPopOut{ true };
		// 爆炸半径倍率：1.0 = 只用爆炸自己的 radius；
		// >1 = 更远的墙也会被震碎（"炸在墙右边，墙也会碎"）。
		float blastRadiusScale{ 1.5f };
		// 1 = 已经分离的动态碎块也会被冲击推走（真的像被炸开）。
		bool blastPushDebris{ true };
		// v0.4.70：移动型 AOE（冰风暴这类"投射物带范围伤害"）的力度与范围倍率。
		float projectileBlastSpeed{ 900.0f };
		float projectileBlastRadiusScale{ 1.0f };
		// v0.4.73：范围法术的最小生效半径（冰风暴效果只写 15 单位，不放大等于没有）。
		float projectileBlastMinRadius{ 200.0f };
		// 全局力度倍率：JSON 里每块的力度会先乘这个值，方便整体调强/调弱。
		float launchMultiplier{ 1.0f };
		// JSON 里没写 launch 时用的兜底力度（游戏单位/秒，0 = 不弹射）。
		float launchDefaultSpeed{ 0.0f };
		// v0.4.86：JSON 每块的 spin（度/秒）上限。原来硬编码 720，用户设 1140 会被截断。
		float maxLaunchSpin{ 1500.0f };
		// v0.4.88：手动强制重扫的按键（DirectX 扫描码；0 = 关闭）。F10 = 0x44，F11 = 0x57。
		int rescanKey{ 0 };
		// v0.4.93：释放瞬间沿发射方向"脱槽"平移，避开和邻居碎块/静态墙的重叠体积。
		// 实测：穿插的碎块变成动态后会被解穿透按回去，速度/自旋 0.1 秒内被吃光（位移只有 0.3 单位）。
		bool  launchPopOut{ true };
		float launchPopOutDistance{ 4.0f };   // 游戏单位，70 ≈ 1 米
		// 方向来源：0=自动（武器挥动 → 命中点 → 瞄准），1=只用武器挥动，2=只用命中点，3=只用瞄准。
		int launchDirectionMode{ 0 };
		// 自动/挥动模式里，采样到的挥动方向最多算多久以内有效（秒）。
		float swingMaxAgeSeconds{ 0.4f };
		// 挥动速度低于这个值（游戏单位/秒）就当没在挥，退回其它方向来源。
		float swingMinSpeed{ 25.0f };
		// 连锁/悬空释放的碎块（不是被直接命中的那块）拿到的力度比例。
		// 1 = 和被击中那块一样猛；0 = 完全不给弹射，只往下掉。
		float chainLaunchFactor{ 0.35f };
		// 1 = 忽略 JSON 里每块的力度，全部用 fLaunchDefaultSpeed（JSON 的 up/spread/spin 仍然生效）。
		// 调参时用：先把整体力度试舒服，再写回 JSON。
		bool overrideLaunchSpeed{ false };
		// 命中面的表面法线在发射方向里的权重（0 = 只用攻击方向，1 = 只用表面法线）。
		// 打墙时法线朝外，碎块才会真的从墙里弹出来，而不是被推向墙体内部。
		float launchNormalBias{ 0.55f };
		// 挥动方向取"最近 N 秒内"的位移（而不是相邻两帧），避免方向抖成随机值。
		float swingWindowSeconds{ 0.25f };

		// 一次命中释放的半径（游戏单位）。0 = 只释放离瞄准射线最近的那一块；
		// >0 = 释放射线周围这个半径内的所有碎块（范围攻击手感）。
		float releaseRadius{ 0.0f };

		// 是否播放 JSON 里配置的 impact / attach 特效。
		bool enableVfx{ true };

		// 特效路线：false = 插件把 NIF 手工挂到碎块/cell3D（默认，唯一实测能渲染的路）；
		// true = 引擎原生临时特效 BSTempEffectParticle::Spawn（实验性：本项目在 1.6.1170 上
		//        早期试过"返回非空但不渲染"，见 README 4.1；默认关闭，只用于对照/以后复测）。
		bool vfxUseTempEffect{ false };

		// attach 特效生成点从碎块包围球表面再往外挪多少（游戏单位）。
		// 0 仍然保留基础偏移 min(半径×0.6, 32)，**不是**"回到中心"；要完全无偏移见 vfxSpawnAtCenter。
		float vfxSpawnMargin{ 8.0f };

		// v0.4.22：1 = 特效直接生成在碎块中心（worldBound.center），完全不做朝外偏移。
		// 0 = 旧行为：中心 + min(半径×0.6, 32) + fVfxSpawnMargin；impact 命中块再沿法线外移 max(12, margin*2)。
		// 注意：碎块中心在石头内部，这个开关打开后特效很可能被石头挡住看不见。
		bool vfxSpawnAtCenter{ false };

		// 特效回收前的淡出时长（秒）。0 = 直接消失（旧行为）。
		// v0.4.20 起只用于：网格（BSTriShape 等）的 alpha 淡出、以及自然消散超时的兜底淡出。
		float vfxFadeSeconds{ 0.5f };

		// 到寿命后的收尾方式：1 = 只停发射器，让已经存在的粒子按自己的 lifespan 自然死亡完
		// 再回收（v0.4.20 默认；总时长会超过 JSON lifetime，但过渡最自然）。
		// 0 = 旧的"整体淡出"：按比例压粒子颜色/尺寸/渲染粒子数 + 网格 alpha。
		bool vfxNaturalDrain{ true };

		// 自然消散的时长上限（秒，从"停止发射"算起）。超过它还有粒子活着
		// （NIF 没配 AgeDeath 之类），就退回 fVfxFadeSeconds 的淡出收尾，避免粒子永远挂着。
		float vfxDrainMaxSeconds{ 8.0f };

		// 淡出是否由"挂在节点控制器链上的每帧 tick"驱动（推荐，默认 1）。
		// 0 = 不挂 tick 控制器，到寿命直接回收（旧行为，作为安全开关）。
		bool vfxTickFade{ true };

		// 诊断：第一次命中时在三个位置各生成一次特效，用来判断哪种调用方式可见。
		bool vfxSelfTest{ false };

		// 支撑判定模式：0 = 支撑者全部释放才掉；1 = 任一支撑者释放就掉（塌得凶）
		int supportMode{ 0 };

		// v0.4.35（原 kStuckPieceOverrideDistance）：命中闸门的"按打墙处理"距离。
		// 当最近的一块是**锁定块 / 已分离块**时，如果接触点 64 游戏单位内还有
		// "Attached 且未锁定"的块，就当成在打墙（继续碎裂），而不是判定为
		// "打中固定/已分离块"直接返回。
		// 单位：游戏单位（≈70 × Havok）。0 = 只在接触点已经落在可碎块的包围球内时才放行。
		// 大型建筑（比如整栋房子只有右侧两块可碎）调小到 32 可以避免"砍左边、右边掉"。
		float stuckPieceOverrideDistance{ 64.0f };

		[[nodiscard]] static Settings& Get();
		void                        Load();
		[[nodiscard]] std::filesystem::path ResolvePath() const;

	private:
		void ParseLine(std::string_view a_section, std::string_view a_key, std::string_view a_value);
	};

}

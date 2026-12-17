#pragma once

#include "Fracture.h"
#include "PCH.h"

#include <array>


namespace FractureLab
{
	// v0.4.96：锁定同步用（定义在 FractureGraph.h，这里只需要前置声明）。
	struct SiteGraph;

	// 每个引用（TESObjectREFR）在场景里的一份可破坏状态。
	// 引用加载 3D 时建立，3D 卸载时销毁。
	// v0.4.62：一次"外力冲击"（爆炸 / 龙吼 / 冲击法术）的几何与强度。
	// 用它代替"单点射线"的破坏判定：范围内的每个单元都会碎，碎块沿**径向**飞出去。
	struct BlastInfo
	{
		RE::NiPoint3 center{};   // 爆心（世界坐标，游戏单位）
		float        radius{ 0.0f };   // 生效半径（已经乘过 fBlastRadiusScale）
		float        speed{ 0.0f };    // 爆心的基准速度（游戏单位/秒，已经乘过 fBlastForceScale）
		const char*  cause{ "爆炸冲击" };
		// v0.4.70：可选的"推进方向"（移动型 AOE，比如冰风暴往前吹）。
		// directionWeight=0 → 纯径向；>0 → 径向与这个方向按权重混合。
		RE::NiPoint3 direction{};
		float        directionWeight{ 0.0f };
	};

	class FractureSystem
	{
	public:
		static FractureSystem& GetSingleton();

		// 3D 已就绪：扫描 _i/_f 配对并把碎块隐藏起来。
		// a_source 只用于日志（事件来源）。
		bool OnReferenceLoaded(RE::TESObjectREFR* a_ref, std::string_view a_source);

		// TESCellAttachDetachEvent：引用的 3D 挂上/摘下世界。
		void OnReference3DAttached(RE::TESObjectREFR* a_ref);

		// v0.4.31（存档安全）：读档前 / 新游戏时把**全部运行时状态**丢掉。
		// 这不是"冻结碎块"，只是放弃本会话的缓存：没有序列化、没有持久化，
		// 新世界加载后由 3D 附着事件重新 Discover。
		// 必须这么做，因为 Entry 里的 NiPointer 会把旧世界的 3D 子树（含 Havok 刚体）
		// 一直留在内存里，而旧引用指针在新世界加载后可能已经失效。
		void ResetAllState(const char* a_reason);

		// v0.4.59：读档/新游戏**完成**后的统一处理（主线程同步执行，不排任何任务）：
		//   1. 解除读档挂起；2. 立刻全量扫一遍已加载 cell（发现所有引用 → 每个都
		//   ApplyTemplateLocals + ShowIntact，也就是"恢复到未被破坏的样子"）；
		//   3. 再对已接管的单元强制恢复完整模型。
		// 为什么必须在读档时做：v0.4.58 删掉后台线程后，发现引用变成输入驱动，
		// 于是"第一次打墙"才触发发现 → 会看到"碎块先变完整模型、再掉下来"的闪变。
		void OnLoadFinished(const char* a_reason);

		// v0.4.33：把所有已接管的单元强制恢复成"完整模型"（_i 显示、_f 隐藏）。
		// 由 kPostLoadGame / kNewGame 调用；受 bForceIntactOnLoad 控制。
		// 只改可见性 + 运动类型（kFixed），不动物理世界、不写存档。
		// v0.4.58：同时解除"读档期间挂起"（ResetAllState 里挂起，这里恢复）。
		void ForceAllIntact(const char* a_reason);

		// v0.4.88：手动强制重扫（热键 iRescanKey 触发）：补扫 persistent cell + 恢复完整模型。
		void RescanNow(const char* a_reason);

		// v0.4.88：手动强制重扫（热键 iRescanKey 触发）：补扫 persistent cell + 把已接管的单元强制恢复成完整模型。

		// v0.4.45：周期清扫（默认 2 秒一次，跟输入事件的密度走）。
		// 只做"兄弟节点体检"：包围球/子树 world + 三角网刚体钉回，**不碰 _i/_f 可见性**。
		// 替代 v0.4.39 那两次无差别的"读档后补做"（它会把你刚打碎的墙又复原）。
		void SweepSiblings();

		// v0.4.58：不再起后台线程（AddTask 实测会跑到 job 线程上，见 .cpp 里的崩溃分析）。
		// 这个函数保留只是为了 main.cpp 的调用点，现在只打一行日志。



		void StartSweepThread();

		// 引用卸载：按 FormID 丢弃记录（不解引用指针，避免悬空）。
		void OnReferenceUnloaded(RE::FormID a_formID);

		// 运行时生成的"爆炸引用"（火球、冰风暴、龙吼冲击波……）。
		// 只有带冲击力（BGSExplosion::data.force > 0）的爆炸才触发破坏，
		// 冲击点就是爆点本身，因此完全不依赖准星。这是"读游戏自己的力系统"的入口。
		void OnExplosionRef(RE::TESObjectREFR* a_ref);

		// 记下"施法瞬间的瞄准方向"。投射物法术飞到一半时准星可能早就移开了，
		// 命中定位要用施法那一刻的方向，而不是命中瞬间的准星。
		void RememberCastAim(RE::FormID a_casterID, const RE::NiPoint3& a_from, const RE::NiPoint3& a_direction);
		[[nodiscard]] bool GetCastAim(RE::FormID a_casterID, RE::NiPoint3& a_from, RE::NiPoint3& a_direction);

		// 有力的瞬时法术（龙吼冲击波这类没有投射物的）：沿瞄准方向打一条射线，
		// 命中已接管的可破坏单元就触发破坏。返回是否触发了任意单元。
		// a_force = 法术/龙吼自己带的 force（法术数据里读出来的），用来决定冲击强度。
		bool BreakAlongForce(const RE::NiPoint3& a_from, const RE::NiPoint3& a_direction, RE::TESObjectREFR* a_caster, float a_force = 0.0f);

		// 切到碎块状态。
		// a_hitPoint 非空 = 投射物落点（最准的接触点）。
		// a_attacker 非空 = 这一击的攻击者（玩家或 NPC）。有它时"打在哪一块"由
		//   攻击者的武器位置打向模型的射线决定，不再依赖玩家准星。
		// a_blast 非空 = **外力冲击**（爆炸/龙吼）：碎块沿"从爆心向外"的径向飞出去，
		//   力度按距离衰减、并乘以该块的 JSON force 倍率（v0.4.62）。
		bool Break(RE::TESObjectREFR* a_ref, std::string_view a_cause, const RE::NiPoint3* a_hitPoint = nullptr,
			RE::TESObjectREFR* a_attacker = nullptr, const BlastInfo* a_blast = nullptr,
			const RE::NiPoint3* a_direction = nullptr);   // v0.4.68：显式方向（投射物速度），优先级最高

		// v0.4.67：**径向冲击专用**的破坏入口。
		// 和 Break 的区别（这是"一炸只有一块飞出去"的根因）：
		//   Break 只挑"离接触点最近的一块"释放，其余靠支撑链连锁，且最近那块如果已经分离就整下不碎；
		//   BreakBlast 直接把**范围内所有还没释放的碎块**逐块释放，每块都按径向给自己那一下力。
		// 返回释放了几块。
		std::size_t BreakBlast(RE::TESObjectREFR* a_ref, const BlastInfo& a_blast);

		// v0.4.70：**移动型 AOE 法术**（冰风暴这类"投射物带范围伤害"）的入口。
		// 由 Projectile::UpdateImpl 的钩子每帧调用：拿投射物当前位置/速度/范围，
		// 范围内有可破坏单元就做一次径向+前向的冲击（按投射物限流，默认 150ms）。
		void OnProjectileUpdate(RE::Projectile* a_proj);

		// v0.4.71：遍历引擎的全局投射物列表（`Projectile::Manager`），逐个丢给 OnProjectileUpdate。
		// 由主线程 Tick 节流调用 —— 不依赖那个实测不触发的 UpdateImpl 钩子。
		void ProcessProjectiles();

		// v0.4.71：**投射物命中**专用入口 —— 碎块顺着投射物方向飞出去（像被冰矛挑飞）。
		// 走 BreakBlast + 纯前向方向；也会推走附近的已分离碎块。
		std::size_t BreakProjectileHit(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_hitPoint,
			const RE::NiPoint3& a_direction, RE::hkpRigidBody* a_impactBody = nullptr);

		// v0.4.80（方案 B）：`Projectile::AddImpact` 钩子每命中一次就记一条。
		// 为什么不用 `runtime.impacts`（方案 A）：实测命中事件触发时那个列表**已经空了**
		//（日志 13 次全是"命中碰撞体=无"），所以只能在 impact 发生的那一刻把数据截下来。
		void OnProjectileImpact(RE::Projectile* a_proj, RE::TESObjectREFR* a_ref,
			const RE::NiPoint3& a_targetLoc, const RE::NiPoint3& a_velocity, RE::hkpCollidable* a_collidable);

		// 取"最近一次、且基对象匹配"的 impact（500ms 内有效）。
		[[nodiscard]] bool RecentProjectileImpact(RE::FormID a_baseFormID, RE::NiPoint3& a_pointOut,
			RE::hkpRigidBody*& a_bodyOut) const;

		// v0.4.70：给命中事件用 —— 找"离命中点最近的活着的投射物"的速度方向。
		// 冰矛这类投射物命中时，真实引用可能已经销毁，但我们在它飞行时记录过速度。
		[[nodiscard]] bool ProjectileDirectionNear(const RE::NiPoint3& a_point, float a_maxDistance, RE::NiPoint3& a_out) const;

		// v0.4.73：同时拿到"方向 + 那个投射物最后的位置"。
		// 冰矛这类命中事件**不带命中点**（日志里没有"有命中点"），
		// 所以要用投射物自己的位置当命中点，否则整条投射物冲击路径还是走不到。
		[[nodiscard]] bool ProjectileNear(const RE::NiPoint3& a_point, float a_maxDistance,
			RE::NiPoint3& a_dirOut, RE::NiPoint3& a_posOut) const;

		// v0.4.76：**按"投射物基对象 FormID"精确匹配**（命中事件给的就是这个 ID）。
		// 原来按"离目标最近的活投射物"找，只要附近还有别的法术在飞，就会拿错人 ——
		// 表现就是"瞄准这一块，判定打到另一块"。
		// 只认 500ms 内还在更新的那个，匹配不到就返回 false（由调用方走别的退路）。
		// v0.4.79：额外输出"引擎记下的命中碰撞体"（可为空）。
		[[nodiscard]] bool ProjectileForHit(RE::FormID a_baseFormID, RE::NiPoint3& a_dirOut, RE::NiPoint3& a_posOut,
			const RE::NiCollisionObject*& a_impactObjectOut) const;

		// 复原成完整模型。
		bool Restore(RE::TESObjectREFR* a_ref);

		// 处理到点的复原、等待 3D 的引用，以及（节流后的）附近补扫。
		// v0.4.58：**必须在主线程**。开头有 IsMainThread() 守门，非主线程调用会被丢弃
		// （2026-11-25 的崩溃就是 AddTask 把 Pump 跑到 job 线程上引发的）。
		void Pump();
		// v0.4.60：主线程每帧 tick（由 PositionPlayerEvent 驱动，100ms 节流后转成 Pump）。
		// 用来替代 v0.4.58 删掉的后台定时线程，同时也让"龙吼冲击波到点"这类
		// 延迟任务能按时执行（不再依赖玩家输入）。
		void Tick();
		// v0.4.58：主线程守门。记下插件初始化时的线程 id，之后的入口都对照它。
		[[nodiscard]] static bool IsMainThread();
		// v0.4.58：把"下一帧复核某个引用"排进主线程队列（替代原来的 SKSE AddTask）。
		void QueueRecheck(RE::TESObjectREFR* a_ref);
		// 消费上面的队列（只在 Pump 里、主线程调用）。
		void ProcessRechecks();
		// 采样玩家武器/手的挥动位置（每个输入事件调一次，很轻；不是每帧任务）。
		void SampleAttackSwing();

		// 当前这一击的力度方向。返回值 false 表示算不出方向（此时不施加弹射）。
		[[nodiscard]] bool GetAttackDirection(const RE::NiPoint3* a_hitPoint, RE::NiPoint3& a_outDirection, const char*& a_outSource) const;

		[[nodiscard]] std::size_t TrackedCount() const { return _entries.size(); }

	private:

		// v0.4.96：把 JSON 里的 motion_system 同步成"这块是否永久锁定"。
		// 之前只在 Break() 里做 —— 所以**读档后第一个命中是龙吼/爆炸**时，
		// 锁定标记还是默认 false，BreakBlast 会把静态布景块也一起放出来。
		void SyncPieceLocks(FractureSite* a_site, const SiteGraph* a_graph);
		struct Entry
		{
			RE::FormID                                 formID{ 0 };
			RE::NiPointer<RE::NiAVObject>              root;
			std::vector<std::unique_ptr<FractureSite>> sites;
			int                                        probeTicks{ -1 };  // >0：还在等状态快照
		};

		struct PendingReset
		{
			RE::FormID                            formID{ 0 };
			RE::RefHandle                         handle{ 0 };
			std::chrono::steady_clock::time_point when;
		};

		struct PendingScan
		{
			RE::FormID    formID{ 0 };
			RE::RefHandle handle{ 0 };
			int           attempts{ 0 };
		};

		[[nodiscard]] Entry* Find(RE::TESObjectREFR* a_ref);
		void                 SweepNearPlayer();

		void                 WatchLockedPieces();
		void                 DumpProbe(Entry& a_entry);
		void                 DumpNodeState(const char* a_tag, RE::NiAVObject* a_node);

		// 挥动采样：位置 + 时间戳（一圈采样算"最近 N 秒的位移方向"）。
		struct SwingSample
		{
			RE::NiPoint3                          position{};
			std::chrono::steady_clock::time_point when{};
		};
		static constexpr int kSwingSamples = 10;

		std::unordered_map<RE::TESObjectREFR*, Entry> _entries;
		std::vector<PendingReset>                     _resets;
		std::vector<PendingScan>                      _retries;

		// v0.4.45：周期清扫的上次执行时间（只做兄弟节点体检）。
		std::chrono::steady_clock::time_point _lastSiblingSweep{};

		// v0.4.60：主线程 tick 的上次时间（100ms 节流）。
		std::chrono::steady_clock::time_point _lastTick{};

		// v0.4.50：读档/换 cell 之后先做一次"整个 cell 的全量接管扫描"（不等玩家走近）。
		// ResetAllState 和每次进入新 cell 时置 true。
		// v0.4.51：扫描范围已改成"整个已加载 cell 网格"，这个标志只用于日志/首轮标记。
		bool _fullScanPending{ true };

		// v0.4.58：主线程复核队列（替代原来的 SKSE AddTask）。		// 3D 刚附着、碰撞体可能还没进 Havok 世界，需要"过一会儿再看一眼"；
		// 以前用 AddTask 排一次性任务，但实测那会跑到 job 线程上（崩溃根因），
		// 现在只往这个队列里塞引用，由主线程的 Pump 消费。
		std::vector<RE::NiPointer<RE::TESObjectREFR>> _rechecks;

		// v0.4.58：读档/换世界期间挂起（kPreLoadGame 置 true，kPostLoadGame/kNewGame 清掉）。
		// 这段时间 Havok 世界正在销毁/重建（crash-2026-11-25-05-48 就是
		// GMemoryHeapPT::DestroyItself / shutdownHeapEngine 里崩的），此时任何
		// "碰刚体/碰场景图"的操作都可能踩到半销毁的对象。
		bool _suspended{ false };




		// v0.4.70：正在飞的投射物（冰矛、冰风暴、火球……）。
		// 目的：① 命中时能给出真实飞行方向；② 移动型 AOE 每帧算出"范围"。
		struct TrackedProjectile
		{
			RE::NiPointer<RE::Projectile>         ref;
			RE::NiPoint3                          prevPos{};
			RE::NiPoint3                          lastPos{};
			RE::NiPoint3                          velocity{};
			RE::FormID                            baseFormID{ 0 };   // v0.4.76：投射物基对象（命中事件给的就是它）
			float                                 area{ -1.0f };   // -1 = 还没算过
			// v0.4.79：引擎记录的"打中了哪个碰撞体"（来自 Projectile 运行数据的 impacts）。
			RE::NiPointer<RE::NiCollisionObject>  lastImpactObject;
			bool                                  hasPrev{ false };
			std::chrono::steady_clock::time_point lastBlast{};
			std::chrono::steady_clock::time_point lastSeen{};
		};
		std::unordered_map<RE::Projectile*, TrackedProjectile> _projectiles;

		// v0.4.80：最近的投射物撞击记录（由 AddImpact 钩子写入）。
		struct ImpactRecord
		{
			RE::FormID                            baseFormID{ 0 };
			RE::NiPoint3                          point{};
			RE::NiPoint3                          velocity{};
			RE::hkpRigidBody*                     body{ nullptr };
			std::chrono::steady_clock::time_point when{};
		};
		mutable std::vector<ImpactRecord> _impacts;

		// 龙吼冲击波这类"瞬间力法术"不是立刻在施法者身上生效，而是飞过去才碰到墙。
		// 这里按"距离 / 波速"排一个到点触发，避免施法一瞬间墙就碎（非常违和）。
		struct PendingForce
		{
			RE::FormID                            formID{ 0 };
			RE::RefHandle                         handle{ 0 };
			RE::NiPoint3                          point{};
			std::chrono::steady_clock::time_point when;
			float                                 force{ 0.0f };  // v0.4.63：法术自带的 force（0 = 用默认值）
		};
		std::vector<PendingForce> _pendingForces;

		// 同一击的后续碎块：分帧释放，避免同时变动态互相挤压而被顶穿地面。
		struct PendingRelease
		{
			RE::FormID                            formID{ 0 };
			RE::RefHandle                         handle{ 0 };
			std::size_t                           siteIndex{ 0 };
			std::size_t                           pieceIndex{ 0 };
			LaunchSpec                            launch{};
			bool                                  hasLaunch{ false };
			// v0.4.98：排队释放时也要记住"要不要脱槽 / 往哪脱"。
			bool                                  hasPopDir{ false };
			RE::NiPoint3                          popDir{};
			std::chrono::steady_clock::time_point when;
		};
		std::vector<PendingRelease> _pendingReleases;

		// 施法瞬间的瞄准方向（按施法者 FormID），只在很短的时间窗内有效。
		struct CastAim
		{
			RE::NiPoint3                          from{};
			RE::NiPoint3                          direction{ 0.0f, 1.0f, 0.0f };
			std::chrono::steady_clock::time_point when{};
		};
		std::unordered_map<RE::FormID, CastAim> _castAims;
		std::chrono::steady_clock::time_point         _lastPump{};
		std::chrono::steady_clock::time_point         _lastSweep{};
		std::chrono::steady_clock::time_point         _lastLockWatch{};

		RE::NiAVObject*    _swingNode{ nullptr };
		RE::NiAVObject*    _swingRoot{ nullptr };  // 缓存节点所属的玩家 3D 根（3D 重建就重找）
		RE::TESObjectREFR* _swingOwner{ nullptr };
		std::string        _swingNodeName;
		std::chrono::steady_clock::time_point _swingCheckedAt{};
		std::array<SwingSample, kSwingSamples> _swingSamples{};
		int                _swingCount{ 0 };
		int                _swingHead{ 0 };  // 下一个写入位置
	};
}

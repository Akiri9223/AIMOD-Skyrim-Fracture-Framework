#pragma once

#include "Config.h"
#include "PCH.h"

namespace FractureLab
{
	// 单个 NiAVObject 的显示状态快照（用于精确恢复艺术家原本的隐藏设置）。
	struct NodeVisibility
	{
		RE::NiPointer<RE::NiAVObject> node;
		bool                          originalHidden{ false };
	};

	// 碎块的显式生命周期状态。
	//   Attached  = 还属于完整模型（碰撞层/位置都归 _i 管）
	//   Detaching = 正在做"静态→动态"的转换（只在 ReleasePiece 内部出现）
	//   Detached  = 已经完全分离，是独立动态刚体，**不再参与原始物体的破坏判定**
	//   Destroyed = 已失效（引用卸载/节点没了）
	enum class PieceStage : std::uint8_t
	{
		kAttached = 0,
		kDetaching = 1,
		kDetached = 2,
		kDestroyed = 3
	};

	// 一个碎块节点的碰撞体状态快照。
	struct BodyState
	{
		bool          hasRigidBody{ false };
		RE::COL_LAYER originalLayer{ RE::COL_LAYER::kUnidentified };
	};

	struct PieceState
	{
		RE::NiPointer<RE::NiAVObject>         node;
		BodyState                             body;
		PieceStage                            stage{ PieceStage::kAttached };
		bool                                  released{ false };
		bool                                  probePending{ false };
		int                                   probesDone{ 0 };
		std::chrono::steady_clock::time_point releasedAt{};

		// v0.4.23：扫描时（还没挂任何特效）记下的"干净"包围球。
		// attach VFX 是碎块节点的子节点，粒子扩散后会把父节点的 worldBound 撑大；
		// 选块用的是包围球表面距离，被撑大后这块就会"永远最近"→ 挡住其他块的碎裂。
		// 选块/距离判定一律用这里的原始值，不要用会变的 node->worldBound。
		RE::NiPoint3 cleanBoundLocalCenter{};  // 节点局部空间
		float        cleanBoundRadius{ 0.0f };
		bool         hasCleanBound{ false };

		// v0.4.24：NIF 的 Motion System 不是 1/2/3（动态）时，这块永久静止：
		// 不参与释放、不参与连锁（也不会被别的块连带）。
		bool locked{ false };
		int  motionSystem{ 0 };  // NIF 里写的值（1/2/3 动态，4/5/… 锁定）

		// v0.4.25：锁定块看门狗。建立基准后，只要它被切动态或位置动了就 warn。
		bool  lockBaselineValid{ false };
		bool  lockWarned{ false };
		float lockBaselineBody[3]{ 0.0f, 0.0f, 0.0f };  // Havok 单位

		// v0.4.26：读档/重进 cell 时，把节点和刚体拉回 NIF 里的原始变换。
		// （游戏会把碎块的位移/旋转连同引用一起存进存档；不重置的话“看起来完整、
		//   一打就变成一地歪掉的碎块”。）
		RE::NiTransform originalLocal{};
		bool            hasOriginalLocal{ false };
	};

	// 一条瞄准射线（玩家眼睛 + 前方向）。
	struct AimRay
	{
		RE::NiPoint3 start{};
		RE::NiPoint3 direction{ 0.0f, 1.0f, 0.0f };
		bool         valid{ false };
	};

	// 碎块"从静态转成动态"那一次要施加的初速度。
	// velocity / angular 已经换算成 Havok 单位（米/秒、弧度/秒）。
	struct LaunchSpec
	{
		RE::NiPoint3 velocity{};
		RE::NiPoint3 angular{};
		bool         valid{ false };
		// v0.4.97：这一块是"连锁/悬空释放"的（不是被打中的那一块）。
		// 用来分别控制连锁块是否弹射 / 是否脱槽。
		bool         chained{ false };
		const char*  source{ "none" };
	};

	// "<模型名>_i" 与 "<模型名>_f" 组成一个可破坏单元。
	class FractureSite
	{
	public:
		std::string base;  // 模型名（不含后缀）

		RE::NiPointer<RE::NiAVObject> intactRoot;  // <模型名>_i
		RE::NiPointer<RE::NiAVObject> piecesRoot;  // <模型名>_f

		// v0.4.26：NIF 模板里的原始 local（_i 和每块碎块）。
		// 读档后 3D 根节点/子节点可能带着上一次物理模拟的位移，ShowIntact/ShowFractured
		// 会先按这份原始值重置，再进入完整/碎块态。
		RE::NiTransform intactOriginalLocal{};
		bool            hasIntactOriginal{ false };
		RE::NiTransform piecesOriginalLocal{};
		bool            hasPiecesOriginal{ false };

		std::vector<NodeVisibility> intactNodes;  // _i 整棵子树
		std::vector<NodeVisibility> pieceNodes;   // _f 整棵子树

		std::vector<PieceState> pieces;  // _f 下（含自身）带独立变换的碎块节点
		BodyState               intactBody;

		bool fractured{ false };  // 是否已进入"碎块态"（_i 已隐藏）

		[[nodiscard]] bool        Valid() const { return intactRoot && piecesRoot; }
		[[nodiscard]] std::size_t CollidablePieceCount() const;
		[[nodiscard]] std::size_t ReleasedCount() const;
		[[nodiscard]] bool        AllReleased() const;

		// 初始状态：只显示 _i，_f 的视觉隐藏、碰撞体移出碰撞层并逐块冻结。
		void ShowIntact();

		// 进入碎块态：隐藏 _i，显示全部碎块，碎块恢复碰撞但仍然是 kFixed（静止）。
		void ShowFractured();

		// 复原到完整状态。
		void Restore() { ShowIntact(); }

		// 逐块释放：把某一块从 kFixed 切成 kDynamic 并唤醒。
		// a_world 只用于释放前的地面探测（可空；空时从节点自己反查当前 cell 的 bhkWorld）。
		// quality 交给 NIF：引擎在切成动态时会把 collidable 的 quality 还原成 NIF 里的值；
		// 只有它仍停在静态档（0/1/2）时才运行期兜底补成 MOVING(4)。
		// a_launch 非空时，在这一刻（只在这一刻）给它一个初速度作为"受力弹射"。
		// v0.4.98：a_popDir 非空时才做"脱槽"平移（由调用点决定是否允许，
		// 这样 "bChainLaunch=0 但 bChainPopOut=1" 的连锁块也能脱槽）。
		bool ReleasePiece(std::size_t a_index, RE::bhkWorld* a_world = nullptr, const LaunchSpec* a_launch = nullptr,
			const RE::NiPoint3* a_popDir = nullptr);

		// 诊断：这一块刚体的完整状态（世界/quality/运动类型/位置/速度）的可读文本。
		[[nodiscard]] std::string DescribePhysics(std::size_t a_index) const;

		// 诊断：整组碎块的注册情况汇总（多少块在 Havok 世界里、quality 分布）。
		void LogPhysicsReport(const char* a_tag) const;

		// 释放前的地面探测：如果这块的刚体中心已经在地形表面以下，就把它抬到地面之上。
		// 静态网格没有"内部"，从内部出发的刚体不会产生接触，切动态后只会一路掉下去。
		// 必须在 SetMotionType(kDynamic) 之前调用（变动态之后就不许再动位置了）。
		bool LiftAboveGround(std::size_t a_index, RE::bhkWorld* a_world);

		// 诊断：向下打一条射线找"这块下面的地面"。a_groundGameZ / a_bodyGameZ 都是游戏单位，
		// 返回 false = 脚下没探到任何东西（可能是射线起点已经在碰撞体内部）。
		bool ProbeGround(std::size_t a_index, RE::bhkWorld* a_world, float& a_groundGameZ, float& a_bodyGameZ);

		// 诊断：把地面探测结果写进日志（穿地排查用）。
		void LogGroundProbe(const char* a_tag, std::size_t a_index, RE::bhkWorld* a_world);

		[[nodiscard]] PieceStage PieceStageOf(std::size_t a_index) const;

		// v0.4.24：NIF 运动系统锁定（非 DYNAMIC/SPHERE/BOX）的碎块永久保持静止，
		// 不释放、不参与连锁、也不会被其他块连带。
		void SetPieceLocked(std::size_t a_index, bool a_locked, int a_motionSystem = 0);
		[[nodiscard]] bool IsPieceLocked(std::size_t a_index) const;
		[[nodiscard]] int  PieceMotionSystemOf(std::size_t a_index) const;

		// v0.4.26：用 NIF 模板的节点 local 覆盖原始变换（按节点名匹配）。
		void SetOriginalLocalsFromMap(const std::unordered_map<std::string, RE::NiTransform>& a_locals);

		// v0.4.33：用 NIF 模板里**作者写的可见性**覆盖 `NodeVisibility::originalHidden`。
		// 必须在 Discover 之后、ShowIntact 之前调用（`ApplyTemplateLocals` 里做）。
		// 不这么做的话，Discover 若跑在"已处于碎块态"的实例上，快照就是错的：
		// ShowIntact 会把完整模型藏起来（墙消失），ShowFractured 会把碎块藏起来（一打就没）。
		void SetOriginalVisibilityFromMap(const std::unordered_map<std::string, bool>& a_hidden);

		// v0.4.34：用 NIF 模板里**作者写的碰撞层**覆盖 `intactBody.originalLayer` /
		// `piece.body.originalLayer`。碎块态下两者的层都是 kNonCollidable(15)，
		// 若被当成"原始层"快照下来，恢复完整模型后就是"看得见、没碰撞"。
		void SetOriginalLayersFromMap(const std::unordered_map<std::string, int>& a_layers);

		// v0.4.39：所属引用的 FormID（Discover 时由 FractureSystem 填），
		// 只用于诊断（按 formID 反查引用再取 Get3D()，比从节点往上爬可靠）。
		RE::FormID ownerFormID{ 0 };

		// v0.4.43：模板里"带刚体的节点"的整份出厂信息。
		// 用来把**不属于本单元的兄弟节点**（比如塔的 otherparts）也恢复成 NIF 的样子：
		// 引擎在 cell 加载后会把所有刚体激活成动态，而插件原来只冻结 _i 和碎块，
		// 兄弟节点的刚体就会自己掉落（实测：otherparts 滚到旁边空地上躺着）。
		struct SiblingTemplate
		{
			RE::NiTransform local{};
			int             layer{ -1 };
		};

		// a_layers 的键就是"模板里带刚体的节点名"（TemplateCollisionLayer 只对带 body 的节点返回 >0）。
		void SetSiblingTemplatesFromMap(const std::unordered_map<std::string, RE::NiTransform>& a_locals,
			const std::unordered_map<std::string, int>& a_layers);

		// 把"引用根下面、不属于本单元"的节点里被引擎激活成动态的**三角网**刚体：
		// 拉回模板 local、冻结、位姿对齐、清速度。返回处理了几个。
		// v0.4.44 起只处理三角网（MOPP/BV 树/压缩网格）形状 —— "动态 + 三角网"是 Havok
		// 不支持的组合，必须钉住；合法的动态装饰（凸包/球/盒）一律不碰。
		std::size_t PinSiblingBodies();

		// v0.4.38：诊断。从 intactRoot 往上找到"引用根节点"，把它**每个直接子节点**
		// 的 名字 / 是否 culled / 有无刚体 / 运动类型 打出来。
		// 用途：像"otherparts 这种既不是 _i 也不是 _f 的普通模型部分，读档后看不见了"
		// 这种问题，一眼就能看出它在场景图里到底还在不在、被谁 culled。
		void LogRootChildren(const char* a_tag) const;

		// v0.4.41：对"引用根下面、不属于任何单元"的普通模型节点重算包围球。
		// 引擎按包围球做视锥剔除；读档后兄弟节点的 bound 可能是坏的 → 整块不渲染。
		// a_force = true 时无条件整棵子树重算（3D 附着时用一次）；
		// a_force = false 时只在"看起来坏了"时动手（周期清扫用，避免每 2 秒改一遍别人的 world）。
		std::size_t RepairSiblingBounds(bool a_force);

		// v0.4.45：只修兄弟节点的"体检"（包围球/子树 world + 三角网刚体钉回），
		// **完全不碰 _i/_f 的可见性**。周期清扫和 ShowIntact 都用它。
		void RepairSiblings(bool a_force);

		// v0.4.43：模板里所有带刚体节点的出厂 local / layer / motion。
		std::unordered_map<std::string, SiblingTemplate> siblingTemplates;

		// v0.4.55：碎块的**几何中心**（节点局部空间）。
		// 挑"朝外"的 emit_points 必须用它 —— 碎块几何中心离节点原点常有几十上百单位，
		// 用原点当中心会让朝向筛选选错面（特效从背面/内部冒出来）。
		[[nodiscard]] bool PieceGeometryLocalCenter(std::size_t a_index, RE::NiPoint3& a_out) const;

		// 把 _i 和所有碎块的节点 local + 刚体变换重置回原始值，并重算 cleanBound。
		// ShowIntact/ShowFractured 开头都会调用，用来清掉存档/上一次物理留下的位移。
		void ResetTransformsToOriginal();

		// v0.4.27：冻结之后再核对一遍"刚体是不是真的在节点位姿上"。
		// 复位那一步如果发生在动态态（读档/重进 cell 时引擎正好把碎块激活成动态），
		// 位姿写入会被物理覆盖；这里读回刚体位置补一次，并返回补了几块。
		std::size_t RepairAttachedPose();
		void RecaptureCleanBounds();

		// v0.4.25：锁定块看门狗（由 FractureSystem::Pump 每 0.5s 调一次）。
		// 锁定块本该永远 motion=5、位置不动；一旦变成动态或位移超过阈值就打 warn，
		// 用来抓“到底是谁把它切动态了 / 它有没有真的掉下去”。
		void TickLockedWatchdog();

		// 释放后过一小段时间复核：打印刚体状态，并检查网格节点有没有跟上刚体。
		void TickProbes();

		// 记录当前 cell 的 bhkWorld（碎裂时由 FractureSystem 传入）。
		void          SetCellWorld(RE::bhkWorld* a_world) { cellWorld = a_world; }
		[[nodiscard]] RE::bhkWorld* GetCellWorld() const { return cellWorld; }

		// 只选中、不释放：按瞄准射线找半径内（或最近）的碎块。
		[[nodiscard]] std::optional<std::size_t> PickAlongRay(const AimRay& a_ray, float a_radius) const;

		// 只选中、不释放：取离某个世界坐标点最近的碎块（按包围球表面距离算）。
		// a_radius > 0 时只考虑半径内的块；a_radius <= 0 时忽略距离，永远给出一块。
		// 供"碰撞触发"用：接触点由攻击者的武器射线打在模型上得出，不再依赖准星。
		// v0.4.89：a_skipLocked=true 时跳过锁定块（NIF 运动系统 4-7，永远不参与破坏）。
		[[nodiscard]] std::optional<std::size_t> PickNearestToPoint(const RE::NiPoint3& a_point, float a_radius, bool a_skipLocked = false) const;

		// 同上，但**包含已经释放的碎块**。用来判断"这一击是不是打在已经掉下去的那块上"。
		// v0.4.89：a_skipLocked=true 时跳过锁定块。大的静态块包围球很大，
		// 按球面距离它们会永远排第一（实测门模型的 f_01，R=505，distance=-241，把真正的目标挤到第 5）。
		[[nodiscard]] std::optional<std::size_t> NearestPieceIncludingReleased(const RE::NiPoint3& a_point, bool a_skipLocked = false) const;

		// v0.4.28：接触点到某块"包围球表面"的距离（负 = 接触点在这个球里面）。
		// 用来区分"打的是墙"和"打的是躺在地上的碎块"。
		[[nodiscard]] float PieceSurfaceDistance(std::size_t a_index, const RE::NiPoint3& a_point) const;

		// v0.4.28：给"已经释放、但还卡在原位"的碎块补一记速度。
		// 卡住的块会永远是最"近"的那块，把后面每一击都挡掉；这里只写速度
		// （硬规则允许），不改运动类型/位置/quality。
		void NudgeReleasedPiece(std::size_t a_index, const RE::NiPoint3& a_direction, float a_speedGameUnits);

		// v0.4.62：外力冲击（爆炸/龙吼）把**已经分离的动态碎块**也推走。
		// 只写速度（硬规则允许），不改运动类型/位置/quality。
		// 距离衰减：1.0 在爆心、0 在半径边缘。返回被推动的块数。
		std::size_t PushPieces(const RE::NiPoint3& a_center, float a_radius, float a_speedGameUnits);

		// v0.4.75：**只推指定的那一块**（投射物命中已分离碎块时用）。
		// 用质量补偿的冲量（会唤醒休眠刚体），失败再退回写速度。
		// 返回是否真的推动了。
		bool PushPieceByIndex(std::size_t a_index, const RE::NiPoint3& a_direction, float a_speedGameUnits);

		// v0.4.29：诊断。逐块打印"本地/世界/包围球/干净包围球/刚体/误差"，
		// 用来对比"第一次进入 cell"和"传送回来之后"的 33 块数据是不是同一份。
		// 只在 bPhysicsProbe=1 时调用；只写日志，不改任何状态。
		void LogPieceTable(const char* a_tag) const;

		// v0.4.29：诊断。给一个世界坐标点，打印"包围球表面距离"最好的前 N 块
		// （谁最近、是 Attached 还是已分离、半径多大、距离多少），
		// 用来回答"为什么总是选中某一角落的块"。只写日志。
		void LogPickCandidates(const RE::NiPoint3& a_point, std::size_t a_topN = 5) const;

		[[nodiscard]] RE::NiAVObject* PieceNodeAt(std::size_t a_index) const;
		[[nodiscard]] std::size_t     PieceCount() const { return pieces.size(); }
		[[nodiscard]] bool            IsReleased(std::size_t a_index) const { return a_index < pieces.size() && pieces[a_index].released; }
		[[nodiscard]] std::string     PieceNameAt(std::size_t a_index) const;
		[[nodiscard]] std::optional<std::size_t> FindPieceIndex(std::string_view a_name) const;
		[[nodiscard]] std::optional<std::size_t> FindPieceByBody(RE::hkpRigidBody* a_body) const;

		// v0.4.79：按**碰撞对象**找块（引擎 impact 数据里的 `colObj` 就是它）。
		// 这是"到底打中了哪一块"最可靠的来源 —— 不用反推距离，直接比对指针。
		[[nodiscard]] std::optional<std::size_t> FindPieceByCollisionObject(const RE::NiCollisionObject* a_object) const;
		// 这个刚体是不是"本单元自己的"（_i 或任一碎块）。射线接触点只有打在自己身上才可信，
		// 否则可能先撞到玩家自己、挡路的 NPC 或旁边的地形，把选块带偏。
		// 一个刚体都识别不出来时返回 true（不做判断，宁可放行）。
		[[nodiscard]] bool OwnsBody(RE::hkpRigidBody* a_body) const;

		// 按瞄准射线释放：半径内（或最靠近射线）的碎块。
		// a_radius <= 0 时只释放"最靠近射线"的那一块。
		// 返回释放的块数。
		std::size_t ReleaseAlongRay(const AimRay& a_ray, float a_radius);

		// 把所有已释放的碎块再唤醒一次（给一点初速度）。
		void WakePieces();

		// 手动把碎块节点的位移从刚体搬到网格上（实验性：只同步平移）。
		void SyncPiecesFromBodies();

		// 统计当前有多少块是动态类运动类型。
		[[nodiscard]] std::size_t CountDynamicPieces() const;

	private:
		void          SetVisible(std::vector<NodeVisibility>& a_nodes, bool a_visible);
		[[nodiscard]] float NodeBodyOffset(RE::NiAVObject* a_node) const;

		RE::bhkWorld* cellWorld{ nullptr };
	};

	// 扫描一棵 NIF 场景图，找出所有 _i/_f 配对。
	[[nodiscard]] std::vector<std::unique_ptr<FractureSite>> Discover(RE::NiAVObject* a_root, const Settings& a_settings);

	// 轻量预检查：场景图里是否存在带完整模型后缀的节点。
	[[nodiscard]] bool ContainsIntactNode(RE::NiAVObject* a_root, const Settings& a_settings);

	// 工具：节点是否带可用的刚体碰撞。
	[[nodiscard]] bool HasRigidBody(RE::NiAVObject* a_node);

	// 读取刚体的 Havok 运动类型（0=invalid 1=dynamic 3=boxInertia 4=keyframed 5=fixed）。
	[[nodiscard]] int GetMotionType(RE::NiAVObject* a_node);

	// 读取刚体在世界空间的位置（Havok 单位）。没有刚体时返回 false。
	[[nodiscard]] bool GetBodyWorldPosition(RE::NiAVObject* a_node, float (&a_out)[3]);

	// 给碰撞对象打上 kSyncOnUpdate / kActive 标志（实验性）。
	void SetCollisionFlags(RE::NiAVObject* a_node, bool a_enable);

	// 逐节点切换运动类型。a_arg3 是引擎那个无名 bool：
	// 原型里 (type, true, true, true) 是能生效的写法，这里两个都试并记录结果。
	[[nodiscard]] bool SetNodeMotion(RE::NiAVObject* a_node, RE::hkpMotion::MotionType a_type, bool a_activate);

	// 给单个刚体一点初速度，把它从休眠里叫醒。
	void WakeNode(RE::NiAVObject* a_node);

	// 该运动类型是否属于"会被模拟"的动态类。
	[[nodiscard]] bool IsDynamicMotionType(int a_type);

	// 玩家瞄准射线（相机 root 的位置与朝向）。
	[[nodiscard]] AimRay GetPlayerAimRay();

	// 任意角色的"施法/攻击朝向"：玩家用相机，其他角色用 3D 的朝向 + 视线高度。
	// 用于按"施法瞬间的方向"定位法术冲击点，而不是用命中瞬间的玩家准星。
	[[nodiscard]] AimRay GetAimRayFor(RE::TESObjectREFR* a_caster);

	// 用 Havok 射线拾取直接问"打到了哪个刚体"，用来精确定位被击中的碎块。
	// a_normalOut 非空时输出命中点的表面法线（世界空间，已翻成"朝向射线起点"）。
	// a_pointOut 非空时输出命中点本身（世界坐标），这是"碰撞触发"里接触点的来源。
	[[nodiscard]] RE::hkpRigidBody* PickBodyAlongRay(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to, RE::NiPoint3* a_normalOut = nullptr, RE::NiPoint3* a_pointOut = nullptr);

	// 同上，但直接接受一个 bhkWorld（没有引用的地方也能打射线，比如释放前的地面探测）。
	[[nodiscard]] RE::hkpRigidBody* PickBodyInWorld(RE::bhkWorld* a_world, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to, RE::NiPoint3* a_normalOut = nullptr, RE::NiPoint3* a_pointOut = nullptr);
}

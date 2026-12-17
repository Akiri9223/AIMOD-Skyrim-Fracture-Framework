#pragma once

#include "PCH.h"

namespace FractureLab
{
	// 一条特效配置（来自 JSON 的 impact_vfx / attach_vfx 数组元素）。
	struct VfxSpec
	{
		std::string model;
		float       lifetime{ 1.0f };
		float       scale{ 1.0f };
		bool        follow{ false };

		// JSON 里是否真的写了 "lifetime"。
		// impact 没写时要沿用旧行为（-1 = 由 NIF 自己决定），不能拿默认 1.0 当"1 秒"。
		bool hasLifetime{ false };

		// v0.4.52：从碎块的 emit_points 里取几个点生成。
		//   0（JSON 没写）→ **用这块导出的全部点**（脚本采 4 个就 4 个、手动标 5 个就 5 个，自动适配）；
		//   这块没有 emit_points → 退回旧的单点；
		//   N > 0 → 最多取 N 个（点数不够就全用）。
		int points{ 0 };
	};

	// 碎块表面上的一个"特效发射点"（JSON 的 emit_points 数组元素）。
	// 坐标是**碎块节点局部空间**、游戏单位；运行时用 piece->world * p 换成世界坐标。
	struct EmitPoint
	{
		RE::NiPoint3 position{};
		float        weight{ 1.0f };  // 手动标记时来自顶点组权重（优先级/概率）
		float        scale{ 1.0f };   // 该面尺寸给出的建议缩放
	};

	struct FragmentInfo
	{
		std::string              id;
		std::vector<std::string> neighbors;
		std::vector<std::string> supportedBy;
		std::vector<std::string> supports;
		std::vector<VfxSpec>     impactVfx;
		std::vector<VfxSpec>     attachVfx;
		std::vector<EmitPoint>   emitPoints;  // v0.4.52：Blender 脚本导出的发射点（可为空）

		// v0.4.24：NIF 里这块的 Motion System（hkpMotion::MotionType）。
		// 1=DYNAMIC / 2=SPHERE_INERTIA / 3=BOX_INERTIA 才算“可以被释放”；
		// 4=KEYFRAMED / 5=FIXED / 其它 = 永久静止，插件不会释放它，也不参与连锁。
		// 旧 JSON 没写这个字段时按 1（动态）处理，保持向后兼容。
		int motionSystem{ 1 };

		// 初始弹射（碎块"从静态变动态"的那一次）：
		// launchSpeed 的单位是游戏单位/秒（70 单位 ≈ 1 米/秒）；<= 0 表示用 site 级默认值。
		// launchUp 是额外上抬比例，launchSpread 是随机锥角（度），launchSpin 是随机自旋（度/秒）。
		float launchSpeed{ 0.0f };
		float launchUp{ 0.05f };   // v0.4.69：默认上抬调小（之前 0.2 会让近战看起来"往上飘"）
		float launchSpread{ 0.0f };
		float launchSpin{ 0.0f };
		// v0.4.94：**法术/龙吼路径专用自旋**（度/秒）；<0 = 用 INI 的 fBlastSpin。
		float blastSpin{ -1.0f };

		// v0.4.62：这块对"外力（爆炸/龙吼/法术冲击）"的敏感度倍率（JSON 的 force）。
		// 1.0 = 正常；0.3 = 很沉、被炸也不怎么飞；2.5 = 很轻、一炸就飞。
		// Blender 面板「碎块关系图」里按碎块设置，没写就是 1.0（向后兼容）。
		float forceScale{ 1.0f };
	};

	// 1=DYNAMIC / 2=SPHERE_INERTIA / 3=BOX_INERTIA 是“动态物体”的运动系统。
	// 其它（4 KEYFRAMED、5 FIXED、6 THIN_BOX、7 CHARACTER…）一律视为不可释放的静态块。
	[[nodiscard]] constexpr bool IsDynamicMotionSystem(int a_motionSystem)
	{
		return a_motionSystem == 1 || a_motionSystem == 2 || a_motionSystem == 3;
	}

	struct SiteGraph
	{
		std::string               site;
		int                       maxHop{ 3 };
		float                     launchDefault{ 0.0f };  // site 级默认弹射力度，0 = 没写
		std::vector<FragmentInfo> fragments;

		[[nodiscard]] const FragmentInfo* Find(std::string_view a_id) const;
	};

	struct NifGraph
	{
		std::string            nif;
		std::vector<SiteGraph> sites;

		[[nodiscard]] const SiteGraph* FindSite(std::string_view a_site) const;
	};

	// 按 NIF 相对路径（如 "meshes\\Test Objects\\Test Objects.nif"）找同目录同名 .json。
	// 结果带缓存；读不到返回 nullptr（此时调用方应退回"只释放被击中的那一块"）。
	[[nodiscard]] const NifGraph* LoadNifGraph(const std::string& a_nifPath);

	// 把 "Data\\<相对路径>" 解析成真实可读路径（MO2 的虚拟文件系统也走这条）。
	[[nodiscard]] std::filesystem::path ResolveDataPath(const std::string& a_relative);

	// 找一个对象的基础模型路径（例如 "meshes\\Test Objects\\Test Objects.nif"）。
	[[nodiscard]] std::string GetReferenceModelPath(RE::TESObjectREFR* a_ref);
}

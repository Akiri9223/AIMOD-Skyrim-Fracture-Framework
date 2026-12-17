#include "Fracture.h"

namespace FractureLab
{
	namespace
	{
		std::string_view NodeName(RE::NiAVObject* a_node)
		{
			if (!a_node) {
				return {};
			}
			const char* name = a_node->name.c_str();
			return name ? std::string_view{ name } : std::string_view{};
		}

		bool EndsWith(std::string_view a_text, std::string_view a_suffix)
		{
			return a_text.size() > a_suffix.size() &&
			       a_text.compare(a_text.size() - a_suffix.size(), a_suffix.size(), a_suffix) == 0;
		}

		// 定义在下面；这里先声明，PieceBoundCenter 要用。
		float WorldScaleInverse();

		// v0.4.23：选块/距离判定用"扫描时记下的干净包围球"。
		// 碎块节点上挂了 attach VFX 之后，粒子扩散会把 node->worldBound 撑大；
		// 直接用它会让这坨特效所在的碎块变成"永远最近"，其它静态块就不触发碎裂。
		//
		// v0.4.30：**中心一律从刚体取，绝不用 node->worldBound.center**。
		// 实测 2026-11-22 10:21:57（传送回来之后）：33 块里 32 块的 worldBound.center 是垃圾
		// （f_09 真实中心 (18269,-46814,-53) → worldBound 说 (16689,-45067,-316)，偏 2085 单位），
		// 而同一时刻 local / world / worldBound.radius / 刚体位姿全部正确且与第一次访问逐字节一致。
		// 后果：所有"表面距离"都变成 100+，每击都挑到垃圾中心最"近"的那块（常常是角落的 f_01），
		// 于是墙再也打不碎。刚体位姿是权威的（nodeDelta=0.0），所以中心从刚体换算。
		RE::NiPoint3 PieceBoundCenter(const PieceState& a_piece)
		{
			if (!a_piece.node) {
				return {};
			}
			float body[3]{};
			if (a_piece.body.hasRigidBody && GetBodyWorldPosition(a_piece.node.get(), body)) {
				const float inverse = WorldScaleInverse();  // Havok -> 游戏单位（≈70）
				return RE::NiPoint3{ body[0] * inverse, body[1] * inverse, body[2] * inverse };
			}
			if (a_piece.hasCleanBound) {
				return a_piece.node->world * a_piece.cleanBoundLocalCenter;
			}
			return a_piece.node->world.translate;
		}

		float PieceBoundRadius(const PieceState& a_piece)
		{
			if (a_piece.hasCleanBound) {
				return a_piece.cleanBoundRadius;
			}
			return a_piece.node ? a_piece.node->worldBound.radius : 0.0f;
		}

		// 在**挂任何特效之前**抓一份原始包围球（扫描时调用）。
		// 不能放到 ReleasePiece：Break 的特效循环会先给排队块挂 attach VFX，之后才轮到它释放，
		// 那时 node->worldBound 已经被粒子撑大了。
		void CaptureCleanBound(PieceState& a_piece)
		{
			if (a_piece.hasCleanBound || !a_piece.node) {
				return;
			}
			const auto& wb = a_piece.node->worldBound;
			if (!(wb.radius > 0.0f) || !(a_piece.node->world.scale > 1e-4f)) {
				return;
			}
			a_piece.cleanBoundRadius = wb.radius;
			a_piece.cleanBoundLocalCenter = a_piece.node->world.Invert() * wb.center;
			a_piece.hasCleanBound = true;
		}

		RE::bhkRigidBody* GetBhkRigidBody(RE::NiAVObject* a_node)
		{
			if (!a_node || !a_node->collisionObject) {
				return nullptr;
			}
			auto* collision = a_node->collisionObject->AsBhkNiCollisionObject();
			if (!collision || !collision->body) {
				return nullptr;
			}
			return collision->body->AsBhkRigidBody();
		}

		RE::hkpRigidBody* GetHavokBody(RE::NiAVObject* a_node)
		{
			auto* bhk = GetBhkRigidBody(a_node);
			if (!bhk || !bhk->referencedObject) {
				return nullptr;
			}
			// CommonLibSSE-NG 自己也是这样从 bhk 包装取内层刚体的（见 NiAVObject::GetCollisionLayer）。
			return static_cast<RE::hkpRigidBody*>(bhk->referencedObject.get());
		}

		// 引擎调用依赖 Address Library 的 ID；统一兜住异常，不让它穿过引擎代码。
		template <class F>
		bool TryEngineCall(const char* a_what, F&& a_fn)
		{
			try {
				a_fn();
				return true;
			} catch (const std::exception& e) {
				logger::error("引擎调用 '{}' 失败: {}", a_what, e.what());
			} catch (...) {
				logger::error("引擎调用 '{}' 失败（未知异常）", a_what);
			}
			return false;
		}

		// bool 返回值的版本（SetMotionType 这类会告诉你成没成功）
		template <class F>
		bool TryEngineReturn(const char* a_what, F&& a_fn)
		{
			try {
				return static_cast<bool>(a_fn());
			} catch (const std::exception& e) {
				logger::error("引擎调用 '{}' 失败: {}", a_what, e.what());
			} catch (...) {
				logger::error("引擎调用 '{}' 失败（未知异常）", a_what);
			}
			return false;
		}

		void SetLayer(RE::NiAVObject* a_node, RE::COL_LAYER a_layer)
		{
			if (!HasRigidBody(a_node)) {
				return;
			}
			TryEngineCall("NiAVObject::SetCollisionLayer", [&]() {
				a_node->SetCollisionLayer(a_layer);
			});
		}

		// v0.4.26：把节点 local 重置回 NIF 原始值，并同步刚体。
		void ResetNodeLocal(RE::NiAVObject* a_node, const RE::NiTransform& a_local)
		{
			if (!a_node) {
				return;
			}
			a_node->local = a_local;
			if (auto* parent = a_node->parent) {
				a_node->world = parent->world * a_local;
			} else {
				a_node->world = a_local;
			}
			a_node->UpdateWorldBound();
		}

		RE::hkQuaternion QuatFromMatrix(const RE::NiMatrix3& a_matrix)
		{
			const float m00 = a_matrix.entry[0][0], m01 = a_matrix.entry[0][1], m02 = a_matrix.entry[0][2];
			const float m10 = a_matrix.entry[1][0], m11 = a_matrix.entry[1][1], m12 = a_matrix.entry[1][2];
			const float m20 = a_matrix.entry[2][0], m21 = a_matrix.entry[2][1], m22 = a_matrix.entry[2][2];

			const float trace = m00 + m11 + m22;
			float       x, y, z, w;
			if (trace > 0.0f) {
				const float s = std::sqrt(trace + 1.0f) * 2.0f;
				w = 0.25f * s;
				x = (m21 - m12) / s;
				y = (m02 - m20) / s;
				z = (m10 - m01) / s;
			} else if (m00 > m11 && m00 > m22) {
				const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
				w = (m21 - m12) / s;
				x = 0.25f * s;
				y = (m01 + m10) / s;
				z = (m02 + m20) / s;
			} else if (m11 > m22) {
				const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
				w = (m02 - m20) / s;
				x = (m01 + m10) / s;
				y = 0.25f * s;
				z = (m12 + m21) / s;
			} else {
				const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
				w = (m10 - m01) / s;
				x = (m02 + m20) / s;
				y = (m12 + m21) / s;
				z = 0.25f * s;
			}

			RE::hkQuaternion quat;
			quat.vec = RE::hkVector4{ x, y, z, w };
			return quat;
		}

		// v0.4.27：读刚体当前的旋转，转成"行主序"的 NiMatrix3 布局（row=行，col=列）。
		// hkRotation 是**列向量**布局（col0/col1/col2 = 三个基向量），NiMatrix3 是行主序；
		// 这两者的约定只要差一次转置，整套碎块的朝向就会整体歪掉，而位置日志完全看不出来。
		void ReadBodyRotation(RE::NiAVObject* a_node, float (&a_out)[3][3])
		{
			for (int r = 0; r < 3; ++r) {
				for (int c = 0; c < 3; ++c) {
					a_out[r][c] = 0.0f;
				}
			}
			auto* bhk = GetBhkRigidBody(a_node);
			if (!bhk) {
				return;
			}
			RE::hkTransform transform;
			if (!TryEngineCall("bhkRigidBody::GetTransform", [&]() { bhk->GetTransform(transform); })) {
				return;
			}
			const float* cols[3] = {
				reinterpret_cast<const float*>(std::addressof(transform.rotation.col0)),
				reinterpret_cast<const float*>(std::addressof(transform.rotation.col1)),
				reinterpret_cast<const float*>(std::addressof(transform.rotation.col2))
			};
			for (int c = 0; c < 3; ++c) {
				for (int r = 0; r < 3; ++r) {
					a_out[r][c] = cols[c][r];
				}
			}
		}

		// 读得到有效旋转才返回 true。读不到时千万别拿全 0 去比：
		// 全 0 矩阵和任何旋转的差都 ~1.0，会骗过"换个约定试试"的判断。
		bool ReadBodyRotationChecked(RE::NiAVObject* a_node, float (&a_out)[3][3])
		{
			ReadBodyRotation(a_node, a_out);
			for (int r = 0; r < 3; ++r) {
				for (int c = 0; c < 3; ++c) {
					if (!std::isfinite(a_out[r][c])) {
						return false;
					}
				}
			}
			// 有效的旋转矩阵三个基向量长度都应该是 1（用第一列的长度做粗检）。
			const float len = std::sqrt(a_out[0][0] * a_out[0][0] + a_out[1][0] * a_out[1][0] + a_out[2][0] * a_out[2][0]);
			return len > 0.9f && len < 1.1f;
		}

		float RotationDiff(const float (&a_body)[3][3], const RE::NiMatrix3& a_want)
		{
			float diff = 0.0f;
			for (int r = 0; r < 3; ++r) {
				for (int c = 0; c < 3; ++c) {
					diff = std::max(diff, std::abs(a_body[r][c] - a_want.entry[r][c]));
				}
			}
			return diff;
		}

		// 刚体当前旋转和节点世界旋转的最大差（0 = 完全一致）。给 DescribePhysics 用。
		float BodyRotationDelta(RE::NiAVObject* a_node)
		{
			if (!a_node) {
				return -1.0f;
			}
			float body[3][3];
			if (!ReadBodyRotationChecked(a_node, body)) {
				return -1.0f;
			}
			return RotationDiff(body, a_node->world.rotate);
		}

		void ZeroBodyVelocity(RE::NiAVObject* a_node)
		{
			auto* bhk = GetBhkRigidBody(a_node);
			if (!bhk) {
				return;
			}
			TryEngineCall("bhkRigidBody::SetLinearVelocity(0)", [&]() {
				bhk->SetLinearVelocity(RE::hkVector4{ 0.0f, 0.0f, 0.0f, 0.0f });
			});
			TryEngineCall("bhkRigidBody::SetAngularVelocity(0)", [&]() {
				bhk->SetAngularVelocity(RE::hkVector4{ 0.0f, 0.0f, 0.0f, 0.0f });
			});
		}

		// v0.4.27：把刚体摆回节点当前的位姿。
		// 三件事和 v0.4.26 不同：
		//   1. **先冻结再摆**。动态刚体的位姿由模拟写回，在动态态下调 SetPositionAndRotation
		//      等于跟 Havok 抢同一个字段；实测读档/重进 cell 时碎块正好是动态的（引擎在
		//      3D 建好之后会把 NIF 里的 DYNAMIC 刚体重新激活），这就是"复位有时不生效"的来源。
		//   2. **清速度**。冻结不会替我们清掉上一场模拟留下的线速度/角速度。
		//   3. **摆完读回来核对旋转**。QuatFromMatrix 是手写的（矩阵是行主序、hkQuaternion 是
		//      (x,y,z,w)），约定错了不会有任何日志。这里读回 bhkRigidBody::GetTransform，
		//      和节点世界旋转比一次；差得多就试共轭（= 转置）再比一次，留误差小的那个。
		//      这样无论如何都不会比 v0.4.26 更差，并且会打一行日志告诉你约定到底对不对。
		void ResetBodyFromNode(RE::NiAVObject* a_node, bool* a_usedConjugate = nullptr, bool a_freezeFirst = true)
		{
			if (a_usedConjugate) {
				*a_usedConjugate = false;
			}
			if (!a_node) {
				return;
			}
			auto* bhk = GetBhkRigidBody(a_node);
			if (!bhk) {
				return;
			}

			// 1) 动态态下位姿写了也会被覆盖：先冻结。
			//    a_freezeFirst=false 只给"明确要求别碰运动类型"的调用方用（bFreezeIntact=0 的 _i）。
			if (a_freezeFirst && IsDynamicMotionType(GetMotionType(a_node))) {
				(void)SetNodeMotion(a_node, RE::hkpMotion::MotionType::kFixed, false);
			}

			float scale = 1.0f / 70.0f;
			TryEngineCall("bhkWorld::GetWorldScale", [&]() { scale = RE::bhkWorld::GetWorldScale(); });
			if (!(scale > 0.0f)) {
				scale = 1.0f / 70.0f;
			}
			const auto&   world = a_node->world;
			RE::hkVector4 position{ world.translate.x * scale, world.translate.y * scale, world.translate.z * scale, 0.0f };
			auto          rotation = QuatFromMatrix(world.rotate);

			auto apply = [&](RE::hkQuaternion& a_quat) {
				return TryEngineCall("bhkRigidBody::SetPositionAndRotation", [&]() {
					bhk->SetPositionAndRotation(position, a_quat);
				});
			};

			(void)apply(rotation);

			// 2) 读回来核对旋转。>0.05 就认为约定不对（单位矩阵级误差远小于这个值）。
			float body[3][3];
			const bool readable = ReadBodyRotationChecked(a_node, body);
			const float diffPlain = readable ? RotationDiff(body, world.rotate) : -1.0f;
			if (readable && diffPlain > 0.05f) {
				RE::hkQuaternion conjugate = rotation;
				float*          comps = reinterpret_cast<float*>(std::addressof(conjugate.vec));
				comps[0] = -comps[0];
				comps[1] = -comps[1];
				comps[2] = -comps[2];
				(void)apply(conjugate);
				const bool readableConj = ReadBodyRotationChecked(a_node, body);
				const float diffConj = readableConj ? RotationDiff(body, world.rotate) : diffPlain;
				if (diffConj < diffPlain) {
					if (a_usedConjugate) {
						*a_usedConjugate = true;
					}
					logger::debug("  旋转约定：用共轭四元数才对（差 {:.3f} -> {:.3f}）", diffPlain, diffConj);
				} else {
					// 共轭也不对 → 退回去，保持 v0.4.26 的行为，只把差值留给日志。
					(void)apply(rotation);
					logger::debug("  旋转复位后仍和节点不一致（差 {:.3f}，共轭 {:.3f}）——记下来，别急着改公式",
						diffPlain, diffConj);
				}
			}

			// 3) 清掉残留速度（冻结不会替我们清）。
			ZeroBodyVelocity(a_node);
		}

		int GetLayer(RE::NiAVObject* a_node)
		{
			if (!HasRigidBody(a_node)) {
				return -1;
			}
			int layer = -1;
			TryEngineCall("NiAVObject::GetCollisionLayer", [&]() {
				layer = static_cast<int>(a_node->GetCollisionLayer());
			});
			return layer;
		}

		void CollectNodes(RE::NiAVObject* a_node, std::vector<RE::NiAVObject*>& a_out)
		{
			if (!a_node) {
				return;
			}
			a_out.push_back(a_node);

			auto* asNode = a_node->AsNode();
			if (!asNode) {
				return;
			}
			auto&      children = asNode->GetChildren();
			const auto count = static_cast<std::uint32_t>(children.size());
			for (std::uint32_t i = 0; i < count; ++i) {
				const auto& child = children[i];
				if (child) {
					CollectNodes(child.get(), a_out);
				}
			}
		}

		void CollectNodeVisibility(RE::NiAVObject* a_node, std::vector<NodeVisibility>& a_out)
		{
			if (!a_node) {
				return;
			}
			a_out.push_back(NodeVisibility{ RE::NiPointer<RE::NiAVObject>{ a_node }, a_node->GetAppCulled() });

			auto* asNode = a_node->AsNode();
			if (!asNode) {
				return;
			}
			auto&      children = asNode->GetChildren();
			const auto count = static_cast<std::uint32_t>(children.size());
			for (std::uint32_t i = 0; i < count; ++i) {
				const auto& child = children[i];
				if (child) {
					CollectNodeVisibility(child.get(), a_out);
				}
			}
		}

		// v0.4.37：收集一棵子树里"自带刚体"的节点名（不含传入的根节点本身）。
		// 用来诊断"完整模型的碰撞体分散在子节点上"这种结构。
		void CollectChildBodyNames(RE::NiAVObject* a_node, std::vector<std::string>& a_out)
		{
			if (!a_node) {
				return;
			}
			if (HasRigidBody(a_node)) {
				a_out.push_back(a_node->name.c_str());
			}
			if (auto* asNode = a_node->AsNode()) {
				for (auto& child : asNode->GetChildren()) {
					CollectChildBodyNames(child.get(), a_out);
				}
			}
		}

		std::string DescribeCollision(RE::NiAVObject* a_node)
		{
			if (!a_node) {
				return "节点为空";
			}
			if (!a_node->collisionObject) {
				return "无碰撞对象";
			}
			const auto* colRTTI = a_node->collisionObject->GetRTTI();
			std::string text = colRTTI ? colRTTI->GetName() : "?";

			auto* bhk = a_node->collisionObject->AsBhkNiCollisionObject();
			if (!bhk) {
				return text + "（不是 bhk 碰撞）";
			}
			if (!bhk->body) {
				return text + "（body 为空）";
			}
			const auto* bodyRTTI = bhk->body->GetRTTI();
			text += " / ";
			text += bodyRTTI ? bodyRTTI->GetName() : "?";
			text += bhk->body->AsBhkRigidBody() ? "（刚体可用）" : "（AsBhkRigidBody 返回空）";
			return text;
		}

		RE::NiAVObject* FindSibling(RE::NiAVObject* a_node, std::string_view a_name)
		{
			auto* parent = a_node ? a_node->parent : nullptr;
			if (!parent) {
				return nullptr;
			}
			auto&      children = parent->GetChildren();
			const auto count = static_cast<std::uint32_t>(children.size());
			for (std::uint32_t i = 0; i < count; ++i) {
				const auto& child = children[i];
				if (child && NodeName(child.get()) == a_name) {
					return child.get();
				}
			}
			return nullptr;
		}

		RE::NiAVObject* FindInList(const std::vector<RE::NiAVObject*>& a_nodes, std::string_view a_name)
		{
			for (auto* node : a_nodes) {
				if (node && NodeName(node) == a_name) {
					return node;
				}
			}
			return nullptr;
		}

		const char* MotionName(int a_type)
		{
			switch (static_cast<RE::hkpMotion::MotionType>(a_type)) {
			case RE::hkpMotion::MotionType::kDynamic:
				return "dynamic";
			case RE::hkpMotion::MotionType::kSphereInertia:
				return "dynamic-sphere";
			case RE::hkpMotion::MotionType::kBoxInertia:
				return "dynamic-box";
			case RE::hkpMotion::MotionType::kKeyframed:
				return "keyframed";
			case RE::hkpMotion::MotionType::kFixed:
				return "fixed";
			case RE::hkpMotion::MotionType::kThinBoxInertia:
				return "dynamic-thinbox";
			case RE::hkpMotion::MotionType::kCharacter:
				return "character";
			default:
				return "invalid";
			}
		}

		const char* QualityName(int a_quality)
		{
			switch (a_quality) {
			case 0:
				return "INVALID";
			case 1:
				return "FIXED";
			case 2:
				return "KEYFRAMED";
			case 3:
				return "DEBRIS";
			case 4:
				return "MOVING";
			case 5:
				return "CRITICAL";
			default:
				return "?";
			}
		}

		// 刚体的碰撞质量类型。0/1 都是"静态"档：Havok 会把两块这样的刚体当成
		// 静态-静态对，直接跳过碰撞检测，所以动态碎块必须离开这一档。
		int GetQualityType(RE::NiAVObject* a_node)
		{
			auto* hk = GetHavokBody(a_node);
			if (!hk) {
				return -1;
			}
			auto* collidable = hk->GetCollidableRW();
			return collidable ? static_cast<int>(collidable->broadPhaseHandle.objectQualityType) : -1;
		}

		bool SetQualityType(RE::NiAVObject* a_node, int a_quality)
		{
			auto* hk = GetHavokBody(a_node);
			if (!hk) {
				return false;
			}
			auto* collidable = hk->GetCollidableRW();
			if (!collidable) {
				return false;
			}
			collidable->broadPhaseHandle.objectQualityType = static_cast<std::int8_t>(a_quality);
			return true;
		}

		// collision object 的 flags 在 bhkNiCollisionObject 上（不是 bhkRigidBody）。
		std::uint32_t GetCollisionObjectFlags(RE::NiAVObject* a_node)
		{
			if (!a_node || !a_node->collisionObject) {
				return 0;
			}
			auto* collision = a_node->collisionObject->AsBhkNiCollisionObject();
			return collision ? static_cast<std::uint32_t>(collision->flags.get()) : 0;
		}

		bool InHavokWorld(RE::NiAVObject* a_node)
		{
			auto* hk = GetHavokBody(a_node);
			return hk && hk->world;
		}

		// 世界单位（游戏单位）<-> Havok 单位的换算系数。
		float WorldScaleInverse()
		{
			float inverse = 1.0f;
			TryEngineCall("bhkWorld::GetWorldScaleInverse", [&]() {
				inverse = RE::bhkWorld::GetWorldScaleInverse();
			});
			return (inverse > 0.0f) ? inverse : 1.0f;
		}

		// 从节点自己的 userData（引用）反查当前 cell 的 bhkWorld。
		RE::bhkWorld* GetWorldFromNode(RE::NiAVObject* a_node)
		{
			auto* ref = a_node ? a_node->GetUserData() : nullptr;
			auto* cell = ref ? ref->GetParentCell() : nullptr;
			if (!cell) {
				return nullptr;
			}
			try {
				return cell->GetbhkWorld();
			} catch (...) {
				logger::error("取 bhkWorld 失败");
			}
			return nullptr;
		}
	}

	bool HasRigidBody(RE::NiAVObject* a_node)
	{
		return GetBhkRigidBody(a_node) != nullptr;
	}

	bool SetNodeMotion(RE::NiAVObject* a_node, RE::hkpMotion::MotionType a_type, bool a_activate)
	{
		if (!HasRigidBody(a_node)) {
			return false;
		}

		const auto wanted = static_cast<int>(a_type);
		const int  before = GetMotionType(a_node);
		if (before == wanted) {
			// 已经是目标类型：不用再调，避免引擎把它重新初始化一遍。
			if (a_activate) {
				WakeNode(a_node);
			}
			return true;
		}

		// 原型里生效的写法是 (type, true, true, true)；引擎自己的 TESObjectREFR 用的是
		// (type, true, false, activate)。两个都试，并把结果写进日志，方便一次定位。
		bool ok = TryEngineReturn("NiAVObject::SetMotionType(arg3=true)", [&]() {
			return a_node->SetMotionType(static_cast<std::uint32_t>(a_type), true, true, a_activate);
		});
		int after = GetMotionType(a_node);
		if (after != wanted && !(a_type == RE::hkpMotion::MotionType::kDynamic && IsDynamicMotionType(after))) {
			ok = TryEngineReturn("NiAVObject::SetMotionType(arg3=false)", [&]() {
				return a_node->SetMotionType(static_cast<std::uint32_t>(a_type), true, false, a_activate);
			});
			after = GetMotionType(a_node);
		}

		// 引擎把 kDynamic 落成具体的动态子类型（比如 2 = sphere inertia），
		// 所以判断"成功"要看是否属于动态类，而不是等于 1。
		const bool dynamicTarget = (a_type == RE::hkpMotion::MotionType::kDynamic);
		const bool reached = dynamicTarget ? IsDynamicMotionType(after) : (after == wanted);

		logger::debug("  运动切换 '{}': {} -> {}（目标 {}，调用结果 {}）",
			a_node->name.c_str(), before, after, wanted, reached ? "成功" : "失败");

		return reached;
	}

	void WakeNode(RE::NiAVObject* a_node)
	{
		auto* bhk = GetBhkRigidBody(a_node);
		if (!bhk) {
			return;
		}
		TryEngineCall("bhkRigidBody::SetLinearVelocity", [&]() {
			bhk->SetLinearVelocity(RE::hkVector4{ 0.0f, 0.0f, -0.05f, 0.0f });
		});
	}

	AimRay GetPlayerAimRay()
	{
		AimRay ray;

		auto* camera = RE::PlayerCamera::GetSingleton();
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!camera || !player) {
			return ray;
		}
		auto* root = camera->cameraRoot.get();
		if (!root) {
			return ray;
		}

		ray.start = root->world.translate;
		// 相机朝 +Y，旋转矩阵作用在 (0,1,0) 上得到前方向。
		RE::NiPoint3 direction = root->world.rotate * RE::NiPoint3(0.0f, 1.0f, 0.0f);
		const float  len = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
		if (len < 1e-4f) {
			return ray;
		}
		ray.direction = direction / len;
		ray.valid = true;
		return ray;
	}

	AimRay GetAimRayFor(RE::TESObjectREFR* a_caster)
	{
		if (!a_caster) {
			return AimRay{};
		}

		// 玩家：用相机（准星）方向，和原版手感一致。
		if (auto* player = RE::PlayerCharacter::GetSingleton(); player && a_caster == player) {
			return GetPlayerAimRay();
		}

		// 其他角色：用 3D 根节点的朝向 + 视线高度。
		AimRay ray;
		auto*  root = a_caster->Get3D();
		if (!root) {
			return ray;
		}
		ray.start = root->world.translate;
		ray.start.z += 110.0f;

		auto direction = root->world.rotate * RE::NiPoint3(0.0f, 1.0f, 0.0f);
		const float len = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
		if (len < 1e-4f) {
			return ray;
		}
		ray.direction = direction / len;
		ray.valid = true;
		return ray;
	}

	int GetMotionType(RE::NiAVObject* a_node)	{
		auto* hk = GetHavokBody(a_node);
		if (!hk) {
			return -1;
		}
		return static_cast<int>(hk->motion.type.get());
	}

	bool GetBodyWorldPosition(RE::NiAVObject* a_node, float (&a_out)[3])
	{
		a_out[0] = a_out[1] = a_out[2] = 0.0f;

		auto* bhk = GetBhkRigidBody(a_node);
		if (!bhk) {
			return false;
		}

		RE::hkVector4 position;
		const bool ok = TryEngineCall("bhkRigidBody::GetPosition", [&]() {
			bhk->GetPosition(position);
		});
		if (!ok) {
			return false;
		}

		const auto* raw = reinterpret_cast<const float*>(std::addressof(position));
		a_out[0] = raw[0];
		a_out[1] = raw[1];
		a_out[2] = raw[2];
		return true;
	}

	void SetCollisionFlags(RE::NiAVObject* a_node, bool a_enable)
	{
		if (!a_node || !a_node->collisionObject) {
			return;
		}
		auto* bhk = a_node->collisionObject->AsBhkNiCollisionObject();
		if (!bhk) {
			return;
		}
		using Flag = RE::bhkNiCollisionObject::Flag;
		if (a_enable) {
			bhk->flags.set(Flag::kActive, Flag::kSyncOnUpdate);
		} else {
			bhk->flags.reset(Flag::kActive, Flag::kSyncOnUpdate);
		}
	}

	bool IsDynamicMotionType(int a_type)
	{
		switch (static_cast<RE::hkpMotion::MotionType>(a_type)) {
		case RE::hkpMotion::MotionType::kDynamic:
		case RE::hkpMotion::MotionType::kSphereInertia:
		case RE::hkpMotion::MotionType::kBoxInertia:
		case RE::hkpMotion::MotionType::kThinBoxInertia:
			return true;
		default:
			return false;
		}
	}

	bool ContainsIntactNode(RE::NiAVObject* a_root, const Settings& a_settings)
	{
		if (!a_root) {
			return false;
		}
		if (EndsWith(NodeName(a_root), a_settings.intactSuffix)) {
			return true;
		}
		auto* asNode = a_root->AsNode();
		if (!asNode) {
			return false;
		}
		auto&      children = asNode->GetChildren();
		const auto count = static_cast<std::uint32_t>(children.size());
		for (std::uint32_t i = 0; i < count; ++i) {
			const auto& child = children[i];
			if (child && ContainsIntactNode(child.get(), a_settings)) {
				return true;
			}
		}
		return false;
	}

	std::size_t FractureSite::CollidablePieceCount() const
	{
		return static_cast<std::size_t>(std::count_if(pieces.begin(), pieces.end(), [](const PieceState& a_piece) {
			return a_piece.body.hasRigidBody;
		}));
	}

	std::size_t FractureSite::CountDynamicPieces() const
	{
		return static_cast<std::size_t>(std::count_if(pieces.begin(), pieces.end(), [](const PieceState& a_piece) {
			return a_piece.body.hasRigidBody && IsDynamicMotionType(GetMotionType(a_piece.node.get()));
		}));
	}

	std::size_t FractureSite::ReleasedCount() const
	{
		return static_cast<std::size_t>(std::count_if(pieces.begin(), pieces.end(), [](const PieceState& a_piece) {
			return a_piece.released;
		}));
	}

	bool FractureSite::AllReleased() const
	{
		return std::all_of(pieces.begin(), pieces.end(), [](const PieceState& a_piece) {
			// v0.4.24：运动系统锁定的块永远不释放，不能让它把“整组已碎”卡成 false。
			return a_piece.released || a_piece.locked || !a_piece.body.hasRigidBody;
		});
	}

	RE::hkpRigidBody* PickBodyInWorld(RE::bhkWorld* a_world, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to, RE::NiPoint3* a_normalOut, RE::NiPoint3* a_pointOut)
	{
		if (!a_world) {
			return nullptr;
		}

		float scale = 1.0f;
		TryEngineCall("bhkWorld::GetWorldScale", [&]() { scale = RE::bhkWorld::GetWorldScale(); });
		if (scale <= 0.0f) {
			scale = 1.0f;
		}

		RE::NiPoint3 normal{};
		bool         hasNormal = false;
		RE::NiPoint3 point{};
		bool         hasPoint = false;

		RE::hkpRigidBody* body = nullptr;
		TryEngineCall("bhkWorld::PickObject", [&]() {
			RE::bhkPickData pick;
			pick.rayInput.from = RE::hkVector4(a_from.x * scale, a_from.y * scale, a_from.z * scale, 0.0f);
			pick.rayInput.to = RE::hkVector4(a_to.x * scale, a_to.y * scale, a_to.z * scale, 0.0f);
			pick.rayInput.filterInfo = 0;

			if (!a_world->PickObject(pick)) {
				return;
			}
			const auto* collidable = pick.rayOutput.rootCollidable;
			if (!collidable) {
				return;
			}
			body = collidable->GetOwner<RE::hkpRigidBody>();

			// 命中点 = 起点 + (终点-起点) * hitFraction。这就是模型表面上的接触点，
			// "碰撞触发"用它来决定哪一块碎块变成动态（不再用准星去猜）。
			const float fraction = std::clamp(pick.rayOutput.hitFraction, 0.0f, 1.0f);
			point = a_from + (a_to - a_from) * fraction;
			hasPoint = true;

			// 表面法线（Havok 世界空间）。统一翻成"朝向射线起点"，
			// 这样拿它当弹射方向时，碎块是往墙外飞而不是往墙里钻。
			const auto* raw = reinterpret_cast<const float*>(std::addressof(pick.rayOutput.normal));
			RE::NiPoint3 candidate{ raw[0], raw[1], raw[2] };
			const float  length = std::sqrt(candidate.x * candidate.x + candidate.y * candidate.y + candidate.z * candidate.z);
			if (length > 1e-4f) {
				candidate = candidate / length;
				const float towards = (a_from.x - a_to.x) * candidate.x + (a_from.y - a_to.y) * candidate.y + (a_from.z - a_to.z) * candidate.z;
				if (towards < 0.0f) {
					candidate = RE::NiPoint3{ -candidate.x, -candidate.y, -candidate.z };
				}
				normal = candidate;
				hasNormal = true;
			}
		});

		if (a_normalOut) {
			*a_normalOut = hasNormal ? normal : RE::NiPoint3{};
		}
		if (a_pointOut) {
			// 没有命中时给一个明确无效的标记：调用方只在拿到 body 时才用这个点。
			*a_pointOut = hasPoint ? point : RE::NiPoint3{ 0.0f, 0.0f, 0.0f };
		}
		return body;
	}

	RE::hkpRigidBody* PickBodyAlongRay(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to, RE::NiPoint3* a_normalOut, RE::NiPoint3* a_pointOut)
	{
		if (!a_ref) {
			return nullptr;
		}
		auto* cell = a_ref->GetParentCell();
		auto* world = cell ? cell->GetbhkWorld() : nullptr;
		return PickBodyInWorld(world, a_from, a_to, a_normalOut, a_pointOut);
	}

	RE::NiAVObject* FractureSite::PieceNodeAt(std::size_t a_index) const
	{
		if (a_index >= pieces.size()) {
			return nullptr;
		}
		return pieces[a_index].node.get();
	}

	std::string FractureSite::PieceNameAt(std::size_t a_index) const
	{
		auto* node = PieceNodeAt(a_index);
		if (!node) {
			return {};
		}
		const char* name = node->name.c_str();
		return name ? std::string(name) : std::string{};
	}

	std::optional<std::size_t> FractureSite::FindPieceIndex(std::string_view a_name) const
	{
		for (std::size_t i = 0; i < pieces.size(); ++i) {
			const auto* node = pieces[i].node.get();
			if (!node) {
				continue;
			}
			const char* name = node->name.c_str();
			if (name && a_name == name) {
				return i;
			}
		}
		return std::nullopt;
	}

	std::optional<std::size_t> FractureSite::FindPieceByBody(RE::hkpRigidBody* a_body) const
	{
		if (!a_body) {
			return std::nullopt;
		}
		for (std::size_t i = 0; i < pieces.size(); ++i) {
			if (GetHavokBody(pieces[i].node.get()) == a_body) {
				return i;
			}
		}
		return std::nullopt;
	}

	std::optional<std::size_t> FractureSite::FindPieceByCollisionObject(const RE::NiCollisionObject* a_object) const
	{
		// v0.4.79：引擎 impact 数据里的 colObj 就是命中那一刻的碰撞对象，
		// 直接和碎块节点自己的 collisionObject 比指针 —— 精确到块，不靠距离反推。
		if (!a_object) {
			return std::nullopt;
		}
		for (std::size_t i = 0; i < pieces.size(); ++i) {
			auto* node = pieces[i].node.get();
			if (!node) {
				continue;
			}
			if (static_cast<const RE::NiCollisionObject*>(node->collisionObject.get()) == a_object) {
				return i;
			}
		}
		return std::nullopt;
	}

	bool FractureSite::OwnsBody(RE::hkpRigidBody* a_body) const
	{
		if (!a_body) {
			return false;
		}

		bool anyKnown = false;
		if (intactRoot) {
			if (auto* body = GetHavokBody(intactRoot.get())) {
				anyKnown = true;
				if (body == a_body) {
					return true;
				}
			}
		}
		for (const auto& piece : pieces) {
			if (auto* body = GetHavokBody(piece.node.get())) {
				anyKnown = true;
				if (body == a_body) {
					return true;
				}
			}
		}

		// 一个刚体都认不出来（NIF 的碰撞挂在子节点上等）：无从判断，放行。
		return !anyKnown;
	}

	std::optional<std::size_t> FractureSite::PickAlongRay(const AimRay& a_ray, float a_radius) const
	{
		struct Score
		{
			std::size_t index;
			float       along;
			float       perp;
		};
		std::vector<Score> scores;
		scores.reserve(pieces.size());

		for (std::size_t i = 0; i < pieces.size(); ++i) {
			const auto& piece = pieces[i];
			if (piece.released || !piece.node || !piece.body.hasRigidBody) {
				continue;
			}
			const auto  center = PieceBoundCenter(piece);
			const auto  delta = center - a_ray.start;
			const float along = delta.x * a_ray.direction.x + delta.y * a_ray.direction.y + delta.z * a_ray.direction.z;
			if (along < 0.0f) {
				continue;
			}
			const float sx = delta.x - along * a_ray.direction.x;
			const float sy = delta.y - along * a_ray.direction.y;
			const float sz = delta.z - along * a_ray.direction.z;
			const float perp = std::sqrt(sx * sx + sy * sy + sz * sz);
			// 必须真的打在碎块的包围球上才作数，否则会选中射线旁边更近的块
			if (perp > PieceBoundRadius(piece) + 8.0f) {
				continue;
			}
			scores.push_back(Score{ i, along, perp });
		}

		if (scores.empty()) {
			return std::nullopt;
		}

		if (a_radius > 0.0f) {
			// 半径模式：取最近的一个，剩下的由调用方按半径批量处理
			const auto best = std::min_element(scores.begin(), scores.end(), [](const Score& a_lhs, const Score& a_rhs) {
				return a_lhs.perp < a_rhs.perp;
			});
			return best != scores.end() ? std::optional<std::size_t>(best->index) : std::nullopt;
		}

		const auto best = std::min_element(scores.begin(), scores.end(), [](const Score& a_lhs, const Score& a_rhs) {
			// 先看"沿射线谁更近"：射穿物体时要选正面那块，而不是背面离轴线更近的那块
			if (std::abs(a_lhs.along - a_rhs.along) > 1.0f) {
				return a_lhs.along < a_rhs.along;
			}
			return a_lhs.perp < a_rhs.perp;
		});
		return best != scores.end() ? std::optional<std::size_t>(best->index) : std::nullopt;
	}

	std::optional<std::size_t> FractureSite::NearestPieceIncludingReleased(const RE::NiPoint3& a_point, bool a_skipLocked) const
	{
		std::optional<std::size_t> best;
		float                      bestDistance = std::numeric_limits<float>::max();

		for (std::size_t i = 0; i < pieces.size(); ++i) {
			const auto& piece = pieces[i];
			if (!piece.node || !piece.body.hasRigidBody) {
				continue;
			}
			// v0.4.89：锁定块（运动系统 4-7）不参与挑块 —— 它们的包围球可能是整扇门，
			// 按球面距离永远最"近"，会把真正的目标块挤下去。
			if (a_skipLocked && piece.locked) {
				continue;
			}
			const auto  center = PieceBoundCenter(piece);
			const auto  delta = center - a_point;
			const float distance = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z) - PieceBoundRadius(piece);
			if (distance < bestDistance) {
				bestDistance = distance;
				best = i;
			}
		}

		// v0.4.23 诊断：挂上 attach VFX 后 live 包围球会被粒子撑大，这里用原始值判定。
		if (best && pieces[*best].hasCleanBound && pieces[*best].node) {
			const float live = pieces[*best].node->worldBound.radius;
			const float clean = pieces[*best].cleanBoundRadius;
			if (live > clean * 1.5f + 8.0f) {
				logger::debug("VFX 把碎块 '{}' 的包围球撑大了：live={:.1f}，判定改用原始 {:.1f}",
					PieceNameAt(*best), live, clean);
			}
		}
		return best;
	}

	std::optional<std::size_t> FractureSite::PickNearestToPoint(const RE::NiPoint3& a_point, float a_radius, bool a_skipLocked) const
	{
		std::optional<std::size_t> best;
		float                      bestDistance = std::numeric_limits<float>::max();

		for (std::size_t i = 0; i < pieces.size(); ++i) {
			const auto& piece = pieces[i];
			if (piece.released || !piece.node || !piece.body.hasRigidBody) {
				continue;
			}
			if (a_skipLocked && piece.locked) {
				continue;
			}
			const auto  center = PieceBoundCenter(piece);
			const auto  delta = center - a_point;
			// 距离按"包围球表面"算：大块的球心即使远，表面也可能就贴着接触点。
			const float distance = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z) - PieceBoundRadius(piece);
			if (a_radius > 0.0f && distance > a_radius) {
				continue;
			}
			if (distance < bestDistance) {
				bestDistance = distance;
				best = i;
			}
		}
		return best;
	}

	// v0.4.28：接触点到某块包围球表面的距离（负 = 接触点在这个球里面）。
	float FractureSite::PieceSurfaceDistance(std::size_t a_index, const RE::NiPoint3& a_point) const
	{
		if (a_index >= pieces.size()) {
			return -1.0f;
		}
		const auto& piece = pieces[a_index];
		const auto  center = PieceBoundCenter(piece);
		const auto  delta = center - a_point;
		const float length = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
		return length - PieceBoundRadius(piece);
	}

	// v0.4.28：给"已经释放、但还卡在原位"的碎块补一记速度。
	// 背景（2026-11-22 09:45 实测）：碎块切动态后 0.7s 内速度就被邻居吃成 0，位置几乎没动，
	// 于是它一直是最"近"的一块；后面每一击都被判成"打中的是已经分离的碎块"→ 整面墙再也打不碎。
	// 这里只写线速度/角速度（硬规则允许"动态块只能写速度"），不动运动类型/位置/quality。
	void FractureSite::NudgeReleasedPiece(std::size_t a_index, const RE::NiPoint3& a_direction, float a_speedGameUnits)
	{
		if (a_index >= pieces.size()) {
			return;
		}
		auto& piece = pieces[a_index];
		if (!piece.node || !piece.body.hasRigidBody || piece.locked) {
			return;
		}
		if (piece.stage == PieceStage::kAttached) {
			return;  // 还没释放的块不走这条路（它由 ReleasePiece 负责）
		}
		auto* node = piece.node.get();
		if (!IsDynamicMotionType(GetMotionType(node))) {
			return;  // 只推已经变动态的块
		}
		auto* bhk = GetBhkRigidBody(node);
		if (!bhk) {
			return;
		}

		float len = std::sqrt(a_direction.x * a_direction.x + a_direction.y * a_direction.y + a_direction.z * a_direction.z);
		RE::NiPoint3 dir = a_direction;
		if (len < 1e-4f) {
			dir = RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
			len = 1.0f;
		}
		dir.x /= len;
		dir.y /= len;
		dir.z = std::clamp(dir.z / len, -0.2f, 1.0f);

		float scale = 1.0f / 70.0f;
		TryEngineCall("bhkWorld::GetWorldScale", [&]() { scale = RE::bhkWorld::GetWorldScale(); });
		if (!(scale > 0.0f)) {
			scale = 1.0f / 70.0f;
		}

		const float speed = (a_speedGameUnits > 0.0f) ? a_speedGameUnits : 600.0f;
		RE::hkVector4 velocity{
			dir.x * speed * scale,
			dir.y * speed * scale,
			(dir.z + 0.25f) * speed * scale,
			0.0f
		};
		TryEngineCall("bhkRigidBody::SetLinearVelocity(补推)", [&]() {
			bhk->SetLinearVelocity(velocity);
		});
		TryEngineCall("bhkRigidBody::SetAngularVelocity(补推)", [&]() {
			bhk->SetAngularVelocity(RE::hkVector4{ 0.0f, 0.0f, 0.0f, 0.0f });
		});
		logger::info("  补推卡住的碎块 '{}': 速度=({:.2f},{:.2f},{:.2f})（Havok，方向=({:.2f},{:.2f},{:.2f})）",
			node->name.c_str(),
			dir.x * speed * scale, dir.y * speed * scale, (dir.z + 0.25f) * speed * scale,
			dir.x, dir.y, dir.z);
	}

	bool FractureSite::PushPieceByIndex(std::size_t a_index, const RE::NiPoint3& a_direction, float a_speedGameUnits)
	{
		// v0.4.75：投射物命中"已经分离的那一块"时只推它。
		// 之前走 PushPieces(半径 1) 但一直返回 0（日志 `推动=0`），
		// 说明有某个 continue 提前跳过了。这里把原因打出来，并且对"被冻住的块"兜底写速度。
		if (a_index >= pieces.size()) {
			return false;
		}
		auto& piece = pieces[a_index];
		if (!piece.node) {
			logger::debug("  推块失败 '{}': 没有节点", PieceNameAt(a_index));
			return false;
		}
		if (!piece.body.hasRigidBody) {
			logger::debug("  推块失败 '{}': NIF 里没有刚体", PieceNameAt(a_index));
			return false;
		}
		if (piece.locked) {
			logger::debug("  推块失败 '{}': 锁定块", PieceNameAt(a_index));
			return false;
		}
		if (piece.stage == PieceStage::kAttached) {
			logger::debug("  推块失败 '{}': 还是 Attached（该走 ReleasePiece）", PieceNameAt(a_index));
			return false;
		}

		float len = std::sqrt(a_direction.x * a_direction.x + a_direction.y * a_direction.y + a_direction.z * a_direction.z);
		if (len < 1e-3f) {
			return false;
		}
		RE::NiPoint3 dir{ a_direction.x / len, a_direction.y / len, a_direction.z / len };

		float worldScale = 1.0f / 70.0f;
		TryEngineCall("bhkWorld::GetWorldScale", [&]() { worldScale = RE::bhkWorld::GetWorldScale(); });
		if (!(worldScale > 0.0f)) {
			worldScale = 1.0f / 70.0f;
		}

		auto* node = piece.node.get();
		auto* bhk = GetBhkRigidBody(node);
		if (!bhk) {
			logger::debug("  推块失败 '{}': 拿不到 bhkRigidBody", PieceNameAt(a_index));
			return false;
		}

		// 若已经被冻住（比如某次 ShowIntact 之后又标成 Detached），先切回动态再推，
		// 否则任何速度/冲量都不会生效。
		const int motion = GetMotionType(node);
		if (!IsDynamicMotionType(motion)) {
			logger::debug("  推块 '{}': 运动类型={} 不是动态，先切回动态", PieceNameAt(a_index), MotionName(motion));
			(void)SetNodeMotion(node, RE::hkpMotion::MotionType::kSphereInertia, false);
		}

		float mass = 1.0f;
		if (auto* hk = GetHavokBody(node)) {
			const float m = hk->motion.GetMass();
			if (m > 0.05f && m < 10000.0f) {
				mass = m;
			}
		}
		const float impulseScale = a_speedGameUnits * worldScale * mass;
		RE::hkVector4 impulse{ dir.x * impulseScale, dir.y * impulseScale, dir.z * impulseScale, 0.0f };
		bool ok = false;
		TryEngineCall("bhkRigidBody::SetLinearImpulse(单块)", [&]() {
			bhk->SetLinearImpulse(impulse);
			ok = true;
		});
		if (!ok) {
			// 兜底：直接写速度。
			TryEngineCall("bhkRigidBody::SetLinearVelocity(单块)", [&]() {
				bhk->SetLinearVelocity(RE::hkVector4{ dir.x * a_speedGameUnits * worldScale,
					dir.y * a_speedGameUnits * worldScale,
					dir.z * a_speedGameUnits * worldScale, 0.0f });
				ok = true;
			});
		}
		logger::info("  推块 '{}': 方向=({:.2f},{:.2f},{:.2f}) 速度={:.0f} 质量={:.2f} 结果={}",
			PieceNameAt(a_index), dir.x, dir.y, dir.z, a_speedGameUnits, mass, ok ? "OK" : "失败");
		return ok;
	}

	std::size_t FractureSite::PushPieces(const RE::NiPoint3& a_center, float a_radius, float a_speedGameUnits)
	{
		// v0.4.62：爆炸/龙吼的冲击波把**已分离的动态碎块**推走。
		// 只写速度（硬规则：分离后只允许写速度），不改 motion type / 位置 / quality。
		if (!(a_radius > 1.0f) || !(a_speedGameUnits > 0.0f)) {
			return 0;
		}

		float worldScale = 1.0f / 70.0f;
		TryEngineCall("bhkWorld::GetWorldScale", [&]() { worldScale = RE::bhkWorld::GetWorldScale(); });
		if (!(worldScale > 0.0f)) {
			worldScale = 1.0f / 70.0f;
		}

		std::size_t pushed = 0;
		for (std::size_t i = 0; i < pieces.size(); ++i) {
			auto& piece = pieces[i];
			if (!piece.node || !piece.body.hasRigidBody || piece.locked) {
				continue;
			}
			if (piece.stage == PieceStage::kAttached) {
				continue;   // 还没释放的块由 ReleasePiece 负责
			}
			auto* node = piece.node.get();
			if (!IsDynamicMotionType(GetMotionType(node))) {
				continue;
			}
			auto* bhk = GetBhkRigidBody(node);
			if (!bhk) {
				continue;
			}

			// 用碎块当前世界位置算径向（相对爆心）。
			const auto& center = node->worldBound.center;
			RE::NiPoint3 rel{ center.x - a_center.x, center.y - a_center.y, center.z - a_center.z };
			float        dist = std::sqrt(rel.x * rel.x + rel.y * rel.y + rel.z * rel.z);
			if (dist > a_radius) {
				continue;
			}
			if (dist < 1e-3f) {
				rel = RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
				dist = 1.0f;
			}
			rel.x /= dist;
			rel.y /= dist;
			rel.z /= dist;

			// 距离衰减：爆心 1.0 → 边缘 0.15（边缘也要有感觉，不要硬切）。
			const float falloff = std::clamp(1.0f - dist / a_radius, 0.15f, 1.0f);
			const float speed = a_speedGameUnits * falloff;

			// 叠加在现有速度上（像被冲击波推了一把），并给一点上抬。
			// v0.4.64：改用 **冲量**（SetLinearImpulse）而不是直接写速度 ——
			// 躺在地上的碎块早就休眠了，对休眠刚体写速度是无效的（表现就是"推了没反应"），
			// 而施加冲量会唤醒刚体。冲量 = 质量 × Δ速度，质量从 hkpMotion 读。
			float mass = 1.0f;
			if (auto* hk = GetHavokBody(node)) {
				const float m = hk->motion.GetMass();
				if (m > 0.05f && m < 10000.0f) {
					mass = m;
				}
			}
			const float impulseScale = speed * worldScale * mass;
			RE::hkVector4 impulse{
				rel.x * impulseScale,
				rel.y * impulseScale,
				(rel.z + 0.35f) * impulseScale,
				0.0f
			};
			TryEngineCall("bhkRigidBody::SetLinearImpulse(冲击)", [&]() { bhk->SetLinearImpulse(impulse); });
			++pushed;
			logger::debug("  冲击推走碎块 '{}': 距离={:.0f} 衰减={:.2f} 速度={:.0f} 质量={:.2f}",
				node->name.c_str(), dist, falloff, speed, mass);
		}
		return pushed;
	}

	PieceStage FractureSite::PieceStageOf(std::size_t a_index) const
	{
		if (a_index >= pieces.size()) {
			return PieceStage::kDestroyed;
		}
		return pieces[a_index].stage;
	}

	// v0.4.29：逐块诊断表（只写日志）。用途：对比"第一次进入 cell"和"传送回来之后"
	// 这 33 块的 本地/世界/包围球/干净包围球/刚体/误差 是不是同一份数据。
	// 判定用的"中心/半径"是 PieceBoundCenter/PieceBoundRadius（可能是 cleanBound），
	// 和 node->worldBound（live）故意分两行打，避免混淆。
	void FractureSite::LogPieceTable(const char* a_tag) const
	{
		logger::info("--- 碎块表 [{}] '{}'：{} 块（local/world=游戏单位，body=Havok 单位）---",
			a_tag, base, pieces.size());
		std::size_t noClean = 0;
		std::size_t attachedButDynamic = 0;
		for (std::size_t i = 0; i < pieces.size(); ++i) {
			const auto& piece = pieces[i];
			if (!piece.node) {
				logger::info("  #{} <节点为空>", i);
				continue;
			}
			auto* node = piece.node.get();
			if (!piece.hasCleanBound) {
				++noClean;
			}
			const int  motion = GetMotionType(node);
			const int  quality = GetQualityType(node);
			const bool attachedDynamic = piece.stage == PieceStage::kAttached && IsDynamicMotionType(motion);
			if (attachedDynamic) {
				++attachedButDynamic;
			}

			float      body[3]{};
			const bool hasBody = GetBodyWorldPosition(node, body);
			const auto center = PieceBoundCenter(piece);
			const auto& local = node->local.translate;
			const auto& world = node->world.translate;

			// v0.4.30：worldBound.center 和刚体中心的偏差。>200 就说明这颗包围球的中心不可信
			// （传送回来之后 32/33 块会这样），选块已经不用它了，这里只留证据。
			float boundDelta = -1.0f;
			if (hasBody) {
				const float inverse = WorldScaleInverse();
				const auto& bc = node->worldBound.center;
				const float dx = bc.x - body[0] * inverse;
				const float dy = bc.y - body[1] * inverse;
				const float dz = bc.z - body[2] * inverse;
				boundDelta = std::sqrt(dx * dx + dy * dy + dz * dz);
			}

			logger::info("  #{} '{}' stage={} locked={} released={} motion={} quality={} inWorld={} hasClean={}",
				i, node->name.c_str(), static_cast<int>(piece.stage), piece.locked, piece.released,
				motion, quality, InHavokWorld(node) ? "是" : "否", piece.hasCleanBound);
			logger::info("      local=({:.1f},{:.1f},{:.1f}) world=({:.1f},{:.1f},{:.1f})"
						 " liveBoundC=({:.1f},{:.1f},{:.1f}) liveR={:.1f}"
						 " cleanLocalC=({:.1f},{:.1f},{:.1f}) cleanR={:.1f}",
				local.x, local.y, local.z,
				world.x, world.y, world.z,
				node->worldBound.center.x, node->worldBound.center.y, node->worldBound.center.z,
				node->worldBound.radius,
				piece.cleanBoundLocalCenter.x, piece.cleanBoundLocalCenter.y, piece.cleanBoundLocalCenter.z,
				piece.cleanBoundRadius);
			logger::info("      判定用 center=({:.1f},{:.1f},{:.1f}) R={:.1f} body=({}) nodeDelta={:.1f} rotDelta={:.2f}"
						 " boundCenterDelta={:.1f}{}",
				center.x, center.y, center.z, PieceBoundRadius(piece),
				hasBody ? fmt::format("{:.1f},{:.1f},{:.1f}", body[0], body[1], body[2]) : "无",
				NodeBodyOffset(node), BodyRotationDelta(node), boundDelta,
				boundDelta > 200.0f ? "  ← worldBound 中心不可信（选块已改用刚体中心）" : "");
		}
		logger::info("--- 碎块表结束：没有干净包围球 {} 块，Attached 但已是动态 {} 块", noClean, attachedButDynamic);
	}

	// v0.4.29：给一个世界坐标点，打印"包围球表面距离"最好的前 N 块。
	// 专门用来回答"为什么不管打哪儿都选中 f_01"：如果第 1 名的半径/中心离谱，
	// 这里一眼就能看出来。
	void FractureSite::LogPickCandidates(const RE::NiPoint3& a_point, std::size_t a_topN) const
	{
		struct Candidate
		{
			std::size_t index;
			float       distance;
		};
		std::vector<Candidate> list;
		list.reserve(pieces.size());
		for (std::size_t i = 0; i < pieces.size(); ++i) {
			const auto& piece = pieces[i];
			if (!piece.node || !piece.body.hasRigidBody) {
				continue;
			}
			list.push_back(Candidate{ i, PieceSurfaceDistance(i, a_point) });
		}
		std::sort(list.begin(), list.end(), [](const Candidate& a_lhs, const Candidate& a_rhs) {
			return a_lhs.distance < a_rhs.distance;
		});

		const auto count = std::min(a_topN, list.size());
		logger::info("  选块候选（接触点 world=({:.1f},{:.1f},{:.1f})，按包围球表面距离，共 {} 块，前 {} 名）：",
			a_point.x, a_point.y, a_point.z, list.size(), count);
		for (std::size_t k = 0; k < count; ++k) {
			const auto& candidate = list[k];
			const auto& piece = pieces[candidate.index];
			const auto  center = PieceBoundCenter(piece);
			logger::info("    {}. '{}' distance={:.1f} stage={} locked={} released={} center=({:.1f},{:.1f},{:.1f}) R={:.1f}{}",
				k + 1, piece.node->name.c_str(), candidate.distance,
				static_cast<int>(piece.stage), piece.locked, piece.released,
				center.x, center.y, center.z, PieceBoundRadius(piece),
				piece.hasCleanBound ? "" : "  ← 没有干净包围球（用的是 live bound）");
		}
	}

	void FractureSite::SetPieceLocked(std::size_t a_index, bool a_locked, int a_motionSystem)
	{
		if (a_index >= pieces.size()) {
			return;
		}
		pieces[a_index].locked = a_locked;
		pieces[a_index].motionSystem = a_motionSystem;
	}

	bool FractureSite::IsPieceLocked(std::size_t a_index) const
	{
		return a_index < pieces.size() && pieces[a_index].locked;
	}

	int FractureSite::PieceMotionSystemOf(std::size_t a_index) const
	{
		return a_index < pieces.size() ? pieces[a_index].motionSystem : 0;
	}

	void FractureSite::SetOriginalLocalsFromMap(const std::unordered_map<std::string, RE::NiTransform>& a_locals)
	{
		auto lookup = [&](RE::NiAVObject* a_node, RE::NiTransform& a_out) {
			if (!a_node) {
				return false;
			}
			const auto it = a_locals.find(a_node->name.c_str());
			if (it == a_locals.end()) {
				return false;
			}
			a_out = it->second;
			return true;
		};

		if (lookup(intactRoot.get(), intactOriginalLocal)) {
			hasIntactOriginal = true;
		}
		if (lookup(piecesRoot.get(), piecesOriginalLocal)) {
			hasPiecesOriginal = true;
		}
		for (auto& piece : pieces) {
			if (lookup(piece.node.get(), piece.originalLocal)) {
				piece.hasOriginalLocal = true;
			}
		}
	}

	// v0.4.33：可见性也以 NIF 模板为准。见 Fracture.h 的说明。
	void FractureSite::SetOriginalVisibilityFromMap(const std::unordered_map<std::string, bool>& a_hidden)
	{
		auto apply = [&](std::vector<NodeVisibility>& a_nodes) {
			for (auto& entry : a_nodes) {
				if (!entry.node) {
					continue;
				}
				const auto it = a_hidden.find(entry.node->name.c_str());
				if (it != a_hidden.end()) {
					entry.originalHidden = it->second;
				}
			}
		};
		apply(intactNodes);
		apply(pieceNodes);
	}

	// v0.4.34：碰撞层也以 NIF 模板为准。见 Fracture.h 的说明。
	void FractureSite::SetOriginalLayersFromMap(const std::unordered_map<std::string, int>& a_layers)
	{
		auto lookup = [&](RE::NiAVObject* a_node) -> int {
			if (!a_node) {
				return -1;
			}
			const auto it = a_layers.find(a_node->name.c_str());
			return it != a_layers.end() ? it->second : -1;
		};

		if (intactRoot) {
			const int layer = lookup(intactRoot.get());
			if (layer > 0) {
				intactBody.originalLayer = static_cast<RE::COL_LAYER>(layer);
			}
		}
		for (auto& piece : pieces) {
			const int layer = lookup(piece.node.get());
			if (layer > 0) {
				piece.body.originalLayer = static_cast<RE::COL_LAYER>(layer);
			}
		}
	}

	// v0.4.47：判断"子节点的 world 和自己的 local 对不上"（= 这棵子树没被更新过）。
	// 以前写成"子节点 world 等于引用根的 world"，结果对 `otherparts` 这种
	// "网格 local 带补偿偏移、world 恰好落在引用原点"的正常结构产生**永久误报**
	// （日志里每 750ms 刷一次）。现在按精确公式判断：world 应当等于 parent->world * local。
	bool HasStaleChildWorld(RE::NiAVObject* a_node)
	{
		auto* asNode = a_node ? a_node->AsNode() : nullptr;
		if (!asNode) {
			return false;
		}
		const auto& parentWorld = a_node->world;
		for (auto& child : asNode->GetChildren()) {
			if (!child) {
				continue;
			}
			const auto expected = parentWorld * child->local;
			const auto& actual = child->world.translate;
			const float dx = actual.x - expected.translate.x;
			const float dy = actual.y - expected.translate.y;
			const float dz = actual.z - expected.translate.z;
			if (std::sqrt(dx * dx + dy * dy + dz * dz) > 0.5f) {
				return true;  // 子节点的 world 和 local 不一致 → 真的没更新过
			}
		}
		return false;
	}

	// v0.4.40：数一个节点的直接子节点里"可见/总共"各多少（诊断"节点在、网格被藏"）。
	void CountChildrenVisibility(RE::NiAVObject* a_node, std::size_t& a_total, std::size_t& a_visible)
	{
		a_total = 0;
		a_visible = 0;
		if (!a_node) {
			return;
		}
		auto* asNode = a_node->AsNode();
		if (!asNode) {
			return;
		}
		for (auto& child : asNode->GetChildren()) {
			if (!child) {
				continue;
			}
			++a_total;
			if (!child->GetAppCulled()) {
				++a_visible;
			}
		}
	}

	// 打印直接子节点（含类型），用来确认网格到底还在不在。
	void LogChildrenVisibility(RE::NiAVObject* a_node, const char* a_indent)
	{
		auto* asNode = a_node ? a_node->AsNode() : nullptr;
		if (!asNode) {
			return;
		}
		for (auto& child : asNode->GetChildren()) {
			if (!child) {
				logger::info("{}- <空>", a_indent);
				continue;
			}
			const auto& w = child->world.translate;
			logger::info("{}- '{}' {} culled={} world=({:.1f},{:.1f},{:.1f})",
				a_indent, child->name.c_str(), child->GetRTTI() ? child->GetRTTI()->name : "?",
				child->GetAppCulled() ? "是" : "否",
				w.x, w.y, w.z);
		}
	}

	// v0.4.38/39：诊断——列出"引用根节点"的每个直接子节点。
	// 对"普通模型部分（非 _i/_f）读档后消失"这类问题，这行日志能立刻区分：
	//   ① 节点根本不在（引擎没建出来 / NIF 里没有）  ② 在但被 culled（谁干的看时间点）
	//   ③ 在、可见，那"看不见"就是别的原因（位置/材质/包围盒）
	// v0.4.39：以前是"从 _i 往上爬到没有 parent 的节点"，结果爬到了 WorldRoot Node（没用）。
	// 现在按 ownerFormID 反查引用，直接用引用的 Get3D() 当根。
	void FractureSite::LogRootChildren(const char* a_tag) const
	{
		auto* ref = ownerFormID != 0 ? RE::TESForm::LookupByID<RE::TESObjectREFR>(ownerFormID) : nullptr;
		auto* root = ref ? ref->Get3D() : nullptr;
		if (!root) {
			if (intactRoot) {
				logger::info("--- 引用根 <拿不到> [{}]（本单元 _i='{}'），跳过兄弟节点诊断 ---",
					a_tag, intactRoot->name.c_str());
			}
			return;
		}
		auto* asNode = root->AsNode();
		if (!asNode) {
			return;
		}

		const auto& refPos = ref->GetPosition();
		const auto& rootPos = root->world.translate;
		auto&       children = asNode->GetChildren();
		logger::info("--- 引用根 '{}' 的直接子节点 [{}]：{} 个；引用位置=({:.1f},{:.1f},{:.1f}) 根节点world=({:.1f},{:.1f},{:.1f})",
			root->name.c_str(), a_tag, children.size(),
			refPos.x, refPos.y, refPos.z, rootPos.x, rootPos.y, rootPos.z);

		for (std::uint32_t i = 0; i < children.size(); ++i) {
			auto* child = children[i].get();
			if (!child) {
				logger::info("    [{}] <空>", i);
				continue;
			}
			const char* role = "普通模型";
			if (intactRoot && intactRoot.get() == child) {
				role = "_i（本单元）";
			} else if (piecesRoot && piecesRoot.get() == child) {
				role = "_f（本单元）";
			}
			const auto& w = child->world.translate;
			// v0.4.40：再往下数一层——"节点可见但网格被 culled"是最容易骗过眼睛的情况。
			std::size_t total = 0;
			std::size_t visible = 0;
			CountChildrenVisibility(child, total, visible);
			const auto& b = child->worldBound;
			logger::info("    [{}] '{}' {} culled={} 有刚体={} motion={} world=({:.1f},{:.1f},{:.1f})"
						 " boundC=({:.1f},{:.1f},{:.1f}) boundR={:.1f} 直接子={} 可见={}",
				i, child->name.c_str(), role,
				child->GetAppCulled() ? "是" : "否",
				HasRigidBody(child) ? "是" : "否",
				GetMotionType(child),
				w.x, w.y, w.z,
				b.center.x, b.center.y, b.center.z, b.radius,
				total, visible);
			if (total > 0) {
				LogChildrenVisibility(child, "        ");
			}
		}
	}

	// v0.4.42：递归修一棵子树的 world / worldBound。
	// 实测（2026-11-22 15:33 日志）：`otherparts` 自己的 world 是对的，但它那 4 个
	// `otherparts_i_Mesh_N` 的 world 竟然等于**引用根节点**的 world（(17792,-8352,-3552)），
	// 也就是子节点的 world 从来没按 `parent->world * local` 更新过。
	// 渲染用的是 world，所以它们被画在引用原点附近（大概率埋在地形里）→ 看起来"消失了"。
	void FixSubtreeTransforms(RE::NiAVObject* a_node)
	{
		if (!a_node) {
			return;
		}
		if (auto* parent = a_node->parent) {
			a_node->world = parent->world * a_node->local;
		}
		a_node->UpdateWorldBound();
		if (auto* asNode = a_node->AsNode()) {
			for (auto& child : asNode->GetChildren()) {
				FixSubtreeTransforms(child.get());
			}
		}
	}

	// v0.4.43：把模板里每个带刚体节点的 local/layer 存下来（给兄弟节点复位用）。
	void FractureSite::SetSiblingTemplatesFromMap(const std::unordered_map<std::string, RE::NiTransform>& a_locals,
		const std::unordered_map<std::string, int>& a_layers)
	{
		siblingTemplates.clear();
		for (const auto& [name, layer] : a_layers) {
			SiblingTemplate info;
			info.layer = layer;
			if (const auto it = a_locals.find(name); it != a_locals.end()) {
				info.local = it->second;
			} else {
				continue;  // 没有 local 就没法复位，干脆不登记
			}
			siblingTemplates[name] = info;
		}
	}

	namespace
	{
		// v0.4.44：这个刚体的碰撞形状是不是"三角网"（MOPP / BV 树 / 压缩网格）。
		// 为什么只钉这一类：**动态 + 三角网是 Havok 不支持的组合**，引擎把它激活成动态后
		// 一定会出怪事（掉走、乱飞、穿地）。而合法的动态装饰（木桶、牌子）用的是凸包，
		// 判定为 false 就不会被误伤 —— 这正是"只冻结三角网刚体"的规则。
		bool HasTriMeshShape(RE::NiAVObject* a_node)
		{
			auto* hk = GetHavokBody(a_node);
			if (!hk) {
				return false;
			}
			const auto* collidable = hk->GetCollidable();
			if (!collidable) {
				return false;
			}
			const auto* shape = collidable->GetShape();
			if (!shape) {
				return false;
			}
			switch (shape->type) {
			case RE::hkpShapeType::kMOPP:
			case RE::hkpShapeType::kMOPPEmbedded:
			case RE::hkpShapeType::kBVTree:
			case RE::hkpShapeType::kCompressedMesh:
			case RE::hkpShapeType::kExtendedMesh:
				return true;
			default:
				return false;
			}
		}

		// v0.4.48：节点自己的 local 是否已经偏离模板（被物理挪走过）。
		// 实测：引擎把 `otherparts` 激活 → 它掉走、节点 local 被写坏 → 引擎又把刚体改回 FIXED，
		// 这时"当前是动态"这个条件已经不成立，于是我们一直没修，直到引擎再次激活（靠近时）才修。
		// 所以判断要改成"local 和模板不一致"，而不是"是不是动态"。
		bool IsSiblingDisplaced(RE::NiAVObject* a_node, const RE::NiTransform& a_template, float a_tolerance)
		{
			if (!a_node) {
				return false;
			}
			const auto& t = a_node->local.translate;
			const auto& w = a_template.translate;
			const float dx = t.x - w.x;
			const float dy = t.y - w.y;
			const float dz = t.z - w.z;
			if (std::sqrt(dx * dx + dy * dy + dz * dz) > a_tolerance) {
				return true;
			}
			// 旋转也要比：只看位置的话"原地翻倒"会漏掉。
			const auto& a = a_node->local.rotate;
			const auto& b = a_template.rotate;
			float maxDiff = 0.0f;
			for (int r = 0; r < 3; ++r) {
				for (int c = 0; c < 3; ++c) {
					maxDiff = std::max(maxDiff, std::fabs(a.entry[r][c] - b.entry[r][c]));
				}
			}
			return maxDiff > 0.02f;
		}

		// v0.4.43：递归钉住兄弟子树里"作者写成静态、却被引擎激活成动态"的刚体。
		std::size_t PinSiblingSubtree(RE::NiAVObject* a_node, const std::string& a_base,
			const std::unordered_map<std::string, FractureSite::SiblingTemplate>& a_templates,
			std::vector<std::string>& a_pinnedNames)
		{
			if (!a_node) {
				return 0;
			}
			std::size_t pinned = 0;
			if (HasRigidBody(a_node)) {
				const auto it = a_templates.find(a_node->name.c_str());
				if (it != a_templates.end()) {
					const int  current = GetMotionType(a_node);
					// v0.4.48：KEYFRAMED(4) 视为"动画驱动"，一律不碰（避免和动画抢 local）。
					// 其余情况：只要"当前是动态"**或**"节点已被挪离模板位置"，就修。
					// 后者是关键：引擎会在远处把刚体改回 FIXED，但节点姿态已经停在坏掉的地方，
					// 只按"是不是动态"判断会一直不修（表现就是"靠近它才复原"）。
					const bool displaced = IsSiblingDisplaced(a_node, it->second.local, 1.0f);
					// v0.4.44 的收窄规则保留：只处理三角网刚体（动态+三角网本身非法）。
					// 凸包类的合法动态装饰即使"被挪走"也不碰。
					if (HasTriMeshShape(a_node) && current != 4 &&
						(IsDynamicMotionType(current) || displaced)) {
						// 1) 节点拉回模板 local（父节点 world 已在 RepairSiblingBounds 里算好）
						ResetNodeLocal(a_node, it->second.local);
						// 2) 冻结，3) 刚体跟节点对齐，4) 清速度
						(void)SetNodeMotion(a_node, RE::hkpMotion::MotionType::kFixed, false);
						ResetBodyFromNode(a_node);
						ZeroBodyVelocity(a_node);
						if (it->second.layer > 0) {
							SetLayer(a_node, static_cast<RE::COL_LAYER>(it->second.layer));
						}
						a_pinnedNames.push_back(a_node->name.c_str());
						++pinned;
					}
				}
			}
			if (auto* asNode = a_node->AsNode()) {
				for (auto& child : asNode->GetChildren()) {
					pinned += PinSiblingSubtree(child.get(), a_base, a_templates, a_pinnedNames);
				}
			}
			return pinned;
		}
	}

	std::size_t FractureSite::PinSiblingBodies()
	{
		if (siblingTemplates.empty()) {
			return 0;
		}
		auto* ref = ownerFormID != 0 ? RE::TESForm::LookupByID<RE::TESObjectREFR>(ownerFormID) : nullptr;
		auto* root = ref ? ref->Get3D() : nullptr;
		auto* asNode = root ? root->AsNode() : nullptr;
		if (!asNode) {
			return 0;
		}

		std::size_t              pinned = 0;
		std::vector<std::string> names;
		for (auto& childPtr : asNode->GetChildren()) {
			auto* child = childPtr.get();
			if (!child) {
				continue;
			}
			if ((intactRoot && intactRoot.get() == child) || (piecesRoot && piecesRoot.get() == child)) {
				continue;  // 本单元由 ResetTransformsToOriginal / ShowIntact 负责
			}
			pinned += PinSiblingSubtree(child, base, siblingTemplates, names);
		}

		if (pinned > 0) {
			std::string list;
			for (std::size_t i = 0; i < names.size() && i < 6; ++i) {
				list += (i == 0 ? "'" : ", '");
				list += names[i];
				list += "'";
			}
			logger::warn("'{}': 引用下有 {} 个不属于本单元的**三角网**静态刚体被引擎激活成了动态（{}），"
						 "已按 NIF 模板拉回原位并冻结（凸包类的动态装饰不受影响）",
				base, pinned, list);
		}
		return pinned;
	}

	// v0.4.45：兄弟节点体检 = 包围球/子树 world + 三角网刚体钉回。**不碰可见性**。
	void FractureSite::RepairSiblings(bool a_force)
	{
		(void)RepairSiblingBounds(a_force);
		(void)PinSiblingBodies();
	}

	// v0.4.41：修"普通模型部分读档后消失"。
	// 现象与结论：`otherparts` 节点在、`culled=否`，但画面上不见 —— 那剩下的唯一可能
	// 是**渲染用的包围球/包围盒坏了**（引擎按 bound 做视锥剔除，bind 坏了整块就不画）。
	// 我们以前只对 `_i` / `_f` / 碎块调 `UpdateWorldBound()`，兄弟节点从来没碰过。
	// 这里对"引用根的直接子节点里、不属于任何单元"的普通节点补一次 `UpdateWorldBound()`。
	std::size_t FractureSite::RepairSiblingBounds(bool a_force)
	{
		auto* ref = ownerFormID != 0 ? RE::TESForm::LookupByID<RE::TESObjectREFR>(ownerFormID) : nullptr;
		auto* root = ref ? ref->Get3D() : nullptr;
		auto* asNode = root ? root->AsNode() : nullptr;
		if (!asNode) {
			return 0;
		}

		std::size_t repaired = 0;
		for (auto& childPtr : asNode->GetChildren()) {
			auto* child = childPtr.get();
			if (!child) {
				continue;
			}
			if ((intactRoot && intactRoot.get() == child) || (piecesRoot && piecesRoot.get() == child)) {
				continue;  // 本单元的 _i / _f 由 ResetTransformsToOriginal 负责
			}
			const auto& b = child->worldBound;
			const auto& w = child->world.translate;
			const float dx = b.center.x - w.x;
			const float dy = b.center.y - w.y;
			const float dz = b.center.z - w.z;
			const float off = std::sqrt(dx * dx + dy * dy + dz * dz);
			const float oldRadius = b.radius;
			const bool bad = !(b.radius > 0.0f) || !std::isfinite(b.radius) ||
			                 !std::isfinite(off) || off > (b.radius * 4.0f + 512.0f);
			// v0.4.42：不只看它自己 —— 整棵子树都重算 world/bound。
			// 实测子网格的 world 会停在"引用根"的位置（等于没更新过），渲染就会画错地方。
			const bool childStale = HasStaleChildWorld(child);
			// v0.4.45：周期清扫时（a_force=false）只在"确实看起来坏了"才写，
			// 免得每 2 秒去改别人的 world（有动画的节点也不该被反复碰）。
			if (!a_force && !bad && !childStale) {
				continue;
			}
			FixSubtreeTransforms(child);
			++repaired;
			if (bad || childStale) {
				logger::warn("'{}': 普通模型节点 '{}' 的变换/包围球不可信（R={:.1f}，中心离节点 {:.1f}，子节点世界矩阵{}），"
							 "已连子树一起重算（新 R={:.1f}）",
					base, child->name.c_str(), oldRadius, off, childStale ? "未更新" : "看起来正常",
					child->worldBound.radius);
			} else {
				logger::debug("'{}': 普通模型节点 '{}' 已重算子树的 world/bound（R {:.1f} -> {:.1f}）",
					base, child->name.c_str(), oldRadius, child->worldBound.radius);
			}
		}
		return repaired;
	}

	// v0.4.55：碎块几何中心（节点局部空间）。用 cleanBound（复位时从包围球捕获的那份），
	// 没有就退回"实时包围球中心反算"。**不要用节点原点**：实测碎块几何中心离原点可达 ~100 单位。
	bool FractureSite::PieceGeometryLocalCenter(std::size_t a_index, RE::NiPoint3& a_out) const
	{
		if (a_index >= pieces.size() || !pieces[a_index].node) {
			return false;
		}
		const auto& piece = pieces[a_index];
		if (piece.hasCleanBound) {
			a_out = piece.cleanBoundLocalCenter;
			return true;
		}
		a_out = piece.node->world.Invert() * piece.node->worldBound.center;
		return true;
	}

	void FractureSite::RecaptureCleanBounds()
	{
		for (auto& piece : pieces) {
			if (!piece.node) {
				continue;
			}
			piece.node->UpdateWorldBound();
			const auto& wb = piece.node->worldBound;
			if (wb.radius > 0.0f && piece.node->world.scale > 1e-4f) {
				piece.cleanBoundRadius = wb.radius;
				piece.cleanBoundLocalCenter = piece.node->world.Invert() * wb.center;
				piece.hasCleanBound = true;
			}
		}
	}

	void FractureSite::ResetTransformsToOriginal()
	{
		if (piecesRoot && hasPiecesOriginal) {
			ResetNodeLocal(piecesRoot.get(), piecesOriginalLocal);
		}
		if (intactRoot && hasIntactOriginal) {
			ResetNodeLocal(intactRoot.get(), intactOriginalLocal);
			// bFreezeIntact=0 时 _i 的运动类型归 NIF / 物理，这里只摆姿势不动它。
			ResetBodyFromNode(intactRoot.get(), nullptr, Settings::Get().freezeIntact);
		}
		std::size_t resetCount = 0;
		std::size_t conjCount = 0;
		for (auto& piece : pieces) {
			if (!piece.node || !piece.hasOriginalLocal) {
				continue;
			}
			ResetNodeLocal(piece.node.get(), piece.originalLocal);
			bool usedConjugate = false;
			ResetBodyFromNode(piece.node.get(), &usedConjugate);
			if (usedConjugate) {
				++conjCount;
			}
			++resetCount;
		}
		RecaptureCleanBounds();
		if (resetCount > 0) {
			logger::debug("'{}': 已把 {} 块碎块的节点/刚体重置回 NIF 原始变换{}", base, resetCount,
				conjCount > 0 ? fmt::format("（其中 {} 块的旋转用了共轭四元数）", conjCount) : "");
		}
	}

	// v0.4.27：冻结之后核对刚体位置，不在节点位姿上的补一次。
	// 这一步只碰 kAttached（还没释放）的块：已经变成动态的块，模拟中途挪它是禁忌。
	std::size_t FractureSite::RepairAttachedPose()
	{
		std::size_t repaired = 0;
		for (auto& piece : pieces) {
			if (!piece.node || !piece.body.hasRigidBody || !piece.hasOriginalLocal) {
				continue;
			}
			if (piece.released || piece.stage != PieceStage::kAttached) {
				continue;
			}
			// 没冻结成功的块别动：它的位姿归物理管。
			if (IsDynamicMotionType(GetMotionType(piece.node.get()))) {
				continue;
			}
			const float offset = NodeBodyOffset(piece.node.get());
			if (offset < 0.0f || offset <= 1.0f) {
				continue;
			}
			ResetNodeLocal(piece.node.get(), piece.originalLocal);
			ResetBodyFromNode(piece.node.get());
			++repaired;
			logger::debug("  补位：碎块 '{}' 的刚体原本偏离节点 {:.1f} 游戏单位，已按原始变换摆回",
				piece.node->name.c_str(), offset);
		}
		if (repaired > 0) {
			logger::warn("'{}': 冻结后有 {} 块碎块的刚体不在原始位姿上（复位被物理覆盖过），已补位", base, repaired);
			RecaptureCleanBounds();
		}
		return repaired;
	}

	void FractureSite::TickLockedWatchdog()
	{
		for (auto& piece : pieces) {
			if (!piece.locked || !piece.node || !piece.body.hasRigidBody) {
				continue;
			}
			float body[3]{};
			if (!GetBodyWorldPosition(piece.node.get(), body)) {
				continue;
			}
			const int  motion = GetMotionType(piece.node.get());
			const bool dynamic = IsDynamicMotionType(motion);
			if (!piece.lockBaselineValid) {
				piece.lockBaselineBody[0] = body[0];
				piece.lockBaselineBody[1] = body[1];
				piece.lockBaselineBody[2] = body[2];
				piece.lockBaselineValid = true;
				if (dynamic) {
					piece.lockWarned = true;
					logger::warn("⚠ 锁定碎块 '{}' 的基准状态就是动态：motion={}（{}）——它不该被释放",
						piece.node->name.c_str(), motion, MotionName(motion));
				}
				continue;
			}

			const float dx = body[0] - piece.lockBaselineBody[0];
			const float dy = body[1] - piece.lockBaselineBody[1];
			const float dz = body[2] - piece.lockBaselineBody[2];
			const float moved = std::sqrt(dx * dx + dy * dy + dz * dz);
			if (dynamic || moved > 0.5f) {
				if (!piece.lockWarned) {
					piece.lockWarned = true;
					logger::warn("⚠ 锁定碎块 '{}' 动了！motion={}（{}）位移={:.2f} Havok（≈{:.0f} 游戏单位）"
								 "body=({:.1f},{:.1f},{:.1f}) 基准=({:.1f},{:.1f},{:.1f})",
						piece.node->name.c_str(), motion, MotionName(motion), moved, moved * 70.0f,
						body[0], body[1], body[2],
						piece.lockBaselineBody[0], piece.lockBaselineBody[1], piece.lockBaselineBody[2]);
				}
			} else if (moved < 0.05f) {
				// 回到原位：允许下一次再报（例如被别的块撞了一下又弹回来）
				piece.lockWarned = false;
			}
		}
	}

	bool FractureSite::ProbeGround(std::size_t a_index, RE::bhkWorld* a_world, float& a_groundGameZ, float& a_bodyGameZ)
	{
		a_groundGameZ = 0.0f;
		a_bodyGameZ = 0.0f;
		if (a_index >= pieces.size() || !a_world) {
			return false;
		}
		auto* node = pieces[a_index].node.get();
		if (!node) {
			return false;
		}

		float bodyPos[3]{};
		if (!GetBodyWorldPosition(node, bodyPos)) {
			return false;
		}

		float invScale = 70.0f;
		TryEngineCall("bhkWorld::GetWorldScaleInverse", [&]() { invScale = RE::bhkWorld::GetWorldScaleInverse(); });
		if (invScale <= 0.0f) {
			invScale = 70.0f;
		}

		// bodyPos 是 Havok 单位，射线用游戏单位。
		const RE::NiPoint3 bodyGame{ bodyPos[0] * invScale, bodyPos[1] * invScale, bodyPos[2] * invScale };
		const RE::NiPoint3 to{ bodyGame.x, bodyGame.y, bodyGame.z - 256.0f };
		a_bodyGameZ = bodyGame.z;

		// 从刚体上方往下找"地面"。跳过本单元自己的碰撞体（_i 和还没释放的邻居块）。
		float        probeZ = bodyGame.z + 96.0f;
		for (int attempt = 0; attempt < 6; ++attempt) {
			const RE::NiPoint3 from{ bodyGame.x, bodyGame.y, probeZ };
			RE::NiPoint3       normal{};
			RE::NiPoint3       point{};
			auto*              body = PickBodyInWorld(a_world, from, to, &normal, &point);
			if (!body) {
				return false;
			}
			if (OwnsBody(body)) {
				probeZ = point.z - 8.0f;
				if (probeZ <= to.z) {
					return false;
				}
				continue;
			}
			a_groundGameZ = point.z;
			return true;
		}
		return false;
	}

	void FractureSite::LogGroundProbe(const char* a_tag, std::size_t a_index, RE::bhkWorld* a_world)
	{
		if (!Settings::Get().physicsProbe || a_index >= pieces.size()) {
			return;
		}
		auto* node = pieces[a_index].node.get();
		if (!node) {
			return;
		}

		float groundZ = 0.0f;
		float bodyZ = 0.0f;
		if (!ProbeGround(a_index, a_world, groundZ, bodyZ)) {
			logger::info("  [地面探测 {}] '{}': 脚下没打到任何碰撞体（射线起点可能已经在碰撞体里面）",
				a_tag, node->name.c_str());
			return;
		}

		const float gap = bodyZ - groundZ;
		logger::info("  [地面探测 {}] '{}': bodyZ={:.1f} 地面Z={:.1f} 距地面={:.1f}{}",
			a_tag, node->name.c_str(), bodyZ, groundZ, gap,
			gap < -1.0f ? "  <<< 刚体中心已经在地面以下" : "");
	}

	bool FractureSite::LiftAboveGround(std::size_t a_index, RE::bhkWorld* a_world)
	{
		if (a_index >= pieces.size() || !a_world) {
			return false;
		}
		auto* node = pieces[a_index].node.get();
		if (!node) {
			return false;
		}

		float groundZ = 0.0f;
		float bodyZ = 0.0f;
		if (!ProbeGround(a_index, a_world, groundZ, bodyZ)) {
			return false;
		}

		// 已经在地面之上就什么都不做。
		constexpr float kClearance = 2.0f;
		if (bodyZ >= groundZ + kClearance) {
			return false;
		}

		const float lift = (groundZ + kClearance) - bodyZ;

		float bodyPos[3]{};
		if (!GetBodyWorldPosition(node, bodyPos)) {
			return false;
		}
		float invScale = 70.0f;
		TryEngineCall("bhkWorld::GetWorldScaleInverse", [&]() { invScale = RE::bhkWorld::GetWorldScaleInverse(); });
		if (invScale <= 0.0f) {
			invScale = 70.0f;
		}

		if (auto* bhk = GetBhkRigidBody(node)) {
			RE::hkVector4 position{ bodyPos[0], bodyPos[1], bodyPos[2] + lift / invScale, 0.0f };
			if (TryEngineCall("bhkRigidBody::SetPosition", [&]() { bhk->SetPosition(position); })) {
				logger::info("  [地面修正] '{}': 刚体 z={:.1f} 在地面 z={:.1f} 之下，抬升 {:.1f} 游戏单位",
					node->name.c_str(), bodyZ, groundZ, lift);
				return true;
			}
		}
		return false;
	}

	bool FractureSite::ReleasePiece(std::size_t a_index, RE::bhkWorld* a_world, const LaunchSpec* a_launch,
		const RE::NiPoint3* a_popDir)
	{
		if (a_index >= pieces.size()) {
			return false;
		}

		auto& piece = pieces[a_index];
		if (piece.released) {
			return false;
		}
		// v0.4.24：NIF 里把运动系统写成 FIXED/KEYFRAMED（不是 1/2/3 动态）的块永久静止。
		if (piece.locked) {
			logger::debug("碎块 '{}' 的 NIF 运动系统={}（非动态），保持静止、不释放",
				piece.node ? piece.node->name.c_str() : "?", piece.motionSystem);
			return false;
		}
		piece.released = true;
		piece.stage = PieceStage::kDetaching;
		piece.releasedAt = std::chrono::steady_clock::now();
		piece.probesDone = 0;
		piece.probePending = Settings::Get().physicsProbe;

		if (!piece.node || !piece.body.hasRigidBody) {
			logger::warn("  碎块 '{}' 没有刚体，只能做视觉切换", piece.node ? piece.node->name.c_str() : "?");
			return false;
		}

		auto* node  = piece.node.get();
		auto* world = a_world ? a_world : GetWorldFromNode(node);

		if (Settings::Get().physicsProbe) {
			logger::info("  [释放前] '{}': {}", node->name.c_str(), DescribePhysics(a_index));
		}

		// 切动态之前先确认这块不在"地形里面"：静态网格没有内部，从内部出发的刚体
		// 不会产生接触，切动态后只会一路穿地掉下去。这一步必须在 SetMotionType 之前做。
		(void)LiftAboveGround(a_index, world);

		// 切成动态。引擎会在这一步把 collidable 的 quality 还原成 NIF 里写的值
		// （冻结成 static 的时候它被改成了 INVALID(0)，所以切换之前读到的永远不是真值）。
		const int before = GetMotionType(node);
		bool      ok = SetNodeMotion(node, RE::hkpMotion::MotionType::kDynamic, true);
		if (GetMotionType(node) == before) {
			// 没变化时再补一枪：先唤醒，再切一次
			WakeNode(node);
			ok = SetNodeMotion(node, RE::hkpMotion::MotionType::kDynamic, true);
		}

		// quality 由 NIF 说了算：只有它仍停在"静态档"(0/1/2) 时才兜底补成 MOVING(4)。
		// 静态档和地形（地形同样是静态档）之间会被 Havok 当成静态-静态对整对跳过，
		// 表现就是碎块变成动态后完全没有碰撞、直接穿地。这里必须在 SetMotionType 之后读。
		int quality = GetQualityType(node);
		if (quality >= 0 && quality < 3) {
			(void)SetQualityType(node, 4);
			logger::warn("  碎块 '{}' 的 NIF quality 是静态档({}={})，运行期兜底补成 MOVING(4)",
				node->name.c_str(), quality, QualityName(quality));
			quality = GetQualityType(node);
		}

		WakeNode(node);

		const int motionAfter = GetMotionType(node);
		logger::info("  释放碎块 '{}': motion {} -> {} quality={}({})（{}）",
			node->name.c_str(), before, motionAfter, quality, QualityName(quality), ok ? "ok" : "未生效");

		// v0.4.93（B1 脱槽）：变成动态后先沿发射方向平移一点点，脱离与邻居的重叠体积。
		// 为什么需要：cell fracture 的凸包互相共面/轻微穿插，Havok 解穿透会把刚变动态的块按回去，
		// 实测速度 350~1000 单位/秒的块 0.7 秒只走 0.3 单位、自旋从 1000°/s 掉到个位数。
		// 先"脱槽"再给速度，块就能真正飞出去。
		const auto& popSettings = Settings::Get();
		// v0.4.98：脱槽只由调用点给的 a_popDir 决定（不再依赖 LaunchSpec）。
		// 这样 bChainLaunch=0（连锁块没有初速度）时，只要 bChainPopOut=1 仍然会脱槽。
		if (popSettings.launchPopOut && a_popDir && popSettings.launchPopOutDistance > 0.0f) {
			const auto& v = *a_popDir;
			const float vlen = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
			if (vlen > 1e-3f) {
				RE::NiPoint3 dir{ v.x / vlen, v.y / vlen, v.z / vlen };
				float        bodyPos[3]{};
				if (GetBodyWorldPosition(node, bodyPos)) {
					if (auto* bhk = GetBhkRigidBody(node)) {
						float invScale = 70.0f;
						TryEngineCall("bhkWorld::GetWorldScaleInverse", [&]() { invScale = RE::bhkWorld::GetWorldScaleInverse(); });
						if (invScale <= 0.0f) {
							invScale = 70.0f;
						}
						const float step = popSettings.launchPopOutDistance / invScale;
						RE::hkVector4 position{ bodyPos[0] + dir.x * step, bodyPos[1] + dir.y * step,
							bodyPos[2] + dir.z * step, 0.0f };
						if (TryEngineCall("bhkRigidBody::SetPosition(脱槽)", [&]() { bhk->SetPosition(position); })) {
							logger::debug("  [脱槽] '{}': 沿 ({:.2f},{:.2f},{:.2f}) 平移 {:.1f} 游戏单位",
								node->name.c_str(), dir.x, dir.y, dir.z, popSettings.launchPopOutDistance);
						}
					}
				}
			}
		}

		// 受力弹射：只在"静态 → 动态"这一刻做一次。
		if (a_launch && a_launch->valid) {
			if (auto* bhk = GetBhkRigidBody(node)) {
				TryEngineCall("bhkRigidBody::SetLinearVelocity", [&]() {
					bhk->SetLinearVelocity(RE::hkVector4{ a_launch->velocity.x, a_launch->velocity.y, a_launch->velocity.z, 0.0f });
				});
				TryEngineCall("bhkRigidBody::SetAngularVelocity", [&]() {
					bhk->SetAngularVelocity(RE::hkVector4{ a_launch->angular.x, a_launch->angular.y, a_launch->angular.z, 0.0f });
				});
				// [DEBUG-spin] v0.4.86：读回刚体里真实的自旋，确认 SetAngularVelocity 真的生效。
				if (auto* hk = GetHavokBody(node)) {
					// hkVector4 只有 quad（__m128），没有 x/y/z 成员；这里只读模长。
					const float mag = hk->motion.angularVelocity.Length3();
					logger::info("  [DEBUG-spin] '{}': 设定=({:.2f},{:.2f},{:.2f}) rad/s，读回 |w|={:.2f} rad/s = {:.0f} 度/秒",
						node->name.c_str(),
						a_launch->angular.x, a_launch->angular.y, a_launch->angular.z,
						mag, mag / 0.017453292f);
				} else {
					logger::info("  [DEBUG-spin] '{}': 拿不到 Havok body，无法读回", node->name.c_str());
				}
				if (Settings::Get().physicsProbe) {
					logger::info("  弹射 '{}': 方向来源={} 速度=({:.2f},{:.2f},{:.2f}) 自旋=({:.2f},{:.2f},{:.2f})",
						node->name.c_str(), a_launch->source,
						a_launch->velocity.x, a_launch->velocity.y, a_launch->velocity.z,
						a_launch->angular.x, a_launch->angular.y, a_launch->angular.z);
				}
			}
		}

		if (Settings::Get().physicsProbe) {
			logger::info("  [释放后] '{}': {}", node->name.c_str(), DescribePhysics(a_index));
			// 刚切动态这一刻：这块脚下有没有地面、离地多远。穿地就从这一行看起。
			LogGroundProbe("释放时", a_index, world);
		}

		piece.stage = ok ? PieceStage::kDetached : PieceStage::kAttached;
		return ok;
	}

	float FractureSite::NodeBodyOffset(RE::NiAVObject* a_node) const
	{
		float body[3]{};
		if (!a_node || !GetBodyWorldPosition(a_node, body)) {
			return -1.0f;
		}
		const float inverse = WorldScaleInverse();
		const auto& world = a_node->world.translate;
		const float dx = body[0] * inverse - world.x;
		const float dy = body[1] * inverse - world.y;
		const float dz = body[2] * inverse - world.z;
		return std::sqrt(dx * dx + dy * dy + dz * dz);
	}

	std::string FractureSite::DescribePhysics(std::size_t a_index) const
	{
		auto* node = PieceNodeAt(a_index);
		if (!node) {
			return "节点为空";
		}
		auto* hk = GetHavokBody(node);
		if (!hk) {
			return "没有 Havok 刚体";
		}

		const int motion = static_cast<int>(hk->motion.type.get());
		const auto* collidable = hk->GetCollidable();
		const int  quality = collidable ? static_cast<int>(collidable->broadPhaseHandle.objectQualityType) : -1;
		const std::uint32_t filter = collidable ? collidable->broadPhaseHandle.collisionFilterInfo : 0;
		const int  layer = static_cast<int>(filter & 0x7F);
		const int  group = static_cast<int>((filter >> 8) & 0xFF);
		const auto flags = GetCollisionObjectFlags(node);

		float body[3]{};
		(void)GetBodyWorldPosition(node, body);
		const float offset = NodeBodyOffset(node);
		// v0.4.27：日志里一直只有位置（nodeDelta），旋转从来没被核对过。
		// rotDelta = 刚体旋转和节点世界旋转的最大元素差；正常情况下应该是 0.00。
		const float rotDelta = BodyRotationDelta(node);
		const auto* velocity = reinterpret_cast<const float*>(std::addressof(hk->motion.linearVelocity));
		// v0.4.87：自旋也要在复核时能看到（之前只打线速度，无法判断自旋是不是被引擎吃掉）。
		const float spinMag = hk->motion.angularVelocity.Length3();

		return fmt::format(
			"motion={}({}) quality={}({}) layer={}/{} inWorld={} colFlags={:#x} body=({:.1f},{:.1f},{:.1f}) nodeDelta={:.1f} rotDelta={:.2f} vel=({:.2f},{:.2f},{:.2f}) |w|={:.2f}rad/s({:.0f}度/秒)",
			MotionName(motion), motion,
			QualityName(quality), quality,
			layer, group,
			hk->world ? "是" : "否",
			flags,
			body[0], body[1], body[2],
			offset,
			rotDelta,
			velocity[0], velocity[1], velocity[2],
			spinMag, spinMag / 0.017453292f);
	}

	void FractureSite::LogPhysicsReport(const char* a_tag) const
	{
		std::size_t inWorld = 0;
		std::size_t dynamic = 0;
		std::size_t quality[] = { 0, 0, 0, 0, 0, 0 };  // INVALID/FIXED/KEYFRAMED/DEBRIS/MOVING/CRITICAL
		std::size_t qualityOther = 0;

		for (std::size_t i = 0; i < pieces.size(); ++i) {
			const auto& piece = pieces[i];
			if (!piece.node || !piece.body.hasRigidBody) {
				continue;
			}
			if (InHavokWorld(piece.node.get())) {
				++inWorld;
			}
			if (IsDynamicMotionType(GetMotionType(piece.node.get()))) {
				++dynamic;
			}
			const int q = GetQualityType(piece.node.get());
			if (q >= 0 && q <= 5) {
				++quality[q];
			} else {
				++qualityOther;
			}
		}

		logger::info("  [物理汇总 {}] '{}': {}/{} 块在 Havok 世界，{} 块动态；quality: 静态档(INVALID+FIXED)={} KEYFRAMED={} DEBRIS={} MOVING={} CRITICAL={} 其他={}",
			a_tag, base, inWorld, pieces.size(), dynamic,
			quality[0] + quality[1], quality[2], quality[3], quality[4], quality[5], qualityOther);

		if (inWorld < pieces.size()) {
			logger::warn("  有 {}/{} 块碎块根本没有进 Havok 世界：这些块永远不会动（特效也会跟着卡在半空）",
				pieces.size() - inWorld, pieces.size());
		}
	}

	void FractureSite::TickProbes()
	{
		if (!Settings::Get().physicsProbe) {
			return;
		}
		// 两次复核：0.7s（有没有开始掉）和 2.5s（有没有停在地面上/穿地掉了）。
		static constexpr std::chrono::milliseconds kProbeDelays[] = {
			std::chrono::milliseconds(700),
			std::chrono::milliseconds(2500)
		};
		static constexpr const char* kProbeTags[] = { "复核 0.7s", "复核 2.5s" };

		const auto now = std::chrono::steady_clock::now();
		for (std::size_t i = 0; i < pieces.size(); ++i) {
			auto& piece = pieces[i];
			if (!piece.probePending || !piece.node) {
				continue;
			}
			if (piece.probesDone >= 2 || now - piece.releasedAt < kProbeDelays[piece.probesDone]) {
				continue;
			}

			const int stage = piece.probesDone++;
			if (piece.probesDone >= 2) {
				piece.probePending = false;
			}

			const float offset = NodeBodyOffset(piece.node.get());
			logger::info("  [{}] '{}': {}", kProbeTags[stage], piece.node->name.c_str(), DescribePhysics(i));

			// 同一条复核里再打一行"脚下有没有地面"：穿地的块会显示刚体已经在地面以下。
			LogGroundProbe(kProbeTags[stage], i, GetWorldFromNode(piece.node.get()));

			if (stage > 0) {
				continue;  // 第二次只记录，不再修复
			}

			// 复核时状态仍然不对（没进世界 / quality 还是静态档）只记录，不再改任何物理状态：
			// 这块已经变成动态了，模拟中途动它比让它掉下去更糟。
			const bool inWorld = InHavokWorld(piece.node.get());
			const int  quality = GetQualityType(piece.node.get());
			if (!inWorld || (quality >= 0 && quality < 3)) {
				logger::warn("  碎块 '{}' 复核不合格（inWorld={} quality={}({})）：这块的碰撞可能没生效",
					piece.node->name.c_str(), inWorld ? "是" : "否", quality, QualityName(quality));
			}

			if (offset > 8.0f) {
				logger::warn("  碎块 '{}' 的网格节点没跟上刚体（偏差 {:.1f} 单位）：引擎没有把刚体位姿同步回节点，"
					"可尝试 bSetSyncFlag=1（给碰撞对象加 SYNC_ON_UPDATE）或 bManualSync=1",
					piece.node->name.c_str(), offset);
			}
		}
	}

	std::size_t FractureSite::ReleaseAlongRay(const AimRay& a_ray, float a_radius)
	{
		if (pieces.empty()) {
			return 0;
		}

		// 每块到射线的"垂直距离"和"沿射线距离"，用来挑最近的一块。
		struct Score
		{
			std::size_t index;
			float       along;
			float       perp;
		};
		std::vector<Score> scores;
		scores.reserve(pieces.size());

		for (std::size_t i = 0; i < pieces.size(); ++i) {
			const auto& piece = pieces[i];
			if (piece.released || !piece.node || !piece.body.hasRigidBody) {
				continue;
			}
			const auto  center = PieceBoundCenter(piece);
			const auto  delta = center - a_ray.start;
			const float along = delta.x * a_ray.direction.x + delta.y * a_ray.direction.y + delta.z * a_ray.direction.z;
			if (along < 0.0f) {
				continue;
			}
			const float sx = delta.x - along * a_ray.direction.x;
			const float sy = delta.y - along * a_ray.direction.y;
			const float sz = delta.z - along * a_ray.direction.z;
			const float perp = std::sqrt(sx * sx + sy * sy + sz * sz);
			// 必须真的打在碎块的包围球上才作数，否则会选中射线旁边更近的块
			if (perp > PieceBoundRadius(piece) + 8.0f) {
				continue;
			}
			scores.push_back(Score{ i, along, perp });
		}

		if (scores.empty()) {
			return 0;
		}

		std::size_t released = 0;
		if (a_radius > 0.0f) {
			for (const auto& score : scores) {
				if (score.perp <= a_radius && ReleasePiece(score.index, cellWorld)) {
					++released;
				}
			}
		} else {
			const auto best = std::min_element(scores.begin(), scores.end(), [](const Score& a_lhs, const Score& a_rhs) {
				if (std::abs(a_lhs.perp - a_rhs.perp) > 1.0f) {
					return a_lhs.perp < a_rhs.perp;
				}
				return a_lhs.along < a_rhs.along;
			});
			if (best != scores.end() && ReleasePiece(best->index, cellWorld)) {
				released = 1;
			}
		}
		return released;
	}

	void FractureSite::SetVisible(std::vector<NodeVisibility>& a_nodes, bool a_visible)
	{
		for (auto& entry : a_nodes) {
			if (!entry.node) {
				continue;
			}
			entry.node->SetAppCulled(a_visible ? entry.originalHidden : true);
		}
	}

	void FractureSite::ShowIntact()
	{
		// v0.4.26：读档/回到 cell 后，先把节点和刚体拉回 NIF 原始变换。
		ResetTransformsToOriginal();
		SetVisible(intactNodes, true);
		SetVisible(pieceNodes, false);

		if (intactBody.hasRigidBody) {
			// v0.4.34：kNonCollidable 不可能是完整模型的"原始层"（那是 ShowFractured 设的）。
			// 碎块态下 Discover 会把 15 快照成原层，恢复完整模型后就变成"看得见、没碰撞"。
			if (intactBody.originalLayer == RE::COL_LAYER::kNonCollidable) {
				intactBody.originalLayer = RE::COL_LAYER::kStatic;
				logger::warn("'{}': 完整模型的\"原始碰撞层\"是 kNonCollidable（多半是碎块态快照），已按 kStatic(1) 恢复", base);
			}
			// 已经是原始层时不要再调 SetCollisionLayer：某些 NIF 的 body filter
			// 会在这次调用里被重写，导致完整模型碰撞失效。
			SetLayer(intactRoot.get(), intactBody.originalLayer);
			// NIF 里 _i 的刚体可能是"动态"的，不冻结的话它会自己掉下去，
			// 引擎还会带着整个引用的根节点一起动（表现为"整个模型一起动了"）。
			// bFreezeIntact=0 时不碰它，完全按 NIF 里的运动系统来。
			if (Settings::Get().freezeIntact) {
				(void)SetNodeMotion(intactRoot.get(), RE::hkpMotion::MotionType::kFixed, false);
			} else if (Settings::Get().physicsProbe) {
				logger::info("  [物理汇总 完整模型] '{}_i': 未冻结（bFreezeIntact=0），运动类型保持 NIF 里的 {}",
					base, GetMotionType(intactRoot.get()));
			}
		}

		std::size_t hiddenCount = 0;
		std::size_t layerOkCount = 0;
		std::size_t frozenCount = 0;
		for (auto& piece : pieces) {
			piece.released = false;
			piece.stage = PieceStage::kAttached;
			piece.probePending = false;
			piece.probesDone = 0;
			piece.lockBaselineValid = false;
			piece.lockWarned = false;
			if (!piece.body.hasRigidBody) {
				continue;
			}
			// 碎块不可见时也不该挡路：先挪出碰撞层，再逐块冻结。
			SetLayer(piece.node.get(), RE::COL_LAYER::kNonCollidable);
			if (SetNodeMotion(piece.node.get(), RE::hkpMotion::MotionType::kFixed, false)) {
				++frozenCount;
			}
			if (piece.locked) {
				const int motion = GetMotionType(piece.node.get());
				if (motion != static_cast<int>(RE::hkpMotion::MotionType::kFixed)) {
					logger::warn("⚠ 锁定碎块 '{}' 冻结失败：motion={}（{}），预期 5(FIXED)",
						piece.node->name.c_str(), motion, MotionName(motion));
				}
			}
			++hiddenCount;
			if (GetLayer(piece.node.get()) == static_cast<int>(RE::COL_LAYER::kNonCollidable)) {
				++layerOkCount;
			}
		}

		if (hiddenCount > 0) {
			logger::debug("  _f 碰撞层：{}/{} 块已切到 kNonCollidable，{}/{} 块已冻结",
				layerOkCount, hiddenCount, frozenCount, hiddenCount);
		}

		// v0.4.27：冻结之后再核对一遍位姿（复位时碎块可能还是动态态，写入被物理覆盖）。
		(void)RepairAttachedPose();

		// v0.4.29：诊断表。对比"第一次进入 cell"和"传送回来之后"就靠这两张表。
		if (Settings::Get().physicsProbe) {
			LogPieceTable("ShowIntact 后");
		}

		// v0.4.33：自愈。完整模型不该是隐藏的；如果它仍然是 culled，
		// 说明可见性快照来自"碎块态"（读档 / 进出邻近 cell 复用了同一份 3D 时会发生）。
		// 宁可多显示一次，也不要让整面墙凭空消失。
		if (intactRoot && intactRoot->GetAppCulled()) {
			intactRoot->SetAppCulled(false);
			logger::warn("'{}': 完整模型在 ShowIntact 后仍是隐藏的，已强制显示（可见性快照可能取自碎块态）", base);
		}

		// v0.4.45：兄弟节点体检（包围球 + 三角网刚体钉回），3D 附着时无条件做一遍。
		RepairSiblings(true);

		// v0.4.38：诊断——完整模型的兄弟节点（普通模型部分）现在是什么状态。
		if (Settings::Get().physicsProbe) {
			LogRootChildren("ShowIntact 后");
		}

		fractured = false;
	}

	void FractureSite::ShowFractured()
	{
		// v0.4.26：进入碎块态之前也重置一次，保证碎块出现在 NIF 原位而不是存档里的散落位置。
		ResetTransformsToOriginal();
		SetVisible(intactNodes, false);
		SetVisible(pieceNodes, true);

		if (intactBody.hasRigidBody) {
			SetLayer(intactRoot.get(), RE::COL_LAYER::kNonCollidable);
			// 隐藏后保持固定（即使 bFreezeIntact=0 也这样）：否则隐藏的刚体会继续下坠，
			// 引擎会连带把碎块所在的整份引用一起拖走。
			(void)SetNodeMotion(intactRoot.get(), RE::hkpMotion::MotionType::kFixed, false);

			// 诊断：隐藏后的完整模型必须真的退出碰撞，否则碎块是被关在一个实心壳里，
			// 再大的力度也飞不出来（表现为"推一下就卡住"）。
			if (Settings::Get().physicsProbe) {
				logger::info("  [物理汇总 隐藏完整模型] '{}_i': layer={}（期望 15=NONCOLLIDABLE），motion={}",
					base, GetLayer(intactRoot.get()), GetMotionType(intactRoot.get()));
			}
		}

		std::size_t shownCount = 0;
		std::size_t layerOkCount = 0;
		std::size_t fixedCount = 0;
		std::size_t bogusLayerCount = 0;

		for (auto& piece : pieces) {
			if (!piece.body.hasRigidBody) {
				continue;
			}
			// 只恢复 NIF 里原本的碰撞层，不再使用插件配置改层。
			auto originalLayer = piece.body.originalLayer;
			// v0.4.34：kNonCollidable 不可能是"原始层"（那是插件自己设的）。
			// 碎块态下 Discover 会把 15 当成原层快照下来，结果碎块一释放就没有碰撞。
			if (originalLayer == RE::COL_LAYER::kNonCollidable) {
				originalLayer = RE::COL_LAYER::kStatic;
				piece.body.originalLayer = originalLayer;
				++bogusLayerCount;
			}
			SetLayer(piece.node.get(), originalLayer);
			if (Settings::Get().setSyncFlag) {
				SetCollisionFlags(piece.node.get(), true);
			}
			piece.released = false;
			piece.stage = PieceStage::kAttached;
			piece.lockBaselineValid = false;
			piece.lockWarned = false;
			if (SetNodeMotion(piece.node.get(), RE::hkpMotion::MotionType::kFixed, false)) {
				++fixedCount;
			}
			if (piece.locked) {
				const int motion = GetMotionType(piece.node.get());
				if (motion != static_cast<int>(RE::hkpMotion::MotionType::kFixed)) {
					logger::warn("⚠ 锁定碎块 '{}' 冻结失败：motion={}（{}），预期 5(FIXED)",
						piece.node->name.c_str(), motion, MotionName(motion));
				}
			}
			if (GetLayer(piece.node.get()) == static_cast<int>(originalLayer)) {
				++layerOkCount;
			}
			++shownCount;
		}

		if (shownCount > 0) {
			logger::info("  进入碎块态：{} 块（碰撞层 {}/{} 保持 NIF 原层，{}/{} 已固定）",
				shownCount, layerOkCount, shownCount, fixedCount, shownCount);
		}
		if (bogusLayerCount > 0) {
			logger::warn("'{}': {} 块碎块的\"原始碰撞层\"是 kNonCollidable（多半是碎块态快照），已按 kStatic(1) 恢复",
				base, bogusLayerCount);
		}

		// v0.4.27：冻结之后再核对一遍位姿。这一击的碎块位姿就是从这里开始算的，
		// 一旦有块没摆正，整场碎裂看起来就会"歪"。
		(void)RepairAttachedPose();

		// v0.4.29：诊断表（进入碎块态这一刻的 33 块数据）。
		if (Settings::Get().physicsProbe) {
			LogPieceTable("ShowFractured 后");
		}

		// v0.4.33：自愈。进入碎块态之后**至少要有一块看得见**，否则就是
		// "攻击后墙直接消失"（可见性快照取自完整态时会发生）。这里全部强制显示。
		{
			std::size_t visible = 0;
			std::size_t total = 0;
			for (auto& entry : pieceNodes) {
				if (!entry.node) {
					continue;
				}
				++total;
				if (!entry.node->GetAppCulled()) {
					++visible;
				}
			}
			if (total > 0 && visible == 0) {
				for (auto& entry : pieceNodes) {
					if (entry.node) {
						entry.node->SetAppCulled(false);
					}
				}
				logger::warn("'{}': 碎块态没有任何可见节点，已强制显示全部 {} 个（可见性快照可能取自完整态）", base, total);
			}
		}

		if (!cellWorld) {
			cellWorld = GetWorldFromNode(piecesRoot.get());
		}
		if (Settings::Get().physicsProbe) {
			LogPhysicsReport("进入碎块态");
		}

		fractured = true;
	}

	void FractureSite::WakePieces()
	{
		for (auto& piece : pieces) {
			if (piece.released && piece.body.hasRigidBody) {
				WakeNode(piece.node.get());
			}
		}
	}

	void FractureSite::SyncPiecesFromBodies()
	{
		RE::NiUpdateData update;
		update.time = 0.0f;
		update.flags = RE::NiUpdateData::Flag::kDirty;

		float invScale = 1.0f;
		TryEngineCall("bhkWorld::GetWorldScaleInverse", [&]() {
			invScale = RE::bhkWorld::GetWorldScaleInverse();
		});

		for (auto& piece : pieces) {
			if (!piece.body.hasRigidBody) {
				continue;
			}
			auto* node = piece.node.get();
			auto* bhk = GetBhkRigidBody(node);
			if (!node || !bhk) {
				continue;
			}

			RE::hkTransform transform;
			if (!TryEngineCall("bhkRigidBody::GetTransform", [&]() { bhk->GetTransform(transform); })) {
				continue;
			}

			const auto* t = reinterpret_cast<const float*>(std::addressof(transform.translation));
			const RE::NiPoint3 parentPos = node->parent ? node->parent->world.translate : RE::NiPoint3{};

			node->local.translate = RE::NiPoint3{
				t[0] * invScale - parentPos.x,
				t[1] * invScale - parentPos.y,
				t[2] * invScale - parentPos.z
			};

			TryEngineCall("NiAVObject::Update", [&]() { node->Update(update); });
		}
	}

	std::vector<std::unique_ptr<FractureSite>> Discover(RE::NiAVObject* a_root, const Settings& a_settings)
	{
		std::vector<std::unique_ptr<FractureSite>> sites;
		if (!a_root) {
			return sites;
		}

		std::vector<RE::NiAVObject*> nodes;
		CollectNodes(a_root, nodes);

		std::unordered_set<RE::NiAVObject*> claimed;

		for (auto* node : nodes) {
			if (!node || claimed.contains(node)) {
				continue;
			}

			const auto name = NodeName(node);
			if (!EndsWith(name, a_settings.intactSuffix)) {
				continue;
			}

			const auto base = std::string{ name.substr(0, name.size() - a_settings.intactSuffix.size()) };
			if (base.empty()) {
				continue;
			}
			const auto piecesName = base + a_settings.fractureSuffix;

			auto* piecesRoot = FindSibling(node, piecesName);
			if (!piecesRoot) {
				piecesRoot = FindInList(nodes, piecesName);
			}
			if (!piecesRoot || piecesRoot == node) {
				logger::warn("节点 '{}' 声明为完整模型，但找不到对应的 '{}' 节点，已跳过", name, piecesName);

				// 诊断：把运行期场景图里的节点名打一遍（每个引用只打一次）。
				// 引擎和 NIF 解析器对同一个文件的理解可能不同（例如手工粘贴碰撞块后
				// 子树在运行期消失），这行日志能直接看出引擎到底看到了什么。
				if (Settings::Get().physicsProbe) {
					static std::unordered_set<const void*> s_dumpedRoots;
					if (s_dumpedRoots.insert(a_root).second) {
						logger::info("  [诊断] 运行期场景图共 {} 个节点，名字如下（最多 80 个）：", nodes.size());
						std::size_t shown = 0;
						for (auto* each : nodes) {
							if (!each) {
								continue;
							}
							logger::info("    - '{}'", NodeName(each));
							if (++shown >= 80) {
								logger::info("    ...（还有 {} 个未列出）", nodes.size() - shown);
								break;
							}
						}
					}
				}
				continue;
			}

			auto site = std::make_unique<FractureSite>();
			site->base = base;
			site->intactRoot.reset(node);
			site->piecesRoot.reset(piecesRoot);
			// v0.4.26：实例的 local 先做兜底；随后 FractureSystem 会用 NIF 模板覆盖。
			site->intactOriginalLocal = node->local;
			site->hasIntactOriginal = true;
			site->piecesOriginalLocal = piecesRoot->local;
			site->hasPiecesOriginal = true;

			CollectNodeVisibility(node, site->intactNodes);
			CollectNodeVisibility(piecesRoot, site->pieceNodes);

			site->intactBody.hasRigidBody = HasRigidBody(node);
			if (site->intactBody.hasRigidBody) {
				TryEngineCall("NiAVObject::GetCollisionLayer", [&]() {
					site->intactBody.originalLayer = node->GetCollisionLayer();
				});
			}

			// v0.4.37：完整模型必须是"一个碰撞体"。
			// 插件只管理 `_i` 节点**自己**那颗刚体（换层 / 冻结 / 复位），子节点自带的碰撞体
			// 既不会被换层也不会被冻结 —— 隐藏完整模型后它们仍然是可碰撞的隐形墙，
			// 而且 OwnsBody() 不认识它们（射线打在它们身上会反复穿透重试，甚至算不出接触点）。
			// 这里只做诊断，不改行为。
			{
				std::vector<std::string> extraBodies;
				if (auto* asNode = node->AsNode()) {
					for (auto& child : asNode->GetChildren()) {
						CollectChildBodyNames(child.get(), extraBodies);
					}
				}
				if (!extraBodies.empty()) {
					std::string names;
					for (std::size_t i = 0; i < extraBodies.size() && i < 6; ++i) {
						names += (i == 0 ? "'" : ", '");
						names += extraBodies[i];
						names += "'";
					}
					if (extraBodies.size() > 6) {
						names += fmt::format(" …共 {} 个", extraBodies.size());
					}
					logger::warn("'{}': 完整模型 '{}' 的子树里有 {} 个带碰撞体的子节点（{}）——"
								 "插件只管理 '{}' 自己那颗刚体，隐藏完整模型后这些碰撞体仍然存在（会变成隐形墙）；"
								 "建议把它们的碰撞合并成 '{}' 上的单颗刚体",
						base, name, extraBodies.size(), names, name, name);
					if (!site->intactBody.hasRigidBody) {
						logger::warn("'{}': 完整模型 '{}' 自己没有碰撞体、只有子节点有 —— 隐藏后无法退出碰撞，"
									 "碎块会被关在看不见的实心壳里；请给 '{}' 加一颗覆盖全部形状的碰撞体",
							base, name, name);
					}
				} else if (!site->intactBody.hasRigidBody) {
					logger::warn("'{}': 完整模型 '{}' 没有碰撞体（也没有带碰撞的子节点）——"
								 "命中定位只能靠玩家瞄准射线，可能打不出接触点",
						base, name);
				}
			}

			// _f 节点自身可能带碰撞（单块碎块的情形），子 NiNode 各带一块碰撞。
			auto addPiece = [&site](RE::NiAVObject* a_piece) {
				PieceState state;
				state.node.reset(a_piece);
				state.originalLocal = a_piece->local;
				state.hasOriginalLocal = true;
				state.body.hasRigidBody = HasRigidBody(a_piece);
				if (state.body.hasRigidBody) {
					TryEngineCall("NiAVObject::GetCollisionLayer", [&]() {
						state.body.originalLayer = a_piece->GetCollisionLayer();
					});
				}
				// v0.4.23：趁还没有任何特效挂上来，记一份原始包围球。
				// 注意 attach VFX 是在 Break 的特效循环里挂的，可能早于排队块的 ReleasePiece，
				// 所以不能等释放时再抓；这里强制重算一次 bounds 再抓。
				a_piece->UpdateWorldBound();
				CaptureCleanBound(state);
				if (!state.hasCleanBound) {
					logger::debug("碎块 '{}' 扫描时没有有效包围球，选块会退回 live worldBound", a_piece->name.c_str());
				}
				site->pieces.push_back(std::move(state));
			};

			bool hasChildNodes = false;
			if (auto* asNode = piecesRoot->AsNode()) {
				auto&      children = asNode->GetChildren();
				const auto count = static_cast<std::uint32_t>(children.size());
				for (std::uint32_t i = 0; i < count; ++i) {
					const auto& child = children[i];
					if (child && child->AsNode()) {
						hasChildNodes = true;
						addPiece(child.get());
					}
				}
			}
			if (!hasChildNodes) {
				addPiece(piecesRoot);
			}

			logger::info("可破坏单元 '{}'：完整模型节点 '{}'（碰撞 {}），碎块组 '{}'（{} 块，其中 {} 块带碰撞）",
				base,
				name,
				site->intactBody.hasRigidBody ? "有" : "无",
				piecesName,
				site->pieces.size(),
				site->CollidablePieceCount());

			logger::debug("  详细：'{}' 的碰撞 = {}", name, DescribeCollision(node));
			for (auto& piece : site->pieces) {
				logger::debug("  详细：碎块 '{}' 的碰撞 = {}，运动类型 = {}",
					piece.node ? piece.node->name.c_str() : "?",
					DescribeCollision(piece.node.get()),
					GetMotionType(piece.node.get()));
			}

			claimed.insert(node);
			claimed.insert(piecesRoot);
			for (auto& piece : site->pieces) {
				claimed.insert(piece.node.get());
			}

			sites.push_back(std::move(site));
		}

		return sites;
	}
}

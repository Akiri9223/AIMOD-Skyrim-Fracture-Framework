#include "FractureSystem.h"

#include <thread>
#include "Events.h"
#include "FractureGraph.h"
#include "Vfx.h"

#include <RE/B/BSModelDB.h>

#include <random>

namespace FractureLab
{
	namespace
	{
		// 弹射力度的硬上限：游戏单位/秒（70 ≈ 1 米/秒），防止手抖写出把碎块送出地图的值。
		constexpr float kMaxLaunchSpeed = 3000.0f;
		// 自旋上限：度/秒。
				// v0.4.63：冲击弹射单独给一个更高的上限（普通近战弹射仍是 kMaxLaunchSpeed）。
		constexpr float kMaxBlastSpeed = 12000.0f;   // v0.4.72：force 改成线性后必须抬高上限，否则 10 和 100 都被夹平
		// 瞬间力法术（龙吼冲击波）的"波速"：游戏单位/秒，用来算"多久之后打到墙上"。
		// 只影响时间感（波飞过去的过程），不参与任何物理计算。
		constexpr float kForceWaveSpeed = 3000.0f;

		// v0.4.62：龙吼/冲击法术的径向冲击参数（没有 BGSExplosion 可读，用固定值）。
		constexpr float kShoutBlastRadius = 512.0f;   // 生效半径（游戏单位）
		constexpr float kShoutBlastSpeed = 900.0f;    // 爆心基准速度（游戏单位/秒）

		std::mt19937& Rng()
		{
			static std::mt19937 rng{ std::random_device{}() };
			return rng;
		}

		float RandFloat(float a_min, float a_max)
		{
			std::uniform_real_distribution<float> dist(a_min, a_max);
			return dist(Rng());
		}

		RE::NiPoint3 RandomUnitVector()
		{
			// 球面均匀采样
			const float z = RandFloat(-1.0f, 1.0f);
			const float angle = RandFloat(0.0f, 6.2831853f);
			const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
			return RE::NiPoint3{ r * std::cos(angle), r * std::sin(angle), z };
		}

		float Length(const RE::NiPoint3& a_vector)
		{
			return std::sqrt(a_vector.x * a_vector.x + a_vector.y * a_vector.y + a_vector.z * a_vector.z);
		}

		RE::NiPoint3 Normalized(const RE::NiPoint3& a_vector, const RE::NiPoint3& a_fallback = RE::NiPoint3{ 0.0f, 1.0f, 0.0f })
		{
			const float length = Length(a_vector);
			if (length < 1e-4f) {
				return a_fallback;
			}
			return a_vector / length;
		}

		// 在 a_direction 周围随机锥形偏转 a_spreadDegrees（近似：加一个垂直随机分量再归一化）。
		RE::NiPoint3 SpreadDirection(const RE::NiPoint3& a_direction, float a_spreadDegrees)
		{
			if (a_spreadDegrees <= 0.0f) {
				return a_direction;
			}
			const float tan = std::tan(std::clamp(a_spreadDegrees, 0.0f, 80.0f) * 0.017453292f);
			const auto  jitter = RandomUnitVector() * (tan * RandFloat(0.15f, 1.0f));
			return Normalized(a_direction + jitter, a_direction);
		}

		std::string DescribeRef(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return "<null>";
			}
			std::string name = "?";
			if (auto* base = a_ref->GetBaseObject()) {
				if (const char* baseName = base->GetName(); baseName && *baseName) {
					name = baseName;
				}
			}
			std::string text = fmt::format("{} [{:08X}]", name, a_ref->GetFormID());
			if (auto* cell = a_ref->GetParentCell()) {
				if (const char* editorID = cell->GetFormEditorID(); editorID && *editorID) {
					text += fmt::format(" @{}", editorID);
				}
			}
			return text;
		}

		// v0.4.26：读档/重进 cell 后把碎块从“存档里的散落位置”拉回 NIF 原始位置。
		// 变换来源是 NIF 模板（BSModelDB 缓存），不是实例——实例本身可能已经被存档污染。
		std::string CleanModelPath(std::string a_path)
		{
			std::replace(a_path.begin(), a_path.end(), '/', '\\');
			while (!a_path.empty() && a_path.front() == '\\') {
				a_path.erase(a_path.begin());
			}
			return a_path;
		}

		bool StartsWithNoCase(std::string_view a_text, std::string_view a_prefix)
		{
			if (a_text.size() < a_prefix.size()) {
				return false;
			}
			for (std::size_t i = 0; i < a_prefix.size(); ++i) {
				if (std::tolower(static_cast<unsigned char>(a_text[i])) != std::tolower(static_cast<unsigned char>(a_prefix[i]))) {
					return false;
				}
			}
			return true;
		}

		// v0.4.33：模板节点的两项"出厂值"—— local 变换 + 作者写的可见性。
		// 只看 local 是不够的：**可见性也必须以 NIF 模板为准**。
		// 实测问题（2026-11-22 12:0x）：如果 Discover 跑在一个"已经处于碎块态"的实例上
		// （读了档 / 进出邻近 cell，同一份 3D 被复用），截图下来的 originalHidden 就是
		// "完整模型已隐藏、碎块可见"；之后 ShowIntact 会照着把完整模型藏起来 → 整面墙消失，
		// 而 ShowFractured 又会把碎块藏起来 → 一打就没了。模板才是唯一可信的出厂状态。
		//
		// v0.4.34：**碰撞层同理**。碎块态下 `_i` 的层已经被改成 kNonCollidable(15)，
		// 如果把它当成"原始层"，ShowIntact 就把完整模型恢复成"不参与碰撞" →
		// 视觉上是完整的墙，但没有碰撞；碎块同理（碎块隐藏时层也是 15）→
		// "第一次攻击能检测到，之后整面墙失去碰撞"。所以层也要从模板取。
		struct TemplateNode
		{
			RE::NiTransform local{};
			bool            hidden{ false };
			int             layer{ -1 };  // -1 = 这个节点没有碰撞体
		};

		int TemplateCollisionLayer(RE::NiAVObject* a_node)
		{
			if (!a_node || !a_node->collisionObject) {
				return -1;
			}
			auto* collision = a_node->collisionObject->AsBhkNiCollisionObject();
			if (!collision || !collision->body) {
				return -1;
			}
			int layer = -1;
			try {
				layer = static_cast<int>(a_node->GetCollisionLayer());
			} catch (...) {
				return -1;
			}
			// 只接受"看起来是 NIF 里作者写的层"：1..63 且不是 15（NONCOLLIDABLE 是插件自己设的）。
			if (layer <= 0 || layer > 63 || layer == static_cast<int>(RE::COL_LAYER::kNonCollidable)) {
				return -1;
			}
			return layer;
		}

		void CollectTemplateNodes(RE::NiAVObject* a_object, std::unordered_map<std::string, TemplateNode>& a_out)
		{
			if (!a_object) {
				return;
			}
			if (!a_object->name.empty()) {
				a_out[a_object->name.c_str()] = TemplateNode{ a_object->local, a_object->GetAppCulled(), TemplateCollisionLayer(a_object) };
			}
			if (auto* node = a_object->AsNode()) {
				for (auto& child : node->GetChildren()) {
					CollectTemplateNodes(child.get(), a_out);
				}
			}
		}

		bool LoadTemplateNodes(const std::string& a_model, std::unordered_map<std::string, TemplateNode>& a_out)
		{
			const auto               clean = CleanModelPath(a_model);
			std::vector<std::string> candidates{ clean };
			if (StartsWithNoCase(clean, "meshes\\")) {
				candidates.push_back(clean.substr(7));
			} else {
				candidates.push_back("meshes\\" + clean);
			}

			for (const auto& path : candidates) {
				RE::BSModelDB::DBTraits::ArgsType args;
				args.LODmult = 0;
				args.texLoadLevel = 3;
				args.postProcess = true;

				RE::NiPointer<RE::NiNode> model;
				RE::BSResource::ErrorCode error = RE::BSResource::ErrorCode::kNone;
				try {
					error = RE::BSModelDB::Demand(path.c_str(), model, args);
				} catch (const std::exception& e) {
					logger::error("读档重置: BSModelDB 加载 '{}' 异常: {}", path, e.what());
					continue;
				} catch (...) {
					logger::error("读档重置: BSModelDB 加载 '{}' 异常", path);
					continue;
				}

				if (model) {
					CollectTemplateNodes(model.get(), a_out);
					return !a_out.empty();
				}
				logger::debug("读档重置: BSModelDB '{}' 未加载（error={}）", path, static_cast<int>(error));
			}
			return false;
		}

		void ApplyTemplateLocals(RE::TESObjectREFR* a_ref, std::vector<std::unique_ptr<FractureSite>>& a_sites)
		{
			if (a_sites.empty()) {
				return;
			}
			const auto model = GetReferenceModelPath(a_ref);
			if (model.empty()) {
				return;
			}

			std::unordered_map<std::string, TemplateNode> nodes;
			if (!LoadTemplateNodes(model, nodes)) {
				logger::warn("'{}': 读不到 NIF 模板 '{}'，读档后无法把碎块重置回原位（可见性也沿用实例值）",
					DescribeRef(a_ref), model);
				return;
			}

			std::unordered_map<std::string, RE::NiTransform> locals;
			std::unordered_map<std::string, bool>            hidden;
			std::unordered_map<std::string, int>             layers;
			locals.reserve(nodes.size());
			hidden.reserve(nodes.size());
			layers.reserve(nodes.size());
			for (const auto& [name, info] : nodes) {
				locals[name] = info.local;
				hidden[name] = info.hidden;
				if (info.layer > 0) {
					layers[name] = info.layer;
				}
			}

			for (auto& site : a_sites) {
				site->SetOriginalLocalsFromMap(locals);
				site->SetOriginalVisibilityFromMap(hidden);
				site->SetOriginalLayersFromMap(layers);
				// v0.4.43：兄弟节点（既不是 _i 也不是 _f 的普通模型）也要按模板复位/冻结，
				// 否则引擎加载后把它们激活成动态就会自己掉走。
				site->SetSiblingTemplatesFromMap(locals, layers);
			}
			logger::debug("'{}': 从 NIF 模板取到 {} 个节点的原始变换/可见性/碰撞层（{} 个带层）",
				DescribeRef(a_ref), nodes.size(), layers.size());
		}

		// v0.4.26：引用的 3D 根节点如果被物理拖走/旋转过，按引用 data 里的位置/角度重置。
		// data 是 CK 里的摆放值，插件从不改它；只有 3D 节点会被刚体拖走。
		void ResetRefRootToData(RE::TESObjectREFR* a_ref)
		{
			auto* root = a_ref ? a_ref->Get3D() : nullptr;
			if (!root) {
				return;
			}

			const auto dataPos = a_ref->GetPosition();
			const auto dataAngle = a_ref->GetAngle();
			RE::NiMatrix3 wantRot;
			wantRot.SetEulerAnglesXYZ(dataAngle);

			const auto&  cur = root->world;
			const float  dx = cur.translate.x - dataPos.x;
			const float  dy = cur.translate.y - dataPos.y;
			const float  dz = cur.translate.z - dataPos.z;
			const float  shift = std::sqrt(dx * dx + dy * dy + dz * dz);
			float        rotDiff = 0.0f;
			for (int r = 0; r < 3; ++r) {
				for (int c = 0; c < 3; ++c) {
					rotDiff = std::max(rotDiff, std::abs(cur.rotate.entry[r][c] - wantRot.entry[r][c]));
				}
			}

			// 5 游戏单位 / 0.02 矩阵差以内视为正常，不去碰它。
			if (shift < 5.0f && rotDiff < 0.02f) {
				return;
			}

			RE::NiTransform want;
			want.translate = dataPos;
			want.rotate = wantRot;
			want.scale = 1.0f;

			RE::NiTransform parentWorld;
			if (auto* parent = root->parent) {
				parentWorld = parent->world;
			}
			root->local = parentWorld.Invert() * want;
			root->world = want;
			root->UpdateWorldBound();
			logger::warn("'{}' 的 3D 根节点和引用数据不一致（位移 {:.1f}、旋转差 {:.3f}），已按引用位置重置",
				DescribeRef(a_ref), shift, rotDiff);
		}

		RE::bhkWorld* GetBhkWorld(RE::TESObjectREFR* a_ref)
		{
			auto* cell = a_ref ? a_ref->GetParentCell() : nullptr;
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

		// 只有在真正进入游戏（玩家有 3D）时才做扫描类工作，主菜单阶段一律跳过。
		bool InGame()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			return player && player->Get3D() && player->GetParentCell();
		}

		// 攻击者身上"武器所在的位置"，当作求接触点的射线起点。
		// 玩家和 NPC 共用同一套骨骼，节点名基本一致；找不到武器节点就退到躯干高度，
		// 最后退到引用坐标。a_ok 为 true 时返回值一定可以当射线起点用。
		RE::NiPoint3 AttackOrigin(RE::TESObjectREFR* a_attacker, bool& a_ok)
		{
			a_ok = false;
			if (!a_attacker) {
				return {};
			}

			// 1) 武器/魔法挂点（和 SampleAttackSwing 用的是同一批名字）
			for (const char* name : { "Weapon", "WEAPON", "WeaponRight", "MagicNode", "MagicRight", "WeaponLeft", "MagicLeft" }) {
				if (auto* node = a_attacker->GetNodeByName(RE::BSFixedString(name))) {
					const auto& position = node->world.translate;
					logger::debug("  攻击者武器位置: 节点 '{}' world=({:.1f},{:.1f},{:.1f})",
						name, position.x, position.y, position.z);
					a_ok = true;
					return position;
				}
			}

			// 2) 3D 根节点在脚底：抬到躯干高度再当射线起点
			if (auto* root = a_attacker->Get3D()) {
				auto position = root->world.translate;
				position.z += 110.0f;
				logger::debug("  攻击者武器位置: 没有武器节点，用躯干高度 world=({:.1f},{:.1f},{:.1f})（脚本刷的 NPC 可能没挂点）",
					position.x, position.y, position.z);
				a_ok = true;
				return position;
			}

			// 3) 3D 还没建好：用引用坐标 + 躯干高度
			auto position = a_attacker->GetPosition();
			position.z += 110.0f;
			a_ok = true;
			return position;
		}

		// 一次性把游戏里真实存在的、带 fx/effect 的艺术对象模型打进日志，
		// 方便在 JSON 里填一个确实存在的特效 NIF 路径。
		void LogEffectModelsOnce()
		{
			static bool done = false;
			if (done) {
				return;
			}
			done = true;

			auto* handler = RE::TESDataHandler::GetSingleton();
			if (!handler) {
				logger::warn("拿不到 TESDataHandler，无法列出可用特效模型");
				return;
			}

			try {
				auto&      arts = handler->GetFormArray<RE::BGSArtObject>();
				int        shown = 0;
				for (auto* art : arts) {
					if (!art) {
						continue;
					}
					const char* model = art->GetModel();
					if (!model || !*model) {
						continue;
					}
					std::string lowered(model);
					std::transform(lowered.begin(), lowered.end(), lowered.begin(), [](unsigned char c) {
						return static_cast<char>(std::tolower(c));
					});
					if (lowered.find("fx") == std::string::npos && lowered.find("effect") == std::string::npos) {
						continue;
					}
					logger::info("  可用特效模型: {}", model);
					if (++shown >= 30) {
						break;
					}
				}
				logger::info("（以上 {} 个模型可直接填进 JSON 的 model 字段）", shown);
			} catch (...) {
				logger::warn("列举特效模型失败");
			}
		}

		// 用引擎自己的引用级接口切换运动类型（Papyrus SetMotionType 走的就是这条）。
		bool TrySetRefMotionType(RE::TESObjectREFR* a_ref, RE::TESObjectREFR::MotionType a_type, bool a_activate, bool* a_threw = nullptr)
		{
			if (!a_ref) {
				return false;
			}
			try {
				return a_ref->SetMotionType(a_type, a_activate);
			} catch (const std::exception& e) {
				logger::error("TESObjectREFR::SetMotionType 失败: {}", e.what());
			} catch (...) {
				logger::error("TESObjectREFR::SetMotionType 失败（未知异常）");
			}
			if (a_threw) {
				*a_threw = true;
			}
			return false;
		}
	}

	FractureSystem& FractureSystem::GetSingleton()
	{
		static FractureSystem instance;
		return instance;
	}

	void FractureSystem::SampleAttackSwing()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* root = player ? player->Get3D() : nullptr;
		if (!root) {
			_swingNode = nullptr;
			_swingRoot = nullptr;
			_swingOwner = nullptr;
			_swingNodeName.clear();
			_swingCount = 0;
			return;
		}

		const auto now = std::chrono::steady_clock::now();
		bool       needSearch = (_swingOwner != player) || !_swingNode || (_swingRoot != root);

		// 缓存节点每秒多验一次：玩家 3D 重建（换种族、复活等）后旧指针会悬空。
		if (!needSearch && now - _swingCheckedAt > std::chrono::seconds(2)) {
			_swingCheckedAt = now;
			auto* current = _swingNodeName.empty() ? nullptr : player->GetNodeByName(RE::BSFixedString(_swingNodeName.c_str()));
			if (current != _swingNode) {
				_swingNode = current;
				if (!_swingNode) {
					needSearch = true;
				}
			}
		}

		if (needSearch) {
			_swingOwner = player;
			_swingRoot = root;
			_swingNode = nullptr;
			_swingNodeName.clear();
			_swingCheckedAt = now;
			// 玩家骨骼里武器/魔法的挂点：不同握持方式名字不一样，挨个试。
			for (const char* name : { "Weapon", "WeaponRight", "MagicNode", "MagicRight", "WeaponLeft", "MagicLeft" }) {
				if (auto* node = player->GetNodeByName(RE::BSFixedString(name))) {
					_swingNode = node;
					_swingNodeName = name;
					logger::debug("挥动采样节点: '{}'", name);
					break;
				}
			}
			if (!_swingNode) {
				logger::warn("玩家骨骼里没找到武器/魔法节点，弹射方向只能用命中点或瞄准");
			}
		}
		if (!_swingNode) {
			return;
		}

		_swingSamples[_swingHead] = SwingSample{ _swingNode->world.translate, now };
		_swingHead = (_swingHead + 1) % kSwingSamples;
		if (_swingCount < kSwingSamples) {
			++_swingCount;
		}
	}

	bool FractureSystem::GetAttackDirection(const RE::NiPoint3* a_hitPoint, RE::NiPoint3& a_outDirection, const char*& a_outSource) const
	{
		const auto& settings = Settings::Get();
		const int   mode = settings.launchDirectionMode;

		// 武器挥动方向：用"最近 fSwingWindowSeconds 内的位移"算，
		// 只取相邻两帧会被手臂抖动带偏。
		const auto trySwing = [&]() -> bool {
			if (_swingCount < 2) {
				return false;
			}
			const auto now = std::chrono::steady_clock::now();
			const int  newest = (_swingHead - 1 + kSwingSamples) % kSwingSamples;
			if (now - _swingSamples[newest].when > std::chrono::milliseconds(static_cast<long long>(settings.swingMaxAgeSeconds * 1000.0f))) {
				return false;
			}

			int   chosen = -1;
			float span = 0.0f;
			for (int k = 1; k < _swingCount; ++k) {
				const int idx = (_swingHead - 1 - k + kSwingSamples * 2) % kSwingSamples;
				const float candidateSpan = std::chrono::duration<float>(_swingSamples[newest].when - _swingSamples[idx].when).count();
				if (candidateSpan > settings.swingWindowSeconds) {
					break;
				}
				chosen = idx;
				span = candidateSpan;
			}
			if (chosen < 0 || span < 0.004f) {
				return false;
			}

			const auto  delta = _swingSamples[newest].position - _swingSamples[chosen].position;
			const float speedPerSecond = Length(delta) / span;
			if (speedPerSecond < settings.swingMinSpeed) {
				return false;
			}
			a_outDirection = Normalized(delta);
			a_outSource = "武器挥动";
			return true;
		};

		// 命中点方向：从玩家眼睛指向命中点（箭矢/法术的飞行方向）。
		const auto tryHitPoint = [&]() -> bool {
			auto*       player = RE::PlayerCharacter::GetSingleton();
			auto*       eye = player ? player->Get3D() : nullptr;
			if (!a_hitPoint || !eye) {
				return false;
			}
			const auto delta = *a_hitPoint - eye->world.translate;
			if (Length(delta) <= 1e-3f) {
				return false;
			}
			a_outDirection = Normalized(delta);
			a_outSource = "命中点";
			return true;
		};

		const auto tryAim = [&]() -> bool {
			const auto ray = GetPlayerAimRay();
			if (!ray.valid) {
				return false;
			}
			a_outDirection = ray.direction;
			a_outSource = "瞄准";
			return true;
		};

		switch (mode) {
		case 1:
			return trySwing();
		case 2:
			return tryHitPoint();
		case 3:
			return tryAim();
		default:
			break;
		}

		// 自动：投射物命中优先用飞行方向（弓/法杖也挂在骨骼上，挥动采样在射箭时没意义），
		// 近战优先用挥动方向，其次命中点，最后瞄准。
		if (a_hitPoint && tryHitPoint()) {
			return true;
		}
		if (trySwing()) {
			return true;
		}
		if (tryHitPoint()) {
			return true;
		}
		return tryAim();
	}

	FractureSystem::Entry* FractureSystem::Find(RE::TESObjectREFR* a_ref)
	{
		const auto it = _entries.find(a_ref);
		return it != _entries.end() ? std::addressof(it->second) : nullptr;
	}

	bool FractureSystem::OnReferenceLoaded(RE::TESObjectREFR* a_ref, std::string_view a_source)
	{
		if (!a_ref) {
			return false;
		}

		// 事件回调说明游戏已经跑到主循环，这时输入设备管理器基本已经建好。
		EnsureInputSink();
		LogEffectModelsOnce();

		auto* root = a_ref->Get3D();
		if (!root) {
			// 事件常常比 3D 早一步：记录下来，由后续事件驱动的 Pump 再试。
			const auto handle = a_ref->GetHandle().native_handle();
			if (handle == 0) {
				return false;
			}
			const auto existing = std::find_if(_retries.begin(), _retries.end(), [handle](const PendingScan& a_item) {
				return a_item.handle == handle;
			});
			if (existing == _retries.end()) {
				// 每个引用都会触发一次，用 trace 避免刷屏
				logger::trace("{}: '{}' 的 3D 还没建好，等下一次检查", a_source, DescribeRef(a_ref));
				_retries.push_back(PendingScan{ a_ref->GetFormID(), handle, 0 });
			}
			return false;
		}

		if (auto* existing = Find(a_ref)) {
			if (existing->root.get() == root) {
				// v0.4.26：同一个 3D 再次附着（读档/重进 cell）。把上次物理留下的碎块位移清掉，
				// 否则会出现“表面看起来完整，一打就变成一地歪碎块”。
				ApplyTemplateLocals(a_ref, existing->sites);
				ResetRefRootToData(a_ref);
				for (auto& site : existing->sites) {
					site->ShowIntact();
				}
				logger::debug("{}: '{}' 的 3D 重新附着，已重置为完整态（清除碎块位移）", a_source, DescribeRef(a_ref));
				return false;
			}
			logger::info("{}: '{}' 的 3D 已重建，重新扫描节点", a_source, DescribeRef(a_ref));
			_entries.erase(a_ref);
		}

		// 绝大多数引用（路灯、岩石、家具……）都没有 _i 节点，先用一次不做分配的浅扫描跳过。
		// 这类引用的日志用 trace，避免每个引用刷一行（TESObjectLoaded 会对全场景触发）。
		if (!ContainsIntactNode(root, Settings::Get())) {
			logger::trace("{}: '{}' 没有 _i 节点", a_source, DescribeRef(a_ref));
			return false;
		}

		auto sites = Discover(root, Settings::Get());
		if (sites.empty()) {
			logger::warn("{}: '{}' 有 _i 节点但没有可用的 _i/_f 配对", a_source, DescribeRef(a_ref));
			return false;
		}

		Entry entry;
		entry.formID = a_ref->GetFormID();
		entry.root.reset(root);
		entry.sites = std::move(sites);
		for (auto& site : entry.sites) {
			site->ownerFormID = a_ref->GetFormID();  // v0.4.39：诊断用
		}

		// v0.4.26：读档后实例的节点/刚体可能带着上一次模拟的位移。
		// 先用 NIF 模板的 local 覆盖原始变换，再按引用 data 修正 3D 根节点。
		ApplyTemplateLocals(a_ref, entry.sites);
		ResetRefRootToData(a_ref);

		for (auto& site : entry.sites) {
			site->ShowIntact();

			float bodyPos[3]{};
			const bool hasBodyPos = GetBodyWorldPosition(site->intactRoot.get(), bodyPos);
			const auto& worldPos = site->intactRoot->world.translate;
			logger::debug("  完整模型 '{}': world=({:.1f},{:.1f},{:.1f}) layer={} motion={} body=({})",
				site->base,
				worldPos.x, worldPos.y, worldPos.z,
				static_cast<int>(site->intactRoot->GetCollisionLayer()),
				GetMotionType(site->intactRoot.get()),
				hasBodyPos ? fmt::format("{:.1f},{:.1f},{:.1f}", bodyPos[0], bodyPos[1], bodyPos[2]) : "无");

			// 诊断：仅打印，不再自动 MoveToWorld。NIF/BSXFlags 修好后
			// 刚体由引擎自己注册；手动重复添加会造成卡空中/瞬移。
			if (auto* coll = site->intactRoot->GetCollisionObject()) {
				auto* body = coll->GetRigidBody();
				auto* cellWorld = a_ref->GetParentCell() ? a_ref->GetParentCell()->GetbhkWorld() : nullptr;
				if (body && cellWorld) {
					auto* hkBody = body->referencedObject
					                   ? reinterpret_cast<RE::hkpRigidBody*>(body->referencedObject.get())
					                   : nullptr;
					logger::debug("  完整模型 '{}': wrapperWorld={} hkWorld={} cellWorld={}",
						site->base,
						static_cast<const void*>(body->world),
						static_cast<const void*>(hkBody ? hkBody->world : nullptr),
						static_cast<const void*>(cellWorld->GetWorld1()));
				}
			}
		}

		if (Settings::Get().logSceneGraph) {
			for (const auto& site : entry.sites) {
				logger::info("  '{}': _i 有 {} 个节点 / _f 有 {} 个节点 / {} 块碎块（{} 块带碰撞）",
					site->base,
					site->intactNodes.size(),
					site->pieceNodes.size(),
					site->pieces.size(),
					site->CollidablePieceCount());
			}
		}

		const auto count = entry.sites.size();
		_entries[a_ref] = std::move(entry);

		logger::info("{}: 已接管 '{}'，{} 个可破坏单元（HasCollision={}）",
			a_source, DescribeRef(a_ref), count, a_ref->HasCollision());

		// 有些引用在事件触发时还没把碰撞体加进 Havok 世界，图层/冻结状态会被随后的
		// 初始化覆盖，需要"过一会儿再看一眼"。
		// v0.4.58：以前用 SKSE AddTask 排一次性任务，但实测它会跑到 job 线程上
		// （和主线程同时改场景图 → 崩溃）。现在只塞进主线程复核队列，由 Pump 消费。
		QueueRecheck(a_ref);
		return true;
	}

	void FractureSystem::OnReference3DAttached(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return;
		}
		// 3D 刚挂上可能还没挂完，先直接试一次，失败就进等待队列由 Pump 收尾。
		OnReferenceLoaded(a_ref, "3D附着");
	}

	// v0.4.45：周期清扫 —— 只修兄弟节点，不碰可见性。
	// 为什么需要它：引擎把"NIF 里的静态刚体"激活成动态的时机不确定（常常是引用
	// 进入激活/可见范围之后），而 v0.4.39 那两次定时补做既太早（会撤销玩家刚造成的破坏）
	// 又太晚（漏掉晚来的激活）。改成"每 2 秒体检一次兄弟节点"，两个毛病一起消失。
	void FractureSystem::SweepSiblings()
	{
		for (auto& [formID, entry] : _entries) {
			if (!entry.root) {
				continue;
			}
			for (auto& site : entry.sites) {
				if (site && !site->siblingTemplates.empty()) {
					site->RepairSiblings(false);
				}
			}
		}
	}

	// v0.4.58：**删除后台定时投递线程**。
	//（v0.4.46 的注释"线程只 sleep、活都在主线程"这个前提，实测是错的。）
	//
	// 为什么删（2026-11-25 的崩溃定位）：
	//   v0.4.46 起这个线程每 500ms 调一次 `SKSE::GetTaskInterface()->AddTask([]{ Pump(); })`，
	//   当时的假设是"AddTask 一定在主线程执行"。实际崩溃报告（CrashLogger）显示
	//   `SKSE::TaskInterface::Task*` + `BSJobs::JobThread*` 出现在**工作线程**栈上，
	//   调用链是 Job_Post_process -> skse64 -> FractureFramework.dll -> VCRUNTIME memcpy，
	//   也就是 Pump() 跑在了 job 线程上，和主线程（输入驱动的 Pump）同时改
	//   _entries / 场景图 / Havok / spdlog → 堆和 std::string 被踩坏 → 随机在 memcpy 处崩。
	//   对比 2.7（v0.4.37，没有这个线程）从不崩、2.8（v0.4.51，有它）开始崩，时间点完全对上。
	//
	// 现在：不再有任何跨线程投递。周期清扫改回挂在 Pump 上（输入/命中/3D 附着/读档事件驱动），
	// 也就是 2.7 的行为；另外所有入口都加了主线程守门（见 IsMainThread / Pump 开头）。
	void FractureSystem::StartSweepThread()
	{
		// 保留函数名（main.cpp 还在调），但不再起线程 —— 只打一行日志说明现状。
		logger::info("周期清扫：已改为纯主线程驱动（输入/命中/3D 附着事件触发），不再起后台线程");
	}

	void FractureSystem::ResetAllState(const char* a_reason)
	{
		const auto entries = _entries.size();
		const auto releases = _pendingReleases.size();
		const auto forces = _pendingForces.size();
		const auto resets = _resets.size();
		const auto retries = _retries.size();

		_entries.clear();
		_resets.clear();
		_retries.clear();
		_pendingReleases.clear();
		_pendingForces.clear();
		_lastSiblingSweep = {};
		_fullScanPending = true;  // v0.4.50：读档后先全量扫一遍整个 cell
		_castAims.clear();
		_rechecks.clear();
		// v0.4.58：读档/换世界期间别碰刚体 —— 此时 Havok 世界正在销毁
		// （crash-2026-11-25-05-48 就崩在 GMemoryHeapPT::DestroyItself / shutdownHeapEngine）。
		_suspended = true;

		_swingNode = nullptr;
		_swingRoot = nullptr;
		_swingOwner = nullptr;
		_swingNodeName.clear();
		_swingCount = 0;
		_swingHead = 0;
		_swingCheckedAt = {};

		_lastPump = {};
		_lastSweep = {};
		_lastLockWatch = {};

		ClearAll(a_reason ? a_reason : "重置");

		logger::info("{}: 已丢弃 {} 个引用记录、{} 个待释放、{} 个待触发、{} 个待复原、{} 个待扫描",
			a_reason ? a_reason : "重置", entries, releases, forces, resets, retries);
	}

	void FractureSystem::OnLoadFinished(const char* a_reason)
	{
		const char* tag = a_reason ? a_reason : "?";
		// 1) 解除挂起（ResetAllState 里挂上的），否则下面什么都做不了。
		_suspended = false;
		_rechecks.clear();

		// 2) 立刻全量扫一遍已加载 cell：让每个引用都走一次 OnReferenceLoaded
		//    （ApplyTemplateLocals + ShowIntact）—— 这就是"读档后恢复成没被破坏的样子"。
		//    主线程同步执行，不排任务（v0.4.58 崩溃的教训）。
		const auto before = _entries.size();
		const auto t0 = std::chrono::steady_clock::now();
		SweepNearPlayer();
		const auto ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
		logger::info("{}: 全量扫描完成（{} → {} 个引用，用时 {:.0f}ms）",
			tag, before, _entries.size(), ms);

		// 3) 已接管的单元再强制恢复一次完整模型（清掉物理留下的碎块位移）。
		ForceAllIntact(a_reason);
	}

	void FractureSystem::RescanNow(const char* a_reason)
	{
		// v0.4.88：热键触发 —— 补扫（含 persistent cell）+ 把已接管的单元强制恢复成完整模型。
		const char* tag = a_reason ? a_reason : "手动重扫";
		const auto  before = _entries.size();
		SweepNearPlayer();
		ForceAllIntact(tag);
		logger::info("{}: 手动重扫完成（引用 {} → {}），已强制恢复完整模型", tag, before, _entries.size());
	}

	void FractureSystem::ForceAllIntact(const char* a_reason)
	{
		// v0.4.58：读档完成 → 解除挂起（ResetAllState 里挂上的）。
		_suspended = false;

		if (!Settings::Get().forceIntactOnLoad) {
			logger::info("{}: bForceIntactOnLoad=0，跳过强制恢复完整模型", a_reason ? a_reason : "?");
			return;
		}

		std::size_t sites = 0;
		std::size_t fixed = 0;
		for (auto& [ref, entry] : _entries) {
			for (auto& site : entry.sites) {
				if (!site || !site->Valid()) {
					continue;
				}
				site->ShowIntact();
				++sites;
				if (site->intactRoot && !site->intactRoot->GetAppCulled()) {
					++fixed;
				}
			}
		}
		logger::info("{}: 已把 {} 个可破坏单元强制恢复成完整模型（其中 {} 个确认可见）",
			a_reason ? a_reason : "?", sites, fixed);
	}

	void FractureSystem::OnReferenceUnloaded(RE::FormID a_formID)
	{
		if (a_formID == 0) {
			return;
		}
		for (auto it = _entries.begin(); it != _entries.end();) {
			if (it->second.formID == a_formID) {
				it = _entries.erase(it);
			} else {
				++it;
			}
		}
		for (auto it = _resets.begin(); it != _resets.end();) {
			if (it->formID == a_formID) {
				it = _resets.erase(it);
			} else {
				++it;
			}
		}
		for (auto it = _retries.begin(); it != _retries.end();) {
			if (it->formID == a_formID) {
				it = _retries.erase(it);
			} else {
				++it;
			}
		}
		for (auto it = _pendingReleases.begin(); it != _pendingReleases.end();) {
			if (it->formID == a_formID) {
				it = _pendingReleases.erase(it);
			} else {
				++it;
			}
		}
		for (auto it = _pendingForces.begin(); it != _pendingForces.end();) {
			if (it->formID == a_formID) {
				it = _pendingForces.erase(it);
			} else {
				++it;
			}
		}
	}

	// 运行时生成的爆炸引用。游戏自己的"力"就在 BGSExplosion::data.force / radius 里：
	//   force > 0  = 有冲击力（火球、冰风暴、火墙爆炸、龙吼冲击波……）
	//   force == 0 = 纯视觉/纯伤害的爆炸，不该触发破坏
	// 冲击点直接取爆点，所以这一条完全不需要准星，也不需要 TESHit。
	void FractureSystem::OnExplosionRef(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref || !Settings::Get().fractureOnHit) {
			return;
		}

		// v0.4.63：同一个爆炸可能从两条路径进来（Initialize 钩子 + cell attach），去重。
		{
			static RE::FormID                     lastID = 0;
			static std::chrono::steady_clock::time_point lastTime{};
			const auto now = std::chrono::steady_clock::now();
			if (a_ref->GetFormID() == lastID && now - lastTime < std::chrono::milliseconds(500)) {
				return;
			}
			lastID = a_ref->GetFormID();
			lastTime = now;
		}

		auto* base = a_ref->GetBaseObject();
		auto* explosion = base ? base->As<RE::BGSExplosion>() : nullptr;
		if (!explosion) {
			return;
		}

		const float force = explosion->data.force;
		const float radius = explosion->data.radius;
		const auto  position = a_ref->GetPosition();
		const char* name = explosion->GetName();

		// v0.4.69：**不再因为 force=0 就丢弃爆炸**。
		// 冰风暴（00045F9C Ice Storm，其实不是持续施法，是投射物+爆炸）的爆炸 force 就是 0，
		// 但它确实是物理冲击事件 —— 力度改用 fBlastBaseSpeed 保底。
		if (force <= 0.0f) {
			logger::debug("爆炸 '{}': force=0 radius={:.1f}，用保底速度触发", name ? name : "?", radius);
		}

		const auto& settings = Settings::Get();
		// v0.4.62：把"引擎的 force 数值"换算成碎块速度，并放大生效半径。
		// v0.4.64：原版很多爆炸的 data.force 只有 1.0（实测火球 force=1.0 radius=320），
		// 只按 force×系数 换算出来的速度小到看不见，所以加一个保底速度 fBlastBaseSpeed。
		BlastInfo blast;
		blast.center = position;
		blast.radius = radius * std::max(0.0f, settings.blastRadiusScale);
		blast.speed = std::max(settings.blastBaseSpeed, force * std::max(0.0f, settings.blastForceScale));
		blast.cause = "爆炸冲击";

		logger::info("爆炸 '{}': force={:.1f} radius={:.1f} → 生效半径 {:.0f}、基准速度 {:.0f}（保底 {:.0f}）",
			name ? name : "?", force, radius, blast.radius, blast.speed, settings.blastBaseSpeed);

		// 先收集再触发：Break() 里可能会改 _entries，不能在遍历时调用。
		std::vector<RE::TESObjectREFR*> targets;
		for (auto& [ref, entry] : _entries) {
			if (!entry.root) {
				continue;
			}
			const auto& bound = entry.root->worldBound;
			// 距离按"包围球表面"算，再留一点余量：爆点往往在墙外侧，不能只比球心。
			const float distance = Length(bound.center - position) - bound.radius;
			if (distance > blast.radius + 128.0f) {
				continue;
			}
			if (auto* target = RE::TESForm::LookupByID<RE::TESObjectREFR>(entry.formID)) {
				targets.push_back(target);
			}
		}

		if (targets.empty()) {
			logger::debug("  爆炸范围内没有被接管的可破坏单元");
			return;
		}

		logger::info("  爆炸冲击：{} 个可破坏单元在范围内", targets.size());
		for (auto* target : targets) {
			// 传 blast：碎块沿径向飞出去（不再用"攻击方向"）。
			// v0.4.67：径向冲击专用路径 —— 范围内所有碎块都释放并各自飞出去。
			BreakBlast(target, blast);
		}

		// v0.4.62：已经在碎块状态（之前就被打碎）的单元，也要被冲击波推一把 ——
		// 这就是"碎块受力炸开"。
		if (settings.blastPushDebris) {
			std::size_t pushedTotal = 0;
			for (auto* target : targets) {
				auto* entry = Find(target);
				if (!entry) {
					continue;
				}
				for (auto& site : entry->sites) {
					pushedTotal += site->PushPieces(blast.center, blast.radius, blast.speed * 0.6f);
				}
			}
			if (pushedTotal > 0) {
				logger::info("  冲击波推走 {} 块已分离碎块", pushedTotal);
			}
		}
	}

	void FractureSystem::RememberCastAim(RE::FormID a_casterID, const RE::NiPoint3& a_from, const RE::NiPoint3& a_direction)
	{
		if (a_casterID == 0) {
			return;
		}
		CastAim aim;
		aim.from = a_from;
		aim.direction = Normalized(a_direction, RE::NiPoint3{ 0.0f, 1.0f, 0.0f });
		aim.when = std::chrono::steady_clock::now();
		_castAims[a_casterID] = aim;
	}

	bool FractureSystem::GetCastAim(RE::FormID a_casterID, RE::NiPoint3& a_from, RE::NiPoint3& a_direction)
	{
		const auto it = _castAims.find(a_casterID);
		if (it == _castAims.end()) {
			return false;
		}
		// 只认 3 秒内的施法；更早的方向对这次命中没有意义。
		const auto age = std::chrono::steady_clock::now() - it->second.when;
		if (age > std::chrono::seconds(3)) {
			_castAims.erase(it);
			return false;
		}
		a_from = it->second.from;
		a_direction = it->second.direction;
		// 用掉就清掉：避免几秒后的一次近战误用上一发法术的方向。
		_castAims.erase(it);
		return true;
	}

	bool FractureSystem::BreakAlongForce(const RE::NiPoint3& a_from, const RE::NiPoint3& a_direction, RE::TESObjectREFR* a_caster, float a_force)
	{
		// v0.4.60：龙吼（不卸之力）打不到墙的根因修复。
		// 这个函数只会在**已经接管**的引用里找目标；而"接管"以前以后台定时 Pump
		// 的附近扫描兜底。v0.4.58 删掉线程后，如果墙还没被接管（读档后第一次喊），
		// 这里就直接 return false —— 表现就是"对着墙喊没反应"。
		// 近战没事是因为 Break() 里有"命中时补建"。
		// 现在这里也补一次全 cell 扫描（主线程，SpellCast 事件里调用）。
		if (_entries.empty()) {
			logger::info("瞬时力法术：还没有接管任何引用，先做一次全 cell 扫描");
			SweepNearPlayer();
		}
		if (_entries.empty()) {
			logger::debug("  瞬时力法术：扫描后依然没有可破坏单元");
			return false;
		}

		const auto dir = Normalized(a_direction, RE::NiPoint3{ 0.0f, 1.0f, 0.0f });
		const auto to = a_from + dir * 2048.0f;

		RE::TESObjectREFR* bestRef = nullptr;
		RE::NiPoint3       bestPoint{};
		float              bestDistance = std::numeric_limits<float>::max();

		for (auto& [ref, entry] : _entries) {
			if (!entry.root) {
				continue;
			}
			// v0.4.31（存档安全）：**不要解引用 map 的 key**。
			// key 是 TESObjectREFR*，一旦某个引用的 unload 事件没到（读档、强制卸载、
			// 引擎回收），这个指针就会悬空；这里再用它去发射线 = use-after-free。
			// 一律用 formID 现查一次，查不到就跳过（和 OnExplosionRef 的做法一致）。
			(void)ref;
			auto* liveRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(entry.formID);
			if (!liveRef || liveRef->Get3D() != entry.root.get()) {
				continue;
			}

			RE::NiPoint3 normal{};
			RE::NiPoint3 point{};
			auto*        body = PickBodyAlongRay(liveRef, a_from, to, &normal, &point);
			if (!body) {
				continue;
			}
			// 只认打在这个引用自己的碰撞体上的结果（别被地形/别的引用挡住）。
			bool owned = false;
			for (const auto& site : entry.sites) {
				if (site->OwnsBody(body)) {
					owned = true;
					break;
				}
			}
			if (!owned) {
				continue;
			}
			const float distance = Length(point - a_from);
			if (distance < bestDistance) {
				bestDistance = distance;
				bestRef = ref;
				bestPoint = point;
			}
		}

		if (!bestRef) {
			logger::debug("  瞬时力法术：射线上没有可破坏单元");
			return false;
		}

		// 不是立刻碎：按"冲击波还要飞多远"排一个到点时间。
		// 距离近就几乎立刻（几毫秒），距离远就会明显晚一点，看起来才像波打过去。
		const float distance = Length(bestPoint - a_from);
		const float delay = std::clamp(distance / kForceWaveSpeed, 0.0f, 0.6f);

		PendingForce pending;
		pending.formID = bestRef->GetFormID();
		pending.handle = bestRef->GetHandle().native_handle();
		pending.point = bestPoint;
		pending.when = std::chrono::steady_clock::now() + std::chrono::milliseconds(static_cast<long long>(delay * 1000.0f));
		pending.force = a_force;
		_pendingForces.push_back(pending);

		logger::info("  瞬时力法术：冲击波将在 {:.2f}s 后到达 '{}'（距离 {:.0f}）",
			delay, DescribeRef(bestRef), distance);
		return true;
	}

	void FractureSystem::OnProjectileImpact(RE::Projectile* a_proj, RE::TESObjectREFR* a_ref,
		const RE::NiPoint3& a_targetLoc, const RE::NiPoint3& a_velocity, RE::hkpCollidable* a_collidable)
	{
		// v0.4.80：在 impact 发生的那一刻把"打中了什么"记下来。
		// `a_targetLoc` 是引擎给的**真实接触点**，`a_collidable` 能反查刚体。
		if (!a_proj) {
			return;
		}
		ImpactRecord rec;
		rec.baseFormID = a_proj->GetBaseObject() ? a_proj->GetBaseObject()->GetFormID() : 0;
		rec.point = a_targetLoc;
		rec.velocity = a_velocity;
		rec.when = std::chrono::steady_clock::now();
		if (a_collidable) {
			rec.body = a_collidable->GetOwner<RE::hkpRigidBody>();
		}
		_impacts.push_back(rec);
		// 只保留最近 16 条、2 秒内的
		if (_impacts.size() > 16) {
			_impacts.erase(_impacts.begin(), _impacts.begin() + static_cast<std::ptrdiff_t>(_impacts.size() - 16));
		}
		const auto now = rec.when;
		_impacts.erase(std::remove_if(_impacts.begin(), _impacts.end(), [&](const ImpactRecord& a_r) {
			return now - a_r.when > std::chrono::seconds(2);
		}), _impacts.end());

		logger::debug("投射物撞击记录：基对象={:08X} 接触点=({:.0f},{:.0f},{:.0f}) 刚体={} 目标={}",
			rec.baseFormID, a_targetLoc.x, a_targetLoc.y, a_targetLoc.z,
			rec.body ? "有" : "无", a_ref ? DescribeRef(a_ref) : "<无>");
	}

	bool FractureSystem::RecentProjectileImpact(RE::FormID a_baseFormID, RE::NiPoint3& a_pointOut,
		RE::hkpRigidBody*& a_bodyOut) const
	{
		const auto now = std::chrono::steady_clock::now();
		const ImpactRecord* best = nullptr;
		for (const auto& rec : _impacts) {
			if (rec.baseFormID != a_baseFormID) {
				continue;
			}
			if (now - rec.when > std::chrono::milliseconds(500)) {
				continue;
			}
			if (!best || rec.when > best->when) {
				best = &rec;
			}
		}
		if (!best) {
			return false;
		}
		a_pointOut = best->point;
		a_bodyOut = best->body;
		return true;
	}

	std::size_t FractureSystem::BreakProjectileHit(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_hitPoint,
		const RE::NiPoint3& a_direction, RE::hkpRigidBody* a_impactBody)
	{
		// v0.4.74：**只让被打中的那一块飞**。
		// v0.4.71 用的是 BreakBlast（范围内所有碎块一起释放），半径 160 会把整面墙掀掉 ——
		// 用户明确要的是"冰矛挑飞打中的那一块"。
		if (!a_ref) {
			return 0;
		}
		const float dlen = Length(a_direction);
		if (dlen < 1e-3f) {
			return 0;
		}
		const RE::NiPoint3 dir{ a_direction.x / dlen, a_direction.y / dlen, a_direction.z / dlen };

		auto* entry = Find(a_ref);
		if (!entry || entry->root.get() != a_ref->Get3D()) {
			if (!OnReferenceLoaded(a_ref, "投射物命中补建")) {
				return 0;
			}
			entry = Find(a_ref);
			if (!entry) {
				return 0;
			}
		}

		const auto& settings = Settings::Get();
		// v0.4.78：**投射物命中也必须吃 JSON 的 force 倍率**。
		// 之前这里只有一句 `speed = fProjectileBlastSpeed`（900，写死），
		// 而爆炸/龙吼/冰风暴走 BreakBlast，会乘 `clamp(force,0,20)` ——
		// 于是 force=100 时它们能到 12000，冰矛却永远 900（约 12.9 Havok），
		// 视觉上就是"冰矛的力完全不生效、碎块飞很近"。
		const std::string nifPath = GetReferenceModelPath(a_ref);
		const auto*       graph = nifPath.empty() ? nullptr : LoadNifGraph(nifPath);

		float worldScale = RE::bhkWorld::GetWorldScale();
		if (!(worldScale > 0.0f)) {
			worldScale = 1.0f / 70.0f;
		}
		auto* world = GetBhkWorld(a_ref);

		// 在所有单元里找"离命中点最近的那一块"（含已分离的）。
		FractureSite*    bestSite = nullptr;
		std::size_t      bestIndex = 0;
		float            bestDist = std::numeric_limits<float>::max();

		// v0.4.80：**用 AddImpact 钩子记下的刚体精确判块**。
		// 方案 A（读 runtime.impacts）实测命中事件时列表已空（日志 13 次"命中碰撞体=无"），
		// 所以在 impact 发生那一刻就把它截下来了。
		if (a_impactBody) {
			for (auto& sitePtr : entry->sites) {
				auto* site = sitePtr.get();
				if (!site) {
					continue;
				}
				if (auto idx = site->FindPieceByBody(a_impactBody)) {
					bestSite = site;
					bestIndex = *idx;
					bestDist = site->PieceSurfaceDistance(*idx, a_hitPoint);
					logger::info("  投射物刚体匹配：'{}'（AddImpact 记录）", site->PieceNameAt(*idx));
					break;
				}
			}
		}

		// v0.4.75：优先挑"还没释放"的块 —— 否则一直打在已分离的块上，
		// 墙永远不再分离（日志里 `推走已分离的一块 … 推动=0` 就是这个）。
		FractureSite*    attachedSite = nullptr;
		std::size_t      attachedIndex = 0;
		float            attachedDist = std::numeric_limits<float>::max();

		for (auto& sitePtr : entry->sites) {
			auto* site = sitePtr.get();
			if (!site || site->PieceCount() == 0) {
				continue;
			}
			auto idx = site->NearestPieceIncludingReleased(a_hitPoint, /*a_skipLocked*/ true);
			if (!idx) {
				continue;
			}
			auto* node = site->PieceNodeAt(*idx);
			if (!node) {
				continue;
			}
			const float dist = site->PieceSurfaceDistance(*idx, a_hitPoint);
			if (dist < bestDist) {
				bestDist = dist;
				bestSite = site;
				bestIndex = *idx;
			}

			// 再单独找最近的一块"还在墙上"的。
			if (!site->IsReleased(*idx) && !site->IsPieceLocked(*idx)) {
				if (dist < attachedDist) {
					attachedDist = dist;
					attachedSite = site;
					attachedIndex = *idx;
				}
			} else {
				// 遍历所有块，找已分离里最近的 Attached 块（可能存在，只是不是"最近块"）。
				for (std::size_t i = 0; i < site->PieceCount(); ++i) {
					if (site->IsReleased(i) || site->IsPieceLocked(i)) {
						continue;
					}
					const float d2 = site->PieceSurfaceDistance(i, a_hitPoint);
					if (d2 < attachedDist) {
						attachedDist = d2;
						attachedSite = site;
						attachedIndex = i;
					}
				}
			}
		}

		if (!bestSite) {
			logger::debug("  投射物冲击：没找到可用的碎块");
			return 0;
		}

		// v0.4.80：如果拿到了引擎的命中刚体，就**只认那一块**，不再走"最近块"启发式。
		if (a_impactBody) {
			const SiteGraph* siteGraph = graph ? graph->FindSite(bestSite->base) : nullptr;
			const auto*      info = siteGraph ? siteGraph->Find(bestSite->PieceNameAt(bestIndex)) : nullptr;
			const float      forceScale = std::clamp(info ? info->forceScale : 1.0f, 0.0f, Settings::Get().maxForceScale);
			const float      hitSpeed = std::min(std::max(1.0f, settings.projectileBlastSpeed) * forceScale, kMaxBlastSpeed);

			if (!bestSite->IsReleased(bestIndex) && !bestSite->IsPieceLocked(bestIndex)) {
				if (!bestSite->fractured) {
					bestSite->ShowFractured();
				}
				LaunchSpec spec;
				spec.velocity = RE::NiPoint3{ dir.x * hitSpeed, dir.y * hitSpeed, dir.z * hitSpeed } * worldScale;
				spec.angular = RandomUnitVector() * (120.0f * 0.017453292f);
				spec.valid = true;
				spec.source = "投射物冲击";
				const bool ok = bestSite->ReleasePiece(bestIndex, world, std::addressof(spec), std::addressof(dir));
				logger::info("  投射物冲击(精确)：挑飞 '{}'，方向 ({:.2f},{:.2f},{:.2f}) force={:.1f} 速度={:.0f} 释放={}",
					bestSite->PieceNameAt(bestIndex), dir.x, dir.y, dir.z, forceScale, hitSpeed, ok);
				return ok ? 1 : 0;
			}

			const auto pushed = bestSite->PushPieceByIndex(bestIndex, dir, hitSpeed) ? std::size_t{ 1 } : std::size_t{ 0 };
			logger::info("  投射物冲击(精确)：推走已分离的 '{}'，force={:.1f} 速度={:.0f} 推动={}",
				bestSite->PieceNameAt(bestIndex), forceScale, hitSpeed, pushed);
			return pushed;
		}

		// 优先释放"还在墙上的最近一块"。
		if (attachedSite && attachedIndex < attachedSite->PieceCount()) {
			if (!attachedSite->fractured) {
				attachedSite->ShowFractured();
			}
			// v0.4.78：按这一块自己的 force 倍率放大（和爆炸/龙吼/冰风暴同一套口径）。
			const SiteGraph* siteGraph = graph ? graph->FindSite(attachedSite->base) : nullptr;
			const auto*      info = siteGraph ? siteGraph->Find(attachedSite->PieceNameAt(attachedIndex)) : nullptr;
			const float      forceScale = std::clamp(info ? info->forceScale : 1.0f, 0.0f, Settings::Get().maxForceScale);
			const float      speed = std::min(std::max(1.0f, settings.projectileBlastSpeed) * forceScale, kMaxBlastSpeed);

			LaunchSpec spec;
			spec.velocity = RE::NiPoint3{ dir.x * speed, dir.y * speed, dir.z * speed } * worldScale;
			spec.angular = RandomUnitVector() * (120.0f * 0.017453292f);
			spec.valid = true;
			spec.source = "投射物冲击";
			const bool ok = attachedSite->ReleasePiece(attachedIndex, world, std::addressof(spec), std::addressof(dir));
			logger::info("  投射物冲击：挑飞墙上的 '{}'（距离 {:.0f}），方向 ({:.2f},{:.2f},{:.2f}) force={:.1f} 速度={:.0f} 释放={}",
				attachedSite->PieceNameAt(attachedIndex), attachedDist, dir.x, dir.y, dir.z, forceScale, speed, ok);
			if (ok) {
				return 1;
			}
		}

		// 墙上没有可释放的块了 → 只推走最近的那一块（不再碰别的）。
		if (bestSite) {
			const SiteGraph* siteGraph = graph ? graph->FindSite(bestSite->base) : nullptr;
			const auto*      info = siteGraph ? siteGraph->Find(bestSite->PieceNameAt(bestIndex)) : nullptr;
			const float      forceScale = std::clamp(info ? info->forceScale : 1.0f, 0.0f, Settings::Get().maxForceScale);
			const float      pushSpeed = std::min(std::max(1.0f, settings.projectileBlastSpeed) * forceScale, kMaxBlastSpeed);

			const auto pushed = bestSite->PushPieceByIndex(bestIndex, dir, pushSpeed) ? std::size_t{ 1 } : std::size_t{ 0 };
			logger::info("  投射物冲击：推走已分离的 '{}'（距离 {:.0f}），方向 ({:.2f},{:.2f},{:.2f}) force={:.1f} 速度={:.0f} 推动={}",
				bestSite->PieceNameAt(bestIndex), bestDist, dir.x, dir.y, dir.z, forceScale, pushSpeed, pushed);
			return pushed;
		}
		return 0;
	}

	void FractureSystem::ProcessProjectiles()
	{
		// v0.4.71：`Projectile::UpdateImpl` 钩子实测**根本不被调用**（日志里一条都没有），
		// 于是改用引擎自己的全局投射物列表 `Projectile::Manager`（unlimited / limited / pending）。
		// 这个函数由主线程 Tick 每 100ms 调一次，纯读，安全。
		auto* manager = RE::Projectile::Manager::GetSingleton();
		if (!manager) {
			return;
		}

		auto scan = [this](const RE::BSTArray<RE::ProjectileHandle>& a_handles) {
			for (const auto& handle : a_handles) {
				auto ptr = handle.get();
				if (ptr) {
					OnProjectileUpdate(ptr.get());
				}
			}
		};

		scan(manager->unlimited);
		scan(manager->limited);
		scan(manager->pending);

		// v0.4.76：清掉"已经消失/很久没更新"的跟踪项，避免命中时匹配到旧投射物。
		const auto now = std::chrono::steady_clock::now();
		for (auto it = _projectiles.begin(); it != _projectiles.end();) {
			const auto& tracked = it->second;
			const bool  dead = !tracked.ref || tracked.lastSeen.time_since_epoch().count() == 0 ||
							  now - tracked.lastSeen > std::chrono::seconds(2);
			it = dead ? _projectiles.erase(it) : std::next(it);
		}
	}

	void FractureSystem::OnProjectileUpdate(RE::Projectile* a_proj)
	{
		// v0.4.70：跟踪飞行中的投射物。
		//   ① 记录速度 → 命中事件能拿到真实飞行方向（冰矛问题）；
		//   ② 有范围的投射物（冰风暴这类"移动 AOE"）→ 范围内主动做径向+前向冲击。
		if (!a_proj) {
			return;
		}

		const auto now = std::chrono::steady_clock::now();
		auto&      tracked = _projectiles[a_proj];
		tracked.ref.reset(a_proj);
		tracked.lastSeen = now;
		// v0.4.76：记下"基对象 FormID" —— 命中事件里的 projectile 字段就是它。
		if (auto* base = a_proj->GetBaseObject()) {
			tracked.baseFormID = base->GetFormID();
		}

		// 速度：运行数据里有现成的（velocity / linearVelocity），不必走虚函数。
		auto& runtime = a_proj->GetProjectileRuntimeData();   // v0.4.79：非 const —— BSSimpleList 的 const_iterator 在这个版本里不可用
		RE::NiPoint3 velocity = runtime.linearVelocity;
		if (Length(velocity) < 0.01f) {
			velocity = runtime.velocity;
		}
		tracked.velocity = velocity;
		tracked.lastPos = a_proj->GetPosition();

		// v0.4.79：读引擎自己的命中记录 —— `impacts` 里每条的 `colObj` 就是命中的碰撞体。
		// 取第一条有 colObj 的（列表头通常是最新一次），存下来给命中事件精确判块用。
		tracked.lastImpactObject.reset();
		for (auto& impact : runtime.impacts) {
			if (impact && impact->colObj) {
				// bhkCollisionObject → NiCollisionObject（基类）
				tracked.lastImpactObject.reset(static_cast<RE::NiCollisionObject*>(impact->colObj.get()));
				break;
			}
		}

		const auto position = a_proj->GetPosition();

		// 范围：① 这个投射物对应的效果的 area（冰风暴这类"范围投射物"就在这里）
		//       ② 其次它所属法术效果的最大范围
		//       ③ 再次运行数据/基对象自带的爆炸半径
		if (tracked.area < 0.0f) {
			float       area = 0.0f;
			const char* areaFrom = "无";
			if (runtime.avEffect) {
				const auto effectArea = runtime.avEffect->data.spellmakingArea;
				if (effectArea > 0) {
					area = static_cast<float>(effectArea);
					areaFrom = "效果area";
				}
			}
			if (area <= 0.0f && runtime.spell) {
				const auto largest = runtime.spell->GetLargestArea();
				if (largest > 0) {
					area = static_cast<float>(largest);
					areaFrom = "法术最大area";
				}
			}
			if (area <= 0.0f && runtime.explosion && runtime.explosion->data.radius > 0.0f) {
				area = runtime.explosion->data.radius;
				areaFrom = "运行爆炸半径";
			}
			if (area <= 0.0f) {
				if (auto* base = a_proj->GetBaseObject() ? a_proj->GetBaseObject()->As<RE::BGSProjectile>() : nullptr) {
					if (base->data.explosionType && base->data.explosionType->data.radius > 0.0f) {
						area = base->data.explosionType->data.radius;
						areaFrom = "基对象爆炸半径";
					}
				}
			}
			tracked.area = area;
			// v0.4.72：把"范围从哪来"也打出来，方便判断 15 这种小值是哪条兜底。
			logger::info("投射物 '{}' 范围={:.0f}（来源={}）速度=({:.0f},{:.0f},{:.0f})",
				a_proj->GetName() ? a_proj->GetName() : "?", area, areaFrom, velocity.x, velocity.y, velocity.z);
		}

		// 没有范围：只当"方向记录"，不做破坏。
		if (tracked.area <= 0.0f) {
			tracked.prevPos = position;
			tracked.hasPrev = true;
			return;
		}

		// 限流：同一个投射物 150ms 才处理一次。
		if (tracked.lastBlast.time_since_epoch().count() != 0 &&
			now - tracked.lastBlast < std::chrono::milliseconds(150)) {
			tracked.prevPos = position;
			tracked.hasPrev = true;
			return;
		}

		// 用"上一帧位置 → 当前位置"这条线段当扫掠体积，避免快速投射物一帧跨过墙。
		RE::NiPoint3 segStart = tracked.hasPrev ? tracked.prevPos : position;
		const RE::NiPoint3 segEnd = position;
		const auto         seg = segEnd - segStart;
		const float        segLen = Length(seg);

		const auto& settings = Settings::Get();
		// v0.4.73：先取"最小生效半径"，再乘倍率 —— 冰风暴效果只写 15，不放大等于没触发。
		const float area = std::max(tracked.area, settings.projectileBlastMinRadius) * std::max(0.1f, settings.projectileBlastRadiusScale);
		const float speed = std::max(settings.projectileBlastSpeed, 1.0f);

		// 前向单位矢量（速度太小就用线段方向）。
		RE::NiPoint3 forward = velocity;
		float        flen = Length(forward);
		if (flen < 1.0f && segLen > 1.0f) {
			forward = seg;
			flen = segLen;
		}
		if (flen > 1e-3f) {
			forward.x /= flen;
			forward.y /= flen;
			forward.z /= flen;
		}

		std::size_t hits = 0;
		std::vector<RE::TESObjectREFR*> targets;
		for (auto& [ref, entry] : _entries) {
			if (!entry.root) {
				continue;
			}
			// 用"点到线段"的距离判断，而不是点到点。
			const auto& center = entry.root->worldBound.center;
			float       t = 0.0f;
			if (segLen > 1e-3f) {
				t = std::clamp(((center - segStart).Dot(seg) / (segLen * segLen)), 0.0f, 1.0f);
			}
			const RE::NiPoint3 closest = segStart + seg * t;
			const float        dist = Length(center - closest) - entry.root->worldBound.radius;
			if (dist > area + 64.0f) {
				continue;
			}
			auto* live = RE::TESForm::LookupByID<RE::TESObjectREFR>(entry.formID);
			if (live) {
				targets.push_back(live);
			}
		}

		if (!targets.empty()) {
			BlastInfo blast;
			blast.center = segLen > 1.0f ? (segStart + seg * 0.5f) : position;
			blast.radius = area;
			blast.speed = speed;
			blast.cause = "范围法术冲击";
			blast.direction = forward;
			blast.directionWeight = 0.25f;   // 径向 0.75 + 前向 0.25
			for (auto* target : targets) {
				hits += BreakBlast(target, blast);
				if (settings.blastPushDebris) {
					if (auto* entry = Find(target)) {
						for (auto& site : entry->sites) {
							hits += site->PushPieces(blast.center, blast.radius, blast.speed * 0.5f);
						}
					}
				}
			}
			if (hits > 0) {
				logger::info("范围法术冲击：投射物 '{}' 半径 {:.0f}，处理 {} 块",
					a_proj->GetName() ? a_proj->GetName() : "?", area, hits);
			}
		}

		tracked.lastBlast = now;
		tracked.prevPos = position;
		tracked.hasPrev = true;
	}

	bool FractureSystem::ProjectileDirectionNear(const RE::NiPoint3& a_point, float a_maxDistance, RE::NiPoint3& a_out) const
	{
		// 命中瞬间真实引用可能已经销毁，但飞行时我们记录过速度。
		float bestDist = a_maxDistance;
		bool  found = false;
		for (const auto& [raw, tracked] : _projectiles) {
			if (!(Length(tracked.velocity) > 1.0f)) {
				continue;
			}
			const auto anchor = tracked.hasPrev ? tracked.prevPos : RE::NiPoint3{};
			const float dist = Length(anchor - a_point);
			if (dist < bestDist) {
				bestDist = dist;
				a_out = tracked.velocity;
				found = true;
			}
		}
		return found;
	}

	bool FractureSystem::ProjectileForHit(RE::FormID a_baseFormID, RE::NiPoint3& a_dirOut, RE::NiPoint3& a_posOut,
		const RE::NiCollisionObject*& a_impactObjectOut) const
	{
		// v0.4.76：只认"基对象 FormID 匹配、且 500ms 内还在更新"的那个投射物。
		// v0.4.79：顺带把引擎记录的命中碰撞体带出来（可为空）。
		a_impactObjectOut = nullptr;
		if (a_baseFormID == 0) {
			return false;
		}
		const auto now = std::chrono::steady_clock::now();
		bool       found = false;
		std::chrono::steady_clock::time_point bestSeen{};
		for (const auto& [raw, tracked] : _projectiles) {
			if (tracked.baseFormID != a_baseFormID) {
				continue;
			}
			if (tracked.lastSeen.time_since_epoch().count() == 0 ||
				now - tracked.lastSeen > std::chrono::milliseconds(500)) {
				continue;
			}
			if (!(Length(tracked.velocity) > 1.0f)) {
				continue;
			}
			if (!found || tracked.lastSeen > bestSeen) {
				bestSeen = tracked.lastSeen;
				a_dirOut = tracked.velocity;
				a_posOut = tracked.lastPos;
				a_impactObjectOut = tracked.lastImpactObject.get();
				found = true;
			}
		}
		return found;
	}

	bool FractureSystem::ProjectileNear(const RE::NiPoint3& a_point, float a_maxDistance,
		RE::NiPoint3& a_dirOut, RE::NiPoint3& a_posOut) const
	{
		// v0.4.73：找"离给定点最近的活投射物"，同时给出它的速度和最后位置。
		// 冰矛的命中事件没有命中点，就用这个位置当命中点。
		float bestDist = a_maxDistance;
		bool  found = false;
		for (const auto& [raw, tracked] : _projectiles) {
			if (!(Length(tracked.velocity) > 1.0f)) {
				continue;
			}
			auto* ref = tracked.ref.get();
			if (!ref) {
				continue;
			}
			const RE::NiPoint3 pos = ref->GetPosition();
			const float        dist = Length(pos - a_point);
			if (dist < bestDist) {
				bestDist = dist;
				a_dirOut = tracked.velocity;
				a_posOut = pos;
				found = true;
			}
		}
		return found;
	}

	std::size_t FractureSystem::BreakBlast(RE::TESObjectREFR* a_ref, const BlastInfo& a_blast)
	{		// v0.4.67：径向冲击 —— 范围内**所有**还没释放的碎块都释放并各自飞出去。
		// 不走"挑最近一块 + 支撑链连锁"那套（那套只适合近战单点，也是
		// "一炸只有一块飞出去、其余只是分离"的根因）。
		if (!a_ref || !a_ref->Get3D()) {
			return 0;
		}

		auto* entry = Find(a_ref);
		if (!entry || entry->root.get() != a_ref->Get3D()) {
			if (!OnReferenceLoaded(a_ref, "爆炸时补建")) {
				return 0;
			}
			entry = Find(a_ref);
			if (!entry) {
				return 0;
			}
		}

		const std::string nifPath = GetReferenceModelPath(a_ref);
		const auto*       graph = nifPath.empty() ? nullptr : LoadNifGraph(nifPath);
		auto*             world = GetBhkWorld(a_ref);

		float worldScale = RE::bhkWorld::GetWorldScale();
		if (!(worldScale > 0.0f)) {
			worldScale = 1.0f / 70.0f;
		}

		std::size_t released = 0;
		std::size_t inRange = 0;
		for (auto& sitePtr : entry->sites) {
			auto* site = sitePtr.get();
			if (!site) {
				continue;
			}
			const SiteGraph* siteGraph = graph ? graph->FindSite(site->base) : nullptr;

			// v0.4.96：**爆炸/龙吼这条路也要先同步锁定标记**，否则读档后直接龙吼
			// 会把作者设成静态的布景块一起放出来（实测门模型 f_01~f_04 被吹飞）。
			SyncPieceLocks(site, siteGraph);

			// v0.4.91：这个单元如果**一块可碎的都没有**（全是静态布景块），别切碎块态。
			bool hasBreakable = false;
			for (std::size_t bi = 0; bi < site->PieceCount(); ++bi) {
				if (!site->IsPieceLocked(bi) && !site->IsReleased(bi)) {
					hasBreakable = true;
					break;
				}
			}

			// 先切到碎块态（隐藏 _i、显示 _f）。已经碎过就不用再切。
			if (hasBreakable && !site->fractured) {
				site->ShowFractured();
			}

			for (std::size_t i = 0; i < site->PieceCount(); ++i) {
				auto* node = site->PieceNodeAt(i);
				if (!node || site->IsReleased(i) || site->IsPieceLocked(i)) {
					continue;
				}
				const auto& center = node->worldBound.center;
				RE::NiPoint3 rel{ center.x - a_blast.center.x, center.y - a_blast.center.y, center.z - a_blast.center.z };
				float        dist = std::sqrt(rel.x * rel.x + rel.y * rel.y + rel.z * rel.z);
				if (dist > a_blast.radius) {
					continue;
				}
				++inRange;
				if (dist < 1e-3f) {
					rel = RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
					dist = 1.0f;
				}
				rel.x /= dist;
				rel.y /= dist;
				rel.z /= dist;

				const float falloff = std::clamp(1.0f - dist / std::max(1.0f, a_blast.radius), 0.15f, 1.0f);
				const auto* info = siteGraph ? siteGraph->Find(site->PieceNameAt(i)) : nullptr;
				const float forceScale = std::clamp(info ? info->forceScale : 1.0f, 0.0f, Settings::Get().maxForceScale);   // v0.4.72：线性，10 就是 10 倍（原来 sqrt 让 10 和 100 差别很小）
				const float speed = std::min(a_blast.speed * falloff * forceScale, kMaxBlastSpeed);
				if (speed <= 0.0f) {
					continue;
				}

				// 径向方向：**纯径向**（不做"强制向上"）。
				// v0.4.68：之前统一夹成 z≥0.18，于是"火球在碎块上方爆炸"也会把碎块往上推，
				// 明显违反直觉 —— 爆炸在哪儿，碎块就该背离哪儿飞。
				// v0.4.70：移动型 AOE（冰风暴）按 directionWeight 混入"推进方向"。
				RE::NiPoint3 dir = Normalized(rel, rel);
				if (a_blast.directionWeight > 0.0f) {
					const float dlen = Length(a_blast.direction);
					if (dlen > 1e-3f) {
						const RE::NiPoint3 fwd{ a_blast.direction.x / dlen, a_blast.direction.y / dlen, a_blast.direction.z / dlen };
						const float        w = std::clamp(a_blast.directionWeight, 0.0f, 1.0f);
						dir = Normalized(rel * (1.0f - w) + fwd * w, fwd);
					} else {
						dir = rel;   // 离中心太近、没有径向可言时用前进方向（上层已处理 dlen==0）
					}
				}

				LaunchSpec spec;
				spec.velocity = RE::NiPoint3{ dir.x * speed, dir.y * speed, dir.z * speed } * worldScale;
				// v0.4.94：法术/龙吼路径的自旋 —— 与弹射的 launchSpin 完全分开。
				// 每块 JSON 的 "blast_spin" 优先；没写就用 INI 的 fBlastSpin（默认 180°/s）。
				const float blastSpinDeg = (info && info->blastSpin >= 0.0f) ? info->blastSpin : Settings::Get().blastSpin;
				const float blastSpinClamped = std::min(blastSpinDeg, 5000.0f);
				if (blastSpinClamped > 0.0f) {
					spec.angular = RandomUnitVector() * (blastSpinClamped * 0.017453292f * RandFloat(0.85f, 1.0f));
				} else {
					spec.angular = RE::NiPoint3{};
				}
				spec.valid = true;
				spec.source = a_blast.cause;

				if (site->ReleasePiece(i, world, std::addressof(spec), std::addressof(dir))) {
					++released;
					logger::debug("  冲击释放 '{}': 距离={:.0f} 衰减={:.2f} force={:.2f} 速度={:.0f}",
						site->PieceNameAt(i), dist, falloff, forceScale, speed);

					// v0.4.81：**BreakBlast 也要生成特效**。
					// 之前它只做释放，所以爆炸/冰风暴打中的碎块没有 impact/attach 特效；
					// 3.1 里所有命中都走 Break（特效在 Break 里），这就是"法术打碎块没特效"的根因之一。
					if (info && (!info->impactVfx.empty() || !info->attachVfx.empty())) {
						auto* vfxNode = site->PieceNodeAt(i);
						if (vfxNode) {
							const auto&  c = vfxNode->worldBound.center;
							RE::NiPoint3 outward{ c.x - a_blast.center.x, c.y - a_blast.center.y, c.z - a_blast.center.z };
							if (Length(outward) < 1.0f) {
								outward = RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
							} else {
								outward = Normalized(outward, RE::NiPoint3{ 0.0f, 0.0f, 1.0f });
							}
							const float margin = Settings::Get().vfxSpawnMargin;
							const auto  pos = Settings::Get().vfxSpawnAtCenter ? c : AttachSpawnPoint(vfxNode, outward, margin);

							for (const auto& spec : info->impactVfx) {
								SpawnVfx(a_ref, spec, vfxNode, pos, 1.0f, true);
							}
							for (const auto& spec : info->attachVfx) {
								SpawnVfx(a_ref, spec, vfxNode, pos, 1.0f, true);
							}
						}
					}
				}
			}
		}

		if (inRange > 0) {
			logger::info("  冲击释放：半径 {:.0f} 内 {} 块，实际释放 {} 块（'{}'）",
				a_blast.radius, inRange, released, DescribeRef(a_ref));
		}
		return released;
	}

	void FractureSystem::SyncPieceLocks(FractureSite* a_site, const SiteGraph* a_graph)
	{
		if (!a_site || !a_graph) {
			return;
		}
		std::size_t lockedCount = 0;
		for (std::size_t i = 0; i < a_site->PieceCount(); ++i) {
			const auto* info = a_graph->Find(a_site->PieceNameAt(i));
			const int   motion = info ? info->motionSystem : 1;
			const bool  locked = info && !IsDynamicMotionSystem(motion);
			a_site->SetPieceLocked(i, locked, motion);
			if (locked) {
				++lockedCount;
			}
		}
		if (lockedCount > 0) {
			logger::debug("'{}': {} 块的运动系统不是动态（4/5/…），锁定为永久静止、不参与连锁",
				a_site->base, lockedCount);
		}
	}

	bool FractureSystem::Break(RE::TESObjectREFR* a_ref, std::string_view a_cause, const RE::NiPoint3* a_hitPoint, RE::TESObjectREFR* a_attacker, const BlastInfo* a_blast, const RE::NiPoint3* a_direction)
	{
		if (!a_ref) {
			return false;
		}

		// 命中这一瞬间也采一次挥动位置：两次采样的位移方向就是这一击的力度方向。
		SampleAttackSwing();

		auto* root = a_ref->Get3D();
		if (!root) {
			return false;
		}

		auto* entry = Find(a_ref);
		if (!entry || entry->root.get() != root) {
			// 没收到加载通知（例如插件中途载入）：命中时补建状态，再立刻碎掉。
			if (!OnReferenceLoaded(a_ref, "命中时补建")) {
				return false;
			}
			entry = Find(a_ref);
			if (!entry) {
				return false;
			}
		}

		// 1) 选单元：用玩家瞄准射线打各个 _i 的包围球，取最近命中的那个。
		//    同一份 NIF 里的 Cube / Sphere 因此互不干扰。
		auto ray = GetPlayerAimRay();

		auto* player = RE::PlayerCharacter::GetSingleton();
		// 攻击者不是玩家（NPC、队友、召唤物……）时，"打在哪"完全由它自己决定，
		// 不再借用玩家准星；玩家自己攻击时保持原来的准星逻辑，避免回归。
		const bool attackerIsOther = a_attacker && a_attacker != player;

		RE::NiPoint3 attackOrigin{};
		bool         haveAttackOrigin = false;
		if (attackerIsOther) {
			attackOrigin = AttackOrigin(a_attacker, haveAttackOrigin);
		}

		FractureSite* site = nullptr;

		if (a_hitPoint) {
			// 已经知道命中点（投射物落点 / 爆炸中心）：按"离命中点最近的单元"选，
			// 完全不看准星。多单元 NIF（Cube/Sphere）时这条尤其重要。
			float best = std::numeric_limits<float>::max();
			for (auto& candidate : entry->sites) {
				if (!candidate->intactRoot) {
					continue;
				}
				const auto& bound = candidate->intactRoot->worldBound;
				const float distance = Length(*a_hitPoint - bound.center) - bound.radius;
				if (distance < best) {
					best = distance;
					site = candidate.get();
				}
			}
		}

		if (!site) {
			site = [&]() -> FractureSite* {
				float         bestScore = std::numeric_limits<float>::max();
				FractureSite* best = nullptr;
				for (auto& candidate : entry->sites) {
					if (!candidate->intactRoot) {
						continue;
					}
					const auto& bound = candidate->intactRoot->worldBound;
					float       score = 0.0f;
					if (ray.valid) {
						const auto  delta = bound.center - ray.start;
						const float along = delta.x * ray.direction.x + delta.y * ray.direction.y + delta.z * ray.direction.z;
						if (along < 0.0f) {
							continue;
						}
						const float sx = delta.x - along * ray.direction.x;
						const float sy = delta.y - along * ray.direction.y;
						const float sz = delta.z - along * ray.direction.z;
						const float perp = std::sqrt(sx * sx + sy * sy + sz * sz);
						if (perp > bound.radius + 64.0f) {
							continue;  // 射线没打中这个模型
						}
						score = perp;
					}
					if (score < bestScore) {
						bestScore = score;
						best = candidate.get();
					}
				}
				return best;
			}();
		}

		if (!site && haveAttackOrigin) {
			// 玩家没看着这面墙（典型情况：NPC 打墙）。按"攻击者离哪个单元最近"选。
			float best = std::numeric_limits<float>::max();
			for (auto& candidate : entry->sites) {
				if (!candidate->intactRoot || candidate->AllReleased()) {
					continue;
				}
				const auto& bound = candidate->intactRoot->worldBound;
				const float distance = Length(bound.center - attackOrigin) - bound.radius;
				if (distance < best) {
					best = distance;
					site = candidate.get();
				}
			}
		}

		if (!site) {
			// 还是没命中任何模型：取第一个还有碎块可放的单元。
			for (auto& candidate : entry->sites) {
				if (candidate->intactRoot && !candidate->AllReleased()) {
					site = candidate.get();
					break;
				}
			}
		}
		if (!site) {
			return false;
		}

		// 1.5) 接触点：这一击到底打在模型的哪里。
		//      优先级：投射物落点 > 攻击者武器射线 > 玩家准星射线 > 眼睛→模型中心。
		//      拿不到就退回原来的准星选块（行为不比以前差）；真正的保护在选块之后：
		//      选不到块就把碎块态还原，不留"静默切态"的副作用。
		RE::NiPoint3 contact{};
		const char*  contactBy = nullptr;
		// v0.4.90：接触点射线实际打中的是哪一块（能拿到就精确到块，不再靠包围球猜）。
		std::optional<std::size_t> contactPiece;

		// 命中点的表面法线（朝射线起点那一侧），用来让碎块从墙里往外弹。
		RE::NiPoint3 hitSurfaceNormal{};
		bool         haveSurfaceNormal = false;

		auto tryContactRay = [&](const RE::NiPoint3& a_from, const RE::NiPoint3& a_to, const char* a_tag) -> bool {
			const auto dir  = Normalized(a_to - a_from, RE::NiPoint3{ 0.0f, 1.0f, 0.0f });
			auto       from = a_from;

			for (int attempt = 0; attempt < 4; ++attempt) {
				RE::NiPoint3 normal{};
				RE::NiPoint3 point{};
				auto*        body = PickBodyAlongRay(a_ref, from, a_to, &normal, &point);
				if (!body) {
					if (attempt == 0) {
						logger::debug("  接触点射线({})没有命中任何碰撞体", a_tag);
					}
					return false;
				}
				if (site->OwnsBody(body)) {
					contact = point;
					contactBy = a_tag;
					contactPiece = site->FindPieceByBody(body);
					if (Length(normal) > 0.5f) {
						hitSurfaceNormal = normal;
						haveSurfaceNormal = true;
					}
					return true;
				}
				// 被别的东西挡住（挤在中间的人群、地形、道具）：从挡住的位置往前挪一点
				// 继续打，直到打中这个单元自己的碰撞面。人多的时候这一步是必需的，
				// 否则"被 20 个强盗围住"时射线永远先撞到人。
				logger::debug("  接触点射线({})第 {} 次被别的碰撞体挡住，穿透后重试", a_tag, attempt + 1);
				from = point + dir * 8.0f;
				if (Length(a_to - from) < 8.0f) {
					return false;
				}
			}
			return false;
		};

		if (a_hitPoint) {
			// 投射物落点 / 爆炸中心：这就是真实接触点，不用再打射线。
			contact = *a_hitPoint;
			contactBy = "命中点(投射物/爆炸)";
		}

		if (!contactBy && a_attacker) {
			// 投射物法术：用"施法瞬间的瞄准方向"定位。
			// 火球飞到一半时玩家的准星往往已经移开，用命中瞬间的准星会选错块。
			RE::NiPoint3 castFrom{};
			RE::NiPoint3 castDir{};
			if (GetCastAim(a_attacker->GetFormID(), castFrom, castDir)) {
				(void)tryContactRay(castFrom, castFrom + castDir * 4096.0f, "施法瞄准");
			}
		}

		if (!contactBy && haveAttackOrigin && site->intactRoot) {
			const auto& center = site->intactRoot->worldBound.center;
			if (!tryContactRay(attackOrigin, center, "攻击者武器")) {
				// 贴脸砍时武器挂点可能已经在碰撞体内部（Havok 从内部出发的射线不返回命中）：
				// 沿"远离模型中心"的方向退一段再打。
				const auto away = Normalized(attackOrigin - center, RE::NiPoint3{ 0.0f, 1.0f, 0.0f });
				(void)tryContactRay(attackOrigin + away * 96.0f, center, "攻击者武器(后撤)");
			}
		}

		if (!contactBy && haveAttackOrigin && site->intactRoot) {
			// 攻击者那条射线彻底打不通（起点在碰撞体里 / 被完全挡住）：
			// 从"朝向攻击者那一侧的包围球表面"朝模型中心打。这条线一定能命中模型
			// 面向攻击者的那一面，接触点虽然粗一点，但方向绝对没错。
			const auto& bound       = site->intactRoot->worldBound;
			const auto  dirToCenter = Normalized(bound.center - attackOrigin, RE::NiPoint3{ 0.0f, 1.0f, 0.0f });
			const auto  start       = bound.center - dirToCenter * (bound.radius + 64.0f);
			(void)tryContactRay(start, bound.center, "攻击者方向(球面)");
		}

		if (!contactBy && ray.valid) {
			(void)tryContactRay(ray.start, ray.start + ray.direction * 4096.0f, "玩家瞄准");
		}
		// 注意：这里**不再**有"眼睛→模型中心"那种兜底。
		// 它是纯粹的猜测：玩家打地上已经分离的碎块时，那条射线会把接触点算到墙上，
		// 于是又去放一块墙上的碎块（实测过）。宁可这次不触发，也不乱放。

		if (!contactBy) {
			// 拿不到接触点就**不触发**。以前这里会退回"按准星选块"，结果玩家打地上
			// 已经分离的碎块时，射线被地形挡住 → 猜一个墙上的点 → 放掉墙上的另一块。
			// 现在宁可这一击不生效，也不再猜。
			logger::info("'{}' 被{}命中，但算不出接触点（攻击者={}），本次不触发",
				DescribeRef(a_ref), a_cause, a_attacker ? DescribeRef(a_attacker) : "<无>");
			return false;
		}

		logger::debug("  接触点来源={} point=({:.1f},{:.1f},{:.1f}) 攻击者={}",
			contactBy, contact.x, contact.y, contact.z,
			a_attacker ? DescribeRef(a_attacker) : "<无>");

		// 1.85) v0.4.24：同步“NIF 运动系统锁定”标记。非 1/2/3（动态）的块永久静止，
		//       不参与释放/连锁。必须在选块和 guard 之前做。
		const std::string nifPath = GetReferenceModelPath(a_ref);
		const auto*       graph = nifPath.empty() ? nullptr : LoadNifGraph(nifPath);
		const SiteGraph*  siteGraph = graph ? graph->FindSite(site->base) : nullptr;
		SyncPieceLocks(site, siteGraph);

		// 1.9) 打中的如果是"已经分离出去的那一块"，这一击不该再放别的块。
		//      碎块有显式状态：只有 Attached 的块参与原始物体的破坏判定，
		//      Detaching / Detached 一律不参与（不靠距离判断，靠状态）。
		//
		//      v0.4.28：加一个例外——**卡在原位的已分离块不能把整面墙锁死**。
		//      实测（2026-11-22 09:45:56~09:46:20）：碎块切动态后 0.7s 内速度就被邻居吃成 0，
		//      位置几乎没动（f_16: 释放时 (261.8,-668.8,-0.9)，0.7s 后 (261.9,-668.8,-0.9)），
		//      于是它永远是最"近"的一块，连续 19 次命中全被它挡掉，墙再也打不碎。
		//
		//      v0.4.29：同一条规则也用在**锁定块**上（f_01 是故意设成静态的）。
		//      实测 09:57:58~09:58:39：传送回来后每一次命中都被 f_01 挡掉，而接触点遍布整面墙
		//      —— 说明"最近的那块"和"玩家真正打的位置"经常不是同一块。
		//      判据统一成：接触点 fStuckPieceOverrideDistance 内还有 Attached 且未锁定的块 → 按"打墙"处理。
		// v0.4.29：诊断——这一击的接触点离各块有多远、谁最近、半径多大。
		// 只写日志；"为什么总是选中角落的 f_01"就靠这 5 行判断。
		if (Settings::Get().physicsProbe) {
			site->LogPickCandidates(contact);
		}

		std::optional<std::size_t> stuckPiece;
		if (auto hitPiece = site->NearestPieceIncludingReleased(contact, /*a_skipLocked*/ true)) {
			const auto stage = site->PieceStageOf(*hitPiece);
			const bool locked = site->IsPieceLocked(*hitPiece);
			if (locked || stage != PieceStage::kAttached) {
				// v0.4.35：这个距离从常量改成 INI 键 fStuckPieceOverrideDistance（游戏单位）。
				// 大型建筑（整栋房子只有右侧两块可碎）可以调小，避免"砍左边、右边掉"。
				const float                overrideDistance = Settings::Get().stuckPieceOverrideDistance;
				std::optional<std::size_t> attached;
				float                      nearestAttachedDistance = -1.0f;
				if (auto pick = site->PickNearestToPoint(contact, 0.0f, /*a_skipLocked*/ true)) {
					if (!site->IsPieceLocked(*pick)) {
						attached = pick;
						nearestAttachedDistance = site->PieceSurfaceDistance(*pick, contact);
					}
				}

				if (attached && nearestAttachedDistance <= overrideDistance) {
					if (stage != PieceStage::kAttached) {
						stuckPiece = *hitPiece;  // 只有已分离的块才补推；锁定块必须保持静止
					}
					logger::debug("'{}' 被{}命中：{} '{}'，但墙上 '{}' 离接触点只有 {:.1f}（阈值 {:.0f}），按“打墙”处理{}",
						DescribeRef(a_ref), a_cause,
						locked ? "最近的是固定碎块" : "最近的是已分离的碎块",
						site->PieceNameAt(*hitPiece), site->PieceNameAt(*attached), nearestAttachedDistance,
						overrideDistance,
						stuckPiece ? "（并补推卡住那块）" : "");
				} else if (locked) {
					logger::info("'{}' 被{}命中：打中的是固定碎块 '{}'（NIF 运动系统={}，非动态），保持静止、不触发破坏",
						DescribeRef(a_ref), a_cause, site->PieceNameAt(*hitPiece), site->PieceMotionSystemOf(*hitPiece));
					return false;
				} else {
					logger::debug("'{}' 被{}命中：打中的是已经分离的碎块 '{}'（阶段={}，最近的可碎块距离 {:.1f}），不触发新的破坏",
						DescribeRef(a_ref), a_cause, site->PieceNameAt(*hitPiece), static_cast<int>(stage),
						nearestAttachedDistance);
					return false;
				}
			}
		}

		// v0.4.90：**真正打中的是静态布景块**（NIF 运动系统 4-7，作者故意设成静态的部分）
		// → 什么都不做：不切碎块态、不释放任何块、不放特效。
		// 用户要求："打到该是静止的碎块的位置，就不要切换到碎块模型"。
		// 注意：这里用的是**射线实际命中的那个刚体**，不是包围球最近的块，
		// 所以不会因为"大块包围球把接触点包住"而误判。
		if (contactPiece && site->IsPieceLocked(*contactPiece)) {
			logger::info("'{}' 被{}命中：打中的是静态布景块 '{}'（NIF 运动系统={}），不切碎块态、不触发破坏",
				DescribeRef(a_ref), a_cause, site->PieceNameAt(*contactPiece),
				site->PieceMotionSystemOf(*contactPiece));
			return false;
		}

		// 2) 首次命中该单元：切到碎块态（_i 隐藏、碎块显示但仍固定）。
		const bool justFractured = !site->fractured;
		if (justFractured) {
			site->SetCellWorld(GetBhkWorld(a_ref));
			site->ShowFractured();
			entry->probeTicks = 3;
		}

		// 3) 选块：离接触点最近、且**仍然 Attached** 的碎块。这是"哪一块变动态"的唯一依据。
		//    不再有"按准星兜底"——那等于又回到"猜一块来放"，问题一就是这么来的。
		std::optional<std::size_t> picked;
		const char*                pickedBy = "无";

		// v0.4.90：射线已经命中具体某一块时，就用它（比包围球"最近块"精确）。
		if (contactPiece && !site->IsPieceLocked(*contactPiece) &&
			site->PieceStageOf(*contactPiece) == PieceStage::kAttached) {
			picked = contactPiece;
			pickedBy = "射线命中块";
		}
		if (!picked) {
			picked = site->PickNearestToPoint(contact, Settings::Get().releaseRadius);
			if (picked) {
				pickedBy = "接触点最近块";
			}
		}
		if (!picked) {
			// 这一击选不到任何块：把刚刚切过去的碎块态还原，别留下"静默切态"。
			if (justFractured) {
				site->ShowIntact();
				entry->probeTicks = -1;
			}
			logger::info("'{}' 被{}命中，但单元 '{}' 没有可释放的碎块（接触点来源={}）",
				DescribeRef(a_ref), a_cause, site->base, contactBy);
			return false;
		}

		// 5) 关系图 → 支撑链：支撑者全部被释放的碎块也跟着掉
		//    （nifPath / graph / siteGraph / 运动系统锁定标记在 1.85 已经取过）

		std::vector<std::size_t> releaseOrder;
		releaseOrder.push_back(*picked);

		const FragmentInfo* hitInfo = nullptr;
		std::size_t         chained = 0;

		if (siteGraph) {
			const auto hitName = site->PieceNameAt(*picked);
			hitInfo = siteGraph->Find(hitName);

			std::unordered_set<std::string> released{ hitName };
			// v0.4.56：max_hop 的含义改成"一次命中最多释放几块（含被打中的那块）"。
			// 所以连锁名额 = max_hop - 1；max_hop=1 → 只释放被打中的那块（无连锁）；0 = 不限。
			const int  maxHop      = siteGraph->maxHop;
			const bool unlimited   = (maxHop == 0);
			const int  chainBudget = unlimited ? 0 : std::max(0, maxHop - 1);
			bool                           progress = true;

			while (progress && (unlimited || static_cast<int>(chained) < chainBudget)) {
				progress = false;
				for (const auto& fragment : siteGraph->fragments) {
					if (released.contains(fragment.id) || fragment.supportedBy.empty()) {
						continue;  // 已释放，或本来就踩在地上
					}
					const bool loose = Settings::Get().supportMode == 1;
					bool       loseSupport = false;
					for (const auto& supporter : fragment.supportedBy) {
						const bool gone = released.contains(supporter);
						if (loose) {
							if (gone) {  // 任一支撑者没了就掉
								loseSupport = true;
								break;
							}
						} else if (!gone) {  // 严格：必须全部没
							loseSupport = false;
							break;
						} else {
							loseSupport = true;
						}
					}
					if (!loseSupport) {
						continue;
					}
					released.insert(fragment.id);
					if (auto index = site->FindPieceIndex(fragment.id)) {
						// v0.4.24：运动系统锁定的块永远不释放，连锁直接跳过。
						if (site->IsPieceLocked(*index)) {
							logger::debug("  连锁跳过 '{}'：NIF 运动系统={}（非动态，永久静止）",
								fragment.id, site->PieceMotionSystemOf(*index));
							continue;
						}
						// ★ 只把"当前仍然是 Attached"的块算进本击。关系图是静态的，
						// 上一击已经分离的块在 JSON 里仍然是合法候选；不查运行时状态的话，
						// 它们会混进 releaseOrder，特效就会在已经躺在地上的旧碎块身上生成
						// （2026-11-22 02:50 日志：f_28/f_16/f_17 阶段=2 仍在"本击第 k 块"里）。
						if (site->PieceStageOf(*index) != PieceStage::kAttached || site->IsReleased(*index)) {
							logger::debug("  连锁跳过 '{}'：已经分离（阶段={}），不属于本击", fragment.id,
								static_cast<int>(site->PieceStageOf(*index)));
							continue;
						}
						releaseOrder.push_back(*index);
					}
					progress = true;
					++chained;
					if (!unlimited && static_cast<int>(chained) >= chainBudget) {
						break;
					}
				}
			}
		} else {
			logger::debug("没有找到 '{}' 的关系图，只释放被击中的那一块", nifPath);
		}

		// 6.5) 悬空检测：没有任何仍在站立的碎块位于正下方 → 判为悬空，直接释放
		if (siteGraph) {
			const bool unlimited   = (siteGraph->maxHop == 0);
			const int  chainBudget = unlimited ? 0 : std::max(0, siteGraph->maxHop - 1);
			auto      hasSupportBelow = [&](std::size_t a_index) {
                auto* a = site->PieceNodeAt(a_index);
                if (!a) {
                    return true;
                }
                const auto& ca = a->worldBound.center;
                const float ra = a->worldBound.radius;

                for (std::size_t j = 0; j < site->PieceCount(); ++j) {
                    if (j == a_index) {
                        continue;
                    }
                    if (site->IsReleased(j) || std::find(releaseOrder.begin(), releaseOrder.end(), j) != releaseOrder.end()) {
                        continue;
                    }
                    auto* b = site->PieceNodeAt(j);
                    if (!b) {
                        continue;
                    }
                    const auto& cb = b->worldBound.center;
                    if (cb.z >= ca.z - 1.0f) {
                        continue;  // 不在下方
                    }
                    const float dx = cb.x - ca.x;
                    const float dy = cb.y - ca.y;
                    if (std::sqrt(dx * dx + dy * dy) <= ra + b->worldBound.radius) {
                        return true;
                    }
                }
                return false;
            };

			for (std::size_t i = 0; i < site->PieceCount(); ++i) {
				if (site->IsReleased(i) || std::find(releaseOrder.begin(), releaseOrder.end(), i) != releaseOrder.end()) {
					continue;
				}
				// v0.4.24：运动系统锁定的块不参与任何释放（包括悬空检测）。
				if (site->IsPieceLocked(i)) {
					continue;
				}
				if (!unlimited && static_cast<int>(chained) >= chainBudget) {
					break;
				}
				if (!hasSupportBelow(i)) {
					releaseOrder.push_back(i);
					++chained;
				}
			}
		}

		// 6) 逐块释放；"静态 → 动态"这一刻施加 JSON 里配置的弹射力度。
		auto* cellWorld = GetBhkWorld(a_ref);

		RE::NiPoint3 attackDir{};
		const char*  attackSource = "无";
		bool         haveDirection = GetAttackDirection(a_hitPoint, attackDir, attackSource);

		// v0.4.68：调用方直接给了方向（投射物的真实速度矢量）时，它是最高优先级 ——
		// 冰锥/冰矛这类斜着飞过来的投射物，只有这条能保证碎块顺着法术方向飞。
		if (a_direction) {
			const float dlen = Length(*a_direction);
			if (dlen > 1e-3f) {
				attackDir = RE::NiPoint3{ a_direction->x / dlen, a_direction->y / dlen, a_direction->z / dlen };
				attackSource = "投射物速度";
				haveDirection = true;
			}
		}

		// v0.4.67：投射物命中时，**真正的飞行方向 = 命中点 − 施法者位置**。
		// 之前用"准星/攻击方向 + 表面法线"混合，冰锥明明是斜着打过来的，
		// 碎块却顺着法线从侧面飞上天 —— 就是这个偏差。
		if (a_hitPoint && a_attacker && a_attacker != RE::PlayerCharacter::GetSingleton()) {
			const auto from = a_attacker->GetPosition();
			RE::NiPoint3 flight{ a_hitPoint->x - from.x, a_hitPoint->y - from.y, a_hitPoint->z - from.z };
			const float  len = Length(flight);
			if (len > 8.0f) {
				attackDir = RE::NiPoint3{ flight.x / len, flight.y / len, flight.z / len };
				attackSource = "投射物飞行方向";
				haveDirection = true;
			}
		} else if (a_hitPoint && a_attacker) {
			// 玩家自己打的：施法者位置在相机附近，用"眼睛→命中点"更准。
			auto ray = GetPlayerAimRay();
			if (ray.valid) {
				RE::NiPoint3 flight{ a_hitPoint->x - ray.start.x, a_hitPoint->y - ray.start.y, a_hitPoint->z - ray.start.z };
				const float  len = Length(flight);
				if (len > 8.0f) {
					attackDir = RE::NiPoint3{ flight.x / len, flight.y / len, flight.z / len };
					attackSource = "投射物飞行方向(玩家)";
					haveDirection = true;
				}
			}
		}

		// v0.4.62：外力冲击（爆炸/龙吼）不走"攻击方向"，而是每块各自算径向。
		// 这里只做一次日志，真正的方向在 makeLaunch 里按块计算。
		if (a_blast) {
			logger::info("  外力冲击：爆心=({:.1f},{:.1f},{:.1f}) 半径={:.0f} 基准速度={:.0f}",
				a_blast->center.x, a_blast->center.y, a_blast->center.z, a_blast->radius, a_blast->speed);
		}

		// 发射方向 = 攻击方向 + 命中面的表面法线。
		// 只用攻击方向的话，贴着墙砍时方向常常指向墙体内部，碎块被顶死在墙里飞不出来；
		// 法线是"从墙往外"，两者混合才能真的把碎块打出来。
		RE::NiPoint3 launchDir = attackDir;
		const char*  launchSource = attackSource;
		bool         haveLaunchDir = haveDirection;

		// v0.4.69：**投射物命中不混法线**。
		// 冰矛/冰锥是斜着飞过来的，混进"墙面法线"就变成从侧面飞上天（用户反复反馈的问题）。
		// 有命中点 = 投射物/爆炸类：方向就是"施法点 → 命中点"（或投射物速度），一路到底。
		const bool projectileLike = (a_hitPoint != nullptr);

		if (haveSurfaceNormal && !projectileLike) {
			const float bias = std::clamp(Settings::Get().launchNormalBias, 0.0f, 1.0f);
			if (haveDirection) {
				launchDir = Normalized(attackDir * (1.0f - bias) + hitSurfaceNormal * bias, attackDir);
				launchSource = "攻击方向+法线";
			} else {
				launchDir = hitSurfaceNormal;
				launchSource = "表面法线";
			}
			haveLaunchDir = true;
		}

		if (projectileLike && !haveLaunchDir) {
			// 兜底：至少用"玩家眼睛/攻击者 → 命中点"当方向。
			RE::NiPoint3 origin = a_attacker ? a_attacker->GetPosition() : RE::PlayerCharacter::GetSingleton()->GetPosition();
			RE::NiPoint3 v{ a_hitPoint->x - origin.x, a_hitPoint->y - origin.y, a_hitPoint->z - origin.z };
			const float  len = Length(v);
			if (len > 1.0f) {
				launchDir = RE::NiPoint3{ v.x / len, v.y / len, v.z / len };
				launchSource = "命中点方向";
				haveLaunchDir = true;
			}
		}
		if (haveLaunchDir) {
			logger::debug("  发射方向来源={} dir=({:.2f},{:.2f},{:.2f})（法线={}，bias={}）",
				launchSource, launchDir.x, launchDir.y, launchDir.z,
				haveSurfaceNormal ? "有" : "无", Settings::Get().launchNormalBias);
		}

		// v0.4.28：这一击最近的是"卡在原位的已分离块"——给它补一记速度，把它从墙里顶出来，
		// 否则下一击还会被它挡住（它已经是动态刚体，这里只写速度，硬规则允许）。
		if (stuckPiece && haveLaunchDir) {
			site->NudgeReleasedPiece(*stuckPiece, launchDir, 600.0f);
		}

		const float worldScale = RE::bhkWorld::GetWorldScale();
		const float hkPerGameUnit = (worldScale > 0.0f) ? worldScale : (1.0f / 70.0f);
		std::size_t launched = 0;

		auto makeLaunch = [&](std::size_t a_index, LaunchSpec& a_spec) -> bool {
			const auto& settings = Settings::Get();
			if (!settings.launchEnabled) {
				return false;
			}
			// 有外力冲击时方向由每块自己算（径向），不需要攻击方向。
			if (!haveLaunchDir && !a_blast) {
				return false;
			}
			const auto* info = siteGraph ? siteGraph->Find(site->PieceNameAt(a_index)) : nullptr;
			float       speed = info ? info->launchSpeed : 0.0f;
			const float jsonSpeed = speed;
			const float jsonSpin = info ? std::max(0.0f, info->launchSpin) : 0.0f;
			if (settings.overrideLaunchSpeed) {
				// 调参模式：JSON 只提供 up/spread/spin，力度统一用 INI 的值。
				speed = settings.launchDefaultSpeed;
			} else {
				if (speed <= 0.0f && siteGraph) {
					speed = siteGraph->launchDefault;
				}
				if (speed <= 0.0f) {
					speed = settings.launchDefaultSpeed;
				}
			}
			speed = std::min(speed * settings.launchMultiplier, kMaxLaunchSpeed);
			// v0.4.85：把"JSON 给的速度 vs 最终速度"打出来。
			// 之前 bOverrideLaunchSpeed=1 时 JSON 力度被静默忽略（默认速度只有 70），
			// 用户完全看不出"设了 1000 却一动不动"，现在一查日志就知道。
			logger::debug("  力度 '{}': JSON速度={:.0f} JSON自旋={:.0f} 覆盖={} 倍率={:.2f} → 速度={:.0f}（{:.1f} Havok/秒），实际自旋上限={:.0f} 度/秒",
				site->PieceNameAt(a_index), jsonSpeed, jsonSpin, settings.overrideLaunchSpeed ? 1 : 0,
				settings.launchMultiplier, speed, speed * hkPerGameUnit, settings.maxLaunchSpin);
			// v0.4.70：**力的影响倍率（JSON force）不再影响"弹射"**。
			// 按用户要求：force 只用于爆炸/龙吼/移动 AOE；普通弹射（bEnableLaunch）完全按
			// JSON launch / INI fLaunchDefaultSpeed 来，不受 force 放大或缩小。
			const bool chainedPiece = (a_index != *picked);
			if (chainedPiece) {
				// v0.4.97：连锁块可以完全不给弹射（只自然掉落）。
				if (!settings.chainLaunch) {
					return false;
				}
				// 连锁/悬空释放的块不是被打中的那块：只给一部分力度，否则整面墙会像被炸开。
				speed *= settings.chainLaunchFactor;
			}
			if (speed <= 0.0f) {
				return false;
			}

			const float up = info ? std::max(0.0f, info->launchUp) : 0.2f;
			const float spread = info ? info->launchSpread : 0.0f;
			// v0.4.86：上限改成 INI 的 fMaxLaunchSpin（原来硬编码 720，JSON 写 1140 会被砍掉近一半）。
			const float spin = std::min(jsonSpin, settings.maxLaunchSpin);

			// v0.4.62：外力冲击 —— 每块自己算"从爆心向外"的方向与力度。
			//   · 方向：碎块世界中心 - 爆心（径向），加一点上抬；
			//   · 力度：基准速度 × 距离衰减 × 该块 JSON 里的 force 倍率；
			//   · 连锁块不再额外打折（爆炸本来就该把整块墙掀开）。
			auto blastDir = launchDir;
			float blastSpeed = 0.0f;
			if (a_blast) {
				auto* pieceNode = site->PieceNodeAt(a_index);
				if (!pieceNode) {
					return false;
				}
				const auto& pc = pieceNode->worldBound.center;
				RE::NiPoint3 rel{ pc.x - a_blast->center.x, pc.y - a_blast->center.y, pc.z - a_blast->center.z };
				float        dist = std::sqrt(rel.x * rel.x + rel.y * rel.y + rel.z * rel.z);
				if (dist < 1e-3f) {
					rel = RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
					dist = 1.0f;
				}
				rel.x /= dist;
				rel.y /= dist;
				rel.z /= dist;
				const float falloff = std::clamp(1.0f - dist / std::max(1.0f, a_blast->radius), 0.15f, 1.0f);
				// v0.4.63：force 用**平方根**参与计算。
				// 如果直接用倍数，JSON 写 10 和 100 都会被速度上限吃掉，看起来"改多少都一样"
				//（用户实测的反馈）。sqrt 之后：0.25→0.5×、1→1×、4→2×、100→10×。
				const float forceScale = std::clamp(info ? info->forceScale : 1.0f, 0.0f, Settings::Get().maxForceScale);   // v0.4.72：线性，10 就是 10 倍（原来 sqrt 让 10 和 100 差别很小）
				blastSpeed = std::min(a_blast->speed * falloff * forceScale, kMaxBlastSpeed);
				blastDir = rel;
				// v0.4.65：径向也保证一点向上（否则从高处炸会变成把碎块往地里砸）。
				blastDir.z = std::clamp(blastDir.z, 0.18f, 1.0f);
				logger::debug("  冲击弹射 '{}': 距离={:.0f} 衰减={:.2f} force={:.2f} 速度={:.0f} 方向=({:.2f},{:.2f},{:.2f})",
					site->PieceNameAt(a_index), dist, falloff, forceScale, blastSpeed,
					blastDir.x, blastDir.y, blastDir.z);
				if (blastSpeed <= 0.0f) {
					return false;
				}
			}

			auto dir = a_blast ? blastDir : launchDir;
			// v0.4.70：**彻底去掉强制向上**。
			// 之前夹 z ≥ 0.18 / 额外 +up 都是为了让碎块"看起来飞起来"，但会让近战、上方爆炸都往上飘。
			// 现在方向完全由物理/作者数据决定，`launchUp` 这个值也不再使用。
			dir = Normalized(dir, launchDir);
			dir = SpreadDirection(dir, spread);

			const float useSpeed = a_blast ? blastSpeed : speed;
			auto        velocity = dir * useSpeed;

			a_spec.velocity = velocity * hkPerGameUnit;
			// v0.4.97: mark chain-released piece (controls launch + popout separately)
			a_spec.chained = chainedPiece;
			if (spin > 0.0f) {
				a_spec.angular = RandomUnitVector() * (spin * 0.017453292f * RandFloat(0.85f, 1.0f));
			}
			a_spec.valid = true;
			a_spec.source = launchSource;
			return true;
		};

		// 同一击的多块同时变动态会互相挤压：解穿透会把其中几块顶到地形表面以下，
		// 一旦进了静态网格的"内部"就只会一路掉下去（日志里 0.7s 就已经是自由落体）。
		// 所以第一块立刻释放（手感不变），其余按固定间隔排队，由 Pump 逐块放。
		constexpr float kReleaseSpacingSeconds = 0.12f;

		std::size_t siteIndex = 0;
		for (std::size_t si = 0; si < entry->sites.size(); ++si) {
			if (entry->sites[si].get() == site) {
				siteIndex = si;
				break;
			}
		}

		std::size_t releasedCount = 0;
		std::size_t queuedCount = 0;
		const auto  nowRelease = std::chrono::steady_clock::now();
		std::size_t order = 0;

		for (const auto index : releaseOrder) {
			LaunchSpec spec;
			const bool hasLaunch = makeLaunch(index, spec);

			// v0.4.98：**脱槽与弹射解耦**。
			//   · 被打中的那一块：总是允许脱槽；
			//   · 连锁块：由 bChainPopOut 决定（即使 bChainLaunch=0 也会脱槽）；
			//   · 方向：优先用发射方向，没有就用"从接触点指向这块"的方向。
			RE::NiPoint3 popDir{};
			bool         hasPopDir = false;
			const bool   isPicked = (index == *picked);
			if (Settings::Get().launchPopOut && (isPicked || Settings::Get().chainPopOut)) {
				if (hasLaunch && Length(spec.velocity) > 1e-3f) {
					popDir = spec.velocity;
					hasPopDir = true;
				} else if (auto* popNode = site->PieceNodeAt(index)) {
					const auto  away = popNode->worldBound.center - contact;
					if (Length(away) > 1e-3f) {
						popDir = away;
						hasPopDir = true;
					}
				}
			}

			if (order == 0) {
				const bool released = site->ReleasePiece(index, cellWorld, hasLaunch ? std::addressof(spec) : nullptr,
					hasPopDir ? std::addressof(popDir) : nullptr);
				if (released) {
					++releasedCount;
					if (hasLaunch) {
						++launched;
					}
				}
			} else {
				PendingRelease pending;
				pending.formID = a_ref->GetFormID();
				pending.handle = a_ref->GetHandle().native_handle();
				pending.siteIndex = siteIndex;
				pending.pieceIndex = index;
				pending.hasLaunch = hasLaunch;
				pending.launch = spec;
				pending.hasPopDir = hasPopDir;
				pending.popDir = popDir;
				pending.when = nowRelease + std::chrono::milliseconds(
					static_cast<long long>(kReleaseSpacingSeconds * 1000.0f * static_cast<float>(order)));
				_pendingReleases.push_back(pending);
				++queuedCount;
			}
			++order;
		}

		if (launched > 0) {
			logger::info("  弹射 {} 块：方向来源={}，方向=({:.2f},{:.2f},{:.2f})，全局倍率={}，覆盖JSON力度={}",
				launched, launchSource, launchDir.x, launchDir.y, launchDir.z, Settings::Get().launchMultiplier,
				Settings::Get().overrideLaunchSpeed ? "是(用fLaunchDefaultSpeed)" : "否(用JSON)");
		}

		const std::size_t dynamic = site->CountDynamicPieces();
		const std::size_t collidable = site->CollidablePieceCount();

		if (releasedCount == 0 && queuedCount == 0 && dynamic == 0) {
			logger::info("'{}' 被{}命中，但单元 '{}' 没有刚体可切",
				DescribeRef(a_ref), a_cause, site->base);
			return false;
		}

		logger::info("'{}' 被{}命中：单元 '{}' 立即释放 {} 块、排队 {} 块（选中方式={}，连锁 {}，已释放 {}/{}，动态 {} 块）",
			DescribeRef(a_ref), a_cause, site->base, releasedCount, queuedCount, pickedBy, chained,
			site->ReleasedCount(), collidable, dynamic);

		// 7) 特效：impact / attach 都给"这一击真正释放的每一块"
		//    （旧版 impact 只给被击中的那一块，连锁下来的块身上没有；实测 user 要求每块都有。）
		if (auto* cell = a_ref->GetParentCell(); cell && Settings::Get().enableVfx) {
			// 诊断自检：每次进游戏只做一次
			static bool selfTested = false;
			if (Settings::Get().vfxSelfTest && !selfTested) {
				selfTested = true;
				if (hitInfo && !hitInfo->impactVfx.empty()) {
					if (auto* node = site->PieceNodeAt(*picked)) {
						RunVfxSelfTest(a_ref, hitInfo->impactVfx.front().model.c_str(), node->worldBound.center, node);
					}
				}
			}

			const float spawnMargin = Settings::Get().vfxSpawnMargin;

			// 碎块的 worldBound.center 在石头内部，特效生成在那里会被石头自己完全挡住
			// （2026-11-21 实测：impact 用命中点能看见，attach 用碎块中心就什么都看不见）。
			// 对外方向优先用命中面的法线（墙的外面），没有法线就用"碎块中心 → 接触点"。
			auto outwardFor = [&](RE::NiAVObject* a_node) -> RE::NiPoint3 {
				if (haveSurfaceNormal) {
					return hitSurfaceNormal;
				}
				const auto toContact = contact - a_node->worldBound.center;
				if (Length(toContact) > 1.0f) {
					return Normalized(toContact);
				}
				return RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
			};

			// v0.4.52：按碎块的 emit_points 生成 N 个特效（不配 points 时仍是单点，行为不变）。
			// 点的坐标是碎块节点局部空间 → node->world * p 得到世界坐标；
			// 只挑"朝向命中方向"那一侧的点，避免从背面/底面冒；不够时退回全部点。
			// v0.4.55：朝向判断要用**碎块几何中心**（a_localCenter），不能用节点原点 ——
			// 实测碎块几何中心离原点可达 ~100 单位，用原点会选到背面的点。
			auto spawnEmitVfx = [&](const VfxSpec& a_spec, RE::NiAVObject* a_node, const RE::NiPoint3& a_fallbackPos,
				const FragmentInfo* a_info, const RE::NiPoint3& a_outward, const RE::NiPoint3& a_localCenter) {
				if (!a_node) {
					return;
				}
				if (!a_info || a_info->emitPoints.empty()) {
					// 旧 JSON（没有 emit_points）或这块没标点：保持原来的单点行为
					SpawnVfx(a_ref, a_spec, a_node, a_fallbackPos);
					return;
				}

				// v0.4.57：**按朝向排序**（朝外的优先），但**不丢弃**背面的点：
				// 以前只保留 dot>0.1 的点，导致"设了 3 个点，实际只冒出 1~2 个"。
				// 现在先按 dot 从大到小排，再取前 wanted 个 —— 数量一定够，朝向好的优先。
				std::vector<std::pair<const EmitPoint*, float>> ranked;
				ranked.reserve(a_info->emitPoints.size());
				std::size_t facingCount = 0;
				for (const auto& point : a_info->emitPoints) {
					const auto  rel = point.position - a_localCenter;  // 相对几何中心
					const auto  len = Length(rel);
					float       dot = 1.0f;
					if (len > 1e-3f) {
						dot = (rel.x * a_outward.x + rel.y * a_outward.y + rel.z * a_outward.z) / len;
					}
					if (dot > 0.1f) {
						++facingCount;
					}
					ranked.emplace_back(std::addressof(point), dot);
				}
				std::stable_sort(ranked.begin(), ranked.end(),
					[](const auto& a, const auto& b) { return a.second > b.second; });

				std::vector<const EmitPoint*> usable;
				usable.reserve(ranked.size());
				for (const auto& entry : ranked) {
					usable.push_back(entry.first);
				}

				// 确定性随机：同一块 → 同一组点（看起来稳定，不会闪）
				std::uint32_t seed = static_cast<std::uint32_t>(std::hash<std::string>{}(a_node->name.c_str()));
				seed ^= static_cast<std::uint32_t>(a_info->emitPoints.size() * 2654435761u);
				std::mt19937 rng(seed);

				// v0.4.53：points 没写（0）时**用掉这块导出的全部 emit_points** ——
				// 脚本自动采 4 个、手动标 5 个，效果就生成 4/5 个，自动适配。
				// 写了 "points": N 才限制成 N 个（不够就全用）。
				const std::size_t wantedCount = a_spec.points > 0 ? static_cast<std::size_t>(a_spec.points)
																  : usable.size();
				const std::size_t wanted = std::min<std::size_t>(usable.size(), wantedCount);

				// 前 wanted 个（按朝向排好的）里再打乱顺序，避免每次都在同一个位置先冒
				std::shuffle(usable.begin(), usable.begin() + static_cast<std::ptrdiff_t>(wanted), rng);

				logger::debug("  特效[emit_points] '{}'：导出 {} 点，朝外 {} 点，本次生成 {} 点",
					a_node->name.c_str(), a_info->emitPoints.size(), facingCount, wanted);
				for (std::size_t i = 0; i < wanted; ++i) {
					const auto world = a_node->world * usable[i]->position;
					const auto rel = Length(usable[i]->position - a_localCenter);
					logger::debug("  特效[emit_points] '{}' 点 {}/{}：local=({:.1f},{:.1f},{:.1f}) 离几何中心 {:.1f} "
								  "world=({:.1f},{:.1f},{:.1f}) scale×{:.2f}",
						a_node->name.c_str(), i + 1, wanted,
						usable[i]->position.x, usable[i]->position.y, usable[i]->position.z, rel,
						world.x, world.y, world.z, usable[i]->scale);
					SpawnVfx(a_ref, a_spec, a_node, world, usable[i]->scale, /*a_forceManual*/ true);
				}
			};

			if (hitInfo && !hitInfo->impactVfx.empty()) {
				// 命中点本身在墙面上：不往外挪的话爆炸有一半在墙里，表现就是"只剩一片黄光"。
				// 沿表面法线推出一点，让爆炸整个落在墙外面。
				const float impactOffset = std::max(12.0f, spawnMargin * 2.0f);
				auto        pickedNode = site->PieceNodeAt(*picked);
				RE::NiPoint3 pickedImpact{};
				if (Settings::Get().vfxSpawnAtCenter && pickedNode) {
					// v0.4.22：完全无偏移，命中块也直接放在碎块中心（不再沿法线外移）。
					pickedImpact = pickedNode->worldBound.center;
				} else if (a_hitPoint) {
					const auto outward = pickedNode ? Normalized(outwardFor(pickedNode)) : RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
					pickedImpact = *a_hitPoint + outward * impactOffset;
				} else if (pickedNode) {
					pickedImpact = AttachSpawnPoint(pickedNode, outwardFor(pickedNode), spawnMargin);
				}

				std::size_t impactOrdinal = 0;
				for (const auto index : releaseOrder) {
					auto* node = site->PieceNodeAt(index);
					if (!node) {
						continue;
					}
					// 兜底：本击没有释放它（已经被上一击分离）就不生成特效。
					// 被击中的那块 `*picked` 在立即释放之后本来就是 Detached，单独放行。
					if (index != *picked && site->PieceStageOf(index) != PieceStage::kAttached) {
						logger::debug("  特效跳过 impact 碎块 '{}'：本击没有释放它（阶段={}）",
							node->name.c_str(), static_cast<int>(site->PieceStageOf(index)));
						continue;
					}

					// 被击中的那块用命中点（外移后），连锁下来的块用自己外侧的点 ——
					// 这样每块碎块身上都能看到 impact 特效，而不是只有中间那一块。
					const auto position = (index == *picked) ? pickedImpact
															 : AttachSpawnPoint(node, outwardFor(node), spawnMargin);
					logger::debug("  特效生成点：impact 碎块 '{}' 中心=({:.1f},{:.1f},{:.1f}) 半径={:.1f} → ({:.1f},{:.1f},{:.1f}){}",
						node->name.c_str(),
						node->worldBound.center.x, node->worldBound.center.y, node->worldBound.center.z,
						node->worldBound.radius,
						position.x, position.y, position.z,
						index == *picked ? "（命中点外移）" : "（连锁块）");
					logger::debug("  特效归属：impact 碎块 '{}'（本击第 {}/{} 块，阶段={}，离碎块中心 {:.1f}）",
						node->name.c_str(), impactOrdinal + 1, releaseOrder.size(),
						static_cast<int>(site->PieceStageOf(index)),
						Length(position - node->worldBound.center));
					++impactOrdinal;

					// v0.4.52：这一块自己的 emit_points（连锁块也用自己那份）
					const auto* pieceInfo = siteGraph ? siteGraph->Find(site->PieceNameAt(index)) : nullptr;
					const auto  outward = outwardFor(node);
					for (const auto& spec : hitInfo->impactVfx) {
						auto impact = spec;
						// v0.4.21：impact 也支持 JSON 的 lifetime。
						//   lifetime > 0  → 到点停发射，剩下的粒子自然死亡（v0.4.20 的收尾方式）；
						//   lifetime <= 0 或 JSON 里没写 → 由 NIF 自己决定（序列时长 / 3s 兜底），保持旧行为。
						if (!spec.hasLifetime) {
							impact.lifetime = -1.0f;
						}
						RE::NiPoint3 localCenter{};
						(void)site->PieceGeometryLocalCenter(index, localCenter);
						spawnEmitVfx(impact, node, position, pieceInfo, outward, localCenter);
					}
				}
			}

			if (siteGraph) {
				std::size_t attachOrdinal = 0;
				for (const auto index : releaseOrder) {
					const auto  name = site->PieceNameAt(index);
					const auto* info = siteGraph->Find(name);
					if (!info || info->attachVfx.empty()) {
						continue;
					}
					auto* node = site->PieceNodeAt(index);
					if (!node) {
						continue;
					}
					// 兜底：本击没有释放它（已经被上一击分离）就不生成特效。
					if (index != *picked && site->PieceStageOf(index) != PieceStage::kAttached) {
						logger::debug("  特效跳过 attach 碎块 '{}'：本击没有释放它（阶段={}）",
							node->name.c_str(), static_cast<int>(site->PieceStageOf(index)));
						continue;
					}
					// 生成点只推到碎块朝外那一面的表面附近（贴着这一块），不按世界 AABB 推远。
					const auto position = AttachSpawnPoint(node, outwardFor(node), spawnMargin);
					logger::debug("  特效生成点：attach 碎块 '{}' 中心=({:.1f},{:.1f},{:.1f}) 半径={:.1f} → ({:.1f},{:.1f},{:.1f})",
						node->name.c_str(),
						node->worldBound.center.x, node->worldBound.center.y, node->worldBound.center.z,
						node->worldBound.radius,
						position.x, position.y, position.z);
					logger::debug("  特效归属：attach 碎块 '{}'（本击第 {}/{} 块，阶段={}，离碎块中心 {:.1f}）",
						node->name.c_str(), attachOrdinal + 1, releaseOrder.size(),
						static_cast<int>(site->PieceStageOf(index)),
						Length(position - node->worldBound.center));
					++attachOrdinal;
					const auto outward = outwardFor(node);
					for (const auto& spec : info->attachVfx) {
						RE::NiPoint3 localCenter{};
						(void)site->PieceGeometryLocalCenter(index, localCenter);
						spawnEmitVfx(spec, node, position, info, outward, localCenter);
					}
				}
			}
		}

		// 5) 安全网：逐块切换完全没生效时，退回引用级整体切动态，至少让它塌下来。
		if (dynamic == 0) {
			bool       threw = false;
			const bool ok = TrySetRefMotionType(a_ref, RE::TESObjectREFR::MotionType::kDynamic, true, &threw);
			site->WakePieces();
			logger::warn("  逐块切换未生效，退回引用级整体切动态：{}",
				threw ? "抛异常" : (ok ? "成功" : "未生效"));
			DumpProbe(*entry);
		}

		if (site->AllReleased()) {
			logger::info("  单元 '{}' 已全部碎裂", site->base);
		}

		const float delay = Settings::Get().resetDelaySeconds;
		if (delay > 0.0f) {
			_resets.push_back(PendingReset{
				a_ref->GetFormID(),
				a_ref->GetHandle().native_handle(),
				std::chrono::steady_clock::now() + std::chrono::milliseconds(static_cast<std::int64_t>(delay * 1000.0f)) });
		}

		return true;
	}

	bool FractureSystem::Restore(RE::TESObjectREFR* a_ref)
	{
		auto* entry = Find(a_ref);
		if (!entry) {
			return false;
		}
		for (auto& site : entry->sites) {
			site->Restore();
		}
		logger::info("'{}' 已复原成完整模型", DescribeRef(a_ref));
		return true;
	}

	void FractureSystem::SweepNearPlayer()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* cell = player ? player->GetParentCell() : nullptr;
		if (!player || !cell) {
			return;
		}

		const auto& settings = Settings::Get();
		const auto  origin = player->GetPosition();
		const auto  radius = settings.sweepRadius;

		std::size_t taken = 0;
		auto        take = [this, &taken](RE::TESObjectREFR& a_ref) {
			auto* ref = std::addressof(a_ref);
			if (!ref || _entries.contains(ref)) {
				return RE::BSContainer::ForEachResult::kContinue;
			}
			auto* root = ref->Get3D();
			if (!root || !ContainsIntactNode(root, Settings::Get())) {
				return RE::BSContainer::ForEachResult::kContinue;
			}
			if (OnReferenceLoaded(ref, "附近扫描")) {
				++taken;
			}
			return RE::BSContainer::ForEachResult::kContinue;
		};

		// v0.4.51：改成扫**整个已加载的 cell 网格**（uGridsToLoad × uGridsToLoad），
		// 而不是"玩家周围 fSweepRadius"或"玩家所在的那一个 cell"。
		// 实测定案：塔在相邻的 cell 里、玩家肉眼能看见（3D 已建好），
		// 但 `ForEachReferenceInRange`（按玩家坐标）和"只扫玩家 cell"都枚举不到它，
		// 只有玩家本人走进那个 cell 才会被发现 —— 这就是"必须靠近"。
		try {
			auto* tes = RE::TES::GetSingleton();
			if (cell->IsInteriorCell()) {
				cell->ForEachReference(take);
			} else if (tes && tes->gridCells) {
				auto* grid = tes->gridCells;
				const auto len = grid->length;
				for (std::uint32_t y = 0; y < len; ++y) {
					for (std::uint32_t x = 0; x < len; ++x) {
						if (auto* each = grid->GetCell(x, y)) {
							each->ForEachReference(take);
						}
					}
				}
			} else {
				cell->ForEachReferenceInRange(origin, radius, take);
			}
		} catch (...) {
			logger::error("附近扫描失败");
		}

		// v0.4.88：**persistent ref 不在 gridCells 里**。
		// 门、传送点、任务道具这类引用住在 worldspace 的 persistentCell，
		// 只扫 gridCells 会永远漏掉它们 —— 实测「村门读档后仍是碎块、碎块还全变动态」就是这个。
		std::size_t persistentTaken = 0;
		if (!cell->IsInteriorCell()) {
			if (auto* ws = cell->GetRuntimeData().worldSpace) {
				if (auto* persistent = ws->persistentCell) {
					auto takePersistent = [this, &persistentTaken](RE::TESObjectREFR& a_ref) {
						auto* ref = std::addressof(a_ref);
						if (!ref || _entries.contains(ref)) {
							return RE::BSContainer::ForEachResult::kContinue;
						}
						auto* root = ref->Get3D();
						if (!root || !ContainsIntactNode(root, Settings::Get())) {
							return RE::BSContainer::ForEachResult::kContinue;
						}
						if (OnReferenceLoaded(ref, "persistent 扫描")) {
							++persistentTaken;
						}
						return RE::BSContainer::ForEachResult::kContinue;
					};
					try {
						persistent->ForEachReference(takePersistent);
					} catch (...) {
						logger::warn("附近扫描: 枚举 persistent cell 引用时抛异常");
					}
				}
			}
		}

		if (persistentTaken > 0) {
			logger::info("persistent 扫描：新接管 {} 个模型（门/传送点这类引用）", persistentTaken);
			taken += persistentTaken;
		}

		if (taken > 0) {
			logger::info("附近扫描：新接管 {} 个模型（已加载网格）", taken);
		}
	}

	void FractureSystem::DumpNodeState(const char* a_tag, RE::NiAVObject* a_node)
	{
		if (!a_node) {
			logger::info("    {}: <空>", a_tag);
			return;
		}

		const auto& t = a_node->local.translate;
		const auto& w = a_node->world.translate;
		float       body[3]{};
		const bool  hasBody = GetBodyWorldPosition(a_node, body);

		logger::info("    {} '{}': 隐藏={} motion={} world=({:.1f},{:.1f},{:.1f}) local=({:.1f},{:.1f},{:.1f}) 刚体=({})",
			a_tag,
			a_node->name.c_str(),
			a_node->GetAppCulled(),
			GetMotionType(a_node),
			w.x, w.y, w.z,
			t.x, t.y, t.z,
			hasBody ? fmt::format("{:.1f},{:.1f},{:.1f}", body[0], body[1], body[2]) : "无");
	}

	void FractureSystem::DumpProbe(Entry& a_entry)
	{
		logger::info("  --- 状态快照（刚体是 Havok 单位，local 是节点本地坐标）---");
		for (auto& site : a_entry.sites) {
			DumpNodeState("完整模型", site->intactRoot.get());
			DumpNodeState("碎块组", site->piecesRoot.get());
			for (std::size_t i = 0; i < site->pieces.size() && i < 3; ++i) {
				auto* node = site->pieces[i].node.get();
				DumpNodeState("碎块", node);
				if (auto* asNode = node ? node->AsNode() : nullptr) {
					auto& children = asNode->GetChildren();
					if (!children.empty() && children[0]) {
						DumpNodeState("  其中网格", children[0].get());
					}
				}
			}
		}
	}

	void FractureSystem::WatchLockedPieces()
	{
		const auto now = std::chrono::steady_clock::now();
		if (now - _lastLockWatch < std::chrono::milliseconds(500)) {
			return;
		}
		_lastLockWatch = now;
		for (auto& entryPair : _entries) {
			for (auto& site : entryPair.second.sites) {
				if (site) {
					site->TickLockedWatchdog();
				}
			}
		}
	}

	// v0.4.58：主线程守门 + 复核队列。
	// 记下插件初始化时（SKSE 主线程）的线程 id，之后所有入口对照它。
	namespace
	{
		std::atomic<std::thread::id> g_mainThreadId{ std::thread::id{} };

		std::thread::id MainThreadId()
		{
			auto id = g_mainThreadId.load(std::memory_order_relaxed);
			if (id == std::thread::id{}) {
				// 第一次调用时就当作主线程（插件初始化阶段），之后固定下来。
				id = std::this_thread::get_id();
				g_mainThreadId.store(id, std::memory_order_relaxed);
			}
			return id;
		}
	}

	bool FractureSystem::IsMainThread()
	{
		return std::this_thread::get_id() == MainThreadId();
	}

	void FractureSystem::QueueRecheck(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return;
		}
		_rechecks.emplace_back(a_ref);   // NiPointer：引用没了也不会悬空
	}

	void FractureSystem::ProcessRechecks()
	{
		if (_rechecks.empty()) {
			return;
		}
		auto pending = std::move(_rechecks);
		_rechecks.clear();
		for (auto& guard : pending) {
			auto* ref = guard.get();
			if (!ref) {
				continue;
			}
			auto* entry = Find(ref);
			if (!entry || entry->root.get() != ref->Get3D()) {
				continue;   // 3D 换了/没了：这次复核没意义
			}
			bool fractured = false;
			for (const auto& site : entry->sites) {
				if (site->fractured) {
					fractured = true;
					break;
				}
			}
			if (fractured) {
				continue;
			}
			for (auto& site : entry->sites) {
				site->ShowIntact();
			}
			logger::debug("已复核 '{}' 的初始状态", DescribeRef(ref));

			// 诊断：从玩家眼睛向完整模型中心打一条 Havok 射线。
			// 命中 = 碰撞体确实在 Havok 世界里；未命中 = 碰撞体没有注册/被移出世界。
			if (!entry->sites.empty()) {
				auto* site = entry->sites.front().get();
				auto  ray = GetPlayerAimRay();
				if (ray.valid && site->intactRoot) {
					auto* body = PickBodyAlongRay(ref, ray.start, site->intactRoot->worldBound.center);
					const char* what = body ? (site->FindPieceByBody(body) ? "命中碎块" : "命中完整模型/未知") : "未命中";
					logger::info("碰撞射线诊断: '{}' -> {}", site->base, what);
				}
			}
		}
	}

	void FractureSystem::Tick()
	{
		// 每帧由 PositionPlayerEvent 调用；节流到 100ms（10Hz），
		// 既能让"龙吼冲击波到点（≤0.6s）"和"错峰释放（120ms）"及时执行，
		// 又不会每帧都跑一遍场景图遍历。
		if (!IsMainThread() || _suspended) {
			return;
		}
		const auto now = std::chrono::steady_clock::now();
		if (_lastTick.time_since_epoch().count() != 0 && now - _lastTick < std::chrono::milliseconds(100)) {
			return;
		}
		_lastTick = now;

		// v0.4.71：扫一遍引擎的全局投射物列表（移动 AOE / 方向记录）。
		ProcessProjectiles();

		// Pump 内部：到点的力/错峰释放/VFX 都在 200ms 总节流**之前**处理，
		// 所以这里 100ms 一次的调用能保证它们按时跑。
		Pump();
	}

	void FractureSystem::Pump()
	{
		// v0.4.58：主线程守门。AddTask 实测会跑到 job 线程上（崩溃根因），
		// 所以任何非主线程进来的调用都直接丢弃，避免两个线程同时改场景图/物理。
		if (!IsMainThread()) {
			static std::atomic<bool> logged{ false };
			if (!logged.exchange(true)) {
				logger::error("Pump() 在非主线程被调用 —— 已忽略。这是崩溃隐患，请把调用点改成主线程。");
			}
			return;
		}

		// v0.4.58：读档/换世界期间挂起，别碰半销毁的刚体。
		if (_suspended) {
			return;
		}

		// v0.4.58：先处理"3D 刚附着、需要复核"的引用（原来用 SKSE AddTask，现在纯主线程）。
		ProcessRechecks();
		// 挥动采样放在最前面：输入事件有多密就采多密，且不受下面的节流影响。
		SampleAttackSwing();

		// v0.4.25：锁定块看门狗（2Hz）。锁定块本该永远固定，一旦它变动态/位移就 warn。
		WatchLockedPieces();

		// 特效寿命回收放在节流之前，避免输入稀疏时残留在场景里。
		UpdateVfx();

		// 到点的"瞬间力法术"（龙吼冲击波）：也放在节流之前，
		// 这样延迟精度跟着输入事件的密度走，不会被 200ms 节流拖成"忽快忽慢"。
		if (!_pendingForces.empty()) {
			const auto nowPending = std::chrono::steady_clock::now();
			for (auto it = _pendingForces.begin(); it != _pendingForces.end();) {
				if (nowPending < it->when) {
					++it;
					continue;
				}
				RE::NiPointer<RE::TESObjectREFR> ref;
				if (RE::TESObjectREFR::LookupByHandle(it->handle, ref) && ref && ref->GetFormID() == it->formID) {
					// v0.4.62：龙吼/冲击法术也走"径向冲击"，碎块顺着冲击波方向飞出去。
					const auto& settings = Settings::Get();
					BlastInfo   blast;
					blast.center = it->point;
					blast.radius = kShoutBlastRadius;
					// v0.4.63：优先用法术/龙吼自己的 force（冷酷之力实测 85），没有才退回固定值。
					blast.speed = (it->force > 0.0f) ? std::min(it->force * std::max(0.0f, settings.blastForceScale), kMaxBlastSpeed)
					                                     : kShoutBlastSpeed;
					blast.cause = "法术冲击";
					// v0.4.92：龙吼/冲击法术 = **范围内所有可碎块一起释放**，回到 BreakBlast。
					// v0.4.81 为了特效把它换成了 Break()，而 Break 只释放"被打中的那块 + 连锁"
					// （还受 max_hop 限制）→ 用户实测"龙吼现在只吹动一块"。
					// 现在 BreakBlast 内部已经会生成 impact/attach 特效，所以直接用它。
					(void)BreakBlast(ref.get(), blast);

					// 已经碎掉的部分也被推一把。
					if (settings.blastPushDebris) {
						if (auto* entry = Find(ref.get())) {
							std::size_t pushed = 0;
							for (auto& site : entry->sites) {
								pushed += site->PushPieces(blast.center, blast.radius, blast.speed * 0.6f);
							}
							if (pushed > 0) {
								logger::debug("  冲击波推走 {} 块已分离碎块", pushed);
							}
						}
					}
				}
				it = _pendingForces.erase(it);
			}
		}

		// 分帧释放：同一击的后续碎块逐块变动态，避免同时挤压被顶穿地面。
		if (!_pendingReleases.empty()) {
			const auto nowReleasePending = std::chrono::steady_clock::now();
			for (auto it = _pendingReleases.begin(); it != _pendingReleases.end();) {
				if (nowReleasePending < it->when) {
					++it;
					continue;
				}
				RE::NiPointer<RE::TESObjectREFR> ref;
				if (RE::TESObjectREFR::LookupByHandle(it->handle, ref) && ref && ref->GetFormID() == it->formID) {
					if (auto* entry = Find(ref.get()); entry && it->siteIndex < entry->sites.size()) {
						auto& target = entry->sites[it->siteIndex];
						target->ReleasePiece(it->pieceIndex, GetBhkWorld(ref.get()),
							it->hasLaunch ? std::addressof(it->launch) : nullptr,
							it->hasPopDir ? std::addressof(it->popDir) : nullptr);
					}
				}
				it = _pendingReleases.erase(it);
			}
		}

		// 手动同步放在节流之前：输入事件有多少就跑多少次，尽量让碎块看起来连贯。
		if (Settings::Get().manualSync) {
			for (auto& [ref, entry] : _entries) {
				for (auto& site : entry.sites) {
					if (site->fractured) {
						site->SyncPiecesFromBodies();
					}
				}
			}
		}

		const auto now = std::chrono::steady_clock::now();

		// 输入事件会疯狂触发，这里做个最小间隔。
		if (_lastPump.time_since_epoch().count() != 0 && now - _lastPump < std::chrono::milliseconds(200)) {
			return;
		}
		_lastPump = now;

		const auto& settings = Settings::Get();

		// 1) 到点的复原
		for (auto it = _resets.begin(); it != _resets.end();) {
			if (now < it->when) {
				++it;
				continue;
			}
			RE::NiPointer<RE::TESObjectREFR> ref;
			if (RE::TESObjectREFR::LookupByHandle(it->handle, ref) && ref && ref->GetFormID() == it->formID) {
				Restore(ref.get());
			}
			it = _resets.erase(it);
		}

		// 1.5) v0.4.45：周期清扫（2 秒一次）—— 只修兄弟节点，不碰 _i/_f 可见性。
		// 以前这里是"读档后 +2s/+6s 强制恢复完整模型"，它会把你刚打碎的墙又复原；
		// 现在改成只做体检（包围球/子树 world + 三角网刚体钉回），修不了"破坏状态"。
		if (_lastSiblingSweep.time_since_epoch().count() == 0 ||
			now - _lastSiblingSweep >= std::chrono::milliseconds(500)) {
			_lastSiblingSweep = now;
			SweepSiblings();
		}

		// 2) 事件到了但 3D 还没建好的引用
		for (auto it = _retries.begin(); it != _retries.end();) {
			bool finished = false;
			RE::NiPointer<RE::TESObjectREFR> ref;
			if (!RE::TESObjectREFR::LookupByHandle(it->handle, ref) || !ref || ref->GetFormID() != it->formID) {
				finished = true;
			} else if (ref->Get3D()) {
				OnReferenceLoaded(ref.get(), "延迟重试");
				finished = true;
			} else if (++it->attempts > 60) {
				logger::warn("'{}' 一直等不到 3D，放弃", DescribeRef(ref.get()));
				finished = true;
			}
			if (finished) {
				it = _retries.erase(it);
			} else {
				++it;
			}
		}

		// 2.5) 碎裂后的状态快照：隔几次 Pump 再打一遍，看节点/刚体各自有没有动
		for (auto& [ref, entry] : _entries) {
			if (entry.probeTicks > 0 && --entry.probeTicks == 0) {
				DumpProbe(entry);
			}
			// 释放满 0.7s 的碎块复核一次：刚体在哪、有没有跟地面撞、网格有没有跟上。
			for (auto& site : entry.sites) {
				if (site->fractured) {
					site->TickProbes();
				}
			}
		}

		// 3) 附近补扫：只在游戏内做，主菜单阶段跳过
		if (settings.sweepIntervalSeconds > 0.0f && InGame()) {
			const auto interval = std::chrono::milliseconds(static_cast<std::int64_t>(settings.sweepIntervalSeconds * 1000.0f));
			if (_lastSweep.time_since_epoch().count() == 0) {
				// 第一次只记录起点，等世界再稳定一会儿才扫。
				_lastSweep = now;
			} else if (now - _lastSweep >= interval) {
				_lastSweep = now;
				SweepNearPlayer();
			}
		}
	}
}

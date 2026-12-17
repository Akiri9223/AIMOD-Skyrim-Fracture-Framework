#include "Vfx.h"

#include <RE/B/BSEffectShaderMaterial.h>
#include <RE/B/BSEffectShaderProperty.h>
#include <RE/B/BSLightingShaderProperty.h>
#include <RE/B/BSTempEffectParticle.h>
#include <RE/N/NiControllerManager.h>
#include <RE/N/NiControllerSequence.h>
#include <RE/N/NiPSysData.h>
#include <RE/N/NiParticleSystem.h>
#include <RE/N/NiSourceTexture.h>
#include <RE/N/NiTimeController.h>

#include <functional>

namespace FractureLab
{
	namespace
	{
		// ---- 淡出状态 ----
		//
		// 每个特效在淡出开始时把"原始颜色/尺寸/alpha/缩放"抓一份快照，之后每帧按比例写回去。
		// 关键：这些写入必须发生在引擎的动画/粒子更新**之后**，否则会被覆盖
		// （v0.4.17 之前的淡出就是死在这一点上：Pump 在输入事件里写，随后引擎更新覆盖）。
		// 所以每个节点都挂一个 FadeTickController，追加在控制器链**末尾**，由引擎每帧调用。

		struct ShaderFade
		{
			RE::NiPointer<RE::BSShaderProperty> prop;
			RE::BSEffectShaderMaterial*         effectMaterial{ nullptr };
			RE::NiColorA                        baseColor{};
			float                               baseAlpha{ 1.0f };
			float                               baseColorScale{ 1.0f };
		};

		struct TickRef
		{
			RE::NiPointer<RE::NiAVObject>       node;
			RE::NiPointer<RE::NiTimeController> controller;
		};

		// 淡出模式下按"基准值 × 比例"写回的粒子快照（自然消散模式不用它）。
		struct ParticleFade
		{
			RE::NiPointer<RE::NiParticleSystem> system;
			std::uint16_t                       count{ 0 };
			std::uint16_t                       appliedActive{ 0xFFFF };
			std::vector<RE::NiColorA>           baseColors;
			std::vector<float>                  baseSizes;
		};

		// 生命周期语义（v0.4.20，按用户要求）：
		//   expire = "停止发射"的时刻（JSON lifetime / NIF 序列时长），不是"删除"时刻。
		//   到点后：停掉粒子发射器和 EmitterCtlr，**不整体删除**；剩下的粒子按自己的 lifespan
		//   自然死亡，粒子数降到 0 才回收 → 5 秒的配置 = 5 秒后不再冒新烟、旧烟自然散掉，
		//   而不是整团瞬间消失。
		//   网格（BSTriShape 之类）没有"自然死亡"这回事，仍然用 fVfxFadeSeconds 的 alpha 淡出。
		//   如果 NIF 没配 AgeDeath（粒子永远不死），超过 fVfxDrainMaxSeconds 后退回淡出收尾。
		struct ActiveEffect
		{
			RE::NiPointer<RE::NiAVObject>         node;
			RE::NiPointer<RE::NiNode>             parent;
			std::chrono::steady_clock::time_point spawn;
			std::chrono::steady_clock::time_point expire;    // 停止发射时刻
			std::chrono::steady_clock::time_point endTime;   // 真正开始收尾的时刻
			std::string                           model;
			std::string                           piece;
			int                                   id{ 0 };
			bool                                  follow{ false };
			bool                                  manual{ false };
			bool                                  endStarted{ false };
			bool                                  fadingOut{ false };   // 走 alpha/颜色淡出（旧模式或超时兜底）
			bool                                  readyRemove{ false };
			bool                                  tickWarning{ false };
			float                                 sequenceStartTime{ 0.0f };
			float                                 baseScale{ 1.0f };
			float                                 fadeSeconds{ 0.0f };    // 网格/兜底的淡出时长
			float                                 drainMaxSeconds{ 8.0f };  // 自然消散上限
			float                                 lastDrainLog{ -1.0f };
			int                                   particleSystems{ 0 };
			int                                   particleCapacity{ 0 };
			std::vector<ShaderFade>               shaderFades;    // 只收网格（不含粒子系统）的 shader
			std::vector<ParticleFade>             particleFades;  // 淡出模式/兜底时才抓
			std::vector<TickRef>                  ticks;
		};

		std::vector<ActiveEffect> g_active;
		std::unordered_set<std::string> g_loggedAssets;
		int g_nextEffectId = 1;

		void TickFade(int a_token, int a_kind);

		// 引擎每帧会调用这个控制器的 Update（挂在根/粒子系统控制器链末尾）。
		// a_kind: 0 = 根节点，1 = 粒子系统（后者在 NiPSysUpdateCtlr 之后跑，写粒子数据不会被覆盖）。
		class FadeTickController final : public RE::NiTimeController
		{
		public:
			void Update(float) override { TickFade(token, kind); }
			bool TargetIsRequiredType() const override { return true; }

			int token{ 0 };
			int kind{ 0 };
		};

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

		std::string CleanModelPath(std::string a_path)
		{
			std::replace(a_path.begin(), a_path.end(), '/', '\\');
			while (!a_path.empty() && a_path.front() == '\\') {
				a_path.erase(a_path.begin());
			}
			if (StartsWithNoCase(a_path, "data\\")) {
				a_path.erase(0, 5);
			}
			return a_path;
		}

		std::string ModelKey(std::string a_path)
		{
			a_path = CleanModelPath(std::move(a_path));
			if (StartsWithNoCase(a_path, "meshes\\")) {
				a_path.erase(0, 7);
			}
			std::transform(a_path.begin(), a_path.end(), a_path.begin(), [](unsigned char a_ch) {
				return static_cast<char>(std::tolower(a_ch));
			});
			return a_path;
		}

		std::string EngineModelPath(std::string a_path)
		{
			a_path = CleanModelPath(std::move(a_path));
			if (StartsWithNoCase(a_path, "meshes\\")) {
				a_path.erase(0, 7);
			}
			return a_path;
		}

		float LengthOf(const RE::NiPoint3& a_vector)
		{
			return std::sqrt(a_vector.x * a_vector.x + a_vector.y * a_vector.y + a_vector.z * a_vector.z);
		}

		const std::unordered_map<std::string, RE::BGSArtObject*>& ArtObjectMap()
		{
			static std::unordered_map<std::string, RE::BGSArtObject*> map;
			static bool                                               built = false;
			if (!built) {
				built = true;
				if (auto* handler = RE::TESDataHandler::GetSingleton()) {
					for (auto* art : handler->GetFormArray<RE::BGSArtObject>()) {
						if (!art) {
							continue;
						}
						const char* model = art->GetModel();
						if (!model || !*model) {
							continue;
						}
						map.try_emplace(ModelKey(model), art);
					}
				}
				logger::info("VFX: 已索引 {} 个带模型的 BGSArtObject", map.size());
			}
			return map;
		}

		RE::NiNode* GetCellRoot(RE::TESObjectCELL* a_cell)
		{
			if (!a_cell) {
				return nullptr;
			}
			auto* loaded = a_cell->GetRuntimeData().loadedData;
			return loaded ? loaded->cell3D.get() : nullptr;
		}

		RE::NiNode* GetRefRoot(RE::TESObjectREFR* a_ref)
		{
			auto* object = a_ref ? a_ref->Get3D() : nullptr;
			return object ? object->AsNode() : nullptr;
		}

		RE::NiPointer<RE::NiNode> LoadEffectNif(const std::string& a_model, std::string& a_usedPath)
		{
			const auto clean = CleanModelPath(a_model);

			std::vector<std::string> candidates;
			candidates.push_back(clean);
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

				RE::NiPointer<RE::NiNode>  model;
				RE::BSResource::ErrorCode  error = RE::BSResource::ErrorCode::kNone;
				try {
					error = RE::BSModelDB::Demand(path.c_str(), model, args);
				} catch (const std::exception& e) {
					logger::error("VFX: BSModelDB 加载 '{}' 异常: {}", path, e.what());
					continue;
				} catch (...) {
					logger::error("VFX: BSModelDB 加载 '{}' 异常", path);
					continue;
				}

				if (model) {
					a_usedPath = path;
					return model;
				}

				logger::debug("VFX: BSModelDB '{}' 未加载（error={}）", path, static_cast<int>(error));
			}
			return {};
		}

		float GetSequenceDuration(const RE::NiPointer<RE::NiNode>& a_model)
		{
			float duration = 0.0f;
			if (auto* manager = a_model ? a_model->GetController<RE::NiControllerManager>() : nullptr) {
				for (const auto& sequence : manager->sequenceArray) {
					if (sequence && sequence->endKeyTime > sequence->beginKeyTime) {
						duration = std::max(duration, sequence->endKeyTime - sequence->beginKeyTime);
					}
				}
			}
			return duration;
		}

		std::size_t CountSequences(RE::NiAVObject* a_object)
		{
			auto* manager = a_object ? a_object->GetController<RE::NiControllerManager>() : nullptr;
			return manager ? manager->sequenceArray.size() : 0;
		}

		struct AssetInfo
		{
			int                      geometries{ 0 };
			int                      particleSystems{ 0 };
			std::vector<std::string> textures;
		};

		void InspectAsset(RE::NiAVObject* a_object, AssetInfo& a_info)
		{
			if (!a_object) {
				return;
			}

			if (auto* geometry = a_object->AsGeometry()) {
				++a_info.geometries;
				if (netimmerse_cast<RE::NiParticleSystem*>(geometry)) {
					++a_info.particleSystems;
				}

				auto& properties = geometry->GetGeometryRuntimeData().properties;
				if (auto* effect = netimmerse_cast<RE::BSEffectShaderProperty*>(properties[RE::BSGeometry::States::kEffect].get())) {
					if (auto* texture = effect->GetBaseTexture(); texture && !texture->name.empty()) {
						a_info.textures.push_back(texture->name.c_str());
					}
				}
			}

			if (auto* node = a_object->AsNode()) {
				for (auto& child : node->GetChildren()) {
					InspectAsset(child.get(), a_info);
				}
			}
		}

		void LogAssetOnce(const std::string& a_model, RE::NiAVObject* a_root, float a_duration)
		{
			if (!g_loggedAssets.insert(ModelKey(a_model)).second) {
				return;
			}

			AssetInfo info;
			InspectAsset(a_root, info);

			std::string textures;
			for (std::size_t i = 0; i < info.textures.size() && i < 3; ++i) {
				if (!textures.empty()) {
					textures += ", ";
				}
				textures += info.textures[i];
			}
			if (textures.empty()) {
				textures = "<无>";
			}

			logger::info("VFX 资产 '{}': 几何体 {} 个（其中粒子系统 {}）、序列 {} 段（{:.2f}s）、贴图 {}",
				a_model, info.geometries, info.particleSystems, CountSequences(a_root), a_duration, textures);

			if (info.geometries == 0) {
				logger::warn("VFX 资产 '{}' 里没有任何几何体/粒子系统，这个 NIF 画不出东西（换一个特效 NIF）", a_model);
			}
			if (info.particleSystems > 0 && info.textures.empty()) {
				logger::warn("VFX 资产 '{}' 有粒子系统但没找到贴图路径；粒子贴图缺失时典型表现就是完全看不见", a_model);
			}
		}

		void ForceEffectVisible(RE::NiAVObject* a_object, bool a_forceAlpha)
		{
			if (!a_object) {
				return;
			}
			a_object->SetAppCulled(false);
			a_object->GetFlags().set(RE::NiAVObject::Flag::kIgnoreFade);
			a_object->GetFlags().set(RE::NiAVObject::Flag::kAlwaysDraw);

			if (a_forceAlpha) {
				if (auto* geometry = a_object->AsGeometry()) {
					auto& properties = geometry->GetGeometryRuntimeData().properties;
					if (auto* effect = netimmerse_cast<RE::BSEffectShaderProperty*>(properties[RE::BSGeometry::States::kEffect].get())) {
						effect->SetMaterialAlpha(1.0f);
					}
					if (auto* lighting = netimmerse_cast<RE::BSLightingShaderProperty*>(properties[RE::BSGeometry::States::kProperty].get())) {
						lighting->SetMaterialAlpha(1.0f);
					}
				}
			}

			if (auto* node = a_object->AsNode()) {
				for (auto& child : node->GetChildren()) {
					ForceEffectVisible(child.get(), a_forceAlpha);
				}
			}
		}

		bool ReadSequenceClock(RE::NiAVObject* a_node, float& a_time)
		{
			auto* manager = a_node ? a_node->GetController<RE::NiControllerManager>() : nullptr;
			if (!manager) {
				return false;
			}
			for (const auto& sequence : manager->sequenceArray) {
				if (sequence) {
					a_time = sequence->lastScaledTime;
					return true;
				}
			}
			return false;
		}

		void ActivateSequences(RE::NiAVObject* a_model, const char* a_tag)
		{
			auto* manager = a_model ? a_model->GetController<RE::NiControllerManager>() : nullptr;
			if (!manager) {
				return;
			}

			logger::debug("VFX[{}]: '{}' 的 NiControllerManager 有 {} 个 sequence",
				a_tag, a_model->name.c_str(), manager->sequenceArray.size());
			for (const auto& sequence : manager->sequenceArray) {
				if (!sequence) {
					continue;
				}
				if (sequence->Inactive()) {
					const bool ok = sequence->Activate(0, false, 1.0f, 0.0f, nullptr, false);
					logger::debug("VFX[{}]: sequence '{}' Activate -> {}", a_tag, sequence->name.c_str(), ok);
				}
				logger::debug("VFX[{}]:   sequence '{}' begin={:.2f} end={:.2f} state={} active={}",
					a_tag, sequence->name.c_str(), sequence->beginKeyTime, sequence->endKeyTime,
					static_cast<int>(sequence->state.get()), !sequence->Inactive());
			}
		}

		// ---- 淡出控制器 ----

		void AttachTick(RE::NiAVObject* a_node, int a_token, int a_kind, std::vector<TickRef>& a_out)
		{
			if (!a_node) {
				return;
			}

			auto* controller = new FadeTickController();
			controller->token = a_token;
			controller->kind = a_kind;
			controller->target = a_node;
			controller->flags.set(RE::NiTimeController::Flag::kActive);
			controller->next = nullptr;

			RE::NiPointer<RE::NiTimeController> ptr{ controller };
			if (!a_node->controllers) {
				a_node->controllers = ptr;
			} else {
				auto* tail = a_node->controllers.get();
				for (int guard = 0; tail && tail->next && guard < 4096; ++guard) {
					tail = tail->next.get();
				}
				if (tail) {
					tail->next = ptr;
				}
			}

			a_out.push_back(TickRef{ RE::NiPointer<RE::NiAVObject>{ a_node }, std::move(ptr) });
		}

		void DetachTick(RE::NiAVObject* a_node, RE::NiTimeController* a_controller)
		{
			if (!a_node || !a_controller) {
				return;
			}

			if (auto* ours = dynamic_cast<FadeTickController*>(a_controller)) {
				ours->token = 0;
			}
			if (a_node->controllers.get() == a_controller) {
				RE::NiPointer<RE::NiTimeController> next = a_controller->next;
				a_node->controllers = next;
				return;
			}

			auto* current = a_node->controllers.get();
			for (int guard = 0; current && current->next && guard < 4096; ++guard) {
				if (current->next.get() == a_controller) {
					RE::NiPointer<RE::NiTimeController> next = a_controller->next;
					current->next = next;
					return;
				}
				current = current->next.get();
			}
		}

		struct EmitterStopResult
		{
			int modifiers{ 0 };
			int controllers{ 0 };
		};

		bool IsEmitterController(const RE::NiTimeController* a_controller)
		{
			const auto* rtti = a_controller ? a_controller->GetRTTI() : nullptr;
			const char* name = rtti ? rtti->GetName() : nullptr;
			return name && std::string_view{ name }.find("EmitterCtlr") != std::string_view::npos;
		}

		// 停掉"发射"这件事，而不是停掉粒子系统本身：
		//   1. NiPSysModifier(order == kEmitter)::SetActive(false) → 不再生成新粒子；
		//   2. 同时摘掉 EmitterCtlr 的 kActive：NIF 里的 "Emitter Active" 插值器每帧可能把
		//      active 又写回 true（smoke.nif 就带 NiPSysEmitterCtlr），不摘掉它等于白停。
		//      NiPSysUpdateCtlr 保持活动，否则剩下的粒子不会老化/死亡。
		// 已有的粒子一个都不动；它们会按自己的 lifespan 自然死（NiPSysAgeDeathModifier）。
		void StopEmitters(RE::NiAVObject* a_object, EmitterStopResult& a_result)
		{
			if (!a_object) {
				return;
			}
			if (auto* system = netimmerse_cast<RE::NiParticleSystem*>(a_object)) {
				for (auto* item = system->modifierList.head; item; item = item->next) {
					auto* modifier = item->element.get();
					if (modifier && modifier->order.get() == RE::NiPSysModifier::ORDER::kEmitter && modifier->active) {
						modifier->SetActive(false);
						++a_result.modifiers;
					}
				}
				for (auto* controller = system->controllers.get(); controller; controller = controller->next.get()) {
					if (IsEmitterController(controller) && controller->flags.any(RE::NiTimeController::Flag::kActive)) {
						controller->flags.reset(RE::NiTimeController::Flag::kActive);
						++a_result.controllers;
					}
				}
			}
			if (auto* node = a_object->AsNode()) {
				for (auto& child : node->GetChildren()) {
					StopEmitters(child.get(), a_result);
				}
			}
		}

		void CaptureShaderFades(RE::NiAVObject* a_object, std::vector<ShaderFade>& a_out, bool a_meshOnly)
		{
			if (!a_object) {
				return;
			}
			if (auto* geometry = a_object->AsGeometry()) {
				// 粒子系统的 shader 不参与网格淡出：粒子的颜色/数量来自 NiPSysData，
				// 单独调材质 alpha 在 smoke.nif 上实测不可见（见 HANDOVER 4.9）。
				if (a_meshOnly && netimmerse_cast<RE::NiParticleSystem*>(geometry)) {
					return;
				}
				auto& properties = geometry->GetGeometryRuntimeData().properties;
				if (auto* effect = netimmerse_cast<RE::BSEffectShaderProperty*>(properties[RE::BSGeometry::States::kEffect].get())) {
					ShaderFade fade;
					fade.prop = RE::NiPointer<RE::BSShaderProperty>{ effect };
					fade.baseAlpha = effect->QMaterialAlpha();
					if (auto* material = static_cast<RE::BSEffectShaderMaterial*>(effect->material);
						material && material->GetType() == RE::BSShaderMaterial::Type::kEffect) {
						fade.effectMaterial = material;
						fade.baseColor = material->baseColor;
						fade.baseColorScale = material->baseColorScale;
					}
					a_out.push_back(std::move(fade));
				}
				if (auto* lighting = netimmerse_cast<RE::BSLightingShaderProperty*>(properties[RE::BSGeometry::States::kProperty].get())) {
					ShaderFade fade;
					fade.prop = RE::NiPointer<RE::BSShaderProperty>{ lighting };
					fade.baseAlpha = lighting->QMaterialAlpha();
					a_out.push_back(std::move(fade));
				}
			}
			if (auto* node = a_object->AsNode()) {
				for (auto& child : node->GetChildren()) {
					CaptureShaderFades(child.get(), a_out, a_meshOnly);
				}
			}
		}

		void CaptureParticleFades(RE::NiAVObject* a_object, std::vector<ParticleFade>& a_out)
		{
			if (!a_object) {
				return;
			}
			if (auto* system = netimmerse_cast<RE::NiParticleSystem*>(a_object)) {
				ParticleFade fade;
				fade.system = RE::NiPointer<RE::NiParticleSystem>{ system };
				auto* data = system->particleData ? netimmerse_cast<RE::NiPSysData*>(system->particleData.get()) : nullptr;
				if (data) {
					const auto count = std::min<std::uint16_t>(data->numVertices, data->maxNumVertices);
					fade.count = count;
					if (data->color && count > 0) {
						fade.baseColors.assign(data->color, data->color + count);
					}
					if (data->sizes && count > 0) {
						fade.baseSizes.assign(data->sizes, data->sizes + count);
					}
				}
				a_out.push_back(std::move(fade));
			}
			if (auto* node = a_object->AsNode()) {
				for (auto& child : node->GetChildren()) {
					CaptureParticleFades(child.get(), a_out);
				}
			}
		}

		void ApplyShaderFade(ActiveEffect& a_effect, float a_mul)
		{
			for (auto& fade : a_effect.shaderFades) {
				if (!fade.prop) {
					continue;
				}
				fade.prop->SetMaterialAlpha(fade.baseAlpha * a_mul);
				if (fade.effectMaterial) {
					fade.effectMaterial->baseColor.red = fade.baseColor.red * a_mul;
					fade.effectMaterial->baseColor.green = fade.baseColor.green * a_mul;
					fade.effectMaterial->baseColor.blue = fade.baseColor.blue * a_mul;
					fade.effectMaterial->baseColor.alpha = fade.baseColor.alpha * a_mul;
					fade.effectMaterial->baseColorScale = fade.baseColorScale * a_mul;
				}
			}
		}

		void ApplyParticleFade(ActiveEffect& a_effect, float a_mul)
		{
			for (auto& fade : a_effect.particleFades) {
				auto* system = fade.system.get();
				if (!system) {
					continue;
				}

				auto* data = system->particleData ? netimmerse_cast<RE::NiPSysData*>(system->particleData.get()) : nullptr;
				if (!data) {
					continue;
				}

				const auto count = std::min<std::uint16_t>(fade.count, data->numVertices);
				if (data->color && fade.baseColors.size() >= count) {
					for (std::uint16_t i = 0; i < count; ++i) {
						const auto& base = fade.baseColors[i];
						data->color[i].red = base.red * a_mul;
						data->color[i].green = base.green * a_mul;
						data->color[i].blue = base.blue * a_mul;
						data->color[i].alpha = base.alpha * a_mul;
					}
				}
				if (data->sizes && fade.baseSizes.size() >= count) {
					for (std::uint16_t i = 0; i < count; ++i) {
						data->sizes[i] = fade.baseSizes[i] * a_mul;
					}
				}

				// 逐帧减少"参与渲染的粒子数"。BSPSysLODModifier 也用这个接口降粒子数，
				// 所以它对渲染一定生效；这比单纯改颜色更直观（烟雾会越来越稀）。
				const auto target = static_cast<std::uint16_t>(
					std::lround(static_cast<float>(fade.count) * a_mul));
				if (target != fade.appliedActive) {
					data->SetActiveVertexCount(target);
					fade.appliedActive = target;
				}
			}
		}

		void ApplyRootFade(ActiveEffect& a_effect, float a_mul)
		{
			if (!a_effect.manual || !a_effect.node || a_effect.baseScale <= 1e-4f) {
				return;
			}
			const float scaled = a_effect.baseScale * (0.02f + 0.98f * a_mul);
			if (std::abs(a_effect.node->local.scale - scaled) <= 1e-4f) {
				return;
			}
			a_effect.node->local.scale = scaled;
			if (auto* parent = a_effect.node->parent) {
				a_effect.node->world = parent->world * a_effect.node->local;
				a_effect.node->UpdateWorldBound();
			}
		}

		ActiveEffect* FindEffect(int a_token)
		{
			if (a_token == 0) {
				return nullptr;
			}
			for (auto& effect : g_active) {
				if (effect.id == a_token) {
					return std::addressof(effect);
				}
			}
			return nullptr;
		}

		struct ParticleStats
		{
			int   systems{ 0 };
			int   live{ 0 };
			int   capacity{ 0 };
			float longestRemaining{ 0.0f };
		};

		// 数"还活着的粒子"。numVertices 是引擎当前的粒子数（死掉的会被 NiPSysAgeDeath 移除），
		// 用它判断自然消散是否结束；particleInfo 只用来报"最长还要多久"。
		void CollectParticleStats(RE::NiAVObject* a_object, ParticleStats& a_stats)
		{
			if (!a_object) {
				return;
			}
			if (auto* system = netimmerse_cast<RE::NiParticleSystem*>(a_object)) {
				++a_stats.systems;
				auto* data = system->particleData ? netimmerse_cast<RE::NiPSysData*>(system->particleData.get()) : nullptr;
				if (data) {
					const auto count = data->numVertices;
					a_stats.live += static_cast<int>(count);
					a_stats.capacity += static_cast<int>(data->maxNumVertices);
					if (data->particleInfo) {
						for (std::uint16_t i = 0; i < count; ++i) {
							const auto& info = data->particleInfo[i];
							if (info.lifespan > 0.0f) {
								a_stats.longestRemaining = std::max(a_stats.longestRemaining, info.lifespan - info.age);
							}
						}
					}
				}
			}
			if (auto* node = a_object->AsNode()) {
				for (auto& child : node->GetChildren()) {
					CollectParticleStats(child.get(), a_stats);
				}
			}
		}

		void BeginEnd(ActiveEffect& a_effect)
		{
			a_effect.endStarted = true;
			a_effect.endTime = std::chrono::steady_clock::now();

			if (!a_effect.node) {
				a_effect.readyRemove = true;
				return;
			}

			if (a_effect.manual) {
				a_effect.baseScale = a_effect.node->local.scale;
			}

			ParticleStats stats;
			CollectParticleStats(a_effect.node.get(), stats);
			a_effect.particleSystems = stats.systems;
			a_effect.particleCapacity = std::max(stats.capacity, stats.live);

			EmitterStopResult stopped;
			StopEmitters(a_effect.node.get(), stopped);

			// 网格部分（BSTriShape 之类）没有"自然死亡"，仍然用 alpha 淡出收尾。
			// 粒子系统的 shader 不参与：粒子的透明度/数量由粒子数据决定（4.9 硬规则 27）。
			CaptureShaderFades(a_effect.node.get(), a_effect.shaderFades, true);

			const auto&  settings = Settings::Get();
			const float  livedFor = std::chrono::duration<float>(a_effect.expire - a_effect.spawn).count();

			if (stats.systems > 0 && stopped.modifiers <= 0) {
				logger::warn("VFX: #{} '{}'（碎块 '{}'）到寿命时没有找到可停的 kEmitter 修改器："
							 "粒子可能继续发射（把 smoke.nif 的修改器列表发我）",
					a_effect.id, a_effect.model, a_effect.piece);
			}

			if (!settings.vfxNaturalDrain) {
				a_effect.fadingOut = true;
				CaptureParticleFades(a_effect.node.get(), a_effect.particleFades);
				logger::info("VFX: #{} '{}'（碎块 '{}'）到寿命 {:.2f}s：停发射器 {} 个/控制器 {} 个，"
							 "改走淡出模式（{:.2f}s，粒子系统 {} 个、shader {} 个）",
					a_effect.id, a_effect.model, a_effect.piece, livedFor,
					stopped.modifiers, stopped.controllers, a_effect.fadeSeconds,
					a_effect.particleFades.size(), a_effect.shaderFades.size());
			} else if (stats.systems == 0) {
				logger::info("VFX: #{} '{}'（碎块 '{}'）到寿命 {:.2f}s：没有粒子系统（纯网格），"
							 "{:.2f}s alpha 淡出后回收",
					a_effect.id, a_effect.model, a_effect.piece, livedFor, a_effect.fadeSeconds);
			} else {
				logger::info("VFX: #{} '{}'（碎块 '{}'）到寿命 {:.2f}s：停发射器 {} 个/控制器 {} 个，"
							 "进入自然消散（活粒子 {}/{}、最长剩余寿命 {:.2f}s、上限 {:.2f}s）",
					a_effect.id, a_effect.model, a_effect.piece, livedFor,
					stopped.modifiers, stopped.controllers, stats.live, a_effect.particleCapacity,
					stats.longestRemaining, a_effect.drainMaxSeconds);
			}
		}

		void StartFallbackFade(ActiveEffect& a_effect, const char* a_reason)
		{
			a_effect.fadingOut = true;
			a_effect.endTime = std::chrono::steady_clock::now();  // 淡出从这一刻重新计时
			CaptureParticleFades(a_effect.node.get(), a_effect.particleFades);
			logger::warn("VFX: #{} '{}'（碎块 '{}'）{}，改用 {:.2f}s 淡出收尾",
				a_effect.id, a_effect.model, a_effect.piece, a_reason, a_effect.fadeSeconds);
		}

		// 引擎每帧调用（根控制器 / 粒子系统控制器）。
		// 根控制器在子节点更新之前跑，粒子系统控制器在 NiPSysUpdateCtlr 之后跑：
		// 所以"状态机"放在根 tick，"写粒子数据"放在粒子系统 tick。
		void TickFade(int a_token, int a_kind)
		{
			auto* effect = FindEffect(a_token);
			if (!effect) {
				return;
			}

			const auto now = std::chrono::steady_clock::now();
			if (!effect->endStarted) {
				if (now < effect->expire) {
					return;
				}
				BeginEnd(*effect);
			}

			const float fade = std::max(0.0f, effect->fadeSeconds);
			const float elapsed = std::max(0.0f, std::chrono::duration<float>(now - effect->endTime).count());
			const float fadeMul = (fade <= 0.0f) ? 0.0f : std::clamp(1.0f - elapsed / fade, 0.0f, 1.0f);

			if (a_kind != 0) {
				// 只有"淡出模式/超时兜底"才写粒子颜色/尺寸/渲染粒子数。
				// 自然消散模式下这里什么都不写：粒子按自己的 lifespan 一个个死，过渡才自然。
				if (effect->fadingOut) {
					ApplyParticleFade(*effect, fadeMul);
				}
				return;
			}

			if (effect->fadingOut) {
				ApplyShaderFade(*effect, fadeMul);
				ApplyRootFade(*effect, fadeMul);
				if (fade <= 0.0f || elapsed >= fade) {
					std::size_t active = 0;
					std::size_t total = 0;
					for (const auto& fadeData : effect->particleFades) {
						if (auto* system = fadeData.system.get()) {
							if (auto* data = system->particleData ? netimmerse_cast<RE::NiPSysData*>(system->particleData.get()) : nullptr) {
								active += data->GetActiveVertexCount();
								total += data->numVertices;
							}
						}
					}
					logger::debug("VFX: #{} 淡出结束：粒子 active {}/{}、根 scale={:.3f}",
						effect->id, active, total, effect->node ? effect->node->local.scale : 0.0f);
					effect->readyRemove = true;
				}
				return;
			}

			// ---- 自然消散 ----
			// 每帧再停一次发射器（极便宜）：万一 NIF 里的 EmitterCtlr 又把 active 写回来，
			// 下一帧就会再被按下去，不会一直冒新烟。
			{
				EmitterStopResult reStopped;
				StopEmitters(effect->node.get(), reStopped);
			}

			// 网格部分如果存在（fireballexp01 的 BSTriShape），仍按 fadeSeconds 淡出；
			// 但**不缩根节点**——根缩放会把还活着的粒子一起缩掉，看起来就不自然了。
			if (!effect->shaderFades.empty()) {
				ApplyShaderFade(*effect, fadeMul);
			}

			ParticleStats stats;
			CollectParticleStats(effect->node.get(), stats);

			if (stats.systems == 0) {
				// 纯网格：alpha（+ 缩小）跑完就回收。
				ApplyRootFade(*effect, fadeMul);
				if (fade <= 0.0f || elapsed >= fade) {
					effect->readyRemove = true;
				}
				return;
			}

			if (stats.live <= 0) {
				// 粒子全死完了，等网格淡出也结束再摘（否则网格会硬切）。
				if (fade <= 0.0f || elapsed >= fade) {
					logger::info("VFX: #{} '{}'（碎块 '{}'）自然消散完成：用时 {:.2f}s，粒子 0/{}",
						effect->id, effect->model, effect->piece, elapsed, effect->particleCapacity);
					effect->readyRemove = true;
				}
				return;
			}

			if (elapsed > effect->drainMaxSeconds + 1e-3f) {
				StartFallbackFade(*effect, "超过 fVfxDrainMaxSeconds 还有粒子活着（NIF 可能没配 AgeDeath）");
				ApplyShaderFade(*effect, 1.0f);
				ApplyParticleFade(*effect, 1.0f);
				ApplyRootFade(*effect, 1.0f);
				return;
			}

			if (effect->lastDrainLog < 0.0f || elapsed - effect->lastDrainLog >= 0.5f) {
				effect->lastDrainLog = elapsed;
				logger::debug("VFX: #{} 自然消散中：粒子 {}/{}、最长剩余寿命 {:.2f}s（已 {:.2f}s / 上限 {:.2f}s）",
					effect->id, stats.live, effect->particleCapacity, stats.longestRemaining, elapsed, effect->drainMaxSeconds);
			}
		}

		void InstallFadeControllers(ActiveEffect& a_effect)
		{
			auto* node = a_effect.node ? a_effect.node->AsNode() : nullptr;
			if (!node) {
				logger::warn("VFX: #{} 的根不是节点，无法挂淡出控制器", a_effect.id);
				return;
			}

			AttachTick(node, a_effect.id, 0, a_effect.ticks);

			std::vector<RE::NiParticleSystem*> systems;
			std::function<void(RE::NiAVObject*)> collect = [&](RE::NiAVObject* a_object) {
				if (!a_object) {
					return;
				}
				if (auto* system = netimmerse_cast<RE::NiParticleSystem*>(a_object)) {
					systems.push_back(system);
				}
				if (auto* asNode = a_object->AsNode()) {
					for (auto& child : asNode->GetChildren()) {
						collect(child.get());
					}
				}
			};
			collect(node);

			for (auto* system : systems) {
				AttachTick(system, a_effect.id, 1, a_effect.ticks);
			}

			logger::debug("VFX: #{} 挂了 {} 个淡出控制器（根 1 + 粒子系统 {}）",
				a_effect.id, a_effect.ticks.size(), systems.size());
		}

		void RemoveFadeControllers(ActiveEffect& a_effect)
		{
			for (auto& tick : a_effect.ticks) {
				DetachTick(tick.node.get(), tick.controller.get());
			}
			a_effect.ticks.clear();
		}

		// ---- 挂载 ----

		bool AttachEffect(RE::NiAVObject* a_model, RE::NiNode* a_parent, const RE::NiPoint3& a_worldPos, float a_scale, bool a_follow, const char* a_anchor)
		{
			if (!a_model || !a_parent) {
				return false;
			}

			a_model->SetAppCulled(false);
			a_model->GetFlags().set(RE::NiAVObject::Flag::kIgnoreFade);
			a_model->GetFlags().set(RE::NiAVObject::Flag::kAlwaysDraw);

			RE::NiTransform desired;
			desired.translate = a_worldPos;
			desired.scale = std::max(0.001f, a_scale);
			if (a_follow) {
				desired.rotate = a_parent->world.rotate;
			}

			RE::NiTransform parentWorld = a_parent->world;
			if (!(parentWorld.scale > 1e-6f)) {
				parentWorld = RE::NiTransform{};
			}

			const RE::NiTransform local = parentWorld.Invert() * desired;
			a_model->local = local;
			if (a_model->parent && a_model->parent != a_parent) {
				a_model->parent = nullptr;
			}
			logger::debug("VFX: 父节点 '{}' world=({:.1f},{:.1f},{:.1f}) scale={:.2f}，目标世界=({:.1f},{:.1f},{:.1f}) scale={:.2f}",
				a_parent->name.c_str(),
				parentWorld.translate.x, parentWorld.translate.y, parentWorld.translate.z, parentWorld.scale,
				a_worldPos.x, a_worldPos.y, a_worldPos.z, desired.scale);

			a_parent->AttachChild(a_model, true);

			{
				bool found = false;
				auto& children = a_parent->GetChildren();
				for (std::uint32_t i = 0; i < children.size(); ++i) {
					if (children[i].get() == a_model) {
						if (a_model->parent != a_parent || a_model->parentIndex != i) {
							logger::debug("VFX: '{}' 挂到 '{}' 的下标 {}，纠正 parent（原={}，原下标={}）",
								a_model->name.c_str(), a_parent->name.c_str(), i,
								a_model->parent ? a_model->parent->name.c_str() : "<空>", a_model->parentIndex);
						}
						a_model->parent = a_parent;
						a_model->parentIndex = i;
						found = true;
						break;
					}
				}
				if (!found) {
					logger::warn("VFX: '{}' AttachChild 后没有出现在 '{}' 的 children 里（特效可能不显示）",
						a_model->name.c_str(), a_parent->name.c_str());
				}
			}

			a_model->local = local;
			a_model->world = desired;
			a_model->UpdateWorldBound();

			// v0.4.56 诊断：特效自身几何相对"生成点"的偏心量。
			// 位置算对了但看起来不在顶点时，这行能区分"我们放错了"还是"特效模型自己偏心"。
			{
				const auto& wb = a_model->worldBound;
				logger::debug("VFX 包围球：'{}' boundC 相对生成点=({:.1f},{:.1f},{:.1f}) boundR={:.1f}",
					a_model->name.c_str(),
					wb.center.x - a_worldPos.x, wb.center.y - a_worldPos.y, wb.center.z - a_worldPos.z,
					wb.radius);
				if (auto* asNode = a_model->AsNode()) {
					for (auto& childPtr : asNode->GetChildren()) {
						auto* child = childPtr.get();
						if (!child) {
							continue;
						}
						const auto& t = child->local.translate;
						logger::debug("  子节点 '{}' local=({:.1f},{:.1f},{:.1f}) scale={:.2f} boundR={:.1f}",
							child->name.c_str(), t.x, t.y, t.z, child->local.scale, child->worldBound.radius);
					}
				}
			}

			auto* manager = a_model->GetController<RE::NiControllerManager>();
			const bool hasSequence = manager && !manager->sequenceArray.empty();
			try {
				RE::NiTimeController::StartAnimations(a_model);
			} catch (const std::exception& e) {
				logger::warn("VFX: StartAnimations '{}' 异常: {}", a_model->name.c_str(), e.what());
			} catch (...) {
				logger::warn("VFX: StartAnimations '{}' 异常", a_model->name.c_str());
			}

			ActivateSequences(a_model, "NIF");
			ForceEffectVisible(a_model, !hasSequence);

			const auto& world = a_model->world;
			logger::debug("VFX[NIF]: '{}' 挂到 {} '{}'，world=({:.1f},{:.1f},{:.1f}) scale={:.2f}",
				a_model->name.c_str(), a_anchor, a_parent->name.c_str(),
				world.translate.x, world.translate.y, world.translate.z, world.scale);
			return true;
		}

		const char* InternModelPath(const std::string& a_path)
		{
			static std::unordered_set<std::string> paths;
			return paths.insert(a_path).first->c_str();
		}

		RE::BSTempEffectParticle* SpawnEngineEffect(RE::TESObjectCELL* a_cell, const std::string& a_model, float a_lifetime,
			const RE::NiPoint3& a_worldPos, float a_scale, RE::NiAVObject* a_target)
		{
			if (!a_cell) {
				return nullptr;
			}

			const std::string path = EngineModelPath(a_model);
			const RE::NiMatrix3 rotation{};
			try {
				return RE::BSTempEffectParticle::Spawn(a_cell, a_lifetime, InternModelPath(path), rotation, a_worldPos,
					std::max(0.01f, a_scale), 0, a_target);
			} catch (const std::exception& e) {
				logger::error("VFX[TEMP]: Spawn '{}' 异常: {}", path, e.what());
			} catch (...) {
				logger::error("VFX[TEMP]: Spawn '{}' 异常", path);
			}
			return nullptr;
		}

		void RegisterEffect(RE::NiPointer<RE::NiAVObject> a_node, RE::NiPointer<RE::NiNode> a_parent, bool a_manual,
			const std::string& a_model, float a_lifetime, float a_fade, bool a_follow,
			int a_id, const std::string& a_piece)
		{
			ActiveEffect active;
			active.node = std::move(a_node);
			active.parent = std::move(a_parent);
			active.spawn = std::chrono::steady_clock::now();
			active.expire = active.spawn + std::chrono::milliseconds(static_cast<std::int64_t>(std::max(0.05f, a_lifetime) * 1000.0f));
			active.model = a_model;
			active.piece = a_piece;
			active.id = a_id;
			active.follow = a_follow;
			active.manual = a_manual;
			active.fadeSeconds = std::max(0.0f, a_fade);
			active.drainMaxSeconds = std::max(0.0f, Settings::Get().vfxDrainMaxSeconds);

			if (active.node) {
				active.baseScale = active.node->local.scale;
				if (!a_manual) {
					active.baseScale = 0.0f;
				}
				ReadSequenceClock(active.node.get(), active.sequenceStartTime);
			}

			g_active.push_back(std::move(active));
			if (Settings::Get().vfxTickFade) {
				InstallFadeControllers(g_active.back());
			} else {
				logger::debug("VFX: #{} 未启用 tick 淡出（bVfxTickFade=0），到寿命直接回收", a_id);
			}

			logger::debug("VFX: 登记特效 #{} '{}'（{}，碎块 '{}'，停止发射 {:.2f}s，网格淡出 {:.2f}s，自然消散={}）",
				a_id, a_model, a_manual ? "手挂" : "引擎", a_piece, a_lifetime, a_fade,
				Settings::Get().vfxNaturalDrain ? "开" : "关");
		}
	}

	RE::NiPoint3 AttachSpawnPoint(RE::NiAVObject* a_piece, const RE::NiPoint3& a_outward, float a_margin)
	{
		if (!a_piece) {
			return a_outward;
		}

		const auto center = a_piece->worldBound.center;

		// v0.4.22：完全无偏移模式。直接把生成点放在碎块中心（石头内部，可能被挡住）。
		if (Settings::Get().vfxSpawnAtCenter) {
			return center;
		}

		float      radius = a_piece->worldBound.radius;
		if (!std::isfinite(radius) || radius < 0.5f || radius > 4096.0f) {
			radius = 24.0f;
		}

		RE::NiPoint3 direction = a_outward;
		float        length = LengthOf(direction);
		if (length < 1e-3f) {
			if (auto* camera = RE::PlayerCamera::GetSingleton(); camera && camera->cameraRoot) {
				direction = camera->cameraRoot->world.translate - center;
				length = LengthOf(direction);
			}
		}
		if (length < 1e-3f) {
			direction = RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
			length = 1.0f;
		}
		direction = direction / length;

		// 只推到"贴着碎块朝外那一面"的距离。不要用 bhkRigidBody::GetAabbWorldspace()：
		// 它返回旋转后的世界 AABB，比碎块本身大 1.5~2 倍，会把特效推到 80+ 单位外。
		const float reach = std::min(radius * 0.6f, 32.0f);
		return center + direction * (reach + std::max(0.0f, a_margin));
	}

	void SpawnVfx(RE::TESObjectREFR* a_ref, const VfxSpec& a_spec, RE::NiAVObject* a_target, const RE::NiPoint3& a_worldPos,
		float a_scaleMul, bool a_forceManual)
	{
		const auto& settings = Settings::Get();
		const float finalScale = std::max(0.01f, a_spec.scale * (a_scaleMul > 0.0f ? a_scaleMul : 1.0f));

		if (!a_ref || a_spec.model.empty() || !settings.enableVfx) {
			return;
		}

		if (a_spec.follow && !a_target) {
			logger::warn("VFX: '{}' 配置了 follow=true 但没有碎块节点，跳过", a_spec.model);
			return;
		}

		auto* cell = a_ref->GetParentCell();
		if (!cell) {
			logger::warn("VFX: '{}' 不在任何 cell 里，跳过", a_spec.model);
			return;
		}

		const bool useOwnLifetime = a_spec.lifetime <= 0.0f;

		const int         effectId = g_nextEffectId++;
		const std::string pieceName = (a_target && !a_target->name.empty())
										? std::string{ a_target->name.c_str() }
										: std::string{ "<无>" };
		const float distanceToPiece = a_target ? LengthOf(a_worldPos - a_target->worldBound.center) : -1.0f;
		logger::debug("VFX 归属：特效 #{} '{}' → 碎块 '{}'（世界=({:.1f},{:.1f},{:.1f})，离碎块中心 {:.1f}，follow={}）",
			effectId, a_spec.model, pieceName,
			a_worldPos.x, a_worldPos.y, a_worldPos.z, distanceToPiece, a_spec.follow);

		// 1) ARTO
		// v0.4.54：a_forceManual（emit_points 用的）跳过 ARTO —— ApplyArtObject 只在 target
		// 节点上生成，根本不看 a_worldPos，用在"表面某一点"上会错位到碎块原点。
		if (!a_forceManual && !useOwnLifetime && a_spec.follow && a_target && std::abs(finalScale - 1.0f) < 0.01f) {
			const auto& arts = ArtObjectMap();
			const auto  it = arts.find(ModelKey(a_spec.model));
			if (it != arts.end() && it->second &&
				it->second->data.artType.get() == RE::BGSArtObject::ArtType::kMagicHitEffect) {
				try {
					auto* effect = a_ref->ApplyArtObject(it->second, a_spec.lifetime, nullptr, false, false, a_target, false);
					if (effect) {
						logger::info("VFX[ARTO]: '{}' [{:08X}] 挂到碎块 '{}'（{}s）",
							a_spec.model, it->second->GetFormID(), a_target->name.c_str(), a_spec.lifetime);
						return;
					}
					logger::warn("VFX[ARTO]: '{}' 的 ApplyArtObject 返回空，改用临时特效/NIF 加载", a_spec.model);
				} catch (const std::exception& e) {
					logger::error("VFX[ARTO]: ApplyArtObject '{}' 异常: {}，改用临时特效/NIF 加载", a_spec.model, e.what());
				} catch (...) {
					logger::error("VFX[ARTO]: ApplyArtObject '{}' 异常，改用临时特效/NIF 加载", a_spec.model);
				}
			}
		}

		// 2) 加载模板
		std::string usedPath;
		auto        model = LoadEffectNif(a_spec.model, usedPath);
		if (!model) {
			logger::warn("VFX[NIF]: 模型 '{}' 加载失败（Data\\meshes 下不存在，或 NIF 无法解析）", a_spec.model);
			return;
		}

		const float ownDuration = GetSequenceDuration(model);
		LogAssetOnce(a_spec.model, model.get(), ownDuration);

		const float fadeConfig = std::clamp(settings.vfxFadeSeconds, 0.0f, 5.0f);

		// expireAfter = "停止发射"的时刻。网格淡出 / 自然消散都从这一刻开始，
		// 所以不再把淡出时长算进"寿命"里（v0.4.19 是 lifetime = 序列时长 + 淡出）。
		float expireAfter = 3.0f;
		if (ownDuration > 0.2f) {
			// 有序列：序列完整播完就停发射（再往后序列会冻在最后一帧）。
			float wanted = useOwnLifetime ? ownDuration : std::max(0.1f, a_spec.lifetime);
			if (!useOwnLifetime && wanted > ownDuration + 0.35f) {
				logger::info("VFX: '{}' 的 NIF 序列只有 {:.2f}s，JSON lifetime {:.2f}s 压到 {:.2f}s（避免冻在最后一帧）",
					a_spec.model, ownDuration, wanted, ownDuration);
				wanted = ownDuration;
			}
			expireAfter = wanted;
		} else {
			expireAfter = useOwnLifetime ? 3.0f : std::max(0.1f, a_spec.lifetime);
		}

		// 网格（或自然消散超时兜底）的淡出时长；粒子本体默认不淡出，交给自然死亡。
		float fade = std::min(fadeConfig, std::max(0.05f, expireAfter * 0.6f));
		if (fadeConfig <= 0.0f) {
			fade = 0.0f;
		}

		logger::debug("VFX[NIF]: 模型 '{}' 由 BSModelDB 加载为 '{}'（对象={}，已挂父节点={}），自身序列时长 {:.2f}s，"
					  "本次停止发射 {:.2f}s、网格淡出 {:.2f}s、自然消散上限 {:.2f}s",
			a_spec.model, usedPath, static_cast<const void*>(model.get()),
			model->parent ? model->parent->name.c_str() : "<无>", ownDuration,
			expireAfter, fade, settings.vfxDrainMaxSeconds);

		// 3) 实验性引擎临时特效（默认关）
		if (settings.vfxUseTempEffect && GetCellRoot(cell)) {
			// 引擎自己按 lifetime 整体回收，没法"停发射后自然消散"，所以给它算上淡出时长。
			const float engineLifetime = expireAfter + fade;
			auto*       effect = SpawnEngineEffect(cell, usedPath, engineLifetime, a_worldPos, finalScale,
				a_spec.follow ? a_target : nullptr);
			if (effect) {
				RE::NiPointer<RE::NiAVObject> object = effect->particleObject;
				if (object) {
					ForceEffectVisible(object.get(), CountSequences(object.get()) == 0);
					ActivateSequences(object.get(), "TEMP");
					logger::info("VFX[TEMP]: '{}' 引擎临时特效已生成（寿命 {:.2f}s，跟随={}，位置=({:.1f},{:.1f},{:.1f})，对象={}，克隆任务={}）",
						a_spec.model, engineLifetime, a_spec.follow, a_worldPos.x, a_worldPos.y, a_worldPos.z,
						static_cast<const void*>(object.get()), effect->cloneTask ? "有" : "无");
					RegisterEffect(std::move(object), RE::NiPointer<RE::NiNode>{}, false, a_spec.model, engineLifetime, fade, a_spec.follow, effectId, pieceName);
					return;
				}
				logger::warn("VFX[TEMP]: '{}' Spawn 返回了对象但 particleObject 为空，回退手挂 NIF", a_spec.model);
			} else {
				logger::warn("VFX[TEMP]: '{}' Spawn 返回空，回退手挂 NIF", a_spec.model);
			}
		}

		// 4) 手挂：模板只用于读信息，永远挂克隆体
		auto* clone = model->Clone();
		if (!clone || !clone->AsNode()) {
			logger::warn("VFX: '{}' 克隆失败，放弃这次手挂", a_spec.model);
			return;
		}
		clone->parent = nullptr;
		clone->parentIndex = 0;
		RE::NiPointer<RE::NiAVObject> owned{ clone };
		logger::debug("VFX: '{}' 从模型库模板克隆一份再挂（模板={}，克隆={}）",
			a_spec.model, static_cast<const void*>(model.get()), static_cast<const void*>(clone));

		RE::NiNode* parent = nullptr;
		const char* anchor = "";
		bool        follow = a_spec.follow;

		if (follow && a_target) {
			parent = a_target->AsNode();
			anchor = "碎块";
		}

		if (!parent) {
			if (follow) {
				logger::warn("VFX: follow=true 但碎块节点为空，退化为世界固定");
				follow = false;
			}
			parent = GetRefRoot(a_ref);
			anchor = "引用根节点";
			if (!parent) {
				parent = GetCellRoot(cell);
				anchor = "cell3D（可能不被引擎 Update）";
			}
		}

		if (!parent) {
			logger::warn("VFX[NIF]: '{}' 找不到可挂载的父节点", a_spec.model);
			return;
		}

		if (!AttachEffect(owned.get(), parent, a_worldPos, finalScale, follow, anchor)) {
			logger::warn("VFX[NIF]: '{}' 挂载失败", a_spec.model);
			return;
		}

		RegisterEffect(std::move(owned), RE::NiPointer<RE::NiNode>{ parent }, true, a_spec.model, expireAfter, fade, follow, effectId, pieceName);
	}

	// v0.4.31（存档安全）：读档前 / 新游戏时无条件清空。
	// 语义和 UpdateVfx 的回收一致（摘控制器 + DetachChild），只是不看寿命、不淡出。
	void ClearAll(const char* a_reason)
	{
		if (g_active.empty()) {
			return;
		}
		logger::info("VFX: 清空 {} 个活动特效（{}）", g_active.size(), a_reason ? a_reason : "?");
		for (auto& effect : g_active) {
			try {
				RemoveFadeControllers(effect);
				if (effect.manual && effect.node && effect.parent && effect.node->parent == effect.parent.get()) {
					effect.parent->DetachChild(effect.node.get());
				}
			} catch (...) {
				logger::warn("VFX: 清空 #{} 时异常（忽略，继续清下一个）", effect.id);
			}
		}
		g_active.clear();
	}

	void UpdateVfx()
	{
		if (g_active.empty()) {
			return;
		}

		const auto now = std::chrono::steady_clock::now();
		for (auto it = g_active.begin(); it != g_active.end();) {
			// 安全模式：不挂 tick 控制器时，到寿命直接回收（旧行为）。
			if (!Settings::Get().vfxTickFade && now >= it->expire) {
				it->readyRemove = true;
			}

			if (it->readyRemove) {
				RemoveFadeControllers(*it);
				if (it->manual && it->node && it->parent && it->node->parent == it->parent.get()) {
					it->parent->DetachChild(it->node.get());
				}
				logger::debug("VFX: 回收 #{} '{}'（{}，碎块 '{}'，存活 {:.2f}s）",
					it->id, it->model, it->manual ? "手挂" : "引擎", it->piece,
					std::chrono::duration<float>(now - it->spawn).count());
				it = g_active.erase(it);
				continue;
			}

			// 兜底：控制器一直没被引擎调用（节点没被 Update）时，收尾不会推进。
			// 只告警；超过寿命 30s（+ 自然消散上限）仍没动静就强制回收，避免永远残留。
			if (!it->endStarted && now > it->expire + std::chrono::seconds(5)) {
				if (!it->tickWarning) {
					it->tickWarning = true;
					logger::warn("VFX: #{} '{}' 超过寿命 5s 还没收到引擎 tick（收尾无法推进）：检查节点是否被引擎 Update",
						it->id, it->model);
				}
				const auto hardLimit = it->expire + std::chrono::seconds(30) +
					std::chrono::milliseconds(static_cast<std::int64_t>(std::max(0.0f, it->drainMaxSeconds) * 1000.0f));
				if (now > hardLimit) {
					logger::warn("VFX: #{} 强制回收（30s 没有 tick）", it->id);
					RemoveFadeControllers(*it);
					if (it->manual && it->node && it->parent && it->node->parent == it->parent.get()) {
						it->parent->DetachChild(it->node.get());
					}
					it = g_active.erase(it);
					continue;
				}
			}
			++it;
		}
	}

	void RunVfxSelfTest(RE::TESObjectREFR* a_ref, const char* a_model, const RE::NiPoint3& a_base, RE::NiAVObject* a_target)
	{
		if (!a_ref || !a_model || !*a_model) {
			return;
		}
		auto* cell = a_ref->GetParentCell();
		if (!cell) {
			return;
		}

		logger::info("=== 特效自检开始（{}）===", a_model);

		for (int i = 0; i < 3; ++i) {
			VfxSpec spec;
			spec.model = a_model;
			spec.lifetime = -1.0f;
			spec.scale = 1.0f;
			spec.follow = false;

			const RE::NiPoint3 position{
				a_base.x + static_cast<float>(i) * 128.0f,
				a_base.y,
				a_base.z + 64.0f
			};
			SpawnVfx(a_ref, spec, nullptr, position);
		}

		if (a_target) {
			VfxSpec spec;
			spec.model = a_model;
			spec.lifetime = -1.0f;
			spec.scale = 1.0f;
			spec.follow = true;
			const auto outward = RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
			SpawnVfx(a_ref, spec, a_target, AttachSpawnPoint(a_target, outward, Settings::Get().vfxSpawnMargin));
		}

		logger::info("=== 自检结束（A/B/C 三个固定位置 + 1 个跟随碎块）===");
	}
}

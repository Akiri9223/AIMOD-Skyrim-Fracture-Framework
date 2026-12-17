#include "FractureGraph.h"
#include "Json.h"

namespace FractureLab
{
	namespace
	{
		std::string Normalize(std::string a_path)
		{
			std::replace(a_path.begin(), a_path.end(), '/', '\\');
			std::transform(a_path.begin(), a_path.end(), a_path.begin(), [](unsigned char c) {
				return static_cast<char>(std::tolower(c));
			});
			return a_path;
		}

		std::vector<std::string> ReadStringArray(const Json::Value* a_value)
		{
			std::vector<std::string> out;
			if (!a_value || a_value->type != Json::Value::Type::kArray) {
				return out;
			}
			out.reserve(a_value->items.size());
			for (const auto& item : a_value->items) {
				if (item.type == Json::Value::Type::kString) {
					out.push_back(item.text);
				}
			}
			return out;
		}

		std::vector<VfxSpec> ReadVfxArray(const Json::Value* a_value)
		{
			std::vector<VfxSpec> out;
			if (!a_value || a_value->type != Json::Value::Type::kArray) {
				return out;
			}
			for (const auto& item : a_value->items) {
				if (item.type != Json::Value::Type::kObject) {
					continue;
				}
				VfxSpec spec;
				spec.model = item.GetString("model");
				if (spec.model.empty()) {
					continue;
				}
				if (const auto* lifetime = item.Find("lifetime"); lifetime && lifetime->type == Json::Value::Type::kNumber) {
					spec.lifetime = static_cast<float>(lifetime->number);
					spec.hasLifetime = true;
				}
				spec.scale = static_cast<float>(item.GetNumber("scale", 1.0));
				spec.follow = item.GetBool("follow", false);
				// v0.4.52：从碎块 emit_points 里取几个点（0 = 旧行为）
				spec.points = item.GetInt("points", 0);
				if (spec.points < 0) {
					spec.points = 0;
				}
				out.push_back(std::move(spec));
			}
			return out;
		}

		// v0.4.52：读 emit_points 数组。
		//   "emit_points": [ { "p": [x, y, z], "w": 1.0, "s": 2.0 }, ... ]
		// 也兼容直接写成 [x, y, z] 的简写。坐标是碎块节点局部空间。
		std::vector<EmitPoint> ReadEmitPoints(const Json::Value* a_value)
		{
			std::vector<EmitPoint> out;
			if (!a_value || a_value->type != Json::Value::Type::kArray) {
				return out;
			}
			for (const auto& item : a_value->items) {
				const Json::Value* p = nullptr;
				float weight = 1.0f;
				float scale = 1.0f;
				if (item.type == Json::Value::Type::kArray) {
					p = std::addressof(item);
				} else if (item.type == Json::Value::Type::kObject) {
					p = item.Find("p");
					weight = static_cast<float>(item.GetNumber("w", 1.0));
					scale = static_cast<float>(item.GetNumber("s", 1.0));
				}
				if (!p || p->type != Json::Value::Type::kArray || p->items.size() < 3) {
					continue;
				}
				const auto& p0 = p->items[0];
				const auto& p1 = p->items[1];
				const auto& p2 = p->items[2];
				if (p0.type != Json::Value::Type::kNumber || p1.type != Json::Value::Type::kNumber ||
					p2.type != Json::Value::Type::kNumber) {
					continue;
				}
				EmitPoint point;
				point.position.x = static_cast<float>(p0.number);
				point.position.y = static_cast<float>(p1.number);
				point.position.z = static_cast<float>(p2.number);
				point.weight = weight;
				point.scale = scale;
				out.push_back(point);
			}
			return out;
		}

		// JSON 里每块碎块的 launch 既可以是数字，也可以是对象：
		//   "launch": 320
		//   "launch": { "speed": 320, "up": 0.2, "spread": 10, "spin": 40 }
		bool ReadLaunch(const Json::Value* a_value, FragmentInfo& a_info)
		{
			if (!a_value) {
				return false;
			}
			if (a_value->type == Json::Value::Type::kNumber) {
				a_info.launchSpeed = static_cast<float>(a_value->number);
				return true;
			}
			if (a_value->type != Json::Value::Type::kObject) {
				return false;
			}
			a_info.launchSpeed = static_cast<float>(a_value->GetNumber("speed", a_info.launchSpeed));
			a_info.launchUp = static_cast<float>(a_value->GetNumber("up", a_info.launchUp));
			a_info.launchSpread = static_cast<float>(a_value->GetNumber("spread", a_info.launchSpread));
			a_info.launchSpin = static_cast<float>(a_value->GetNumber("spin", a_info.launchSpin));
			return true;
		}

		std::optional<NifGraph> BuildGraph(std::string_view a_text, const std::string& a_nifPath)
		{
			auto root = Json::Parse(a_text);
			if (!root || root->type != Json::Value::Type::kObject) {
				logger::error("JSON 解析失败: {}", a_nifPath);
				return std::nullopt;
			}

			NifGraph graph;
			graph.nif = root->GetString("nif");

			const auto* sites = root->Find("sites");
			if (!sites || sites->type != Json::Value::Type::kArray) {
				logger::warn("JSON 里没有 sites 数组: {}", a_nifPath);
				return std::nullopt;
			}

			for (const auto& siteValue : sites->items) {
				if (siteValue.type != Json::Value::Type::kObject) {
					continue;
				}
				SiteGraph site;
				site.site = siteValue.GetString("site");
				site.maxHop = siteValue.GetInt("max_hop", 3);
				site.launchDefault = static_cast<float>(siteValue.GetNumber("launch_default", 0.0));

				const auto* fragments = siteValue.Find("fragments");
				if (!fragments || fragments->type != Json::Value::Type::kArray) {
					continue;
				}
				for (const auto& fragmentValue : fragments->items) {
					if (fragmentValue.type != Json::Value::Type::kObject) {
						continue;
					}
					FragmentInfo info;
					info.id = fragmentValue.GetString("id");
					if (info.id.empty()) {
						continue;
					}
					info.neighbors = ReadStringArray(fragmentValue.Find("neighbors"));
					info.supportedBy = ReadStringArray(fragmentValue.Find("supported_by"));
					info.supports = ReadStringArray(fragmentValue.Find("supports"));
					info.impactVfx = ReadVfxArray(fragmentValue.Find("impact_vfx"));
					info.attachVfx = ReadVfxArray(fragmentValue.Find("attach_vfx"));
					info.emitPoints = ReadEmitPoints(fragmentValue.Find("emit_points"));
					info.motionSystem = fragmentValue.GetInt("motion_system", 1);
					// v0.4.62：这块对外力的敏感度倍率（Blender「力的影响倍率」）。
					info.forceScale = static_cast<float>(fragmentValue.GetNumber("force", 1.0));
					// v0.4.94：可选 "blast_spin"（度/秒）；不写就用 INI 的 fBlastSpin。
					info.blastSpin = static_cast<float>(fragmentValue.GetNumber("blast_spin", -1.0));
					if (!(info.forceScale > 0.0f)) {
						info.forceScale = 0.0f;   // 0 = 完全不受外力（但仍可被直接命中打碎）
					}
					(void)ReadLaunch(fragmentValue.Find("launch"), info);
					site.fragments.push_back(std::move(info));
				}

				if (!site.fragments.empty()) {
					const auto withLaunch = std::count_if(site.fragments.begin(), site.fragments.end(), [](const FragmentInfo& a_info) {
						return a_info.launchSpeed > 0.0f;
					});
					logger::info("关系图 '{}': {} 块碎块，max_hop={}，{} 块配了弹射力度",
						site.site, site.fragments.size(), site.maxHop, withLaunch);
					graph.sites.push_back(std::move(site));
				}
			}

			if (graph.sites.empty()) {
				return std::nullopt;
			}
			return graph;
		}
	}

	const FragmentInfo* SiteGraph::Find(std::string_view a_id) const
	{
		for (const auto& fragment : fragments) {
			if (fragment.id == a_id) {
				return std::addressof(fragment);
			}
		}
		return nullptr;
	}

	const SiteGraph* NifGraph::FindSite(std::string_view a_site) const
	{
		for (const auto& site : sites) {
			if (site.site == a_site) {
				return std::addressof(site);
			}
		}
		return nullptr;
	}

	std::filesystem::path ResolveDataPath(const std::string& a_relative)
	{
		std::error_code ec;

		std::vector<std::filesystem::path> roots;
		roots.push_back(std::filesystem::current_path(ec));
		const auto exePath = std::filesystem::path{ std::wstring_view{ REL::Module::get().filePath() } };
		if (!exePath.empty()) {
			roots.push_back(exePath.parent_path());
		}

		for (const auto& root : roots) {
			if (root.empty()) {
				continue;
			}
			auto candidate = root / "Data" / a_relative;
			if (std::filesystem::exists(candidate, ec)) {
				return candidate;
			}
			candidate = root / a_relative;
			if (std::filesystem::exists(candidate, ec)) {
				return candidate;
			}
		}
		return {};
	}

	const NifGraph* LoadNifGraph(const std::string& a_nifPath)
	{
		static std::unordered_map<std::string, std::optional<NifGraph>> cache;

		const auto key = Normalize(a_nifPath);
		const auto cached = cache.find(key);
		if (cached != cache.end()) {
			return cached->second ? std::addressof(*cached->second) : nullptr;
		}

		// TESModel 里的路径有的带 "meshes\" 前缀、有的不带，两种都试
		std::vector<std::string> candidates{ a_nifPath };
		const auto lowered = Normalize(a_nifPath);
		if (lowered.rfind("meshes\\", 0) != 0) {
			candidates.push_back("meshes\\" + a_nifPath);
		}

		std::optional<NifGraph> graph;
		std::filesystem::path   found;

		for (const auto& candidate : candidates) {
			auto path = ResolveDataPath(candidate);
			if (path.empty()) {
				continue;
			}
			path.replace_extension(".json");

			std::error_code ec;
			if (!std::filesystem::exists(path, ec)) {
				continue;
			}

			std::ifstream file(path, std::ios::binary);
			if (!file.is_open()) {
				continue;
			}
			std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
			graph = BuildGraph(text, path.string());
			if (graph) {
				found = path;
				break;
			}
		}

		if (!graph) {
			logger::debug("找不到关系图（试过 '{}' 及其 meshes\\ 变体）", a_nifPath);
		} else {
			logger::info("已加载关系图: {}", found.string());
			// v0.4.52：把 emit_points 的统计打出来，方便确认"脚本导出的点被读到了"。
			for (const auto& site : graph->sites) {
				std::size_t withPoints = 0;
				std::size_t totalPoints = 0;
				for (const auto& fragment : site.fragments) {
					if (!fragment.emitPoints.empty()) {
						++withPoints;
						totalPoints += fragment.emitPoints.size();
					}
				}
				if (totalPoints > 0) {
					logger::info("  单元 '{}'：{} 块里有 {} 块带 emit_points（共 {} 个点；"
								 "VFX 规则没写 \"points\" 时每块用全部点，写了就限制成 N 个）",
						site.site, site.fragments.size(), withPoints, totalPoints);
				} else {
					logger::debug("  单元 '{}'：没有 emit_points（特效仍是单点生成）", site.site);
				}
			}
		}

		auto [it, inserted] = cache.emplace(key, std::move(graph));
		return it->second ? std::addressof(*it->second) : nullptr;
	}

	std::string GetReferenceModelPath(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return {};
		}
		auto* base = a_ref->GetBaseObject();
		if (!base) {
			return {};
		}
		const char* model = nullptr;
		if (auto* modelForm = base->As<RE::TESModel>()) {
			model = modelForm->GetModel();
		}
		return model ? std::string(model) : std::string{};
	}
}

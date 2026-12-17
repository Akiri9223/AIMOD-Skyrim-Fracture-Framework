// 独立测试：用 Blender 插件导出的真实 JSON 验证解析器。
// 编译：见 tools/build_json_test.ps1
#include "Json.h"

#include <cstdio>
#include <fstream>
#include <string>

static std::string ReadAll(const char* path)
{
	std::ifstream file(path, std::ios::binary);
	if (!file.is_open()) {
		return {};
	}
	return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

int main(int argc, char** argv)
{
	if (argc < 2) {
		std::printf("usage: json_test <file.json>\n");
		return 2;
	}

	const auto text = ReadAll(argv[1]);
	if (text.empty()) {
		std::printf("FAIL: cannot read %s\n", argv[1]);
		return 1;
	}

	auto root = FractureLab::Json::Parse(text);
	if (!root) {
		std::printf("FAIL: parse error\n");
		return 1;
	}

	std::printf("nif: %s\n", root->GetString("nif").c_str());

	const auto* sites = root->Find("sites");
	if (!sites || sites->type != FractureLab::Json::Value::Type::kArray) {
		std::printf("FAIL: no sites array\n");
		return 1;
	}

	int totalFragments = 0;
	int totalVfx = 0;
	for (const auto& site : sites->items) {
		const auto siteName = site.GetString("site");
		const int  maxHop = site.GetInt("max_hop", -1);
		const auto* fragments = site.Find("fragments");
		const size_t count = (fragments && fragments->type == FractureLab::Json::Value::Type::kArray)
		                         ? fragments->items.size()
		                         : 0;
		std::printf("site '%s' max_hop=%d fragments=%zu\n", siteName.c_str(), maxHop, count);
		totalFragments += static_cast<int>(count);

		if (!fragments) {
			continue;
		}
		for (const auto& fragment : fragments->items) {
			const auto id = fragment.GetString("id");
			const auto* neighbors = fragment.Find("neighbors");
			const auto* supported = fragment.Find("supported_by");
			const auto* impact = fragment.Find("impact_vfx");
			const auto* attach = fragment.Find("attach_vfx");
			const size_t nNeighbors = neighbors ? neighbors->items.size() : 0;
			const size_t nSupported = supported ? supported->items.size() : 0;
			const size_t nImpact = impact ? impact->items.size() : 0;
			const size_t nAttach = attach ? attach->items.size() : 0;
			totalVfx += static_cast<int>(nImpact + nAttach);

			if (nImpact || nAttach) {
				std::printf("  %s: neighbors=%zu supported_by=%zu impact=%zu attach=%zu\n",
					id.c_str(), nNeighbors, nSupported, nImpact, nAttach);
				for (const auto& entry : impact->items) {
					std::printf("    impact: %s (%.1fs, follow=%d)\n",
						entry.GetString("model").c_str(),
						entry.GetNumber("lifetime", 1.0),
						entry.GetBool("follow", false) ? 1 : 0);
				}
			}
		}
	}

	std::printf("total: %d fragments, %d vfx entries\n", totalFragments, totalVfx);
	return totalFragments > 0 ? 0 : 1;
}

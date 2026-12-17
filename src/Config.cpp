#include "Config.h"

namespace FractureLab
{
	namespace
	{
		std::string_view Trim(std::string_view a_text)
		{
			const auto notSpace = [](char a_ch) {
				return !std::isspace(static_cast<unsigned char>(a_ch));
			};
			while (!a_text.empty() && !notSpace(a_text.front())) {
				a_text.remove_prefix(1);
			}
			while (!a_text.empty() && !notSpace(a_text.back())) {
				a_text.remove_suffix(1);
			}
			return a_text;
		}

		std::string ToLower(std::string_view a_text)
		{
			std::string result(a_text);
			std::transform(result.begin(), result.end(), result.begin(), [](char a_ch) {
				return static_cast<char>(std::tolower(static_cast<unsigned char>(a_ch)));
			});
			return result;
		}

		bool ToBool(std::string_view a_value, bool a_default)
		{
			const auto lowered = ToLower(Trim(a_value));
			if (lowered == "1" || lowered == "true" || lowered == "yes" || lowered == "on") {
				return true;
			}
			if (lowered == "0" || lowered == "false" || lowered == "no" || lowered == "off") {
				return false;
			}
			return a_default;
		}

		float ToFloat(std::string_view a_value, float a_default)
		{
			try {
				return std::stof(std::string(Trim(a_value)));
			} catch (...) {
				return a_default;
			}
		}

		int ToInt(std::string_view a_value, int a_default)
		{
			try {
				return std::stoi(std::string(Trim(a_value)));
			} catch (...) {
				return a_default;
			}
		}

		std::string ToText(std::string_view a_value)
		{
			auto text = std::string(Trim(a_value));
			if (text.size() >= 2 && text.front() == '"' && text.back() == '"') {
				text = text.substr(1, text.size() - 2);
			}
			return text;
		}
	}

	Settings& Settings::Get()
	{
		static Settings instance;
		return instance;
	}

	std::filesystem::path Settings::ResolvePath() const
	{
		// 候选位置按优先级排列：MO2/Vortex 用虚拟文件系统时 Data 目录会映射到这里。
		//
		// v0.4.36：改名 FractureFramework。为了不让老安装（或照旧教程配的 INI）静默失效，
		// 新名字一个都找不到时会回退去找旧的 SkyrimNativeLab.ini；`Load()` 会把实际
		// 用到的路径打进日志，看到旧名字就说明是回退。
		static constexpr const char* kNewName = "FractureFramework.ini";
		static constexpr const char* kOldName = "SkyrimNativeLab.ini";

		std::vector<std::filesystem::path> bases;

		std::error_code  ec;
		const auto       exePath = std::filesystem::path{ std::wstring_view{ REL::Module::get().filePath() } };
		if (!exePath.empty()) {
			bases.push_back(exePath.parent_path() / "Data" / "SKSE" / "Plugins");
		}

		const auto cwd = std::filesystem::current_path(ec);
		if (!ec) {
			bases.push_back(cwd / "Data" / "SKSE" / "Plugins");
			bases.push_back(cwd / "SKSE" / "Plugins");
			bases.push_back(cwd);
		}

		for (const char* name : { kNewName, kOldName }) {
			for (const auto& base : bases) {
				const auto candidate = base / name;
				if (std::filesystem::exists(candidate, ec)) {
					return candidate;
				}
			}
		}
		return bases.empty() ? std::filesystem::path{ kNewName } : (bases.front() / kNewName);
	}

	void Settings::ParseLine(std::string_view a_section, std::string_view a_key, std::string_view a_value)
	{
		const auto key   = ToLower(a_key);
		const auto value = a_value;

		if (key == "intactsuffix") {
			if (auto text = ToText(value); !text.empty()) {
				intactSuffix = text;
			}
		} else if (key == "fracturesuffix") {
			if (auto text = ToText(value); !text.empty()) {
				fractureSuffix = text;
			}
		} else if (key == "blogscenegraph") {
			logSceneGraph = ToBool(value, logSceneGraph);
		} else if (key == "fresetdelayseconds") {
			resetDelaySeconds = std::max(0.0f, ToFloat(value, resetDelaySeconds));
		} else if (key == "bfractureonhit") {
			fractureOnHit = ToBool(value, fractureOnHit);
		} else if (key == "ballowvisualonlyfracture") {
			allowVisualOnlyFracture = ToBool(value, allowVisualOnlyFracture);
		} else if (key == "bverboselog") {
			verboseLog = ToBool(value, verboseLog);
		} else if (key == "fsweepintervalseconds") {
			sweepIntervalSeconds = std::max(0.0f, ToFloat(value, sweepIntervalSeconds));
		} else if (key == "fsweepradius") {
			sweepRadius = std::max(0.0f, ToFloat(value, sweepRadius));
		} else if (key == "bsetsyncflag") {
			setSyncFlag = ToBool(value, setSyncFlag);
		} else if (key == "bmanualsync") {
			manualSync = ToBool(value, manualSync);
		} else if (key == "bphysicsprobe") {
			physicsProbe = ToBool(value, physicsProbe);
		} else if (key == "bfreezeintact") {
			freezeIntact = ToBool(value, freezeIntact);
		} else if (key == "bforceintactonload") {
			forceIntactOnLoad = ToBool(value, forceIntactOnLoad);
		} else if (key == "blaunchenabled" || key == "benablelaunch") {
			// INI 里一直写的是 bEnableLaunch，解析器原来只认 blaunchenabled，
			// 导致这个总开关是死的（默认 true 才没暴露）。
			launchEnabled = ToBool(value, launchEnabled);
		} else if (key == "flaunchmultiplier") {
			launchMultiplier = std::max(0.0f, ToFloat(value, launchMultiplier));
		} else if (key == "flaunchdefaultspeed") {
			launchDefaultSpeed = std::max(0.0f, ToFloat(value, launchDefaultSpeed));
		} else if (key == "ilaunchdirectionmode") {
			launchDirectionMode = std::clamp(ToInt(value, launchDirectionMode), 0, 3);
		} else if (key == "fswingmaxageseconds") {
			swingMaxAgeSeconds = std::max(0.0f, ToFloat(value, swingMaxAgeSeconds));
		} else if (key == "fswingminspeed") {
			swingMinSpeed = std::max(0.0f, ToFloat(value, swingMinSpeed));
		} else if (key == "fchainlaunchfactor") {
			chainLaunchFactor = std::clamp(ToFloat(value, chainLaunchFactor), 0.0f, 4.0f);
		} else if (key == "fblastforcescale") {
			blastForceScale = std::max(0.0f, ToFloat(value, blastForceScale));
			} else if (key == "bchainlaunch") {
			chainLaunch = ToBool(value, chainLaunch);
		} else if (key == "bchainpopout") {
			chainPopOut = ToBool(value, chainPopOut);
		} else if (key == "fmaxforcescale") {
			maxForceScale = std::clamp(ToFloat(value, maxForceScale), 1.0f, 1000.0f);
		} else if (key == "fblastspin") {
			blastSpin = std::clamp(ToFloat(value, blastSpin), 0.0f, 5000.0f);
		} else if (key == "fblastbasespeed") {
			blastBaseSpeed = std::max(0.0f, ToFloat(value, blastBaseSpeed));
		} else if (key == "fblastradiusscale") {
			blastRadiusScale = std::clamp(ToFloat(value, blastRadiusScale), 0.0f, 8.0f);
		} else if (key == "bblastpushdebris") {
			blastPushDebris = ToBool(value, blastPushDebris);
		} else if (key == "fprojectileblastspeed") {
			projectileBlastSpeed = std::max(0.0f, ToFloat(value, projectileBlastSpeed));
		} else if (key == "fprojectileblastradiusscale") {
			projectileBlastRadiusScale = std::clamp(ToFloat(value, projectileBlastRadiusScale), 0.1f, 8.0f);
		} else if (key == "fprojectileblastminradius") {
			projectileBlastMinRadius = std::max(0.0f, ToFloat(value, projectileBlastMinRadius));
		} else if (key == "blaunchpopout") {
			launchPopOut = ToBool(value, launchPopOut);
		} else if (key == "flaunchpopoutdistance") {
			launchPopOutDistance = std::clamp(ToFloat(value, launchPopOutDistance), 0.0f, 2000.0f);   // v0.4.99: 上限 64 -> 2000（原来 700 会被砍成 64）
		} else if (key == "irescankey") {
			rescanKey = std::clamp(ToInt(value, rescanKey), 0, 255);
		} else if (key == "fmaxlaunchspin") {
			maxLaunchSpin = std::clamp(ToFloat(value, maxLaunchSpin), 0.0f, 5000.0f);
		} else if (key == "boverridelaunchspeed") {
			overrideLaunchSpeed = ToBool(value, overrideLaunchSpeed);
		} else if (key == "flaunchnormalbias") {
			launchNormalBias = std::clamp(ToFloat(value, launchNormalBias), 0.0f, 1.0f);
		} else if (key == "fswingwindowseconds") {
			swingWindowSeconds = std::max(0.0f, ToFloat(value, swingWindowSeconds));
		} else if (key == "freleaseradius") {
			releaseRadius = std::max(0.0f, ToFloat(value, releaseRadius));
		} else if (key == "benablevfx") {
			enableVfx = ToBool(value, enableVfx);
		} else if (key == "bvfxusetempeffect") {
			vfxUseTempEffect = ToBool(value, vfxUseTempEffect);
		} else if (key == "fvfxspawnmargin") {
			vfxSpawnMargin = std::clamp(ToFloat(value, vfxSpawnMargin), 0.0f, 512.0f);
		} else if (key == "bvfxspawnatcenter") {
			vfxSpawnAtCenter = ToBool(value, vfxSpawnAtCenter);
		} else if (key == "fvfxfadeseconds") {
			// 注意：fVfxFadeSeconds 小写后是 fvfxfadeseconds（v0.4.14 曾误写成 fvxffadeseconds，
			// 导致 INI 里这一项被当成未知键、淡出一直用默认值）。
			vfxFadeSeconds = std::clamp(ToFloat(value, vfxFadeSeconds), 0.0f, 5.0f);
		} else if (key == "bvfxtickfade") {
			vfxTickFade = ToBool(value, vfxTickFade);
		} else if (key == "bvfxnaturaldrain") {
			vfxNaturalDrain = ToBool(value, vfxNaturalDrain);
		} else if (key == "fvfxdrainmaxseconds") {
			vfxDrainMaxSeconds = std::clamp(ToFloat(value, vfxDrainMaxSeconds), 0.0f, 60.0f);
		} else if (key == "bvfxselftest") {
			vfxSelfTest = ToBool(value, vfxSelfTest);
		} else if (key == "isupportmode") {
			supportMode = std::clamp(ToInt(value, supportMode), 0, 1);
		} else if (key == "fstuckpieceoverridedistance") {
			// v0.4.35：闸门的"按打墙处理"距离（游戏单位）。0 = 只认包围球内部。
			// 上限给到 4096（≈58m）足够整栋建筑；再大就没有意义了。
			stuckPieceOverrideDistance = std::clamp(ToFloat(value, stuckPieceOverrideDistance), 0.0f, 4096.0f);
		} else {
			logger::debug("Config: 忽略未知键 [{}] {}", a_section, key);
		}
	}

	void Settings::Load()
	{
		const auto path = ResolvePath();
		std::ifstream file(path);
		if (!file.is_open()) {
			logger::warn("Config: 找不到 {}，使用默认设置", path.string());
			return;
		}

		std::string section;
		std::string line;
		while (std::getline(file, line)) {
			std::string_view view{ Trim(line) };
			if (view.empty() || view.front() == ';' || view.front() == '#') {
				continue;
			}
			if (view.front() == '[' && view.back() == ']') {
				section = std::string(Trim(view.substr(1, view.size() - 2)));
				continue;
			}
			const auto equals = view.find('=');
			if (equals == std::string_view::npos) {
				continue;
			}
			ParseLine(section, view.substr(0, equals), view.substr(equals + 1));
		}

		logger::info("Config: 已读取 {} (intact='{}' fracture='{}' reset={}s)",
			path.string(), intactSuffix, fractureSuffix, resetDelaySeconds);
		// v0.4.66：把"外力冲击"这几个键的实际生效值打出来。
		// 用户反馈"INI 里根本没有 fBlastBaseSpeed" —— 有了这行，就能直接确认
		// 插件到底读到了哪个文件、拿到了什么值，不用再靠猜。
		logger::info("Config: 外力冲击 fBlastBaseSpeed={:.0f} fBlastForceScale={:.1f} fBlastRadiusScale={:.2f} bBlastPushDebris={}；"
					 "弹射 fLaunchMultiplier={:.2f} fLaunchDefaultSpeed={:.0f} bOverrideLaunchSpeed={} fMaxLaunchSpin={:.0f} iRescanKey={} bLaunchPopOut={} fLaunchPopOutDistance={:.1f} fBlastSpin={:.0f} fMaxForceScale={:.0f} bChainLaunch={} bChainPopOut={}",
			blastBaseSpeed, blastForceScale, blastRadiusScale, blastPushDebris ? 1 : 0,
			launchMultiplier, launchDefaultSpeed, overrideLaunchSpeed ? 1 : 0, maxLaunchSpin, rescanKey,
			launchPopOut ? 1 : 0, launchPopOutDistance, blastSpin, maxForceScale,
			chainLaunch ? 1 : 0, chainPopOut ? 1 : 0);
		// v0.4.85：这个开关一开，JSON 里每块的 launch.speed 就完全失效 ——
		// 用户"JSON 速度设得很高但游戏里看不到"就是它造成的（配合 70 的默认速度）。
		// 打开时必须显式警告，不能再静默。
		if (overrideLaunchSpeed) {
			logger::warn("Config: bOverrideLaunchSpeed=1 —— **JSON 里每块的 launch.speed 会被忽略**，"
						 "全部改用 fLaunchDefaultSpeed={:.0f}（当前等效 {:.1f} Havok 单位/秒）。"
						 "想用 JSON 的力度请改成 0。", launchDefaultSpeed, launchDefaultSpeed / 70.0f);
		}
		if (const auto name = path.filename().string(); name != "FractureFramework.ini") {
			logger::warn("Config: 用的是旧文件名 '{}'（v0.4.36 起改名为 FractureFramework.ini）；建议重命名，否则下次可能读到两份不同的配置",
				name);
		}
	}
}

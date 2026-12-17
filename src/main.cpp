#include "Config.h"
#include "Events.h"
#include "FractureSystem.h"
#include "PCH.h"

namespace
{
	// v0.4.61：主线程每帧心跳 —— 挂 PlayerCharacter::Update（vtable 0xAD）。
	// 只做"节流后的 Tick"，不排任务、不起线程，所以不会有 v0.4.58 那种跨线程改场景图的问题。
	struct PlayerUpdateHook
	{
		static void thunk(RE::PlayerCharacter* a_this, float a_delta)
		{
			func(a_this, a_delta);
			FractureLab::FractureSystem::GetSingleton().Tick();
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	void InstallPlayerUpdateHook()
	{
		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_PlayerCharacter[0] };
		PlayerUpdateHook::func = vtbl.write_vfunc(0xAD, PlayerUpdateHook::thunk);
		logger::info("主线程心跳：已挂 PlayerCharacter::Update（每帧 Tick，100ms 节流）");
	}

	void SetupLog()
	{
		auto path = SKSE::log::log_directory();
		if (!path) {
			return;
		}

		*path /= "FractureFramework.log";

		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
		auto log = std::make_shared<spdlog::logger>("global log"s, std::move(sink));
		// 先开到 debug，实际级别由配置里的 bVerboseLog 通过 spdlog::set_level 控制。
		log->set_level(spdlog::level::debug);
		log->flush_on(spdlog::level::info);

		spdlog::set_default_logger(std::move(log));
		spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v"s);
	}

	// v0.4.31（存档安全）：读档 / 新游戏之前，把本会话的所有运行时状态丢掉。
	// 这是一个纯内存操作（清 map / 清 vector / 摘特效），不写存档、不碰 Papyrus，
	// 也不阻止保存；目的只是不让旧世界的 NiAVObject / bhkRigidBody 指针活到新世界。
	void MessageHandler(SKSE::MessagingInterface::Message* a_msg)
	{
		if (!a_msg) {
			return;
		}
		switch (a_msg->type) {
		case SKSE::MessagingInterface::kPreLoadGame:
			// 读档前：丢掉整个会话的运行时状态（旧世界的 3D / 刚体指针不能留到新世界）。
			FractureLab::FractureSystem::GetSingleton().ResetAllState("读档前");
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			// v0.4.33：读档/新游戏之后，强制所有可破坏单元回到"没被攻击过的完整模型"。
			// v0.4.59：改成 OnLoadFinished：解除挂起 + **立刻全量扫描**（主线程同步）
			// + 强制恢复。这样"恢复成完整模型"发生在读档那一刻，而不是你第一次打它的时候
			// （否则会看到"碎块先变完整模型、再掉下来"的闪变）。
			FractureLab::FractureSystem::GetSingleton().OnLoadFinished(
				a_msg->type == SKSE::MessagingInterface::kNewGame ? "新游戏后" : "读档后");
			break;
		default:
			break;
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	SetupLog();

	const auto gameVersion = REL::Module::get().version();
	logger::info("==== FractureFramework 0.5.0 ====");
	logger::info("游戏版本 {}.{}.{}", gameVersion.major(), gameVersion.minor(), gameVersion.patch());

	FractureLab::Settings::Get().Load();

	if (FractureLab::Settings::Get().verboseLog) {
		spdlog::set_level(spdlog::level::debug);
		logger::info("已开启详细日志（debug）");
	}

	FractureLab::RegisterEventSinks();

	// v0.4.61：主线程每帧心跳。
	// 之前用 PositionPlayerEvent 当 tick，实测**不是每帧**（只在玩家位置更新/换 cell 时发），
	// 结果是"对着墙喊龙吼没反应，按 T 等待之后碎块才掉下来"（菜单关闭的输入事件才驱动了 Pump）。
	// 现在直接挂 PlayerCharacter::Update（vtable 0xAD，主线程每帧调用），
	// 里面只做 100ms 节流后的 Tick → 不排任务、不起线程（v0.4.58 的崩溃就是后台线程投递引起的）。
	InstallPlayerUpdateHook();

	// v0.4.63：爆炸钩子（火球/冰风暴/火墙这类"在墙边炸也能震碎"的入口）。
	FractureLab::InstallExplosionHook();

	// v0.4.70：投射物钩子（冰矛方向 / 冰风暴这类移动 AOE）。
	FractureLab::InstallProjectileHook();
	// v0.4.80：投射物撞击钩子（精确判块 / 真实接触点）。
	FractureLab::InstallProjectileImpactHook();

	// v0.4.46：兄弟节点清扫的定时投递（v0.4.47 起 500ms 一次主线程任务）。
	// 之前的清扫挂在 Pump 上，玩家站着不动/没输入时不会跑，表现就是
	// "我得先看到 otherparts，它才会被修"。
	FractureLab::FractureSystem::GetSingleton().StartSweepThread();

	// 读档/新游戏前清空运行时状态（见 MessageHandler 的注释）。
	if (auto* messaging = SKSE::GetMessagingInterface()) {
		if (messaging->RegisterListener(MessageHandler)) {
			logger::info("已注册 SKSE 消息监听：读档前 / 新游戏时清空运行时状态");
		} else {
			logger::warn("SKSE 消息监听注册失败：读档前不会清空运行时状态（旧世界的 3D 指针可能残留）");
		}
	} else {
		logger::warn("拿不到 SKSE MessagingInterface：读档前不会清空运行时状态");
	}

	logger::info("初始化完成：等待带 _i/_f 节点的模型载入");
	return true;
}

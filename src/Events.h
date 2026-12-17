#pragma once

#include "PCH.h"

namespace FractureLab
{
	// 命中事件：近战 / 箭矢 / 法术命中目标引用时触发。
	class HitEventSink final : public RE::BSTEventSink<RE::TESHitEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent* a_event, RE::BSTEventSource<RE::TESHitEvent>* a_source) override;
	};

	// v0.4.63：**爆炸钩子**。
	// 原来靠 TESCellAttachDetach 里"base 是 Explosion 的引用"来发现爆炸，实测根本不触发
	// （日志里一条"爆炸"都没有），所以"火球在墙边炸"永远没反应。
	// 改成挂 Explosion::Initialize（vtable 0xA2）：引擎每生成一个爆炸都会调它，
	// 这是唯一能稳定拿到"爆心 + force + radius"的地方。
	void InstallExplosionHook();

	// v0.4.70：**投射物钩子**（`Projectile::UpdateImpl`，vtable 0xAB）。
	// 目的：① 记录飞行速度 → 命中事件能给出真实方向（冰矛问题）；
	//       ② 有范围的投射物（冰风暴这类移动 AOE）→ 每帧算出范围并主动触发破坏。
	void InstallProjectileHook();

	// v0.4.80（方案 B）：**投射物撞击钩子**（`Projectile::AddImpact`，vtable 0xBD）。
	// 这是唯一能在"命中那一刻"拿到真实接触点 + 被撞刚体的地方；
	// 读 `runtime.impacts` 在命中事件时已经空了（实测 13/13 全空）。
	void InstallProjectileImpactHook();

	// v0.4.60：**主线程每帧 tick**。
	// v0.4.58 删掉后台线程后，所有"到点才做"的事（龙吼冲击波到点、错峰释放、
	// 周期清扫）都只能等输入事件，于是"对着墙喊不卸之力没反应"。
	// PlayerCharacter 自己就是 BSTEventSource<PositionPlayerEvent>，玩家位置更新时
	// 每帧会发这个事件（主线程），拿它当 tick 是最安全的：不排任务、不起线程。
	class PlayerTickEventSink final : public RE::BSTEventSink<RE::PositionPlayerEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::PositionPlayerEvent* a_event, RE::BSTEventSource<RE::PositionPlayerEvent>* a_source) override;
	};

	// 引用加载/卸载（3D 创建与销毁）。
	class ObjectLoadedEventSink final : public RE::BSTEventSink<RE::TESObjectLoadedEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::TESObjectLoadedEvent* a_event, RE::BSTEventSource<RE::TESObjectLoadedEvent>* a_source) override;
	};

	// SKSE 的 NiNode 更新事件：3D 刚挂到引用上时会给一次通知。
	class NiNodeUpdateEventSink final : public RE::BSTEventSink<SKSE::NiNodeUpdateEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const SKSE::NiNodeUpdateEvent* a_event, RE::BSTEventSource<SKSE::NiNodeUpdateEvent>* a_source) override;
	};

	// 引用的 3D 挂上/摘下 Cell（Papyrus 的 OnCellAttach 底层事件）。
	class CellAttachEventSink final : public RE::BSTEventSink<RE::TESCellAttachDetachEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::TESCellAttachDetachEvent* a_event, RE::BSTEventSource<RE::TESCellAttachDetachEvent>* a_source) override;
	};

	// 施法事件：读法术自己的"力"（效果里的爆炸 / 投射物 force）。
	// 有力的瞬时法术（龙吼冲击波这类）直接在这里触发破坏；
	// 有力的投射物法术在这里记下"施法瞬间的瞄准方向"，命中时用它定位，
	// 这样就不受命中瞬间准星朝向的影响。无力的法术（火舌/霜噬/闪电）直接忽略。
	class SpellCastEventSink final : public RE::BSTEventSink<RE::TESSpellCastEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::TESSpellCastEvent* a_event, RE::BSTEventSource<RE::TESSpellCastEvent>* a_source) override;
	};

	// 输入事件只当"心跳"用来驱动清理/补扫，不改变任何输入行为。
	class InputEventSink final : public RE::BSTEventSink<RE::InputEvent*>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>* a_source) override;
	};

	// 注册主要监听器，只在插件加载时调用一次。
	void RegisterEventSinks();

	// 输入设备管理器要等游戏初始化后才存在，所以延迟注册（幂等，可以反复调用）。
	void EnsureInputSink();
}

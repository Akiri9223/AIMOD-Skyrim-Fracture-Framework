#pragma once

#include "Config.h"
#include "FractureGraph.h"
#include "PCH.h"

namespace FractureLab
{
	// 生成一条 JSON 里配置的特效。
	//
	// 实现路线（见 Vfx.cpp）：
	//   1. 如果 Data 里恰好有模型路径相同的 BGSArtObject（ARTO），用引擎原生的
	//      TESObjectREFR::ApplyArtObject 生成引用特效（follow 时挂到 a_target）。
	//   2. 否则用引擎的 BSTempEffectParticle::Spawn 生成"临时粒子特效"
	//      （引擎自己加载模型、克隆粒子系统、推进动画、按 lifetime 回收）。
	//   3. 上面两条都失败时才退回手挂：BSModelDB::Demand 把 NIF 读进来，
	//      follow=true 挂到碎块节点，follow=false 挂到 cell 的 3D 根节点。
	//
	// a_worldPos 是特效在世界空间里的期望位置；a_target 只在 follow=true 时使用。
	// v0.4.52：a_scaleMul 是额外的缩放系数（来自 emit_points 的 "s"，碎块上的大面给大特效）。
	// v0.4.54：a_forceManual = true 时**跳过 ARTO 路径**（ARTO 会忽略 a_worldPos、直接挂到
	//           target 节点上，用在 emit_points 上会让特效跑到碎块原点而不是那个点）。
	void SpawnVfx(RE::TESObjectREFR* a_ref, const VfxSpec& a_spec, RE::NiAVObject* a_target, const RE::NiPoint3& a_worldPos,
		float a_scaleMul = 1.0f, bool a_forceManual = false);

	// 回收已经收尾完成的 NIF 特效。
	// 由 FractureSystem::Pump 每帧（节流前）调用；**这里不做淡出/停发射**。
	//
	// 收尾语义（v0.4.20）：到寿命只是"停止发射"，不是"删除"。剩下的粒子由引擎每帧
	// 推进、按自己的 lifespan 自然死亡（挂在节点控制器链末尾的 FadeTickController 每帧
	// 检查粒子数），全部死完才置 readyRemove 让这里 DetachChild。网格类特效在停发后
	// 用 fVfxFadeSeconds 的 alpha 淡出收尾。
	//
	// 注意：这里**不再**手工推进 NiControllerManager / NiParticleSystem。
	// 特效挂在场景图里，引擎每帧的 UpdateDownwardPass 会用"游戏自己的时间"推进它们；
	// 插件再手工 Update 一次会用另一套时间基把序列拽乱（实测：爆炸序列一出来就是最后一帧，
	// 看起来只有一片黄光）。
	void UpdateVfx();

	// v0.4.31（存档安全）：读档前 / 新游戏时把所有活动特效直接清掉。
	// 特效节点挂在引用 3D 或碎块节点上，而 g_active 用 NiPointer 持有它们 ——
	// 读档会把整个世界拆掉，不清的话这些 NiPointer 会把"已死"的 3D 子树连同
	// 里面的 Havok 刚体一起留在内存里，并在下一次 UpdateVfx 里对它们做 DetachChild。
	// 只在主线程的 SKSE 消息回调里调用（读档前 / 新游戏）；不做淡出，直接摘。
	void ClearAll(const char* a_reason);

	// 诊断用：在三个不同位置/参数各生成一次，用来判断哪种调用方式真的能在画面里看见。
	void RunVfxSelfTest(RE::TESObjectREFR* a_ref, const char* a_model, const RE::NiPoint3& a_base, RE::NiAVObject* a_target);

	// attach 特效的生成点：从碎块包围球中心沿 a_outward 挪到"球面 + 余量"之外。
	//
	// 背景（2026-11-21 实测）：attach_vfx 原来生成在 node->worldBound.center，
	// 也就是碎块正中心，整块特效被石头自己挡住 → 屏幕上什么都没有。
	// 现在按碎块半径把它推到朝向观察者/命中点的那一侧。
	[[nodiscard]] RE::NiPoint3 AttachSpawnPoint(RE::NiAVObject* a_piece, const RE::NiPoint3& a_outward, float a_margin);
}

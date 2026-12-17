#include "Events.h"
#include "FractureSystem.h"

namespace FractureLab
{
	namespace
	{
		HitEventSink          g_hitSink;
		ObjectLoadedEventSink g_objectLoadedSink;
		NiNodeUpdateEventSink g_niNodeUpdateSink;
		CellAttachEventSink   g_cellAttachSink;
		SpellCastEventSink    g_spellCastSink;
		InputEventSink        g_inputSink;
		PlayerTickEventSink   g_playerTickSink;

		bool g_inputSinkRegistered = false;
		bool g_playerTickRegistered = false;

		void Pump()
		{
			FractureSystem::GetSingleton().Pump();
		}

		// 读游戏自己的"力"：一个法术有多大的冲击力。
		// 三处来源取最大值：
		//   1) 效果上的爆炸（BGSExplosion::data.force）—— 火球、火墙、龙吼冲击波
		//   2) 效果挂的投射物自带的 force —— 冰锥、闪电链
		//   3) 那个投射物挂的爆炸 force
		// a_hasProjectile 输出"这个法术是不是靠飞出去的东西命中"。
		float SpellForceOf(RE::SpellItem* a_spell, bool& a_hasProjectile, bool& a_isConcentration)
		{
			a_hasProjectile = false;
			a_isConcentration = false;
			if (!a_spell) {
				return 0.0f;
			}

			float force = 0.0f;
			for (auto* effect : a_spell->effects) {
				auto* setting = (effect && effect->baseEffect) ? effect->baseEffect : nullptr;
				if (!setting) {
					continue;
				}

				// "持续法术"用施法方式判断，而不是投射物类型：
				// 火舌/霜噬/闪电是 kConcentration（按住不放），
				// 龙吼那种锥形冲击波虽然也是 cone 投射物，但它是 kFireAndForget（一次性）。
				if (setting->data.castingType == RE::MagicSystem::CastingType::kConcentration) {
					a_isConcentration = true;
				}

				if (setting->data.explosion) {
					force = std::max(force, setting->data.explosion->data.force);
				}
				if (auto* projectile = setting->data.projectileBase) {
					a_hasProjectile = true;
					force = std::max(force, projectile->data.force);
					if (projectile->data.explosionType) {
						force = std::max(force, projectile->data.explosionType->data.force);
					}
				}
			}
			return force;
		}
	}

	RE::BSEventNotifyControl HitEventSink::ProcessEvent(const RE::TESHitEvent* a_event, RE::BSTEventSource<RE::TESHitEvent>*)
	{
		if (!a_event || !Settings::Get().fractureOnHit) {
			return RE::BSEventNotifyControl::kContinue;
		}

		auto* target = a_event->target.get();
		if (!target) {
			return RE::BSEventNotifyControl::kContinue;
		}

		// 弓箭/法术这些投射物命中时，投射物最后的位置就是真实命中点。
		// 注意：a_event->projectile 是"表单 ID"而不是引用，日志里 0x10fbed 这种
		// 用 LookupByID<TESObjectREFR> 拿不到（会静默失败），所以下面按表单解析。
		RE::NiPoint3 hitPoint{};
		bool         hasHitPoint = false;
		if (a_event->projectile != 0) {
			if (auto* projectileRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_event->projectile)) {
				try {
					hitPoint = projectileRef->GetPosition();
					hasHitPoint = true;
				} catch (...) {
				}
			}
		}

		// 读游戏自己的"力"。
		//   source   = 武器或法术（表单）
		//   projectile = 投射物（表单）
		auto* sourceForm = a_event->source != 0 ? RE::TESForm::LookupByID(a_event->source) : nullptr;
		auto* projectileForm = a_event->projectile != 0 ? RE::TESForm::LookupByID(a_event->projectile) : nullptr;

		float projectileForce = 0.0f;
		float projectileExplosionForce = 0.0f;
		bool  isSprayProjectile = false;
		if (auto* projectile = projectileForm ? projectileForm->As<RE::BGSProjectile>() : nullptr) {
			projectileForce = projectile->data.force;
			projectileExplosionForce = projectile->data.explosionType ? projectile->data.explosionType->data.force : 0.0f;
			isSprayProjectile = projectile->IsFlamethrower() || projectile->IsCone() || projectile->IsBeam();
		}

		bool        spellHasProjectile = false;
		bool        spellIsConcentration = false;
		const float spellForce = sourceForm ? SpellForceOf(sourceForm->As<RE::SpellItem>(), spellHasProjectile, spellIsConcentration) : 0.0f;

		// 爆炸本身也能当"来源"：火球炸开后，爆炸会对命中的引用再发一条 TESHit。
		float explosionForce = 0.0f;
		if (auto* explosion = sourceForm ? sourceForm->As<RE::BGSExplosion>() : nullptr) {
			explosionForce = explosion->data.force;
			if (auto* cause = a_event->cause.get()) {
				auto* causeBase = cause->GetBaseObject();
				if (causeBase && causeBase->GetFormType() == RE::FormType::Explosion) {
					hitPoint = cause->GetPosition();
					hasHitPoint = true;
				}
			}
		}

		const bool isSpray = spellIsConcentration;
		const bool hasForce = projectileForce > 0.0f || projectileExplosionForce > 0.0f || spellForce > 0.0f || explosionForce > 0.0f;

		// 物理来源（武器/盾牌/箭矢）照旧，不受"力"的限制；
		// 其余非空来源（法术、附魔、卷轴、爆炸……）必须是"有力"的才允许触发。
		const auto sourceType = sourceForm ? sourceForm->GetFormType() : RE::FormType::None;
		const bool sourceIsPhysical = sourceType == RE::FormType::Weapon || sourceType == RE::FormType::Armor || sourceType == RE::FormType::Ammo;
		const bool sourceIsMagic = sourceForm && !sourceIsPhysical;

		if (sourceIsMagic || isSpray || hasForce) {
			const char* sourceName = (sourceForm && sourceForm->GetName()) ? sourceForm->GetName() : "?";
			const char* projectileName = (projectileForm && projectileForm->GetName()) ? projectileForm->GetName() : "无";
			logger::debug("  来源 '{}' [{:08X}] 类型={} / 投射物 '{}': 持续施法={} 投射物力={:.1f} 投射物爆炸={:.1f} 法术力={:.1f} 爆炸力={:.1f}",
				sourceName, sourceForm ? sourceForm->GetFormID() : 0, static_cast<int>(sourceType), projectileName,
				isSpray, projectileForce, projectileExplosionForce, spellForce, explosionForce);
		}

		// 1) 持续喷射类法术（火舌/霜噬/闪电）永远不触发破坏。
		if (isSpray) {
			logger::debug("  持续喷射类法术（火舌/霜噬/闪电），不触发破坏");
			return RE::BSEventNotifyControl::kContinue;
		}
		// 2) 其余非法术-物理来源必须真的带冲击力。
		if (sourceIsMagic && !hasForce) {
			logger::debug("  来源没有冲击力，不触发破坏");
			return RE::BSEventNotifyControl::kContinue;
		}

		const char* rawName = target->GetName();
		const std::string targetName = rawName ? rawName : "?";

		// 攻击者：玩家、NPC、队友都从 cause 里拿。以前整条链路只看玩家准星，
		// 所以 NPC 打墙时"打在哪一块"是空的——现在把它交给 Break 去算接触点。
		auto* attacker = a_event->cause.get();
		std::string attackerName = "<无>";
		if (attacker) {
			const char* rawAttackerName = attacker->GetName();
			attackerName = fmt::format("{} [{:08X}]", (rawAttackerName && *rawAttackerName) ? rawAttackerName : "?",
				attacker->GetFormID());
		}

		logger::debug("命中事件: 目标='{}' 攻击者='{}' 武器={:#x} 投射物={:#x}{}",
			targetName, attackerName, a_event->source, a_event->projectile,
			hasHitPoint ? " 有命中点" : "");

			// v0.4.72：投射物命中判定**不能只看 `a_event->projectile`**。
		// 实测冰矛命中时它是 0（日志：`武器=0x439c0 投射物=0x0`），于是整条"投射物冲击"路径被跳过，
		// 碎块退回普通弹射（不吃 force、飞不远）。现在的判定：有命中点，且满足任一：
		//   ① 事件带 projectile FormID；
		//   ② 来源表单是"法术类"（Spell / Enchantment / Scroll / LeveledSpell / Potion）；
		//   ③ 附近能找到我们跟踪过的活投射物。
		const auto sourceTypeForProjectile = sourceForm ? sourceForm->GetFormType() : RE::FormType::None;
		const bool sourceIsProjectileSpell =
			sourceTypeForProjectile == RE::FormType::Spell ||
			sourceTypeForProjectile == RE::FormType::Enchantment ||
			sourceTypeForProjectile == RE::FormType::Scroll ||
			sourceTypeForProjectile == RE::FormType::LeveledSpell;

		bool looksLikeProjectile = (a_event->projectile != 0) || sourceIsProjectileSpell;
		if (!looksLikeProjectile && hasHitPoint) {
			RE::NiPoint3 probe{};
			looksLikeProjectile = FractureSystem::GetSingleton().ProjectileDirectionNear(hitPoint, 256.0f, probe);
		}

		// v0.4.80：优先用 AddImpact 钩子记下的"真实接触点 + 被撞刚体"。
		RE::NiPoint3     impactPoint{};
		RE::hkpRigidBody* impactBody = nullptr;
		const bool haveImpact = FractureSystem::GetSingleton().RecentProjectileImpact(a_event->projectile, impactPoint, impactBody);
		if (haveImpact) {
			logger::debug("  用 AddImpact 记录：接触点=({:.0f},{:.0f},{:.0f}) 刚体={}",
				impactPoint.x, impactPoint.y, impactPoint.z, impactBody ? "有" : "无");
		}

		if (looksLikeProjectile) {
			RE::NiPoint3 point = haveImpact ? impactPoint : (hasHitPoint ? hitPoint : target->GetPosition());
			RE::NiPoint3 dir{};
			bool         haveDir = false;

			// ① v0.4.76：**按基对象 FormID 精确匹配**这次命中的投射物（命中事件给的就是它）。
			// 之前按"离目标最近的活投射物"找，附近还有别的法术在飞时会拿错人 →
			// 表现就是"瞄准这一块，判定打到另一块"。
			RE::NiPoint3                 projPos{};
			const RE::NiCollisionObject* unusedImpact = nullptr;
			if (FractureSystem::GetSingleton().ProjectileForHit(a_event->projectile, dir, projPos, unusedImpact)) {
				haveDir = true;
				point = projPos;   // 命中点用那个投射物的最后位置（比目标根节点精确得多）
				logger::debug("  投射物精确匹配：基对象={:08X} 位置=({:.0f},{:.0f},{:.0f}) 方向=({:.2f},{:.2f},{:.2f}) 命中碰撞体={}",
					a_event->projectile, projPos.x, projPos.y, projPos.z, dir.x, dir.y, dir.z,
					unusedImpact ? "有" : "无");
			}

			// ② 退路：命中点/目标 − 施法者位置。
			if (!haveDir && attacker) {
				const auto from = attacker->GetPosition();
				RE::NiPoint3 v{ point.x - from.x, point.y - from.y, point.z - from.z };
				const float  len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
				if (len > 8.0f) {
					dir = RE::NiPoint3{ v.x / len, v.y / len, v.z / len };
					haveDir = true;
				}
			}

			logger::debug("投射物命中：有命中点={} 有方向={} 用点=({:.0f},{:.0f},{:.0f})",
				hasHitPoint, haveDir, point.x, point.y, point.z);

			// v0.4.83：**完全按 3.1 稳定版** —— 只调一次 Break，然后返回。
			// 之前 `Break` 返回 false 后我还会调 `BreakProjectileHit` 兜底，
			// 而那个函数会"优先挑墙上最近的一块"并释放它 ——
			// 于是"打地上的碎块，墙上另一块莫名其妙变动态"（用户报的 bug）。
			// 3.1 里没有任何兜底：Break 拒绝就什么都不做。
			(void)FractureSystem::GetSingleton().Break(target, "投射物冲击",
				hasHitPoint ? &hitPoint : nullptr, attacker, nullptr, haveDir ? &dir : nullptr);
			Pump();
			return RE::BSEventNotifyControl::kContinue;
		}

		FractureSystem::GetSingleton().Break(target, "攻击", hasHitPoint ? &hitPoint : nullptr, attacker);
		Pump();
		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl ObjectLoadedEventSink::ProcessEvent(const RE::TESObjectLoadedEvent* a_event, RE::BSTEventSource<RE::TESObjectLoadedEvent>*)
	{
		if (!a_event) {
			return RE::BSEventNotifyControl::kContinue;
		}

		EnsureInputSink();

		if (a_event->loaded) {
			if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_event->formID)) {
				auto* base = ref->GetBaseObject();
				if (base && base->GetFormType() == RE::FormType::Explosion) {
					// 运行时生成的爆炸引用（火球、冰风暴、龙吼冲击波……）：
					// 冲击点就是爆点，和准星、TESHit 都无关。
					FractureSystem::GetSingleton().OnExplosionRef(ref);
				} else {
					FractureSystem::GetSingleton().OnReferenceLoaded(ref, "TESObjectLoaded");
				}
			}
		} else {
			FractureSystem::GetSingleton().OnReferenceUnloaded(a_event->formID);
		}

		Pump();
		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl NiNodeUpdateEventSink::ProcessEvent(const SKSE::NiNodeUpdateEvent* a_event, RE::BSTEventSource<SKSE::NiNodeUpdateEvent>*)
	{
		if (!a_event || !a_event->reference) {
			return RE::BSEventNotifyControl::kContinue;
		}
		FractureSystem::GetSingleton().OnReferenceLoaded(a_event->reference, "NiNodeUpdate");
		Pump();
		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl CellAttachEventSink::ProcessEvent(const RE::TESCellAttachDetachEvent* a_event, RE::BSTEventSource<RE::TESCellAttachDetachEvent>*)
	{
		if (!a_event || !a_event->reference) {
			return RE::BSEventNotifyControl::kContinue;
		}

		EnsureInputSink();

		auto* ref = a_event->reference.get();

		// v0.4.32（Havok 生命周期）：3D 从 cell 上摘下来 = 这个引用离开世界了。
		// 必须在这里丢掉它的入口，否则 Entry 里的 NiPointer<NiAVObject> 会把旧 3D
		// （连同里面的 bhkRigidBody / hkpRigidBody）一直保活，而它所在的 hkpWorld
		// 已经被 cell 卸载销毁 —— 之后任何一次 SetPositionAndRotation / quality 写入
		// 都是在碰一个脱离世界的刚体。
		// 这里只丢本插件的缓存，**不动物理世界、不调 MoveToWorld**（引擎负责注销）。
		if (!a_event->attached) {
			if (ref) {
				FractureSystem::GetSingleton().OnReferenceUnloaded(ref->GetFormID());
			}
			return RE::BSEventNotifyControl::kContinue;
		}

		auto* base = ref ? ref->GetBaseObject() : nullptr;
		if (base && base->GetFormType() == RE::FormType::Explosion) {
			// 有些爆炸引用不走 TESObjectLoaded，但会挂到 cell 3D 上，这里补一条路。
			FractureSystem::GetSingleton().OnExplosionRef(ref);
		} else {
			FractureSystem::GetSingleton().OnReference3DAttached(ref);
		}

		// 3D 通常比这个事件晚一点点建好：这里直接补一次 Pump（v0.4.58 起不再用 AddTask ——
		// 实测它会跑到 job 线程上，和主线程同时改场景图会崩）。
		Pump();
		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl SpellCastEventSink::ProcessEvent(const RE::TESSpellCastEvent* a_event, RE::BSTEventSource<RE::TESSpellCastEvent>*)
	{
		if (!a_event || !Settings::Get().fractureOnHit) {
			return RE::BSEventNotifyControl::kContinue;
		}

		auto* caster = a_event->object.get();
		if (!caster) {
			return RE::BSEventNotifyControl::kContinue;
		}

		auto* spellForm = a_event->spell != 0 ? RE::TESForm::LookupByID(a_event->spell) : nullptr;
		auto* spell = spellForm ? spellForm->As<RE::SpellItem>() : nullptr;
		if (!spell) {
			return RE::BSEventNotifyControl::kContinue;
		}

		bool        hasProjectile = false;
		bool        isConcentration = false;
		float       force = SpellForceOf(spell, hasProjectile, isConcentration);
		// v0.4.68：持续施法法术（冰风暴等）即使 force=0 也允许触发 ——
		// 它们的物理影响来自"持续喷射的冲击"，法术数据里常常不写 force。
		// 给一个保底力度，由 fBlastBaseSpeed 决定实际强度。
		if (isConcentration) {
			force = std::max(force, 1.0f);
		} else if (force <= 0.0f) {
			logger::debug("施法 '{}': 没有冲击力，忽略", spellForm->GetName() ? spellForm->GetName() : "?");
			return RE::BSEventNotifyControl::kContinue;
		}
		// v0.4.67：持续施法法术（冰风暴这类）也允许触发破坏，但要限流 ——
		// 这类法术的事件非常密，不限流会把周围瞬间全炸掉。同一施法者 400ms 一次。
		if (isConcentration) {
			static std::unordered_map<RE::FormID, std::chrono::steady_clock::time_point> lastBy;
			const auto now = std::chrono::steady_clock::now();
			auto       it = lastBy.find(caster->GetFormID());
			if (it != lastBy.end() && now - it->second < std::chrono::milliseconds(400)) {
				return RE::BSEventNotifyControl::kContinue;
			}
			lastBy[caster->GetFormID()] = now;
			logger::debug("施法 '{}': 持续施法 force={:.1f}（限流 400ms）",
				spellForm->GetName() ? spellForm->GetName() : "?", force);
		}

		const auto aim = GetAimRayFor(caster);
		const bool isVoice = spell->GetSpellType() == RE::MagicSystem::SpellType::kVoicePower;
		logger::debug("施法 '{}': force={:.1f} 有投射物={} 龙吼={} 朝向有效={}",
			spellForm->GetName() ? spellForm->GetName() : "?", force, hasProjectile, isVoice, aim.valid);

		if (aim.valid) {
			// 投射物法术：记下"施法瞬间"的朝向。等它飞到目标时玩家可能早就看向别处了，
			// 命中定位要用这一刻的方向，而不是命中瞬间的准星。
			FractureSystem::GetSingleton().RememberCastAim(caster->GetFormID(), aim.start, aim.direction);

			// 龙吼冲击波（以及任何没有投射物的力法术）是瞬间生效的：
			// 它们往往不会对静态物产生 TESHit，所以必须在这里沿朝向直接触发。
			if (isVoice || !hasProjectile) {
				FractureSystem::GetSingleton().BreakAlongForce(aim.start, aim.direction, caster, force);   // v0.4.63：带上法术自己的 force
			}
		}

		Pump();
		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl InputEventSink::ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*)
	{
		// v0.4.88：手动重扫热键（INI iRescanKey = DirectX 扫描码，0 = 关闭）。
		// 读档后如果某个模型没被自动接管，按一下立刻补扫 + 恢复，不用再存读档。
		const int key = Settings::Get().rescanKey;
		if (key > 0 && a_event) {
			for (auto* event = *a_event; event; event = event->next) {
				if (event->GetDevice() != RE::INPUT_DEVICE::kKeyboard) {
					continue;
				}
				auto* button = event->AsButtonEvent();
				if (!button || !button->IsDown()) {
					continue;
				}
				if (static_cast<int>(button->GetIDCode()) == key) {
					FractureSystem::GetSingleton().RescanNow("热键重扫");
					break;
				}
			}
		}

		// 其余时候纯粹当心跳：Pump 内部有 200ms 节流，不会在这里做重活。
		Pump();
		return RE::BSEventNotifyControl::kContinue;
	}

	void EnsureInputSink()
	{
		if (g_inputSinkRegistered) {
			return;
		}
		auto* devices = RE::BSInputDeviceManager::GetSingleton();
		if (!devices) {
			return;
		}
		devices->AddEventSink(std::addressof(g_inputSink));
		g_inputSinkRegistered = true;
		logger::info("输入心跳已注册（驱动补扫与复原计时）");
	}

	RE::BSEventNotifyControl PlayerTickEventSink::ProcessEvent(const RE::PositionPlayerEvent*,
		RE::BSTEventSource<RE::PositionPlayerEvent>*)
	{
		// 每帧都会进来；真正的节流在 FractureSystem::Tick 里（100ms）。
		FractureSystem::GetSingleton().Tick();
		return RE::BSEventNotifyControl::kContinue;
	}

	// v0.4.63：爆炸一生成就处理。
	// 原路径（TESCellAttachDetach 里判断 base 是 Explosion）实测从不触发，
	// 所以"火球在墙边炸、不接触墙"完全没有反应。这里挂 Explosion::Initialize。
	struct ExplosionInitializeHook
	{
		static void thunk(RE::Explosion* a_this)
		{
			func(a_this);
			if (a_this) {
				FractureSystem::GetSingleton().OnExplosionRef(a_this);
			}
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	void InstallExplosionHook()
	{
		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_Explosion[0] };
		ExplosionInitializeHook::func = vtbl.write_vfunc(0xA2, ExplosionInitializeHook::thunk);
		logger::info("爆炸钩子：已挂 Explosion::Initialize（vtable 0xA2）");
	}

	// v0.4.70：投射物每帧更新 —— 跟踪速度/范围，并驱动移动型 AOE。
	struct ProjectileUpdateHook
	{
		static void thunk(RE::Projectile* a_this, float a_delta)
		{
			func(a_this, a_delta);
			if (a_this) {
				FractureSystem::GetSingleton().OnProjectileUpdate(a_this);
			}
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	void InstallProjectileHook()
	{
		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_Projectile[0] };
		ProjectileUpdateHook::func = vtbl.write_vfunc(0xAB, ProjectileUpdateHook::thunk);
		logger::info("投射物钩子：已挂 Projectile::UpdateImpl（vtable 0xAB）");
	}

	// v0.4.80：投射物撞击 —— 命中那一刻把"真实接触点 + 被撞刚体"截下来。
	struct ProjectileImpactHook
	{
		static void thunk(RE::Projectile* a_this, RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_targetLoc,
			const RE::NiPoint3& a_velocity, RE::hkpCollidable* a_collidable, std::int32_t a_arg6, std::uint32_t a_arg7)
		{
			func(a_this, a_ref, a_targetLoc, a_velocity, a_collidable, a_arg6, a_arg7);
			if (a_this) {
				FractureSystem::GetSingleton().OnProjectileImpact(a_this, a_ref, a_targetLoc, a_velocity, a_collidable);
			}
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	void InstallProjectileImpactHook()
	{
		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_Projectile[0] };
		ProjectileImpactHook::func = vtbl.write_vfunc(0xBD, ProjectileImpactHook::thunk);
		logger::info("投射物撞击钩子：已挂 Projectile::AddImpact（vtable 0xBD）");
	}

	void RegisterEventSinks()
	{
		if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
			holder->AddEventSink<RE::TESHitEvent>(std::addressof(g_hitSink));
			holder->AddEventSink<RE::TESObjectLoadedEvent>(std::addressof(g_objectLoadedSink));
			holder->AddEventSink<RE::TESCellAttachDetachEvent>(std::addressof(g_cellAttachSink));
			holder->AddEventSink<RE::TESSpellCastEvent>(std::addressof(g_spellCastSink));
			logger::info("已注册 TESHit / TESObjectLoaded / TESCellAttachDetach / TESSpellCast 监听");
		} else {
			logger::error("拿不到 ScriptEventSourceHolder，命中与加载事件都不可用");
		}

		if (auto* source = SKSE::GetNiNodeUpdateEventSource()) {
			source->AddEventSink(std::addressof(g_niNodeUpdateSink));
			logger::info("已注册 NiNodeUpdate 监听");
		} else {
			logger::warn("拿不到 NiNodeUpdate 事件源，只依赖 TESObjectLoaded");
		}

		// 输入设备管理器此刻通常还没建好，先试一次，之后由事件回调补注册。
		EnsureInputSink();

		// v0.4.60：主线程 per-frame tick。
		// PlayerCharacter 继承 BSTEventSource<PositionPlayerEvent>，玩家位置更新时每帧发事件。
		// 用它驱动"龙吼冲击波到点 / 错峰释放 / 周期清扫"，全程主线程，不需要 AddTask 或线程
		//（v0.4.58 的崩溃就是后台线程投递任务引起的）。
		if (!g_playerTickRegistered) {
			if (auto* player = RE::PlayerCharacter::GetSingleton()) {
				if (auto* source = player->AsPositionPlayerEventSource()) {
					source->AddEventSink(std::addressof(g_playerTickSink));
					g_playerTickRegistered = true;
					logger::info("主线程心跳已注册（PositionPlayerEvent → 每帧 tick）");
				} else {
					logger::warn("拿不到 PositionPlayerEvent 事件源，主线程心跳没注册");
				}
			} else {
				logger::warn("拿不到玩家对象，主线程心跳暂时没注册（会在后续事件里再试）");
			}
		}
	}
}

#include NAVBOT_PCH_FILE
#include <mods/zps/zps_lib.h>
#include <mods/zps/zps_mod.h>
#include <bot/zps/zpsbot.h>
#include <bot/tasks_shared/bot_shared_roam.h>
#include <bot/tasks_shared/bot_shared_drop_weapon.h>
#include <bot/tasks_shared/bot_shared_collect_items.h>
#include <bot/tasks_shared/bot_shared_escort_entity.h>
#include <bot/tasks_shared/bot_shared_use_entity.h>
#include <bot/tasks_shared/bot_shared_default_combat_tasks.h>
#include <navmesh/nav_mesh.h>
#include <sdkports/sdk_traces.h>
#include "zpsbot_human_objectives_task.h"

AITask<CZPSBot>* CZPSBotObjectiveFindItemTask::InitialNextTask(CZPSBot* bot)
{
	// roam is used to simulate searching
	return new CBotSharedRoamTask<CZPSBot, CZPSBotPathCost>(bot, 8192.0f);
}

TaskResult<CZPSBot> CZPSBotObjectiveFindItemTask::OnTaskStart(CZPSBot* bot, AITask<CZPSBot>* pastTask)
{
	const CZPSObjectiveManager& mgr = CZombiePanicSourceMod::GetZPSMod()->GetObjectiveManager();
	const std::string& name = mgr.GetItemSearchID();

	if (bot->GetInventoryInterface()->FindItemDeliver(name) != nullptr)
	{
		return PauseFor(new CBotSharedRoamTask<CZPSBot, CZPSBotPathCost>(bot, 8192.0f), "Already have required item, roaming!");
	}

	return Continue();
}

TaskResult<CZPSBot> CZPSBotObjectiveFindItemTask::OnTaskUpdate(CZPSBot* bot)
{
	if (GetNextTask() == nullptr)
	{
		StartNewNextTask(bot, new CBotSharedRoamTask<CZPSBot, CZPSBotPathCost>(bot, 8192.0f), "Restarting roam task!");
	}

	if (m_nextScanTimer.IsElapsed())
	{
		m_nextScanTimer.StartRandom(1.0f, 2.0f);
		const CZPSObjectiveManager& mgr = CZombiePanicSourceMod::GetZPSMod()->GetObjectiveManager();
		const std::string& name = mgr.GetItemSearchID();

		if (bot->GetInventoryInterface()->FindItemDeliver(name))
		{
			return Done("I've got the item!");
		}

		const float detectionRadius = mgr.GetDetectionRadius();
		Vector eyePos = bot->GetEyeOrigin();
		CBaseEntity* found = nullptr;

		auto func = [&name, &detectionRadius, &found, &eyePos](int index, edict_t* edict, CBaseEntity* entity) {
			if (entity)
			{
				CBaseEntity* owner = nullptr;
				entprops->GetEntPropEnt(entity, Prop_Send, "m_hOwner", nullptr, &owner);

				if (owner)
				{
					return true;
				}

				bool cantequip = false;
				entprops->GetEntPropBool(entity, Prop_Send, "m_bCantEquip", cantequip);

				if (cantequip)
				{
					return true;
				}

				const Vector& pos = UtilHelpers::getEntityOrigin(entity);

				if ((pos - eyePos).IsLengthGreaterThan(detectionRadius))
				{
					return true;
				}

				std::string itemid = entprops->GetEntPropString(entity, Prop_Data, "m_strItemID");
				
				if (ke::StrCaseCmp(itemid.c_str(), name.c_str()) == 0)
				{
					found = entity;
					return false;
				}

				// Fallback to targetname for legacy/old maps
				const char* targetname = entityprops::GetEntityTargetname(entity);

				if (targetname && targetname[0] != '\0')
				{
					if (ke::StrCaseCmp(targetname, name.c_str()) == 0)
					{
						found = entity;
						return false;
					}
				}
			}

			return true;
		};

		UtilHelpers::ForEachEntityOfClassname("item_deliver", func);

		if (found)
		{
			m_nextScanTimer.Invalidate();
			
			if (!HasSpaceInInventory(bot))
			{
				const CBotWeapon* todrop = bot->GetInventoryInterface()->FindWeaponToDrop();

				if (todrop)
				{
					return PauseFor(new CBotSharedDropWeaponTask<CZPSBot>(todrop, 2.0f), "Dropping weapon to make space in my inventory!");
				}
			}

			auto task = new CBotSharedCollectItemsTask<CZPSBot, CZPSBotPathCost>(bot, found, NBotSharedCollectItemTask::COLLECT_PRESS_USE);
			auto func = std::bind(NBotSharedCollectItemTask::CommonWeaponValidator<CZPSBot>, std::placeholders::_1, std::placeholders::_2);
			task->SetValidationFunction(func);
			return SwitchTo(task, "Collecting item!");
		}
	}

	return Continue();
}

QueryAnswerType CZPSBotObjectiveFindItemTask::ShouldPickup(CBaseBot* me, CBaseEntity* item)
{
	if (item)
	{
		// don't pick weapons
		if (UtilHelpers::FClassnameIs(item, "weapon_*"))
		{
			return ANSWER_NO;
		}
	}

	return ANSWER_UNDEFINED;
}

bool CZPSBotObjectiveFindItemTask::HasSpaceInInventory(CZPSBot* bot) const
{
	const WeaponInfo* info = extmanager->GetMod()->GetWeaponInfoManager()->GetClassnameInfo("item_deliver");

	if (!info) { return true; }

	int size = static_cast<const ZPSWeaponInfo*>(info)->GetInventorySize();

	if (bot->GetInventoryInterface()->GetInventorySize() + size > CZPSBotInventory::MAX_INVENTORY_SIZE)
	{
		return false;
	}

	return true;
}

bool CZPSBotObjectiveUseItemTask::IsPossible(CZPSBot* bot)
{
	const CZPSObjectiveManager& mgr = CZombiePanicSourceMod::GetZPSMod()->GetObjectiveManager();
	const std::string& name = mgr.GetItemSearchID();
	CBaseEntity* specificitem = mgr.GetGenericTargetEntity();

	// target not set
	if (mgr.GetUseItemTarget() == nullptr)
	{
		return false;
	}

	if (specificitem)
	{
		// bot got the specific item needed
		if (bot->GetInventoryInterface()->HasWeapon(specificitem))
		{
			return true;
		}
	}

	// we have the item in our inventory
	if (bot->GetInventoryInterface()->FindItemDeliver(name) != nullptr)
	{
		return true;
	}

	return false;
}

TaskResult<CZPSBot> CZPSBotObjectiveUseItemTask::OnTaskStart(CZPSBot* bot, AITask<CZPSBot>* pastTask)
{
	return Continue();
}

TaskResult<CZPSBot> CZPSBotObjectiveUseItemTask::OnTaskUpdate(CZPSBot* bot)
{
	// waiting for the weapon switch cooldown
	if (!m_switchDelay.IsElapsed())
	{
		return Continue();
	}

	const CZPSObjectiveManager& mgr = CZombiePanicSourceMod::GetZPSMod()->GetObjectiveManager();
	CBaseEntity* entity = mgr.GetUseItemTarget();

	if (!entity)
	{
		return Done("Use target is NULL!");
	}

	// this will check if the enemy is visible, in range and close enough to the bot.
	if (CBotSharedSelfDefenseTask<CZPSBot, CZPSBotPathCost>::IsPossible(bot))
	{
		return SwitchTo(new CBotSharedSelfDefenseTask<CZPSBot, CZPSBotPathCost>, "Defending myself from an enemy!");
	}

	Vector eyePos = bot->GetEyeOrigin();
	Vector center = UtilHelpers::getWorldSpaceCenter(entity);

	// item_deliver use radius appears to be smaller than the default use radius
	if ((eyePos - center).IsLengthLessThan((CBaseExtPlayer::PLAYER_USE_RADIUS * 0.7f)))
	{
		if (!IsItemEquipped(bot))
		{
			EquipRequiredItem(bot);
			return Continue();
		}

		bot->GetControlInterface()->AimAt(center, IPlayerController::LOOK_PRIORITY, 0.5f, "Looking at use entity!");

		if (bot->GetControlInterface()->IsAimOnTarget())
		{
			bot->GetControlInterface()->PressAttackButton(0.2f);
			return Done("Item used!");
		}
	}

	if (m_nav.NeedsRepath())
	{
		CZPSBotPathCost cost(bot, RouteType::FASTEST_ROUTE);
		Vector pos = trace::getground(center);
		m_nav.ComputePathToPosition(bot, pos, cost);
		m_nav.StartRepathTimer();
	}

	m_nav.Update(bot);
	return Continue();
}

QueryAnswerType CZPSBotObjectiveUseItemTask::ShouldPickup(CBaseBot* me, CBaseEntity* item)
{
	const CZPSObjectiveManager& mgr = CZombiePanicSourceMod::GetZPSMod()->GetObjectiveManager();
	CBaseEntity* entity = mgr.GetUseItemTarget();

	if (!entity)
	{
		return ANSWER_UNDEFINED;
	}

	Vector eyePos = me->GetEyeOrigin();
	Vector p1 = UtilHelpers::getWorldSpaceCenter(entity);
	Vector p2 = UtilHelpers::getWorldSpaceCenter(item);
	float d1 = (eyePos - p1).LengthSqr();
	float d2 = (eyePos - p2).LengthSqr();

	// do not pick up items if the use target is closer than the item
	if (d1 <= d2)
	{
		return ANSWER_NO;
	}

	if (m_nav.GetRemainingPathLength() <= CLOSE_TO_GOAL_RANGE)
	{
		return ANSWER_YES;
	}

	return ANSWER_UNDEFINED;
}

QueryAnswerType CZPSBotObjectiveUseItemTask::ShouldHurry(CBaseBot* me)
{
	if (m_nav.GetRemainingPathLength() <= CLOSE_TO_GOAL_RANGE)
	{
		return ANSWER_YES;
	}

	return ANSWER_UNDEFINED;
}

bool CZPSBotObjectiveUseItemTask::IsItemEquipped(CZPSBot* bot) const
{
	const CZPSObjectiveManager& mgr = CZombiePanicSourceMod::GetZPSMod()->GetObjectiveManager();
	CBaseEntity* specificitem = mgr.GetGenericTargetEntity();
	const CBotWeapon* activeWeapon = bot->GetInventoryInterface()->GetActiveBotWeapon();

	if (!activeWeapon)
	{
		return false;
	}

	if (activeWeapon->GetEntity() == specificitem)
	{
		return true;
	}

	const CBotWeapon* requiredItem = bot->GetInventoryInterface()->FindItemDeliver(mgr.GetItemSearchID());

	if (activeWeapon == requiredItem)
	{
		return true;
	}

	return false;
}

void CZPSBotObjectiveUseItemTask::EquipRequiredItem(CZPSBot* bot)
{
	const CZPSObjectiveManager& mgr = CZombiePanicSourceMod::GetZPSMod()->GetObjectiveManager();
	CBaseEntity* specificitem = mgr.GetGenericTargetEntity();

	const CBotWeapon* weapon = bot->GetInventoryInterface()->GetWeaponOfEntity(specificitem);

	if (weapon)
	{
		m_switchDelay.Start(3.0f);
		bot->GetInventoryInterface()->EquipWeapon(weapon);
		return;
	}

	weapon = bot->GetInventoryInterface()->FindItemDeliver(mgr.GetItemSearchID());

	if (weapon)
	{
		m_switchDelay.Start(3.0f);
		bot->GetInventoryInterface()->EquipWeapon(weapon);
	}
}

bool CZPSBotObjectiveFollowItemCarrierTask::IsPossible(CZPSBot* bot, CBaseEntity** carrier)
{
	CBaseEntity* pPlayer = nullptr;
	const CZPSObjectiveManager& mgr = CZombiePanicSourceMod::GetZPSMod()->GetObjectiveManager();

	auto func = [&pPlayer, &mgr](int client, edict_t* entity, SourceMod::IGamePlayer* player) {
		CBaseEntity* pEntity = UtilHelpers::EdictToBaseEntity(entity);

		if (pEntity)
		{
			if (modhelpers->GetEntityTeamNumber(pEntity) != static_cast<int>(zps::ZPSTeam::ZPS_TEAM_SURVIVORS))
			{
				return;
			}

			if (modhelpers->IsDead(pEntity))
			{
				return;
			}

			if (zpslib::PlayerHasNamedItem(pEntity, mgr.GetItemSearchID().c_str()))
			{
				pPlayer = pEntity;
				return;
			}
		}
	};

	UtilHelpers::ForEachPlayer(func);

	if (pPlayer)
	{
		if (pPlayer == bot->GetEntity())
		{
			return false;
		}

		*carrier = pPlayer;
		return true;
	}

	return false;
}

AITask<CZPSBot>* CZPSBotObjectiveFollowItemCarrierTask::InitialNextTask(CZPSBot* bot)
{
	CBaseEntity* carrier = m_carrier.Get();

	if (carrier)
	{
		return new CBotSharedEscortEntityTask<CZPSBot, CZPSBotPathCost>(bot, carrier, 1e10f, 450.0f);
	}

	return nullptr;
}

TaskResult<CZPSBot> CZPSBotObjectiveFollowItemCarrierTask::OnTaskUpdate(CZPSBot* bot)
{
	CBaseEntity* carrier = m_carrier.Get();

	if (!carrier)
	{
		return Done("Item carrier disconnected!");
	}

	if (GetNextTask() == nullptr)
	{
		return Done("No longer following the item carrier!");
	}

	if (m_checkInventory.IsElapsed())
	{
		m_checkInventory.Start(5.0f);
	}

	return Continue();
}

bool CZPSBotObjectiveDropItemTask::IsPossible(CZPSBot* bot)
{
	const CZPSObjectiveManager& mgr = CZombiePanicSourceMod::GetZPSMod()->GetObjectiveManager();

	CBaseEntity* target = mgr.GetUseItemTarget();

	if (!target)
	{
		return false;
	}

	CZPSBotInventory* inventory = bot->GetInventoryInterface();
	CBaseEntity* item = mgr.GetGenericTargetEntity();

	if (item != nullptr)
	{
		if (inventory->HasWeapon(item))
		{
			return true;
		}
	}

	return inventory->FindItemDeliver(mgr.GetItemSearchID()) != nullptr;
}

TaskResult<CZPSBot> CZPSBotObjectiveDropItemTask::OnTaskUpdate(CZPSBot* bot)
{
	if (!m_switchCooldown.IsElapsed())
	{
		return Continue();
	}

	const CZPSObjectiveManager& mgr = CZombiePanicSourceMod::GetZPSMod()->GetObjectiveManager();

	if (!OwnsRequiredItem(bot))
	{
		return Done("Bot doesn't own the required item!");
	}

	CBaseEntity* target = mgr.GetUseItemTarget();

	if (!target)
	{
		return Done("Drop target is NULL!");
	}

	Vector vTarget = UtilHelpers::getWorldSpaceCenter(target);
	Vector eyePos = bot->GetEyeOrigin();

	if ((eyePos - vTarget).IsLengthLessThan(mgr.GetDetectionRadius()))
	{
		bot->GetCombatInterface()->DisableCombat(0.5f);

		if (!IsItemEquipped(bot))
		{
			EquipRequiredItem(bot);
			return Continue();
		}

		bot->GetControlInterface()->AimAt(vTarget, IPlayerController::LOOK_CRITICAL, 1.0f, "Looking at drop target entity!");

		if (bot->GetControlInterface()->IsAimOnTarget())
		{
			bot->GetInventoryInterface()->DropHeldWeapon();
		}
	}

	if (m_nav.NeedsRepath())
	{
		CZPSBotPathCost cost(bot);
		m_nav.ComputePathToPosition(bot, vTarget, cost);
		m_nav.StartRepathTimer();
	}

	m_nav.Update(bot);
	return Continue();
}

QueryAnswerType CZPSBotObjectiveDropItemTask::ShouldAttack(CBaseBot* me, const CKnownEntity* them)
{
	if (m_nav.GetRemainingPathLength() <= CLOSE_TO_GOAL_RANGE)
	{
		return QueryAnswerType::ANSWER_NO;
	}

	return QueryAnswerType::ANSWER_UNDEFINED;
}

QueryAnswerType CZPSBotObjectiveDropItemTask::ShouldHurry(CBaseBot* me)
{
	if (m_nav.GetRemainingPathLength() <= CLOSE_TO_GOAL_RANGE)
	{
		return QueryAnswerType::ANSWER_YES;
	}

	return QueryAnswerType::ANSWER_UNDEFINED;
}

QueryAnswerType CZPSBotObjectiveDropItemTask::ShouldSwitchToWeapon(CBaseBot* me, const CBotWeapon* weapon)
{
	if (m_nav.GetRemainingPathLength() <= CLOSE_TO_GOAL_RANGE)
	{
		return QueryAnswerType::ANSWER_NO;
	}

	return QueryAnswerType::ANSWER_UNDEFINED;
}

bool CZPSBotObjectiveDropItemTask::OwnsRequiredItem(CZPSBot* bot) const
{
	const CZPSObjectiveManager& mgr = CZombiePanicSourceMod::GetZPSMod()->GetObjectiveManager();
	CZPSBotInventory* inventory = bot->GetInventoryInterface();
	CBaseEntity* item = mgr.GetGenericTargetEntity();

	if (item != nullptr)
	{
		if (inventory->HasWeapon(item))
		{
			return true;
		}
	}

	return inventory->FindItemDeliver(mgr.GetItemSearchID()) != nullptr;
}

bool CZPSBotObjectiveDropItemTask::IsItemEquipped(CZPSBot* bot) const
{
	CZPSBotInventory* inventory = bot->GetInventoryInterface();
	auto weapon = inventory->GetActiveZPSWeapon();

	if (!weapon)
	{
		return false;
	}

	const CZPSObjectiveManager& mgr = CZombiePanicSourceMod::GetZPSMod()->GetObjectiveManager();
	
	CBaseEntity* item = mgr.GetGenericTargetEntity();

	if (weapon->GetEntity() == item)
	{
		return true;
	}

	return weapon->IsItemGenericOfID(mgr.GetItemSearchID());
}

void CZPSBotObjectiveDropItemTask::EquipRequiredItem(CZPSBot* bot)
{
	CZPSBotInventory* inventory = bot->GetInventoryInterface();
	const CZPSObjectiveManager& mgr = CZombiePanicSourceMod::GetZPSMod()->GetObjectiveManager();

	CBaseEntity* item = mgr.GetGenericTargetEntity();
	auto weapon = inventory->GetWeaponOfEntity(item);

	if (weapon)
	{
		inventory->EquipWeapon(weapon);
		m_switchCooldown.Start(2.0f);
		return;
	}

	auto itemdeliver = inventory->FindItemDeliver(mgr.GetItemSearchID());

	if (itemdeliver)
	{
		inventory->EquipWeapon(itemdeliver);
		m_switchCooldown.Start(2.0f);
	}
}

CZPSBotObjectiveUseEntity::CZPSBotObjectiveUseEntity(CBaseEntity* entity) :
	CBotSharedUseEntityTask<CZPSBot, CZPSBotPathCost>(entity)
{
	m_notifiedOthers = false;
}

TaskResult<CZPSBot> CZPSBotObjectiveUseEntity::OnTaskStart(CZPSBot* bot, AITask<CZPSBot>* pastTask)
{
	extmanager->NotifyBotsGoingToTheObjective(bot, zps::bots::OBJID_USE_ENTITY);
	return CBotSharedUseEntityTask<CZPSBot, CZPSBotPathCost>::OnTaskStart(bot, pastTask);
}

TaskResult<CZPSBot> CZPSBotObjectiveUseEntity::OnTaskUpdate(CZPSBot* bot)
{
	constexpr float max_dist = CBotSharedUseEntityTask<CZPSBot, CZPSBotPathCost>::CLOSE_DISTANCE * 2.5f;
	const float distance = GetDistanceToTargetEntity();

	// If a bot is already close, don't care and just let them continue.
	if (distance > CBotSharedUseEntityTask<CZPSBot, CZPSBotPathCost>::CLOSE_DISTANCE)
	{
		if (!m_notifiedOthers)
		{
			// tell others i am close to the objective
			extmanager->NotifyBotsReachedTheObjective(bot, zps::bots::OBJID_USE_ENTITY);
			m_notifiedOthers = true;
		}

		// If the bot is close to the objective, check if another bot is already there.
		if (distance <= max_dist && m_antiBlockCheck.IsElapsed())
		{
			m_antiBlockCheck.Start(0.5f);

			int n = extmanager->QueryNumberOfBotsCompletingObjective(bot, zps::bots::OBJID_USE_ENTITY);

			if (n > 0)
			{
				if (bot->IsDebugging(BOTDEBUG_TASKS))
				{
					bot->DebugPrintToConsole(56, 243, 171, "%s ZPO USE ENTITY: FOUND %i BOTS NEAR OBJECTIVE! MY DISTANCE TO IT: %g \n", 
						bot->GetDebugIdentifier(), n, distance);
				}

				// another bot is already close to the button, roam nearby and provide cover. Limited distance, we don't bots going too far away.
				return PauseFor(new CBotSharedRoamTask<CZPSBot, CZPSBotPathCost>(bot, 1024.0f, true, 1024.0f), "Another teammate is at the button, roaming!");
			}
		}
	}

	return CBotSharedUseEntityTask<CZPSBot, CZPSBotPathCost>::OnTaskUpdate(bot);
}

TaskEventResponseResult<CZPSBot> CZPSBotObjectiveUseEntity::OnReachedObjective(CZPSBot* bot, CBaseBot* other, int objectiveID, const std::any& data)
{
	if (objectiveID == zps::bots::OBJID_USE_ENTITY)
	{
		// Another bot got there first, follow them

		return TrySwitchTo(new CBotSharedEscortEntityTask<CZPSBot, CZPSBotPathCost>(bot, other->GetEntity(), 60.0f, 400.0f),
			PRIORITY_HIGH, "Teammate got near the button first, escorting them!");
	}

	return TryContinue();
}

QueryAnswerType CZPSBotObjectiveUseEntity::IsCompletingObjective(CBaseBot* me, int objectiveID, const std::any& data)
{
	if (objectiveID != zps::bots::OBJID_USE_ENTITY)
	{
		return ANSWER_UNDEFINED;
	}

	// Only if close enough
	if (GetDistanceToTargetEntity() <= CBotSharedUseEntityTask<CZPSBot, CZPSBotPathCost>::CLOSE_DISTANCE)
	{
		return ANSWER_YES;
	}

	return ANSWER_UNDEFINED;
}

TaskResult<CZPSBot> CZPSBotObjectiveMoveToEntity::OnTaskUpdate(CZPSBot* bot)
{
	const CZPSObjectiveManager& mgr = CZombiePanicSourceMod::GetZPSMod()->GetObjectiveManager();

	CBaseEntity* entity = mgr.GetGenericTargetEntity();

	if (!entity)
	{
		return Done("NULL target entity!");
	}

	if (m_nav.NeedsRepath())
	{
		Vector center = UtilHelpers::getWorldSpaceCenter(entity);
		CZPSBotPathCost cost(bot, RouteType::FASTEST_ROUTE);
		m_nav.ComputePathToPosition(bot, center, cost);
		m_nav.StartRepathTimer();
	}

	m_nav.Update(bot);
	return Continue();
}

TaskEventResponseResult<CZPSBot> CZPSBotObjectiveMoveToEntity::OnStuck(CZPSBot* bot)
{
	return TryToMaintain(PRIORITY_MEDIUM);
}

TaskEventResponseResult<CZPSBot> CZPSBotObjectiveMoveToEntity::OnUnstuck(CZPSBot* bot)
{
	return TryToMaintain(PRIORITY_MEDIUM);
}

TaskEventResponseResult<CZPSBot> CZPSBotObjectiveMoveToEntity::OnMoveToFailure(CZPSBot* bot, CPath* path, IEventListener::MovementFailureType reason)
{
	return TryToMaintain(PRIORITY_MEDIUM);
}

TaskEventResponseResult<CZPSBot> CZPSBotObjectiveMoveToEntity::OnMoveToSuccess(CZPSBot* bot, CPath* path)
{
	return TryToMaintain(PRIORITY_MEDIUM);
}

CZPSBotObjectiveUseButtonTask::CZPSBotObjectiveUseButtonTask(CBaseEntity* button) :
	CBotSharedUseEntityTask<CZPSBot, CZPSBotPathCost>(button), m_button(button)
{
	m_isMomentaryRotButton = sdk::buttons::IsMomentaryRotButton(button);
	m_initialButtonPos = m_isMomentaryRotButton ? sdk::buttons::ComputeMomentaryRotButtonPos(button) : -1.0f;
	m_waiting = false;
	m_hasUseSpot = false;
}

void CZPSBotObjectiveUseButtonTask::AddActiveBot(int client)
{
	if (!IsActiveBot(client))
	{
		s_activeBots.push_back(client);
	}
}

void CZPSBotObjectiveUseButtonTask::RemoveActiveBot(int client)
{
	s_activeBots.erase(std::remove(s_activeBots.begin(), s_activeBots.end(), client), s_activeBots.end());
}

bool CZPSBotObjectiveUseButtonTask::IsActiveBot(int client)
{
	return std::find(s_activeBots.begin(), s_activeBots.end(), client) != s_activeBots.end();
}

TaskResult<CZPSBot> CZPSBotObjectiveUseButtonTask::OnTaskStart(CZPSBot* bot, AITask<CZPSBot>* pastTask)
{
	AddActiveBot(bot->GetIndex());

	CBaseEntity* button = m_button.Get();
	m_hasUseSpot = button != nullptr && SelectUseSpot(bot, button);

	if (m_hasUseSpot && bot->IsDebugging(BOTDEBUG_TASKS))
	{
		bot->DebugPrintToConsole(255, 255, 0, "%s OBJECTIVE USE BUTTON: NEAREST AREA HAS NO CLEAR USE LINE, USING SPOT <%g %g %g>! \n",
			bot->GetDebugIdentifier(), m_useSpot.x, m_useSpot.y, m_useSpot.z);
	}

	return CBotSharedUseEntityTask<CZPSBot, CZPSBotPathCost>::OnTaskStart(bot, pastTask);
}

void CZPSBotObjectiveUseButtonTask::OnTaskEnd(CZPSBot* bot, AITask<CZPSBot>* nextTask)
{
	RemoveActiveBot(bot->GetIndex());
	CBotSharedUseEntityTask<CZPSBot, CZPSBotPathCost>::OnTaskEnd(bot, nextTask);
}

bool CZPSBotObjectiveUseButtonTask::OnTaskPause(CZPSBot* bot, AITask<CZPSBot>* nextTask)
{
	RemoveActiveBot(bot->GetIndex());
	return CBotSharedUseEntityTask<CZPSBot, CZPSBotPathCost>::OnTaskPause(bot, nextTask);
}

TaskResult<CZPSBot> CZPSBotObjectiveUseButtonTask::OnTaskResume(CZPSBot* bot, AITask<CZPSBot>* pastTask)
{
	AddActiveBot(bot->GetIndex());
	return CBotSharedUseEntityTask<CZPSBot, CZPSBotPathCost>::OnTaskResume(bot, pastTask);
}

TaskEventResponseResult<CZPSBot> CZPSBotObjectiveUseButtonTask::OnStuck(CZPSBot* bot)
{
	m_useSpotNav.Invalidate();
	return CBotSharedUseEntityTask<CZPSBot, CZPSBotPathCost>::OnStuck(bot);
}

bool CZPSBotObjectiveUseButtonTask::IsUseLineClear(const Vector& from, CBaseEntity* button, const Vector& buttonPos)
{
	// same contents as the game's +USE trace (see IModHelpers::IsUseObstructed), players are ignored
	constexpr int useableContents = MASK_SOLID | CONTENTS_DEBRIS | CONTENTS_PLAYERCLIP;

	trace::CTraceFilterNoNPCsOrPlayers filter(nullptr, COLLISION_GROUP_NONE);
	trace_t tr;
	trace::line(from, buttonPos, useableContents, &filter, tr);

	return !tr.startsolid && (tr.fraction >= 1.0f || tr.m_pEnt == button);
}

bool CZPSBotObjectiveUseButtonTask::SelectUseSpot(CZPSBot* bot, CBaseEntity* button)
{
	const Vector buttonPos = UtilHelpers::getWorldSpaceCenter(button);
	const Vector eyeOffset(0.0f, 0.0f, bot->GetEyeOrigin().z - bot->GetAbsOrigin().z);
	Vector point;

	// The base task paths to the nav area nearest the button. Keep it when the button can be used from there.
	CNavArea* nearest = TheNavMesh->GetNearestNavArea(buttonPos, CPath::PATH_GOAL_MAX_DISTANCE_TO_AREA, true, true);

	if (nearest)
	{
		nearest->GetClosestPointOnArea(buttonPos, &point);
		const Vector eye = point + eyeOffset;

		if ((eye - buttonPos).Length() <= CBaseExtPlayer::PLAYER_USE_RADIUS && IsUseLineClear(eye, button, buttonPos))
		{
			return false;
		}
	}

	// That area can be behind the button (ie: the far side of a machine), find the nearest spot with a clear use line.
	const int team = bot->GetCurrentTeamIndex();
	float bestRange = std::numeric_limits<float>::max();
	bool found = false;

	auto func = [this, &button, &buttonPos, &eyeOffset, &team, &bestRange, &found](CNavArea* area) {
		if (area->IsBlocked(team))
		{
			return true;
		}

		Vector close;
		area->GetClosestPointOnArea(buttonPos, &close);
		const Vector eye = close + eyeOffset;
		const float range = (eye - buttonPos).Length();

		if (range > CBaseExtPlayer::PLAYER_USE_RADIUS || range >= bestRange)
		{
			return true;
		}

		if (!IsUseLineClear(eye, button, buttonPos))
		{
			return true;
		}

		bestRange = range;
		m_useSpot = close;
		found = true;
		return true;
	};

	TheNavMesh->ForAllAreasInRadius(func, buttonPos, USE_SPOT_SEARCH_RADIUS);
	return found;
}

TaskResult<CZPSBot> CZPSBotObjectiveUseButtonTask::MoveToUseSpot(CZPSBot* bot)
{
	if (bot->GetMovementInterface()->IsControllingMovements())
	{
		return Continue();
	}

	if (m_useSpotNav.NeedsRepath())
	{
		CZPSBotPathCost cost(bot);

		if (!m_useSpotNav.ComputePathToPosition(bot, m_useSpot, cost, 0.0f, false))
		{
			// no path to the spot, go for the button as before
			m_hasUseSpot = false;
			return Continue();
		}

		m_useSpotNav.StartRepathTimer();
	}

	m_useSpotNav.Update(bot);
	return Continue();
}

bool CZPSBotObjectiveUseButtonTask::IsAnotherBotCloser(CZPSBot* bot, CBaseEntity* button, const Vector& buttonPos) const
{
	const float myRange = (buttonPos - bot->GetEyeOrigin()).Length();
	const int myIndex = bot->GetIndex();
	bool closer = false;

	auto func = [&bot, &button, &buttonPos, &myRange, &myIndex, &closer](CBaseBot* other) {
		if (closer || other == bot)
		{
			return;
		}

		// only bots currently going for the button compete for it
		if (!IsActiveBot(other->GetIndex()))
		{
			return;
		}

		if (!modhelpers->IsAlive(other->GetEntity()))
		{
			return;
		}

		if (static_cast<CZPSBot*>(other)->GetMyZPSTeam() != zps::ZPSTeam::ZPS_TEAM_SURVIVORS)
		{
			return;
		}

		const float otherRange = (buttonPos - other->GetEyeOrigin()).Length();

		// only hold back for a teammate already within use range, a closer bot may be unable to reach the button (ie: on the floor below it)
		if (otherRange > CBaseExtPlayer::PLAYER_USE_RADIUS)
		{
			return;
		}

		// ties go to the lower client index
		if (otherRange < myRange || (otherRange == myRange && other->GetIndex() < myIndex))
		{
			// a teammate without a clear use line can't press it (ie: behind a machine or below it)
			if (IsUseLineClear(other->GetEyeOrigin(), button, buttonPos))
			{
				closer = true;
			}
		}
	};

	extmanager->ForEachBot(func);
	return closer;
}

TaskResult<CZPSBot> CZPSBotObjectiveUseButtonTask::OnTaskUpdate(CZPSBot* bot)
{
	CBaseEntity* button = m_button.Get();

	if (!button)
	{
		return Done("Button is NULL!");
	}

	// Ends the task if the objective changed while this task was paused (ie: the bot was collecting items).
	const CZPSObjectiveManager& mgr = CZombiePanicSourceMod::GetZPSMod()->GetObjectiveManager();

	if (mgr.GetCurrentObjective() != CZPSObjectiveManager::ObjectiveTypes::OBJECTIVE_USE_BUTTON || mgr.GetUseButton() != button)
	{
		return Done("Task is no longer valid!");
	}

	const Vector eyePos = bot->GetEyeOrigin();
	Vector buttonPos = UtilHelpers::getWorldSpaceCenter(button);
	const float range = (buttonPos - eyePos).Length();

	// another survivor bot is nearer the button, hold position and let it press
	if (range <= CLOSE_DISTANCE && IsAnotherBotCloser(bot, button, buttonPos))
	{
		m_waiting = true;
		bot->GetControlInterface()->AimAt(buttonPos, IPlayerController::LOOK_INTERESTING, 0.5f, "Waiting for teammate to use the button.");
		return Continue();
	}

	m_waiting = false;

	// Walk to the spot picked in OnTaskStart until the button can be used from where the bot stands.
	if (m_hasUseSpot)
	{
		if (range <= CBaseExtPlayer::PLAYER_USE_RADIUS && IsUseLineClear(eyePos, button, buttonPos))
		{
			// stay here, the base task would walk on to the nav area nearest the button
			IPlayerController* input = bot->GetControlInterface();
			input->AimAt(buttonPos, IPlayerController::LOOK_PRIORITY, 0.5f, "Looking at USE entity!");

			if (!input->IsAimOnTarget())
			{
				return Continue();
			}
		}
		else if ((bot->GetAbsOrigin() - m_useSpot).Length2D() <= USE_SPOT_REACHED_RANGE)
		{
			// at the spot and still unable to use the button, go for the button as before
			m_hasUseSpot = false;
		}
		else
		{
			return MoveToUseSpot(bot);
		}
	}

	// Handle +USE obstructions the base task gives up on. The base task aims at the button while in use range.
	if (range <= CBaseExtPlayer::PLAYER_USE_RADIUS && bot->GetControlInterface()->IsAimOnTarget())
	{
		Vector usePos;
		UtilHelpers::math::CalcClosestPointOfEntity(button, eyePos, usePos);
		CBaseEntity* obstruction = nullptr;

		if (modhelpers->IsUseObstructed(bot->GetEntity(), button, &obstruction, &usePos) && obstruction != nullptr)
		{
			// Another player is in the way: send the use input directly. Momentary buttons need +USE held, leave them to the base task.
			if (!m_isMomentaryRotButton && modhelpers->IsPlayer(obstruction))
			{
				if (bot->IsDebugging(BOTDEBUG_TASKS))
				{
					bot->DebugPrintToConsole(255, 255, 0, "%s OBJECTIVE USE BUTTON: +USE IS OBSTRUCTED BY PLAYER \"%s\", SENDING USE INPUT! \n",
						bot->GetDebugIdentifier(), UtilHelpers::textformat::FormatEntity(obstruction));
				}

				if (UtilHelpers::io::FirePlayerUse(button, bot->GetEntity(), bot->GetEntity()))
				{
					return Done("Use input sent!");
				}
			}

			// The closest point of a recessed button (set back in a wall) can sit behind the surrounding
			// world geometry while its center is still visible. Retry against the center.
			if (UtilHelpers::IndexOfEntity(obstruction) == 0 && !modhelpers->IsUseObstructed(bot->GetEntity(), button, nullptr, &buttonPos))
			{
				bot->GetControlInterface()->PressUseButton();

				if (!m_isMomentaryRotButton)
				{
					return Done("Use button pressed!");
				}

				float pos = sdk::buttons::ComputeMomentaryRotButtonPos(button);

				if ((pos == 0.0f || pos == 1.0f) && pos != m_initialButtonPos)
				{
					return Done("Momentary button reached end position!");
				}
			}
		}
	}

	return CBotSharedUseEntityTask<CZPSBot, CZPSBotPathCost>::OnTaskUpdate(bot);
}

QueryAnswerType CZPSBotObjectiveUseButtonTask::ShouldAttack(CBaseBot* me, const CKnownEntity* them)
{
	if (m_waiting)
	{
		return ANSWER_UNDEFINED;
	}

	return CBotSharedUseEntityTask<CZPSBot, CZPSBotPathCost>::ShouldAttack(me, them);
}

QueryAnswerType CZPSBotObjectiveUseButtonTask::ShouldHurry(CBaseBot* me)
{
	if (m_waiting)
	{
		return ANSWER_UNDEFINED;
	}

	return CBotSharedUseEntityTask<CZPSBot, CZPSBotPathCost>::ShouldHurry(me);
}

#include "line_of_fire/LineOfFireBindings.h"

#include <cmath>

#include "dk2ml.hpp"

namespace {
using dk2ml::Enum;
using dk2ml::Field;
using dk2ml::Fn;
using dk2ml::Global;

Fn<void(void*, int)> g_humanUpdate{"?Update@Human_Server@@UEAAXH@Z", dk2ml::Optional};
Fn<void*(void*)> g_waypointRequested{
    "?OnPlayerRequestedWaypointCreation@Human_Server@@QEAAPEAVActionWP_Server@@W4eNetworkMask@@UsActionWP@@_N2@Z",
    dk2ml::Optional};

Field<void*> g_humanBrain{"Human_Server", "m_pBrain", dk2ml::Optional};
Field<uint8_t> g_brainTarget{"AI::BrainPlayer", "m_currentTarget", dk2ml::Optional};
Field<void*> g_targetHuman{"AI::sFirearmTarget", "pHuman", dk2ml::Optional};

Global<uint8_t> g_serverHumanList{"?typeList@Human_Server@@2V?$LinkedList@VHuman_Server@@@@A", dk2ml::Optional};
Field<void*> g_serverHead{"LinkedList<Human_Server>", "head", dk2ml::Optional};
Field<void*> g_serverNext{"LinkedList<Human_Server>", "next", dk2ml::Optional};
Field<void*> g_serverOwner{"LinkedList<Human_Server>", "owner", dk2ml::Optional};

Field<void*> g_entityTemplate{"Entity_Common", "m_pTemplate", dk2ml::Optional};
Field<float> g_health{"Entity_Common", "m_health", dk2ml::Optional};
Field<LofVec3> g_origin{"Entity_Common", "m_origin", dk2ml::Optional};
Field<LofVec3> g_forward{"Entity_Common", "m_forward", dk2ml::Optional};
Field<int> g_humanType{"Human_Template", "type", dk2ml::Optional};
Field<bool> g_surrendered{"Human_Server", "m_isSurrendered", dk2ml::Optional};
Field<bool> g_controlable{"Human_Server", "m_isControlable", dk2ml::Optional};
Field<uint32_t> g_interaction{"Human_Server", "m_interactionEntityID", dk2ml::Optional};
Field<bool> g_onActionWaypoint{"Human_Server", "m_onActionWaypoint", dk2ml::Optional};
Field<float> g_suppressionAmount{"Human_Server", "m_suppressionAmount", dk2ml::Optional};
Field<bool> g_usingBlindfire{"Human_Server", "m_usingBlindfire", dk2ml::Optional};
Field<void*> g_equippedItem{"Human_Server", "m_pEquippedItem", dk2ml::Optional};
Field<void*> g_equipTemplate{"Equipment", "m_pTemplate", dk2ml::Optional};
Field<int> g_equipTemplateType{"Equipment_Template", "type", dk2ml::Optional};
Field<int> g_equipmentState{"Equipment", "m_state", dk2ml::Optional};
Field<uint8_t> g_waypoints{"Human_Server", "m_waypoints", dk2ml::Optional};

Fn<void(void*, bool)> g_firearmGuard{"?Guard@Firearm@@QEAAX_N@Z", dk2ml::Optional};

Fn<bool(const void*)> g_isMoving{"?IsMoving@Human_Server@@QEBA_NXZ", dk2ml::Optional};
Fn<bool(const void*)> g_movementStanding{"?CmdMovementIsStanding@Human_Server@@QEBA_NXZ", dk2ml::Optional};
Fn<void(void*, const LofVec3&)> g_waypointsAdd{"?Add@Waypoints@@QEAAXAEBVVector3@@@Z", dk2ml::Optional};

Fn<bool(const LofVec3*, const LofVec3*, float, const void*, uint32_t, bool)> g_hasLineOfSight{
    "?HasLineOfSight@GameCommon@@SA_NAEBVVector3@@0MPEBVEntity_Common@@I_N@Z", dk2ml::Optional};

Enum g_goodguy{"eHumanType", "HUMAN_GOODGUY", dk2ml::Optional};
Enum g_badguy{"eHumanType", "HUMAN_BADGUY", dk2ml::Optional};
Enum g_visionBlock{"eCollisionFlags", "COL_VISION_BLOCK", dk2ml::Optional};
Enum g_movementBlock{"eCollisionFlags", "COL_MOVEMENT_BLOCK", dk2ml::Optional};
Enum g_reloadingIn{"eEquipmentState", "FIREARM_STATE_READIED_TO_RELOADING", dk2ml::Optional};
Enum g_reloading{"eEquipmentState", "FIREARM_STATE_RELOADING", dk2ml::Optional};
Enum g_reloadingOut{"eEquipmentState", "FIREARM_STATE_RELOADING_TO_READIED", dk2ml::Optional};
Enum g_guardedState{"eEquipmentState", "FIREARM_STATE_GUARDED", dk2ml::Optional};
Enum g_readiedState{"eEquipmentState", "FIREARM_STATE_READIED", dk2ml::Optional};
Enum g_readiedToGuarded{"eEquipmentState", "FIREARM_STATE_READIED_TO_GUARDED", dk2ml::Optional};
Enum g_guardedToReadied{"eEquipmentState", "FIREARM_STATE_GUARDED_TO_READIED", dk2ml::Optional};
Enum g_equipmentFirearm{"EquipmentType::eType", "FIREARM", dk2ml::Optional};

bool g_loggedDisabled = false;

bool DetectBindingsReady()
{
    return g_humanUpdate.Resolved() && g_humanBrain.Resolved() && g_brainTarget.Resolved() &&
           g_targetHuman.Resolved() && g_serverHumanList && g_serverHead.Resolved() &&
           g_serverNext.Resolved() && g_serverOwner.Resolved() && g_entityTemplate.Resolved() &&
           g_health.Resolved() && g_origin.Resolved() && g_forward.Resolved() && g_humanType.Resolved() &&
           g_surrendered.Resolved() && g_controlable.Resolved() && g_goodguy.Resolved() && g_badguy.Resolved() &&
           g_hasLineOfSight.Resolved() && g_visionBlock.Resolved();
}

bool ActionBindingsReady()
{
    return g_waypointRequested.Resolved() && g_interaction.Resolved() && g_onActionWaypoint.Resolved() &&
           g_equippedItem.Resolved() && g_equipmentState.Resolved() && g_waypoints.Resolved() &&
           g_isMoving.Resolved() && g_movementStanding.Resolved() && g_waypointsAdd.Resolved() &&
           g_reloadingIn.Resolved() && g_reloading.Resolved() && g_reloadingOut.Resolved();
}

bool GuardBindingsReady()
{
    return DetectBindingsReady() && g_equippedItem.Resolved() && g_equipTemplate.Resolved() &&
           g_equipTemplateType.Resolved() && g_equipmentState.Resolved() && g_firearmGuard.Resolved() &&
           g_guardedState.Resolved() && g_readiedState.Resolved() && g_readiedToGuarded.Resolved() &&
           g_guardedToReadied.Resolved() && g_equipmentFirearm.Resolved() && g_interaction.Resolved();
}

struct BindingCache {
    bool canDetect = false;
    bool canAct = false;
    bool canGuard = false;
};

BindingCache g_bindingCache{};
bool g_bindingCacheReady = false;

const BindingCache& Bindings()
{
    if (!g_bindingCacheReady) {
        g_bindingCache.canDetect = DetectBindingsReady();
        g_bindingCache.canAct = g_bindingCache.canDetect && ActionBindingsReady();
        g_bindingCache.canGuard = GuardBindingsReady();
        g_bindingCacheReady = true;
    }
    return g_bindingCache;
}
} // namespace

void* LofHumanUpdateHookTarget()
{
    return g_humanUpdate.Resolved() ? g_humanUpdate.Address() : nullptr;
}

void* LofWaypointHookTarget()
{
    return g_waypointRequested.Resolved() ? g_waypointRequested.Address() : nullptr;
}

bool LofCanDetect()
{
    return Bindings().canDetect;
}

bool LofCanAct()
{
    return Bindings().canAct;
}

void LofLogDisabledOnce(const DK2ML_API* api)
{
    if (g_loggedDisabled || !api)
        return;
    g_loggedDisabled = true;
    const BindingCache& b = Bindings();
    if (!b.canDetect)
        api->Log("line-of-fire: disabled, missing detection bindings");
    else if (!b.canAct)
        api->Log("line-of-fire: detection active, reposition action disabled (missing optional bindings)");
    else if (!b.canGuard)
        api->Log("line-of-fire: guard action disabled (missing optional bindings)");
}

void* LofBrainOfHuman(void* human)
{
    if (!human || !g_humanBrain.Resolved())
        return nullptr;
    return g_humanBrain(human);
}

void* LofBrainTargetOf(void* brain)
{
    if (!brain || !g_brainTarget.Resolved())
        return nullptr;
    return static_cast<void*>(&g_brainTarget(brain));
}

void* LofTargetHumanOf(void* firearmTarget)
{
    if (!firearmTarget || !g_targetHuman.Resolved())
        return nullptr;
    return g_targetHuman(firearmTarget);
}

bool LofBeginHumans(LofHumanIter* it)
{
    if (!it || !g_serverHumanList || !g_serverHead.Resolved() || !g_serverNext.Resolved() ||
        !g_serverOwner.Resolved())
        return false;
    void* list = g_serverHumanList.Address();
    it->sentinel = g_serverHead(list);
    it->node = g_serverNext(list);
    return it->node != nullptr;
}

bool LofNextHuman(LofHumanIter* it, void** human)
{
    if (!it || !human || !it->node || it->node == it->sentinel)
        return false;
    void* node = it->node;
    it->node = g_serverNext(node);
    *human = g_serverOwner(node);
    return true;
}

bool LofIsAlive(const void* human)
{
    return human && g_health.Resolved() && g_health(human) > 0.0f;
}

bool LofHumanExists(const void* human)
{
    if (!human)
        return false;
    LofHumanIter it;
    if (!LofBeginHumans(&it))
        return false;
    void* other = nullptr;
    int guard = 0;
    while (LofNextHuman(&it, &other) && guard++ < 4096) {
        if (other == human)
            return true;
    }
    return false;
}

bool LofIsGoodGuy(const void* human)
{
    if (!human || !g_entityTemplate.Resolved() || !g_humanType.Resolved())
        return false;
    void* tmpl = g_entityTemplate(human);
    return tmpl && g_humanType(tmpl) == g_goodguy.Get();
}

bool LofIsBadGuy(const void* human)
{
    if (!human || !g_entityTemplate.Resolved() || !g_humanType.Resolved())
        return false;
    void* tmpl = g_entityTemplate(human);
    return tmpl && g_humanType(tmpl) == g_badguy.Get();
}

bool LofIsSurrenderedOrControlable(const void* human)
{
    if (!human)
        return false;
    const bool surrendered = g_surrendered.Resolved() && g_surrendered(human);
    const bool controlable = g_controlable.Resolved() && g_controlable(human);
    return surrendered || controlable;
}

LofVec3 LofOrigin(const void* human)
{
    return g_origin.Resolved() ? g_origin(human) : LofVec3{};
}

LofVec3 LofForward(const void* human)
{
    return g_forward.Resolved() && human ? g_forward(human) : LofVec3{};
}

bool LofHasLineOfSight(const LofVec3& eye, const LofVec3& targetChest, const void* target)
{
    // Missing required LOS binding is treated as blocked so no automatic action is attempted.
    if (!g_hasLineOfSight.Resolved() || !g_visionBlock.Resolved())
        return false;
    const float dx = targetChest.x - eye.x;
    const float dy = targetChest.y - eye.y;
    const float dz = targetChest.z - eye.z;
    const float lenSq = dx * dx + dy * dy + dz * dz;
    if (lenSq < 1e-8f)
        return true;
    const float inv = 1.0f / std::sqrt(lenSq);
    const LofVec3 dir{dx * inv, dy * inv, dz * inv};
    return g_hasLineOfSight(&eye, &dir, 360.0f, target, static_cast<uint32_t>(g_visionBlock.Get()), false);
}

bool LofHasMovementPath(const LofVec3& from, const LofVec3& to, const void* ignore)
{
    // Movement mask is an optional extra filter; if absent, skip it (fail-open to the documented LOS checks).
    if (!g_hasLineOfSight.Resolved() || !g_movementBlock.Resolved())
        return true;
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float dz = to.z - from.z;
    const float lenSq = dx * dx + dy * dy + dz * dz;
    if (lenSq < 1e-8f)
        return true;
    const float inv = 1.0f / std::sqrt(lenSq);
    const LofVec3 dir{dx * inv, dy * inv, dz * inv};
    return g_hasLineOfSight(&from, &dir, 360.0f, ignore, static_cast<uint32_t>(g_movementBlock.Get()), false);
}

bool LofMovementState(const void* human, bool* moving, bool* standing)
{
    if (!human || !g_isMoving.Resolved() || !g_movementStanding.Resolved())
        return false;
    if (moving)
        *moving = g_isMoving(human);
    if (standing)
        *standing = g_movementStanding(human);
    return true;
}

bool LofActionBlockedByState(const void* human)
{
    if (!human || !LofCanAct())
        return true;
    if (g_interaction(human) != 0 || g_onActionWaypoint(human))
        return true;
    if (LofIsSuppressed(human) || LofIsBlindfiring(human))
        return true;
    void* item = g_equippedItem(human);
    if (!item)
        return true;
    const int64_t state = g_equipmentState(item);
    return state == g_reloadingIn.Get() || state == g_reloading.Get() || state == g_reloadingOut.Get();
}

bool LofIsSuppressed(const void* human)
{
    return human && g_suppressionAmount.Resolved() && g_suppressionAmount(human) > 0.01f;
}

bool LofIsBlindfiring(const void* human)
{
    return human && g_usingBlindfire.Resolved() && g_usingBlindfire(human);
}

bool LofAppendWaypoint(const void* human, const LofVec3& destination)
{
    if (!human || !LofCanAct())
        return false;
    void* base = const_cast<void*>(human);
    uint8_t& waypointsRef = g_waypoints(base);
    g_waypointsAdd(static_cast<void*>(&waypointsRef), destination);
    return true;
}

bool LofCanGuard()
{
    return Bindings().canGuard;
}

bool LofWeaponGuarded(const void* human)
{
    if (!human || !LofCanGuard())
        return false;
    void* item = g_equippedItem(human);
    if (!item)
        return false;
    const int state = g_equipmentState(item);
    return state == g_guardedState.Get() || state == g_readiedToGuarded.Get();
}

bool LofWeaponReadyOrRaising(const void* human)
{
    if (!human || !LofCanGuard())
        return false;
    void* item = g_equippedItem(human);
    if (!item)
        return false;
    const int state = g_equipmentState(item);
    return state == g_readiedState.Get() || state == g_guardedToReadied.Get();
}

bool LofSetWeaponGuard(const void* human, bool guard)
{
    if (!human || !LofCanGuard())
        return false;
    if (g_interaction(human) != 0)
        return false;
    void* item = g_equippedItem(human);
    if (!item)
        return false;
    void* tmpl = g_equipTemplate(item);
    if (!tmpl || g_equipTemplateType(tmpl) != g_equipmentFirearm.Get())
        return false;
    const int state = g_equipmentState(item);
    if (guard) {
        if (state == g_guardedState.Get() || state == g_readiedToGuarded.Get())
            return true;
        if (state != g_readiedState.Get())
            return false;
        g_firearmGuard(const_cast<void*>(item), true);
        return true;
    }
    if (state != g_guardedState.Get())
        return false;
    g_firearmGuard(const_cast<void*>(item), false);
    return true;
}

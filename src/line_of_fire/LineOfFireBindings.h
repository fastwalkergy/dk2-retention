#pragma once

#include <cstdint>

#include "dk2ml.h"
#include "line_of_fire/LineOfFireTypes.h"

struct LofHumanIter {
    void* sentinel = nullptr;
    void* node = nullptr;
};

void* LofHumanUpdateHookTarget();
void* LofWaypointHookTarget();
bool LofCanDetect();
bool LofCanAct();
void LofLogDisabledOnce(const DK2ML_API* api);

void* LofBrainOfHuman(void* human);
void* LofBrainTargetOf(void* brain);
void* LofTargetHumanOf(void* firearmTarget);
bool LofBeginHumans(LofHumanIter* it);
bool LofNextHuman(LofHumanIter* it, void** human);
bool LofIsAlive(const void* human);
bool LofHumanExists(const void* human);
bool LofIsGoodGuy(const void* human);
bool LofIsBadGuy(const void* human);
bool LofIsSurrenderedOrControlable(const void* human);
LofVec3 LofOrigin(const void* human);
LofVec3 LofForward(const void* human);
bool LofHasLineOfSight(const LofVec3& eye, const LofVec3& targetChest, const void* target);
bool LofHasMovementPath(const LofVec3& from, const LofVec3& to, const void* ignore);
bool LofMovementState(const void* human, bool* moving, bool* standing);
bool LofActionBlockedByState(const void* human);
bool LofIsSuppressed(const void* human);
bool LofIsBlindfiring(const void* human);
bool LofAppendWaypoint(const void* human, const LofVec3& destination);
bool LofCanGuard();
bool LofWeaponGuarded(const void* human);
bool LofWeaponReadyOrRaising(const void* human);
bool LofSetWeaponGuard(const void* human, bool guard);

#pragma once

#include <cstdint>
#include <string>

#include "dk2ml.hpp"

struct HashedString {
    const char* m_pString;
    uint32_t m_hash;
    uint32_t pad;
};
static_assert(sizeof(HashedString) == 16, "HashedString layout differs from the PDB");

struct Vec3 {
    float x, y, z;
};

struct Vec2 {
    float x, y;
};
static_assert(sizeof(Vec2) == 8, "Vector2 layout differs from the PDB");

struct ActionWPData {
    int type;
    uint32_t targetId;
    Vec3 direction;
    Vec3 v1;
    Vec3 v2;
    int inventoryItem;
    uint32_t ownerId;
    uint32_t flags;
    int gocode;
    Vec3 origin;
    int wpIndex;
    int state;
    int16_t waitForClearTime;
    int16_t pad;
};
static_assert(sizeof(ActionWPData) == 84, "sActionWP layout differs from the PDB");

uint32_t Fnv1a(const char* s);
uint32_t Fnv1aUtf8(const wchar_t* w);

extern const DK2ML_API* g_api;
extern bool g_ready;

extern dk2ml::Fn<const void*(const void*, const void*, const HashedString&)> g_GetAnimationSet;
extern dk2ml::Fn<void(void*, const void*)> g_ChangeAnimationSet;
extern dk2ml::Fn<void(void*, const void*, const void*)> g_SetAnimationSetFromEquipment;
extern dk2ml::Fn<bool(const Vec3*, const Vec3*, float, const void*, uint32_t, bool)> g_HasLineOfSight;
extern dk2ml::Fn<void(void*, int)> g_HumanUpdate;

extern dk2ml::Field<HashedString> g_setName;
extern dk2ml::Field<HashedString> g_setInherit;
extern dk2ml::Field<HashedString> g_equipName;
extern dk2ml::Field<HashedString> g_equipAnimSet;
extern dk2ml::Field<void*> g_pAnimSet;
extern dk2ml::Field<void*> g_equippedItem;
extern dk2ml::Field<int> g_currentCommand;
extern dk2ml::Enum g_cmdMelee;
extern dk2ml::Enum g_cmdShoot;
extern dk2ml::Enum g_cmdSuppression;
extern dk2ml::Field<bool> g_isSurrendered;
extern dk2ml::Field<bool> g_isControlable;
extern dk2ml::Field<bool> g_isCrouched;
extern dk2ml::Field<bool> g_justFiredWeapon;
extern dk2ml::Field<bool> g_usingBlindfire;
extern dk2ml::Field<bool> g_isAimingDownSights;
extern dk2ml::Field<bool> g_hiddenInFOW;
extern dk2ml::Field<Vec3> g_aimDirection;
extern dk2ml::Field<Vec3> g_sourceAimDirection;
extern dk2ml::Field<Vec3> g_targetAimDirection;

extern dk2ml::Global<uint8_t> g_humanList;
extern dk2ml::Field<void*> g_llHead;
extern dk2ml::Field<void*> g_llNext;
extern dk2ml::Field<void*> g_llOwner;
extern dk2ml::Global<uint8_t> g_actionWPList;
extern dk2ml::Field<void*> g_awpHead;
extern dk2ml::Field<void*> g_awpNext;
extern dk2ml::Field<void*> g_awpOwner;
extern dk2ml::Field<ActionWPData> g_actionWPData;
extern dk2ml::Enum g_actionJumpOverObstacle;
extern dk2ml::Enum g_actionJumpThroughWindow;
extern dk2ml::Enum g_actionDoorKick;
extern dk2ml::Enum g_actionDoorOpen;
extern dk2ml::Enum g_actionDoorClose;
extern dk2ml::Enum g_actionCrowbar;
extern dk2ml::Enum g_actionDynamicHammer;
extern dk2ml::Enum g_actionPickLock;
extern dk2ml::Enum g_actionPickLockMachine;
extern dk2ml::Enum g_actionWindowClear;
extern dk2ml::Enum g_actionBreacherShotgun;
extern dk2ml::Enum g_actionTecTorch;
extern dk2ml::Enum g_actionWaitForGoCode;
extern dk2ml::Enum g_actionWaitForSync;
extern dk2ml::Enum g_actionInteract;
extern dk2ml::Field<void*> g_entityTemplate;
extern dk2ml::Field<float> g_health;
extern dk2ml::Field<Vec3> g_origin;
extern dk2ml::Field<Vec3> g_entityForward;
extern dk2ml::Field<int> g_humanType;
extern dk2ml::Enum g_goodguy;
extern dk2ml::Enum g_badguy;
extern dk2ml::Enum g_colVisionBlock;
extern dk2ml::Enum g_colMovementBlock;
extern dk2ml::Global<void*> g_pGameCommon;
extern dk2ml::Field<void*> g_pPathfinder;
extern dk2ml::Fn<bool(void*, Vec2, Vec2, uint32_t)> g_lineHitsAny;
extern dk2ml::Fn<void(void*, uint32_t)> g_cmdQueueMeleeAttack;
extern dk2ml::Field<uint32_t> g_entityId;

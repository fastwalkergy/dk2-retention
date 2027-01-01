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
extern dk2ml::Field<bool> g_isSurrendered;
extern dk2ml::Field<bool> g_isControlable;
extern dk2ml::Field<bool> g_hiddenInFOW;
extern dk2ml::Field<Vec3> g_aimDirection;
extern dk2ml::Field<Vec3> g_sourceAimDirection;
extern dk2ml::Field<Vec3> g_targetAimDirection;

extern dk2ml::Global<uint8_t> g_humanList;
extern dk2ml::Field<void*> g_llHead;
extern dk2ml::Field<void*> g_llNext;
extern dk2ml::Field<void*> g_llOwner;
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

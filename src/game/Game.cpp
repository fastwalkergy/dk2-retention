#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdint>
#include <string>

#include "game/Game.h"

uint32_t Fnv1a(const char* s)
{
    uint32_t h = 0x811c9dc5u;
    for (; s && *s; ++s) {
        h ^= static_cast<uint8_t>(*s);
        h *= 0x01000193u;
    }
    return h;
}

uint32_t Fnv1aUtf8(const wchar_t* w)
{
    if (!w || !*w)
        return 0;
    const int len = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1)
        return 0;
    std::string s(static_cast<size_t>(len - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], len - 1, nullptr, nullptr);
    return Fnv1a(s.c_str());
}

const DK2ML_API* g_api = nullptr;
bool g_ready = false;

dk2ml::Fn<const void*(const void*, const void*, const HashedString&)> g_GetAnimationSet{
    "EquipmentHelpers::GetAnimationSet"};
dk2ml::Fn<void(void*, const void*)> g_ChangeAnimationSet{"Entity_Client::ChangeAnimationSet"};
dk2ml::Fn<void(void*, const void*, const void*)> g_SetAnimationSetFromEquipment{
    "Human_Client::SetAnimationSetFromEquipment"};
dk2ml::Fn<bool(const Vec3*, const Vec3*, float, const void*, uint32_t, bool)> g_HasLineOfSight{
    "?HasLineOfSight@GameCommon@@SA_NAEBVVector3@@0MPEBVEntity_Common@@I_N@Z"};
dk2ml::Fn<void(void*, int)> g_HumanUpdate{"?Update@Human_Client@@UEAAXH@Z", dk2ml::Optional};

dk2ml::Field<HashedString> g_setName{"sAnimationSet", "name"};
dk2ml::Field<HashedString> g_setInherit{"sAnimationSet", "inherit"};
dk2ml::Field<HashedString> g_equipName{"Equipment_Template", "name", dk2ml::Optional};
dk2ml::Field<HashedString> g_equipAnimSet{"Equipment_Template", "animationSet"};
dk2ml::Field<void*> g_pAnimSet{"Entity_Client", "m_pAnimSet"};
dk2ml::Field<void*> g_equippedItem{"Human_Client", "m_pEquippedItem"};
dk2ml::Field<int> g_currentCommand{"Human_Client", "m_currentCommand", dk2ml::Optional};
dk2ml::Enum g_cmdMelee{"eHumanCommand", "HUMAN_CMD_MELEE", dk2ml::Optional};
dk2ml::Field<bool> g_isSurrendered{"Human_Client", "m_isSurrendered", dk2ml::Optional};
dk2ml::Field<bool> g_isControlable{"Human_Client", "m_isControlable", dk2ml::Optional};
dk2ml::Field<bool> g_hiddenInFOW{"Entity_Client", "m_bHiddenInFOW", dk2ml::Optional};
dk2ml::Field<Vec3> g_aimDirection{"Human_Client", "m_aimDirection", dk2ml::Optional};
dk2ml::Field<Vec3> g_sourceAimDirection{"Human_Client", "m_sourceAimDirection", dk2ml::Optional};
dk2ml::Field<Vec3> g_targetAimDirection{"Human_Client", "m_targetAimDirection", dk2ml::Optional};

dk2ml::Global<uint8_t> g_humanList{"?typeList@Human_Client@@2V?$LinkedList@VHuman_Client@@@@A"};
dk2ml::Field<void*> g_llHead{"LinkedList<Human_Client>", "head"};
dk2ml::Field<void*> g_llNext{"LinkedList<Human_Client>", "next"};
dk2ml::Field<void*> g_llOwner{"LinkedList<Human_Client>", "owner"};
dk2ml::Field<void*> g_entityTemplate{"Entity_Common", "m_pTemplate"};
dk2ml::Field<float> g_health{"Entity_Common", "m_health"};
dk2ml::Field<Vec3> g_origin{"Entity_Common", "m_origin"};
dk2ml::Field<Vec3> g_entityForward{"Entity_Common", "m_forward", dk2ml::Optional};
dk2ml::Field<int> g_humanType{"Human_Template", "type"};
dk2ml::Enum g_goodguy{"eHumanType", "HUMAN_GOODGUY"};
dk2ml::Enum g_badguy{"eHumanType", "HUMAN_BADGUY"};
dk2ml::Enum g_colVisionBlock{"eCollisionFlags", "COL_VISION_BLOCK"};
dk2ml::Enum g_colMovementBlock{"eCollisionFlags", "COL_MOVEMENT_BLOCK", dk2ml::Optional};
dk2ml::Global<void*> g_pGameCommon{"?g_pGameCommon@@3PEAVGameCommon@@EA", dk2ml::Optional};
dk2ml::Field<void*> g_pPathfinder{"GameCommon", "m_pPathfinder", dk2ml::Optional};
dk2ml::Fn<bool(void*, Vec2, Vec2, uint32_t)> g_lineHitsAny{
    "?LineHitsAny@Pathfinder@@QEBA_NVVector2@@0I@Z", dk2ml::Optional};
dk2ml::Fn<void(void*, uint32_t)> g_cmdQueueMeleeAttack{
    "?CmdQueueMeleeAttack@Human_Server@@QEAAXI@Z", dk2ml::Optional};
dk2ml::Field<uint32_t> g_entityId{"Entity_Common", "m_id", dk2ml::Optional};

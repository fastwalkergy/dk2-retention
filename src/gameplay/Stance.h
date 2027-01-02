#pragma once

#include "game/Game.h"

enum class StanceTier { None = 0, Lock = 1 };
enum class MeleeVariant { Base, Fist, Whip };
enum class RifleAutoReason { None, Teammate, Hvt, DoorWindow, Firing };

struct StanceSetInfo {
    const char* name;
    uint32_t hash;
    const void* set;
    bool tried;
    bool logged;
};

void InitStanceHashes();
const void* LookupSet(const HashedString& hs);
const StanceSetInfo* GetStanceSet(StanceTier tier, MeleeVariant variant, bool cover = false);
const StanceSetInfo* GetRifleStanceSet(const void* human);
const StanceSetInfo* GetRifleAutoStanceSet(const void* human, bool exitHysteresis = false,
                                           RifleAutoReason* reasonOut = nullptr);
StanceTier StanceTierOfSet(const void* set);
bool SurrenderedAimDirection(const void* self, Vec3* dir);
StanceTier EvaluateStanceTier(const void* human, StanceTier currentTier, float* distSqOut = nullptr);
MeleeVariant TrooperMeleeVariant(const void* human);
bool ShouldUseCoverStance(const void* human);
void NotifyMeleeQueued(const void* serverHuman);
bool PostPushAimDirection(const void* self, Vec3* dir);
bool PostPushAimBusy(const void* self);
bool IsMeleeCommandActive(const void* human);
void ResetAimEnhancementState(const void* human);
bool IsGoodGuyHuman(const void* human);
bool IsPistolFamilyHashed(const HashedString& hs);
bool IsRifleFamilyHashed(const HashedString& hs);
void RefreshFrameSnapshot();
int FrameGoodGuyCount();
const void* FrameGoodGuyAt(int index);
void SetCachedStance(const void* human, StanceTier tier, const StanceSetInfo* info);
bool GetCachedStance(const void* human, StanceTier* tierOut, const StanceSetInfo** infoOut);
const StanceSetInfo* GetCachedStanceInfo(const void* human);

template <typename Visit> void EachHuman(Visit visit)
{
    if (!g_humanList || !g_llHead.Resolved())
        return;
    void* list = g_humanList.Address();
    void* sentinel = g_llHead(list);
    void* node = g_llNext(list);
    for (int i = 0; node && node != sentinel && i < 4096; ++i) {
        void* human = g_llOwner(node);
        node = g_llNext(node);
        if (human && !visit(human)) {
            return;
        }
    }
}

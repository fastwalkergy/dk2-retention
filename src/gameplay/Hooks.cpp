#include "gameplay/Hooks.h"

#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/Game.h"
#include "gameplay/Settings.h"
#include "gameplay/Stance.h"

namespace {
struct SavedEquipAnimationSet {
    const void* tmpl = nullptr;
    HashedString hs{};
};
constexpr int kMaxSavedAnimSets = 8;
thread_local SavedEquipAnimationSet t_savedAnimSets[kMaxSavedAnimSets]{};
thread_local int t_savedAnimSetDepth = 0;
bool g_loggedSwap = false;
bool g_loggedSurrenderAim = false;
bool g_loggedStaleRestore = false;

const char* TierName(StanceTier tier)
{
    switch (tier) {
    case StanceTier::Lock: return "lock";
    default: return "none";
    }
}

void LogTierChange(StanceTier from, StanceTier to, const char* source, float dSq)
{
    if (dSq < 0.0f || dSq > 1e20f) {
        DebugLog("stance %s -> %s (%s, no nearby enemy)", TierName(from), TierName(to), source);
    } else {
        DebugLog("stance %s -> %s (%s, nearest visible enemy %.2f m)", TierName(from), TierName(to), source,
                 std::sqrt(dSq));
    }
}

// Client resolves animation set inline in Human_Client::SetAnimationSetFromEquipment; temporarily point the
// equipment template's animationSet at the selected stance set so the original function applies it with its own
// side effects, then restore the template.
int SetAnimationSetPre(DK2ML_Regs* regs, void*)
{
    regs->scratch[0] = 0;
    if (!g_ready || !g_equipAnimSet.Resolved() || g_mode == RetentionMode::Off)
        return DK2ML_CALL_ORIGINAL;
    const void* human = reinterpret_cast<const void*>(dk2ml::Arg<uint64_t>(regs, 0));
    if (!IsGoodGuyHuman(human))
        return DK2ML_CALL_ORIGINAL;
    const void* eq1 = reinterpret_cast<const void*>(dk2ml::Arg<uint64_t>(regs, 1));
    const void* eq2 = reinterpret_cast<const void*>(dk2ml::Arg<uint64_t>(regs, 2));
    if (!eq1 && !eq2)
        return DK2ML_CALL_ORIGINAL;
    if (eq1 && eq2 && eq1 != eq2) {
        const HashedString& s1 = g_equipAnimSet(eq1);
        const HashedString& s2 = g_equipAnimSet(eq2);
        if (s1.m_pString && s2.m_pString) {
            const size_t l1 = std::strlen(s1.m_pString);
            const size_t l2 = std::strlen(s2.m_pString);
            if (l1 + l2 + 2 > 160)
                return DK2ML_CALL_ORIGINAL;
            char combined[160];
            std::memcpy(combined, s1.m_pString, l1);
            combined[l1] = '_';
            std::memcpy(combined + l1 + 1, s2.m_pString, l2);
            combined[l1 + l2 + 1] = '\0';
            HashedString combinedHs{combined, Fnv1a(combined), 0};
            if (LookupSet(combinedHs))
                return DK2ML_CALL_ORIGINAL;
        }
    }
    const StanceSetInfo* info = GetCachedStanceInfo(human);
    if (!info || !info->set)
        return DK2ML_CALL_ORIGINAL;

    struct PendingTemplate {
        const void* tmpl;
        HashedString orig;
    };
    PendingTemplate pending[2];
    int pendingCount = 0;
    auto collect = [&](const void* eq) {
        if (!eq || pendingCount >= 2)
            return;
        if (IsExcludedWeapon(eq))
            return;
        const HashedString& cur = g_equipAnimSet(eq);
        if (cur.m_hash == info->hash)
            return;
        if (!IsPistolFamilyHashed(cur) && !IsRifleFamilyHashed(cur))
            return;
        for (int i = 0; i < pendingCount; ++i) {
            if (pending[i].tmpl == eq)
                return;
        }
        pending[pendingCount].tmpl = eq;
        pending[pendingCount].orig = cur;
        ++pendingCount;
    };
    collect(eq1);
    collect(eq2);
    if (pendingCount == 0 || t_savedAnimSetDepth + pendingCount > kMaxSavedAnimSets)
        return DK2ML_CALL_ORIGINAL;

    const int startSlot = t_savedAnimSetDepth;
    for (int i = 0; i < pendingCount; ++i) {
        SavedEquipAnimationSet& saved = t_savedAnimSets[t_savedAnimSetDepth++];
        saved.tmpl = pending[i].tmpl;
        saved.hs = pending[i].orig;
        HashedString& target = g_equipAnimSet(const_cast<void*>(pending[i].tmpl));
        target.m_pString = info->name;
        target.m_hash = info->hash;
        target.pad = 0;
    }
    regs->scratch[0] = static_cast<uint64_t>(startSlot + 1);
    if (!g_loggedSwap) {
        g_loggedSwap = true;
        DebugLog("close-range retention swap active (%s)", info->name);
    }
    return DK2ML_CALL_ORIGINAL;
}

void RestoreSavedAnimSetsFrom(int firstSlot)
{
    if (!g_equipAnimSet.Resolved())
        return;
    for (int i = t_savedAnimSetDepth - 1; i >= firstSlot; --i) {
        const SavedEquipAnimationSet& saved = t_savedAnimSets[i];
        if (saved.tmpl)
            g_equipAnimSet(const_cast<void*>(saved.tmpl)) = saved.hs;
    }
}

void SetAnimationSetPost(DK2ML_Regs* regs, void*)
{
    const uint64_t slotPlusOne = regs->scratch[0];
    if (!slotPlusOne)
        return;
    const int slot = static_cast<int>(slotPlusOne - 1);
    if (slot < 0 || slot >= t_savedAnimSetDepth)
        return;
    RestoreSavedAnimSetsFrom(slot);
    t_savedAnimSetDepth = slot;
}

void HealStaleEquipAnimSets()
{
    if (t_savedAnimSetDepth <= 0)
        return;
    RestoreSavedAnimSetsFrom(0);
    t_savedAnimSetDepth = 0;
    if (!g_loggedStaleRestore && g_api) {
        g_loggedStaleRestore = true;
        DebugLog("stale animation set template restored");
    }
}

// Human_Client::Update lerps m_sourceAimDirection -> m_targetAimDirection into m_aimDirection every render frame.
// Writing all three to one smoothed direction avoids fighting the lerp (jitter) while still easing into and out of
// the surrendered-target aim instead of snapping.
struct AimBlendState {
    void* human;
    Vec3 dir;
    Vec3 natural;
    int settle;
};
// Fixed-size tables assume squad / aim-blend counts stay at or below 16; extra entries degrade to vanilla.
AimBlendState g_aimBlend[16] = {};

float VecLenSq(const Vec3& v)
{
    return v.x * v.x + v.y * v.y + v.z * v.z;
}

Vec3 VecNormalize(const Vec3& v)
{
    const float lenSq = VecLenSq(v);
    if (lenSq < 1e-8f)
        return Vec3{0.0f, 0.0f, 0.0f};
    const float inv = 1.0f / std::sqrt(lenSq);
    return Vec3{v.x * inv, v.y * inv, v.z * inv};
}

float VecDistSq(const Vec3& a, const Vec3& b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

float VecDot(const Vec3& a, const Vec3& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 VecLerpDir(const Vec3& a, const Vec3& b, float t)
{
    return VecNormalize(Vec3{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t});
}

AimBlendState* FindAimState(const void* human)
{
    for (AimBlendState& state : g_aimBlend) {
        if (state.human == human && human)
            return &state;
    }
    return nullptr;
}

AimBlendState* AcquireAimState(void* human)
{
    for (AimBlendState& state : g_aimBlend) {
        if (!state.human) {
            state.human = human;
            state.settle = 0;
            return &state;
        }
    }
    return nullptr;
}

int AimUpdatePre(DK2ML_Regs* regs, void*)
{
    if (!g_ready || g_mode == RetentionMode::Off || !g_targetAimDirection.Resolved() ||
        !g_sourceAimDirection.Resolved() || !g_aimDirection.Resolved())
        return DK2ML_CALL_ORIGINAL;
    void* human = dk2ml::Arg<void*>(regs, 0);
    if (!human)
        return DK2ML_CALL_ORIGINAL;
    if (!IsGoodGuyHuman(human) || g_health(human) <= 0.0f) {
        if (AimBlendState* state = FindAimState(human))
            state->human = nullptr;
        ResetAimEnhancementState(human);
        return DK2ML_CALL_ORIGINAL;
    }
    if (!g_equippedItem.Resolved() || !g_equipAnimSet.Resolved())
        return DK2ML_CALL_ORIGINAL;
    void* item = g_equippedItem(human);
    if (!item || IsExcludedWeapon(item) || !IsPistolFamilyHashed(g_equipAnimSet(item))) {
        if (AimBlendState* state = FindAimState(human))
            state->human = nullptr;
        ResetAimEnhancementState(human);
        return DK2ML_CALL_ORIGINAL;
    }

    Vec3 desired{};
    bool wantAim = false;
    bool postPushAim = false;
    bool stanceActive = false;
    if (g_pAnimSet.Resolved()) {
        void* curSet = g_pAnimSet(human);
        if (curSet && StanceTierOfSet(curSet) != StanceTier::None) {
            stanceActive = true;
            if (PostPushAimDirection(human, &desired)) {
                wantAim = true;
                postPushAim = true;
            } else if (!PostPushAimBusy(human) && SurrenderedAimDirection(human, &desired)) {
                wantAim = true;
            }
        }
    }
    if (!stanceActive)
        ResetAimEnhancementState(human);

    AimBlendState* state = FindAimState(human);
    if (!wantAim && !state)
        return DK2ML_CALL_ORIGINAL;

    const Vec3 curSource = g_sourceAimDirection(human);
    const Vec3 curTarget = g_targetAimDirection(human);
    if (!state) {
        state = AcquireAimState(human);
        if (!state)
            return DK2ML_CALL_ORIGINAL;
        Vec3 natural = VecLenSq(curSource) > 0.25f ? VecNormalize(curSource)
                       : VecLenSq(curTarget) > 0.25f ? VecNormalize(curTarget)
                                                     : desired;
        if (VecLenSq(natural) < 0.25f)
            natural = desired;
        state->dir = natural;
        state->natural = natural;
    } else {
        const Vec3 prev = state->dir;
        if (VecLenSq(curSource) > 0.25f && VecDistSq(curSource, prev) > 1e-4f)
            state->natural = VecNormalize(curSource);
        else if (VecLenSq(curTarget) > 0.25f && VecDistSq(curTarget, prev) > 1e-4f)
            state->natural = VecNormalize(curTarget);
    }

    constexpr float kBlendAlpha = 0.22f;
    if (wantAim) {
        state->dir = VecLerpDir(state->dir, desired, kBlendAlpha);
        state->settle = 0;
    } else {
        state->dir = VecLerpDir(state->dir, state->natural, kBlendAlpha);
        ++state->settle;
        g_sourceAimDirection(human) = state->dir;
        g_targetAimDirection(human) = state->dir;
        g_aimDirection(human) = state->dir;
        if (VecDot(state->dir, state->natural) > 0.9995f || state->settle > 30)
            state->human = nullptr;
        return DK2ML_CALL_ORIGINAL;
    }

    g_sourceAimDirection(human) = state->dir;
    g_targetAimDirection(human) = state->dir;
    g_aimDirection(human) = state->dir;
    if (!postPushAim && !g_loggedSurrenderAim) {
        g_loggedSurrenderAim = true;
        DebugLog("surrendered-target aim active");
    }
    return DK2ML_CALL_ORIGINAL;
}

int MeleeQueuePre(DK2ML_Regs* regs, void*)
{
    void* human = dk2ml::Arg<void*>(regs, 0);
    if (human)
        NotifyMeleeQueued(human);
    return DK2ML_CALL_ORIGINAL;
}

void OnFrame(const DK2ML_Event*, void*)
{
    HealStaleEquipAnimSets();
    if (!g_ready)
        return;
    RefreshFrameSnapshot();
    if (!g_ChangeAnimationSet || !g_pAnimSet.Resolved() || !g_equippedItem.Resolved())
        return;
    const int goodCount = FrameGoodGuyCount();
    for (int i = 0; i < goodCount; ++i) {
        void* human = const_cast<void*>(FrameGoodGuyAt(i));
        if (!human)
            continue;
        void* item = g_equippedItem(human);
        if (!item || IsExcludedWeapon(item)) {
            SetCachedStance(human, StanceTier::None, nullptr);
            continue;
        }
        const HashedString& as = g_equipAnimSet(item);
        const bool pistol = IsPistolFamilyHashed(as);
        const bool rifleStyleOn = g_rifleStyle != RifleStyle::Off;
        const bool rifle = !pistol && rifleStyleOn && IsRifleFamilyHashed(as);
        if (!pistol && !rifle) {
            SetCachedStance(human, StanceTier::None, nullptr);
            continue;
        }
        if (pistol && PostPushAimBusy(human)) {
            StanceTier heldTier = StanceTier::None;
            const StanceSetInfo* heldInfo = nullptr;
            if (GetCachedStance(human, &heldTier, &heldInfo))
                SetCachedStance(human, heldTier, heldInfo);
            continue;
        }
        const bool rifleAuto = rifle && g_rifleStyle == RifleStyle::Auto && g_mode != RetentionMode::Off;
        void* curSet = g_pAnimSet(human);
        if (!curSet)
            continue;
        const StanceTier currentTier = StanceTierOfSet(curSet);
        StanceTier prevTier = StanceTier::None;
        const StanceSetInfo* prevInfo = nullptr;
        const bool hadState = GetCachedStance(human, &prevTier, &prevInfo);
        float distSq = -1.0f;
        StanceTier wantTier = StanceTier::None;
        const StanceSetInfo* info = nullptr;
        RifleAutoReason autoReason = RifleAutoReason::None;
        if (rifleAuto) {
            info = GetRifleAutoStanceSet(human, hadState && prevTier == StanceTier::Lock, &autoReason);
            wantTier = info ? StanceTier::Lock : StanceTier::None;
        } else {
            wantTier = EvaluateStanceTier(human, currentTier, &distSq);
            if (wantTier != StanceTier::None)
                info = pistol ? GetStanceSet(wantTier, TrooperMeleeVariant(human), ShouldUseCoverStance(human))
                              : GetRifleStanceSet(human);
        }
        const StanceTier logFrom = hadState ? prevTier : currentTier;
        if (!rifleAuto && wantTier != logFrom)
            LogTierChange(logFrom, wantTier, "frame", distSq);
        SetCachedStance(human, wantTier, info);
        if (wantTier == StanceTier::None) {
            if (currentTier != StanceTier::None) {
                HashedString copy{as.m_pString, as.m_hash, 0};
                const void* original = LookupSet(copy);
                if (original)
                    g_ChangeAnimationSet(human, original);
                if (rifleAuto) {
                    const uint32_t hid = g_entityId.Resolved() ? g_entityId(human) : 0;
                    const Vec3 pos = g_origin.Resolved() ? g_origin(human) : Vec3{};
                    DebugLog("stance clear -> vanilla (%s, human %u, pos %.2f,%.2f)",
                             autoReason == RifleAutoReason::Firing ? "firing/combat" : "no-trigger", hid, pos.x,
                             pos.z);
                }
            }
            continue;
        }
        if (info && info->set && info->set != curSet) {
            g_ChangeAnimationSet(human, info->set);
            if (!hadState || prevInfo != info) {
                const uint32_t hid = g_entityId.Resolved() ? g_entityId(human) : 0;
                const Vec3 pos = g_origin.Resolved() ? g_origin(human) : Vec3{};
                if (rifleAuto && autoReason != RifleAutoReason::None) {
                    const char* reason = autoReason == RifleAutoReason::Teammate ? "teammate"
                                         : autoReason == RifleAutoReason::Hvt    ? "hvt"
                                                                                 : "door-window";
                    DebugLog("stance set -> %s (%s, human %u, pos %.2f,%.2f)", info->name, reason, hid, pos.x,
                             pos.z);
                } else {
                    DebugLog("stance set -> %s (human %u, pos %.2f,%.2f)", info->name, hid, pos.x, pos.z);
                }
            }
        }
    }
}
} // namespace

int InstallHooks(const DK2ML_API* api)
{
    if (!api)
        return 1;
    if (!dk2ml::Hook(api, g_SetAnimationSetFromEquipment, SetAnimationSetPre, SetAnimationSetPost)) {
        api->Log("failed to hook Human_Client::SetAnimationSetFromEquipment");
        return 2;
    }
    if (!dk2ml::On(api, DK2ML_EVENT_FRAME, OnFrame)) {
        api->Log("failed to subscribe FRAME event");
        if (api->DisableHook(g_SetAnimationSetFromEquipment.Address()) != DK2ML_OK)
            api->Log("failed to disable SetAnimationSetFromEquipment hook during rollback");
        return 4;
    }
    const bool aimBindingsResolved = g_HumanUpdate.Resolved() && g_aimDirection.Resolved() &&
                                     g_sourceAimDirection.Resolved() && g_targetAimDirection.Resolved() &&
                                     g_entityForward.Resolved() && g_pAnimSet.Resolved();
    bool aimHookInstalled = false;
    if (!aimBindingsResolved) {
        api->Log("surrendered-target aim disabled: missing optional bindings");
    } else if (!dk2ml::Hook(api, g_HumanUpdate, AimUpdatePre)) {
        api->Log("surrendered-target aim disabled: failed to hook Human_Client::Update");
    } else {
        aimHookInstalled = true;
    }
    if (g_postPushAim) {
        if (!aimHookInstalled) {
            api->Log("post-push aim disabled: aim hook not installed");
        } else if (!g_cmdQueueMeleeAttack.Resolved()) {
            api->Log("post-push aim disabled: missing optional binding");
        } else if (!dk2ml::Hook(api, g_cmdQueueMeleeAttack, MeleeQueuePre)) {
            api->Log("post-push aim disabled: failed to hook Human_Server::CmdQueueMeleeAttack");
        }
    }
    return 0;
}

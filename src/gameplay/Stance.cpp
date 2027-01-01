#include "gameplay/Stance.h"

#include <chrono>
#include <cmath>

#include "gameplay/Settings.h"

uint32_t g_pistolHash = 0;

namespace {
constexpr float kSurrenderFacingDot = 0.93969262f; // cos(20 deg): only aim/retain surrendered targets near body facing
constexpr float kTeammateClearCos = 0.92718385f;  // cos(22 deg)
constexpr float kTeammateClearRangeSq = 3.0f * 3.0f;
constexpr int kPistolFamilyCacheEntries = 16;
enum SetIndex : int {
    kClassicFist = 0,
    kClassicWhip,
    kClassicBase,
    kV2Fist,
    kV2Whip,
    kV2Base,
    kV2CoverFist,
    kV2CoverWhip,
    kV2CoverBase,
    kSetCount
};
constexpr int kCoverCacheSlots = 16;
constexpr int kAimTableSlots = 16;
struct PistolFamilyCacheEntry {
    uint32_t hash = 0;
    bool isPistol = false;
};
PistolFamilyCacheEntry g_pistolFamilyCache[kPistolFamilyCacheEntries]{};
int g_pistolFamilyCacheNext = 0;
uint64_t g_styleSeed = 0;

struct CoverCacheEntry {
    const void* human = nullptr;
    bool inCover = false;
};
CoverCacheEntry g_coverCache[kCoverCacheSlots]{};
struct TargetChoice {
    const void* human = nullptr;
    const void* target = nullptr;
};
TargetChoice g_targetChoice[kAimTableSlots]{};
struct ClearanceState {
    const void* human = nullptr;
    int hold = 0;
    float side = 1.0f;
};
ClearanceState g_clearance[kAimTableSlots]{};
struct PostPushState {
    const void* human = nullptr;
    int64_t startMs = 0;
    int64_t endMs = 0;
    int deferCount = 0;
    bool started = false;
};
int64_t NowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
PostPushState g_postPush[kAimTableSlots]{};
bool g_loggedPostPushAim = false;

uint64_t StyleHash(const void* human, uint64_t salt)
{
    uint64_t x = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(human)) + g_styleSeed + salt * 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

bool StyleBit(const void* human, uint64_t salt)
{
    return (StyleHash(human, salt) & 1ULL) != 0;
}

float StyleUnit(const void* human, uint64_t salt)
{
    return static_cast<float>((StyleHash(human, salt) >> 11) * (1.0 / 9007199254740992.0));
}

StanceSetInfo g_sets[kSetCount] = {
    {"pistol_retention", 0, nullptr, false, false},
    {"pistol_retention_whip", 0, nullptr, false, false},
    {"pistol_retention_base", 0, nullptr, false, false},
    {"pistol_retention_v2", 0, nullptr, false, false},
    {"pistol_retention_v2_whip", 0, nullptr, false, false},
    {"pistol_retention_v2_base", 0, nullptr, false, false},
    {"pistol_retention_v2_cover", 0, nullptr, false, false},
    {"pistol_retention_v2_cover_whip", 0, nullptr, false, false},
    {"pistol_retention_v2_cover_base", 0, nullptr, false, false},
};

bool IsExcludedSet(uint32_t hash)
{
    for (uint32_t h : g_excludedSets) {
        if (h == hash)
            return true;
    }
    return false;
}

bool IsPistolFamily(const void* set, int depth)
{
    if (!set || depth > 8)
        return false;
    const HashedString& name = g_setName(set);
    if (name.m_hash == g_pistolHash)
        return true;
    if (IsExcludedSet(name.m_hash))
        return false;
    const HashedString& inherit = g_setInherit(set);
    if (!inherit.m_hash)
        return false;
    return IsPistolFamily(LookupSet(inherit), depth + 1);
}

bool IsRetentionCandidate(const void* human)
{
    if (g_health(human) <= 0.0f)
        return false;
    if (g_hiddenInFOW.Resolved() && g_hiddenInFOW(human))
        return false;
    return true;
}

bool HasLineOfSightTo(const void* self, const void* enemy)
{
    if (!g_HasLineOfSight)
        return true;
    const Vec3 from = g_origin(self);
    const Vec3 to = g_origin(enemy);
    const Vec3 eye{from.x, from.y + 1.8f, from.z};
    float dx = to.x - eye.x;
    float dy = (to.y + 1.0f) - eye.y;
    float dz = to.z - eye.z;
    const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (len < 1e-4f)
        return true;
    const Vec3 dir{dx / len, dy / len, dz / len};
    const uint32_t visionBlock = static_cast<uint32_t>(g_colVisionBlock.Get());
    return g_HasLineOfSight(&eye, &dir, 360.0f, enemy, visionBlock, false);
}

float NearestThreatDistSq(const void* self)
{
    struct Candidate {
        const void* enemy;
        float distSq;
    };
    constexpr int kMaxCandidates = 8;
    Candidate candidates[kMaxCandidates];
    int count = 0;
    const Vec3 p = g_origin(self);
    const bool hasForward = g_entityForward.Resolved();
    const Vec3 fwd = hasForward ? g_entityForward(self) : Vec3{0.0f, 0.0f, 0.0f};
    const float fwdLen = std::sqrt(fwd.x * fwd.x + fwd.z * fwd.z);
    EachHuman([&](void* other) {
        if (other == self || !IsRetentionCandidate(other))
            return true;
        void* tmpl = g_entityTemplate(other);
        if (!tmpl || g_humanType(tmpl) != g_badguy.Get())
            return true;
        const Vec3 q = g_origin(other);
        const float dx = q.x - p.x;
        const float dz = q.z - p.z;
        const float d = dx * dx + dz * dz;
        const bool surrendered = (g_isSurrendered.Resolved() && g_isSurrendered(other)) ||
                                 (g_isControlable.Resolved() && g_isControlable(other));
        float limit = g_closeExitSq;
        if (surrendered) {
            limit = g_closeRangeSq;
            const float len = std::sqrt(d);
            if (!hasForward || fwdLen < 1e-4f || len < 1e-4f)
                return true;
            if ((fwd.x * dx + fwd.z * dz) / (fwdLen * len) < kSurrenderFacingDot)
                return true;
        }
        if (d > limit)
            return true;
        if (count < kMaxCandidates) {
            candidates[count++] = {other, d};
        } else {
            int farthest = 0;
            for (int i = 1; i < count; ++i) {
                if (candidates[i].distSq > candidates[farthest].distSq)
                    farthest = i;
            }
            if (d < candidates[farthest].distSq)
                candidates[farthest] = {other, d};
        }
        return true;
    });
    for (int i = 0; i < count; ++i) {
        for (int j = i + 1; j < count; ++j) {
            if (candidates[j].distSq < candidates[i].distSq) {
                Candidate tmp = candidates[i];
                candidates[i] = candidates[j];
                candidates[j] = tmp;
            }
        }
    }
    for (int i = 0; i < count; ++i) {
        if (HasLineOfSightTo(self, candidates[i].enemy))
            return candidates[i].distSq;
    }
    return 1e30f;
}

bool NearMovementObstacle(const void* self, float radius)
{
    if (!g_pGameCommon.Resolved() || !g_pPathfinder.Resolved() || !g_lineHitsAny.Resolved() ||
        !g_colMovementBlock.Resolved() || !g_origin.Resolved())
        return false;
    void* game = *g_pGameCommon;
    if (!game)
        return false;
    void* pathfinder = g_pPathfinder(game);
    if (!pathfinder)
        return false;
    const Vec3 p = g_origin(self);
    const Vec2 from{p.x, p.z};
    const Vec2 dirs[4] = {{1.0f, 0.0f}, {-1.0f, 0.0f}, {0.0f, 1.0f}, {0.0f, -1.0f}};
    const uint32_t mask = static_cast<uint32_t>(g_colMovementBlock.Get());
    for (const Vec2& d : dirs) {
        const Vec2 to{from.x + d.x * radius, from.y + d.y * radius};
        if (g_lineHitsAny(pathfinder, from, to, mask))
            return true;
    }
    return false;
}

CoverCacheEntry* FindCoverEntry(const void* human)
{
    for (CoverCacheEntry& entry : g_coverCache) {
        if (entry.human == human)
            return &entry;
    }
    return nullptr;
}

bool ShouldUseCoverStanceImpl(const void* human)
{
    if (!g_wallCover || g_poseStyle != PoseStyle::V2 || g_mode == RetentionMode::Off || !human)
        return false;
    if (!g_pGameCommon.Resolved() || !g_pPathfinder.Resolved() || !g_lineHitsAny.Resolved() ||
        !g_colMovementBlock.Resolved() || !g_origin.Resolved())
        return false;
    constexpr float kEnterRadius = 0.55f;
    constexpr float kExitRadius = 0.80f;
    CoverCacheEntry* entry = FindCoverEntry(human);
    if (!entry) {
        for (CoverCacheEntry& slot : g_coverCache) {
            if (!slot.human) {
                entry = &slot;
                entry->human = human;
                entry->inCover = false;
                break;
            }
        }
    }
    if (!entry)
        return NearMovementObstacle(human, kEnterRadius);
    if (entry->inCover) {
        if (!NearMovementObstacle(human, kExitRadius))
            entry->inCover = false;
    } else if (NearMovementObstacle(human, kEnterRadius)) {
        entry->inCover = true;
    }
    return entry->inCover;
}

TargetChoice* FindChoice(const void* human)
{
    for (TargetChoice& choice : g_targetChoice) {
        if (choice.human == human)
            return &choice;
    }
    return nullptr;
}

void SetChoice(const void* human, const void* target)
{
    TargetChoice* choice = FindChoice(human);
    if (!choice) {
        for (TargetChoice& slot : g_targetChoice) {
            if (!slot.human) {
                choice = &slot;
                choice->human = human;
                break;
            }
        }
    }
    if (choice)
        choice->target = target;
}

void ClearChoice(const void* human)
{
    if (TargetChoice* choice = FindChoice(human)) {
        choice->human = nullptr;
        choice->target = nullptr;
    }
}

ClearanceState* FindClearance(const void* human)
{
    for (ClearanceState& state : g_clearance) {
        if (state.human == human)
            return &state;
    }
    return nullptr;
}

ClearanceState* AcquireClearance(const void* human)
{
    if (ClearanceState* state = FindClearance(human))
        return state;
    for (ClearanceState& state : g_clearance) {
        if (!state.human) {
            state.human = human;
            state.hold = 0;
            state.side = 1.0f;
            return &state;
        }
    }
    return nullptr;
}

void ClearClearance(const void* human)
{
    if (ClearanceState* state = FindClearance(human))
        *state = ClearanceState{};
}

void ResolveSet(StanceSetInfo& entry)
{
    if (entry.tried)
        return;
    entry.tried = true;
    if (g_GetAnimationSet) {
        HashedString hs{entry.name, entry.hash, 0};
        entry.set = LookupSet(hs);
    }
    if (!entry.set && !entry.logged) {
        entry.logged = true;
        g_api->Log("animation set '%s' is not loaded", entry.name);
    }
}

const StanceSetInfo* TrySet(int index)
{
    StanceSetInfo& entry = g_sets[index];
    ResolveSet(entry);
    return entry.set ? &entry : nullptr;
}
} // namespace

bool SurrenderedAimDirection(const void* self, Vec3* dir)
{
    if (!g_surrenderedAim) {
        ClearChoice(self);
        ClearClearance(self);
        return false;
    }
    if (!self || !dir || !g_entityForward.Resolved())
        return false;
    const Vec3 fwd = g_entityForward(self);
    const float fwdLen = std::sqrt(fwd.x * fwd.x + fwd.z * fwd.z);
    if (fwdLen < 1e-4f)
        return false;

    struct TargetCand {
        const void* human;
        float score;
    };
    TargetCand cands[8];
    int candCount = 0;
    struct FriendCand {
        Vec3 pos;
    };
    FriendCand friends[8];
    int friendCount = 0;
    constexpr float kClearRadiusSq = 5.0f * 5.0f;
    const Vec3 p = g_origin(self);
    bool nearbyThreat = false;
    EachHuman([&](void* other) {
        if (other == self || nearbyThreat || g_health(other) <= 0.0f)
            return true;
        void* tmpl = g_entityTemplate(other);
        if (!tmpl)
            return true;
        const int type = g_humanType(tmpl);
        const Vec3 q = g_origin(other);
        const float dx = q.x - p.x;
        const float dz = q.z - p.z;
        const float distSq = dx * dx + dz * dz;
        if (type == g_goodguy.Get()) {
            if (g_teammateClearance && distSq <= kTeammateClearRangeSq && friendCount < 8)
                friends[friendCount++].pos = q;
            return true;
        }
        if (type != g_badguy.Get())
            return true;
        const bool surrendered = (g_isSurrendered.Resolved() && g_isSurrendered(other)) ||
                                 (g_isControlable.Resolved() && g_isControlable(other));
        const bool hidden = g_hiddenInFOW.Resolved() && g_hiddenInFOW(other);
        if (!surrendered) {
            if (!hidden && distSq <= kClearRadiusSq) {
                nearbyThreat = true;
                return false;
            }
            return true;
        }
        if (hidden || distSq < 1e-6f || distSq > g_closeRangeSq)
            return true;
        if (!HasLineOfSightTo(self, other))
            return true;
        const float dist = std::sqrt(distSq);
        const float facingDot = (fwd.x * dx + fwd.z * dz) / (fwdLen * dist);
        if (facingDot < kSurrenderFacingDot)
            return true;
        const float clampedDot = facingDot > 1.0f ? 1.0f : facingDot;
        const float score = dist + std::acos(clampedDot) * 1.2f;
        if (candCount < 8) {
            cands[candCount++] = {other, score};
        } else {
            int worst = 0;
            for (int i = 1; i < candCount; ++i) {
                if (cands[i].score > cands[worst].score)
                    worst = i;
            }
            if (score < cands[worst].score)
                cands[worst] = {other, score};
        }
        return true;
    });
    if (nearbyThreat || candCount == 0) {
        ClearChoice(self);
        ClearClearance(self);
        return false;
    }

    int best = 0;
    for (int i = 1; i < candCount; ++i) {
        if (cands[i].score < cands[best].score)
            best = i;
    }
    if (const TargetChoice* existing = FindChoice(self)) {
        if (existing->target && existing->target != cands[best].human) {
            for (int i = 0; i < candCount; ++i) {
                if (cands[i].human == existing->target) {
                    if (cands[best].score >= cands[i].score * 0.85f)
                        best = i;
                    break;
                }
            }
        }
    }
    const void* chosen = cands[best].human;
    SetChoice(self, chosen);

    const Vec3 q = g_origin(chosen);
    const float dx = q.x - p.x;
    const float dz = q.z - p.z;
    const float len = std::sqrt(dx * dx + dz * dz);
    if (len < 1e-4f)
        return false;
    const float ax = dx / len;
    const float az = dz / len;

    bool needClear = false;
    float clearSide = 1.0f;
    float nearestFriendSq = kTeammateClearRangeSq + 1.0f;
    if (g_teammateClearance) {
        for (int i = 0; i < friendCount; ++i) {
            const float fx = friends[i].pos.x - p.x;
            const float fz = friends[i].pos.z - p.z;
            const float dsq = fx * fx + fz * fz;
            if (dsq < 0.01f)
                continue;
            const float along = ax * fx + az * fz;
            if (along <= 0.0f)
                continue;
            const float flen = std::sqrt(dsq);
            if (along / flen < kTeammateClearCos)
                continue;
            if (dsq < nearestFriendSq) {
                nearestFriendSq = dsq;
                needClear = true;
                const float cross = ax * fz - az * fx;
                clearSide = cross >= 0.0f ? -1.0f : 1.0f;
            }
        }
    }
    ClearanceState* clearance = FindClearance(self);
    bool clearanceActive = false;
    float side = 1.0f;
    if (needClear) {
        clearance = AcquireClearance(self);
        if (clearance) {
            clearance->hold = 18;
            clearance->side = clearSide;
            side = clearance->side;
        } else {
            side = clearSide;
        }
        clearanceActive = true;
    } else if (clearance && clearance->hold > 0) {
        --clearance->hold;
        side = clearance->side;
        clearanceActive = true;
    }

    float yawRad = 0.0f;
    float pitchRad = -0.17453293f; // -10 deg
    if (clearanceActive) {
        yawRad = side * 0.20943951f; // 12 deg away from the teammate
        pitchRad = -0.38397244f;     // -22 deg
    }
    const float cy = std::cos(yawRad);
    const float sy = std::sin(yawRad);
    float hx = ax * cy - az * sy;
    float hz = ax * sy + az * cy;
    const float hlen = std::sqrt(hx * hx + hz * hz);
    if (hlen > 1e-4f) {
        hx /= hlen;
        hz /= hlen;
    } else {
        hx = ax;
        hz = az;
    }
    const float cp = std::cos(pitchRad);
    dir->x = hx * cp;
    dir->y = std::sin(pitchRad);
    dir->z = hz * cp;
    return true;
}

void InitStanceHashes()
{
    g_styleSeed = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    g_pistolHash = Fnv1a("pistol");
    for (StanceSetInfo& entry : g_sets) {
        entry.hash = Fnv1a(entry.name);
        entry.set = nullptr;
        entry.tried = false;
        entry.logged = false;
    }
    for (PistolFamilyCacheEntry& entry : g_pistolFamilyCache)
        entry = PistolFamilyCacheEntry{};
    g_pistolFamilyCacheNext = 0;
    for (CoverCacheEntry& entry : g_coverCache)
        entry = CoverCacheEntry{};
    for (TargetChoice& choice : g_targetChoice)
        choice = TargetChoice{};
    for (ClearanceState& state : g_clearance)
        state = ClearanceState{};
    for (PostPushState& state : g_postPush)
        state = PostPushState{};
    g_loggedPostPushAim = false;
}

const void* LookupSet(const HashedString& hs)
{
    return g_GetAnimationSet(nullptr, nullptr, hs);
}

const StanceSetInfo* GetStanceSet(StanceTier tier, MeleeVariant variant, bool cover)
{
    if (tier == StanceTier::None)
        return nullptr;
    const int desiredOff = variant == MeleeVariant::Base ? 2 : (variant == MeleeVariant::Whip ? 1 : 0);
    auto tryPose = [&](int blockFist) -> const StanceSetInfo* {
        if (const StanceSetInfo* s = TrySet(blockFist + desiredOff))
            return s;
        if (desiredOff != 0) {
            if (const StanceSetInfo* s = TrySet(blockFist))
                return s;
        }
        return nullptr;
    };
    if (cover && g_poseStyle == PoseStyle::V2) {
        if (const StanceSetInfo* s = tryPose(kV2CoverFist))
            return s;
    }
    const int poseBase = g_poseStyle == PoseStyle::V2 ? kV2Fist : kClassicFist;
    if (const StanceSetInfo* s = tryPose(poseBase))
        return s;
    if (g_poseStyle == PoseStyle::V2) {
        if (const StanceSetInfo* s = tryPose(kClassicFist))
            return s;
    }
    return nullptr;
}

StanceTier StanceTierOfSet(const void* set)
{
    if (!set)
        return StanceTier::None;
    for (int i = 0; i < kSetCount; ++i) {
        if (g_sets[i].set && g_sets[i].set == set)
            return StanceTier::Lock;
    }
    return StanceTier::None;
}

StanceTier EvaluateStanceTier(const void* human, StanceTier currentTier, float* distSqOut)
{
    if (distSqOut)
        *distSqOut = -1.0f;
    if (g_mode == RetentionMode::Off)
        return StanceTier::None;
    if (g_mode == RetentionMode::Always)
        return StanceTier::Lock;
    if (!human)
        return StanceTier::None;
    const float d = NearestThreatDistSq(human);
    if (distSqOut)
        *distSqOut = d;
    if (currentTier == StanceTier::Lock)
        return d <= g_closeExitSq ? StanceTier::Lock : StanceTier::None;
    return d <= g_closeRangeSq ? StanceTier::Lock : StanceTier::None;
}

MeleeVariant TrooperMeleeVariant(const void* human)
{
    if (g_meleeStyle == MeleeStyle::Off || g_meleeChance <= 0.0f)
        return MeleeVariant::Base;
    if (g_meleeChance < 100.0f && StyleUnit(human, 2) * 100.0f >= g_meleeChance)
        return MeleeVariant::Base;
    if (g_meleeStyle == MeleeStyle::Whip)
        return MeleeVariant::Whip;
    if (g_meleeStyle == MeleeStyle::Fist)
        return MeleeVariant::Fist;
    return StyleBit(human, 1) ? MeleeVariant::Whip : MeleeVariant::Fist;
}

bool ShouldUseCoverStance(const void* human)
{
    return ShouldUseCoverStanceImpl(human);
}

bool IsMeleeCommandActive(const void* human)
{
    if (!human || !g_currentCommand.Resolved() || !g_cmdMelee.Resolved())
        return false;
    return g_currentCommand(human) == static_cast<int>(g_cmdMelee.Get());
}

namespace {
PostPushState* FindPostPushState(const void* human)
{
    for (PostPushState& state : g_postPush) {
        if (state.human == human)
            return &state;
    }
    return nullptr;
}
} // namespace

void NotifyMeleeQueued(const void* serverHuman)
{
    if (!g_postPushAim || !serverHuman || g_mode == RetentionMode::Off)
        return;
    if (!IsGoodGuyHuman(serverHuman))
        return;
    void* matched = nullptr;
    if (g_entityId.Resolved()) {
        const uint32_t wantedId = g_entityId(serverHuman);
        if (wantedId != 0) {
            EachHuman([&](void* other) {
                if (!IsGoodGuyHuman(other) || g_health(other) <= 0.0f)
                    return true;
                if (g_entityId.Resolved() && g_entityId(other) == wantedId) {
                    matched = other;
                    return false;
                }
                return true;
            });
        }
    }
    if (!matched && g_origin.Resolved()) {
        const Vec3 serverPos = g_origin(serverHuman);
        float bestDistSq = 0.6f * 0.6f;
        EachHuman([&](void* other) {
            if (!IsGoodGuyHuman(other) || g_health(other) <= 0.0f)
                return true;
            const Vec3 q = g_origin(other);
            const float dx = q.x - serverPos.x;
            const float dz = q.z - serverPos.z;
            const float d = dx * dx + dz * dz;
            if (d < bestDistSq) {
                bestDistSq = d;
                matched = other;
            }
            return true;
        });
    }
    if (!matched)
        return;
    PostPushState* state = FindPostPushState(matched);
    if (!state) {
        for (PostPushState& slot : g_postPush) {
            if (!slot.human) {
                state = &slot;
                state->human = matched;
                break;
            }
        }
    }
    if (state) {
        const int64_t now = NowMs();
        state->startMs = now + 520;
        state->endMs = state->startMs + 400;
        state->deferCount = 0;
        state->started = false;
    }
}

void ClearPostPushAimState(const void* human)
{
    if (PostPushState* state = FindPostPushState(human))
        *state = PostPushState{};
}

void ResetAimEnhancementState(const void* human)
{
    ClearChoice(human);
    ClearClearance(human);
    ClearPostPushAimState(human);
}

bool PostPushAimBusy(const void* self)
{
    if (!g_postPushAim || !self || g_mode == RetentionMode::Off)
        return false;
    PostPushState* state = FindPostPushState(self);
    if (!state || state->endMs == 0)
        return false;
    if (NowMs() >= state->endMs) {
        *state = PostPushState{};
        return false;
    }
    return true;
}

bool PostPushAimDirection(const void* self, Vec3* dir)
{
    if (!g_postPushAim || !self || !dir || g_mode == RetentionMode::Off)
        return false;
    PostPushState* state = FindPostPushState(self);
    if (!state || state->endMs == 0)
        return false;
    const int64_t now = NowMs();
    if (now < state->startMs)
        return false;
    if (!state->started && IsMeleeCommandActive(self)) {
        if (state->deferCount >= 4) {
            *state = PostPushState{};
            return false;
        }
        state->startMs = now + 50;
        state->endMs = state->startMs + 400;
        ++state->deferCount;
        return false;
    }
    state->started = true;
    if (now >= state->endMs) {
        state->human = nullptr;
        state->startMs = 0;
        state->endMs = 0;
        state->started = false;
        return false;
    }
    const Vec3 p = g_origin(self);
    void* best = nullptr;
    float bestDistSq = 2.8f * 2.8f;
    EachHuman([&](void* other) {
        if (other == self || g_health(other) <= 0.0f)
            return true;
        void* tmpl = g_entityTemplate(other);
        if (!tmpl || g_humanType(tmpl) != g_badguy.Get())
            return true;
        if (g_hiddenInFOW.Resolved() && g_hiddenInFOW(other))
            return true;
        const Vec3 q = g_origin(other);
        const float dx = q.x - p.x;
        const float dz = q.z - p.z;
        const float distSq = dx * dx + dz * dz;
        if (distSq < bestDistSq && HasLineOfSightTo(self, other)) {
            bestDistSq = distSq;
            best = other;
        }
        return true;
    });
    if (!best) {
        state->human = nullptr;
        state->startMs = 0;
        state->endMs = 0;
        state->started = false;
        return false;
    }
    const Vec3 q = g_origin(best);
    const Vec3 aim{q.x - p.x, (q.y + 1.0f) - (p.y + 1.8f), q.z - p.z};
    const float len = std::sqrt(aim.x * aim.x + aim.y * aim.y + aim.z * aim.z);
    if (len < 1e-4f)
        return false;
    dir->x = aim.x / len;
    dir->y = aim.y / len;
    dir->z = aim.z / len;
    if (!g_loggedPostPushAim) {
        g_loggedPostPushAim = true;
        g_api->Log("post-push aim active");
    }
    return true;
}

bool IsGoodGuyHuman(const void* human)
{
    if (!human)
        return false;
    void* tmpl = g_entityTemplate(human);
    return tmpl && g_humanType(tmpl) == g_goodguy.Get();
}

bool IsPistolFamilyHashed(const HashedString& hs)
{
    if (!hs.m_hash || !hs.m_pString)
        return false;
    if (hs.m_hash == g_pistolHash)
        return true;
    for (const PistolFamilyCacheEntry& entry : g_pistolFamilyCache) {
        if (entry.hash == hs.m_hash)
            return entry.isPistol;
    }
    HashedString copy{hs.m_pString, hs.m_hash, 0};
    const bool isPistol = IsPistolFamily(LookupSet(copy), 0);
    g_pistolFamilyCache[g_pistolFamilyCacheNext] = PistolFamilyCacheEntry{hs.m_hash, isPistol};
    g_pistolFamilyCacheNext = (g_pistolFamilyCacheNext + 1) % kPistolFamilyCacheEntries;
    return isPistol;
}

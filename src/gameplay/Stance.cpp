#include "gameplay/Stance.h"

#include <chrono>
#include <cmath>

#include "gameplay/Settings.h"

uint32_t g_pistolHash = 0;
uint32_t g_rifleHash = 0;

namespace {
constexpr float kSurrenderFacingDot = 0.93969262f; // cos(20 deg): only aim/retain surrendered targets near body facing
constexpr float kTeammateClearCos = 0.92718385f;  // cos(22 deg)
constexpr float kTeammateClearRangeSq = 3.0f * 3.0f;
constexpr int kPistolFamilyCacheEntries = 16;
constexpr int kCoverCacheSlots = 32;
constexpr int kSnapshotEnemySlots = 256;
constexpr int kSnapshotAllySlots = 64;
constexpr int kTrooperStateSlots = 64;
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
    kRifleHip,
    kRiflePort,
    kSetCount
};
constexpr int kAimTableSlots = 16;
struct PistolFamilyCacheEntry {
    uint32_t hash = 0;
    bool isPistol = false;
};
PistolFamilyCacheEntry g_pistolFamilyCache[kPistolFamilyCacheEntries]{};
int g_pistolFamilyCacheNext = 0;
uint64_t g_styleSeed = 0;
struct SnapshotEnemy {
    const void* human = nullptr;
    Vec3 pos{};
    bool surrendered = false;
};
struct SnapshotAlly {
    const void* human = nullptr;
    Vec3 pos{};
};
struct TrooperStanceCache {
    const void* human = nullptr;
    StanceTier tier = StanceTier::None;
    const StanceSetInfo* info = nullptr;
    uint32_t lastSeen = 0;
    bool valid = false;
};
SnapshotEnemy g_snapshotEnemies[kSnapshotEnemySlots]{};
int g_snapshotEnemiesUsed = 0;
int g_snapshotSurrenderedCount = 0;
int g_snapshotActiveEnemyCount = 0;
constexpr int kDoorWindowActionSlots = 32;
struct DoorWindowActionMarker {
    uint32_t ownerId = 0;
    int actionType = 0;
    Vec3 origin{};
};
DoorWindowActionMarker g_doorWindowActions[kDoorWindowActionSlots]{};
int g_doorWindowActionCount = 0;
constexpr int kWindowLatchSlots = 64;
struct WindowLatch {
    const void* human = nullptr;
    Vec3 pos{};
    uint32_t lastFrame = 0;
    bool valid = false;
};
WindowLatch g_windowLatch[kWindowLatchSlots]{};
SnapshotAlly g_snapshotAllies[kSnapshotAllySlots]{};
int g_snapshotAlliesUsed = 0;
TrooperStanceCache g_trooperStance[kTrooperStateSlots]{};
uint32_t g_frameSerial = 0;

struct CoverCacheEntry {
    const void* human = nullptr;
    bool inCover = false;
    bool hasPos = false;
    float lastX = 0.0f;
    float lastZ = 0.0f;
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
    {"rifle_retention_hip", 0, nullptr, false, false},
    {"rifle_retention_port", 0, nullptr, false, false},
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

bool HasLineOfSightFrom(const Vec3& from, const void* enemy, const Vec3& to)
{
    if (!g_HasLineOfSight)
        return true;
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
        const SnapshotEnemy* enemy;
        float distSq;
    };
    constexpr int kMaxCandidates = 8;
    Candidate candidates[kMaxCandidates];
    int count = 0;
    const Vec3 p = g_origin(self);
    const bool hasForward = g_entityForward.Resolved();
    const Vec3 fwd = hasForward ? g_entityForward(self) : Vec3{0.0f, 0.0f, 0.0f};
    const float fwdLen = std::sqrt(fwd.x * fwd.x + fwd.z * fwd.z);
    for (int i = 0; i < g_snapshotEnemiesUsed; ++i) {
        const SnapshotEnemy& e = g_snapshotEnemies[i];
        if (e.human == self)
            continue;
        const Vec3& q = e.pos;
        const float dx = q.x - p.x;
        const float dz = q.z - p.z;
        const float d = dx * dx + dz * dz;
        float limit = g_closeExitSq;
        if (e.surrendered) {
            limit = g_closeRangeSq;
            const float len = std::sqrt(d);
            if (!hasForward || fwdLen < 1e-4f || len < 1e-4f)
                continue;
            if ((fwd.x * dx + fwd.z * dz) / (fwdLen * len) < kSurrenderFacingDot)
                continue;
        }
        if (d > limit)
            continue;
        if (count < kMaxCandidates) {
            candidates[count++] = {&e, d};
        } else {
            int farthest = 0;
            for (int j = 1; j < count; ++j) {
                if (candidates[j].distSq > candidates[farthest].distSq)
                    farthest = j;
            }
            if (d < candidates[farthest].distSq)
                candidates[farthest] = {&e, d};
        }
    }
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
        const SnapshotEnemy* enemy = candidates[i].enemy;
        if (HasLineOfSightFrom(p, enemy->human, enemy->pos))
            return candidates[i].distSq;
    }
    return 1e30f;
}

bool NearMovementObstacleAt(const Vec3& p, float radius)
{
    if (!g_pGameCommon.Resolved() || !g_pPathfinder.Resolved() || !g_lineHitsAny.Resolved() ||
        !g_colMovementBlock.Resolved())
        return false;
    void* game = *g_pGameCommon;
    if (!game)
        return false;
    void* pathfinder = g_pPathfinder(game);
    if (!pathfinder)
        return false;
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

bool NearCoverObstacleCached(const void* human)
{
    if (!g_pGameCommon.Resolved() || !g_pPathfinder.Resolved() || !g_lineHitsAny.Resolved() ||
        !g_colMovementBlock.Resolved() || !g_origin.Resolved() || !human)
        return false;
    constexpr float kEnterRadius = 0.55f;
    constexpr float kExitRadius = 0.80f;
    constexpr float kPositionEpsilonSq = 0.15f * 0.15f;
    const Vec3 pos = g_origin(human);
    CoverCacheEntry* entry = FindCoverEntry(human);
    if (!entry) {
        for (CoverCacheEntry& slot : g_coverCache) {
            if (!slot.human) {
                entry = &slot;
                entry->human = human;
                entry->inCover = false;
                entry->hasPos = false;
                break;
            }
        }
    }
    if (!entry)
        return NearMovementObstacleAt(pos, kEnterRadius);
    if (entry->hasPos) {
        const float dx = pos.x - entry->lastX;
        const float dz = pos.z - entry->lastZ;
        if (dx * dx + dz * dz <= kPositionEpsilonSq)
            return entry->inCover;
    }
    if (entry->inCover) {
        if (!NearMovementObstacleAt(pos, kExitRadius))
            entry->inCover = false;
    } else if (NearMovementObstacleAt(pos, kEnterRadius)) {
        entry->inCover = true;
    }
    entry->lastX = pos.x;
    entry->lastZ = pos.z;
    entry->hasPos = true;
    return entry->inCover;
}

bool ShouldUseCoverStanceImpl(const void* human)
{
    if (!g_wallCover || g_poseStyle != PoseStyle::V2 || g_mode == RetentionMode::Off || !human)
        return false;
    return NearCoverObstacleCached(human);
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
    if (g_snapshotSurrenderedCount == 0) {
        ClearChoice(self);
        ClearClearance(self);
        return false;
    }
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
    if (g_teammateClearance) {
        for (int i = 0; i < g_snapshotAlliesUsed; ++i) {
            const SnapshotAlly& ally = g_snapshotAllies[i];
            if (ally.human == self || g_health(ally.human) <= 0.0f)
                continue;
            const float dx = ally.pos.x - p.x;
            const float dz = ally.pos.z - p.z;
            const float distSq = dx * dx + dz * dz;
            if (distSq <= kTeammateClearRangeSq && friendCount < 8)
                friends[friendCount++].pos = ally.pos;
        }
    }
    for (int i = 0; i < g_snapshotEnemiesUsed; ++i) {
        const SnapshotEnemy& e = g_snapshotEnemies[i];
        if (g_health(e.human) <= 0.0f)
            continue;
        if (g_hiddenInFOW.Resolved() && g_hiddenInFOW(e.human))
            continue;
        const Vec3& q = e.pos;
        const float dx = q.x - p.x;
        const float dz = q.z - p.z;
        const float distSq = dx * dx + dz * dz;
        if (!e.surrendered) {
            if (distSq <= kClearRadiusSq) {
                nearbyThreat = true;
                break;
            }
            continue;
        }
        if (distSq < 1e-6f || distSq > g_closeRangeSq)
            continue;
        if (!HasLineOfSightFrom(p, e.human, q))
            continue;
        const float dist = std::sqrt(distSq);
        const float facingDot = (fwd.x * dx + fwd.z * dz) / (fwdLen * dist);
        if (facingDot < kSurrenderFacingDot)
            continue;
        const float clampedDot = facingDot > 1.0f ? 1.0f : facingDot;
        const float score = dist + std::acos(clampedDot) * 1.2f;
        if (candCount < 8) {
            cands[candCount++] = {e.human, score};
        } else {
            int worst = 0;
            for (int j = 1; j < candCount; ++j) {
                if (cands[j].score > cands[worst].score)
                    worst = j;
            }
            if (score < cands[worst].score)
                cands[worst] = {e.human, score};
        }
    }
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

bool IsDoorWindowActionType(int type)
{
    const dk2ml::Enum* actions[] = {
        &g_actionJumpOverObstacle, &g_actionJumpThroughWindow, &g_actionDoorKick, &g_actionDoorOpen,
        &g_actionDoorClose,        &g_actionCrowbar,          &g_actionDynamicHammer, &g_actionPickLock,
        &g_actionPickLockMachine,  &g_actionWindowClear,      &g_actionBreacherShotgun, &g_actionTecTorch,
        &g_actionWaitForGoCode,    &g_actionWaitForSync,      &g_actionInteract};
    for (const dk2ml::Enum* action : actions) {
        if (action->Resolved() && type == static_cast<int>(action->Get()))
            return true;
    }
    return false;
}

void RefreshFrameSnapshot()
{
    ++g_frameSerial;
    g_snapshotEnemiesUsed = 0;
    g_snapshotSurrenderedCount = 0;
    g_snapshotActiveEnemyCount = 0;
    g_snapshotAlliesUsed = 0;
    g_doorWindowActionCount = 0;
    if (!g_origin.Resolved() || !g_entityTemplate.Resolved() || !g_humanType.Resolved())
        return;
    EachHuman([&](void* human) {
        if (!human || g_health(human) <= 0.0f)
            return true;
        void* tmpl = g_entityTemplate(human);
        if (!tmpl)
            return true;
        const int type = g_humanType(tmpl);
        if (type == g_goodguy.Get()) {
            if (g_snapshotAlliesUsed < kSnapshotAllySlots) {
                SnapshotAlly& ally = g_snapshotAllies[g_snapshotAlliesUsed++];
                ally.human = human;
                ally.pos = g_origin(human);
            }
            return true;
        }
        if (g_mode == RetentionMode::Off || type != g_badguy.Get())
            return true;
        if (g_hiddenInFOW.Resolved() && g_hiddenInFOW(human))
            return true;
        if (g_snapshotEnemiesUsed >= kSnapshotEnemySlots)
            return true;
        SnapshotEnemy& enemy = g_snapshotEnemies[g_snapshotEnemiesUsed++];
        enemy.human = human;
        enemy.pos = g_origin(human);
        enemy.surrendered = (g_isSurrendered.Resolved() && g_isSurrendered(human)) ||
                            (g_isControlable.Resolved() && g_isControlable(human));
        if (enemy.surrendered)
            ++g_snapshotSurrenderedCount;
        else
            ++g_snapshotActiveEnemyCount;
        return true;
    });
    if (g_actionWPList && g_awpHead.Resolved() && g_awpNext.Resolved() && g_awpOwner.Resolved() &&
        g_actionWPData.Resolved()) {
        void* list = g_actionWPList.Address();
        void* sentinel = g_awpHead(list);
        void* node = g_awpNext(list);
        for (int i = 0; node && node != sentinel && i < 1024; ++i) {
            void* awp = g_awpOwner(node);
            node = g_awpNext(node);
            if (!awp)
                continue;
            const ActionWPData& action = g_actionWPData(awp);
            if (!IsDoorWindowActionType(action.type))
                continue;
            if (g_doorWindowActionCount < kDoorWindowActionSlots) {
                DoorWindowActionMarker& marker = g_doorWindowActions[g_doorWindowActionCount++];
                marker.ownerId = action.ownerId;
                marker.actionType = action.type;
                marker.origin = action.origin;
            }
        }
    }
}

int FrameGoodGuyCount()
{
    return g_snapshotAlliesUsed;
}

const void* FrameGoodGuyAt(int index)
{
    if (index < 0 || index >= g_snapshotAlliesUsed)
        return nullptr;
    return g_snapshotAllies[index].human;
}

TrooperStanceCache* FindTrooperStance(const void* human)
{
    if (!human)
        return nullptr;
    for (TrooperStanceCache& state : g_trooperStance) {
        if (state.valid && state.human == human)
            return &state;
    }
    return nullptr;
}

void SetCachedStance(const void* human, StanceTier tier, const StanceSetInfo* info)
{
    if (!human)
        return;
    constexpr uint32_t kFreshFrames = 2;
    TrooperStanceCache* state = FindTrooperStance(human);
    if (!state) {
        if (tier == StanceTier::None)
            return;
        for (TrooperStanceCache& slot : g_trooperStance) {
            if (!slot.valid || g_frameSerial - slot.lastSeen > kFreshFrames) {
                state = &slot;
                break;
            }
        }
    }
    if (!state)
        return;
    state->human = human;
    state->tier = tier;
    state->info = tier == StanceTier::Lock ? info : nullptr;
    state->lastSeen = g_frameSerial;
    state->valid = true;
}

bool GetCachedStance(const void* human, StanceTier* tierOut, const StanceSetInfo** infoOut)
{
    constexpr uint32_t kFreshFrames = 2;
    TrooperStanceCache* state = FindTrooperStance(human);
    if (!state || g_frameSerial - state->lastSeen > kFreshFrames)
        return false;
    if (tierOut)
        *tierOut = state->tier;
    if (infoOut)
        *infoOut = state->info;
    return true;
}

const StanceSetInfo* GetCachedStanceInfo(const void* human)
{
    StanceTier tier = StanceTier::None;
    const StanceSetInfo* info = nullptr;
    if (!GetCachedStance(human, &tier, &info) || tier != StanceTier::Lock)
        return nullptr;
    return info;
}

void InitStanceHashes()
{
    g_styleSeed = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    g_pistolHash = Fnv1a("pistol");
    g_rifleHash = Fnv1a("rifle");
    for (StanceSetInfo& entry : g_sets) {
        entry.hash = Fnv1a(entry.name);
        entry.set = nullptr;
        entry.tried = false;
        entry.logged = false;
    }
    for (PistolFamilyCacheEntry& entry : g_pistolFamilyCache)
        entry = PistolFamilyCacheEntry{};
    g_pistolFamilyCacheNext = 0;
    for (SnapshotEnemy& enemy : g_snapshotEnemies)
        enemy = SnapshotEnemy{};
    g_snapshotEnemiesUsed = 0;
    g_snapshotSurrenderedCount = 0;
    for (SnapshotAlly& ally : g_snapshotAllies)
        ally = SnapshotAlly{};
    g_snapshotAlliesUsed = 0;
    g_doorWindowActionCount = 0;
    for (WindowLatch& latch : g_windowLatch)
        latch = WindowLatch{};
    for (TrooperStanceCache& state : g_trooperStance)
        state = TrooperStanceCache{};
    g_frameSerial = 0;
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

namespace {
constexpr float kRifleAutoTeammateRangeSq = 2.0f * 2.0f;
constexpr float kRifleAutoTeammateExitRangeSq = 2.2f * 2.2f;
constexpr float kRifleAutoTeammateHalfWidth = 0.75f;
constexpr float kRifleAutoTeammateExitHalfWidth = 0.95f;
bool g_loggedRifleAutoMissingDirection = false;
bool g_loggedRifleAutoMissingCrouch = false;

bool CurrentCommandIs(const void* human, const dk2ml::Enum& command)
{
    return g_currentCommand.Resolved() && command.Resolved() &&
           g_currentCommand(human) == static_cast<int>(command.Get());
}

// Auto checks the intended aim direction immediately (m_targetAimDirection); m_aimDirection is lerped per frame and
// visibly delays stance triggers while turning.
bool GetRifleAutoDirection(const void* human, Vec3* out)
{
    if (!human || !out)
        return false;
    Vec3 v{};
    if (g_targetAimDirection.Resolved()) {
        v = g_targetAimDirection(human);
        if (v.x * v.x + v.z * v.z > 1e-4f) {
            *out = v;
            return true;
        }
    }
    if (g_aimDirection.Resolved()) {
        v = g_aimDirection(human);
        if (v.x * v.x + v.z * v.z > 1e-4f) {
            *out = v;
            return true;
        }
    }
    if (g_entityForward.Resolved()) {
        v = g_entityForward(human);
        if (v.x * v.x + v.z * v.z > 1e-4f) {
            *out = v;
            return true;
        }
    }
    return false;
}

// 2D ray corridor along the muzzle direction; geometric only so Auto stays off the raycast hot path.
bool HasTeammateInMuzzleLine(const void* self, bool exitHysteresis)
{
    if (!self || !g_origin.Resolved())
        return false;
    Vec3 dir{};
    if (!GetRifleAutoDirection(self, &dir)) {
        if (!g_targetAimDirection.Resolved() && !g_aimDirection.Resolved() && !g_entityForward.Resolved() &&
            !g_loggedRifleAutoMissingDirection) {
            g_loggedRifleAutoMissingDirection = true;
            if (g_api)
                g_api->Log("rifleStyle 'auto' disabled: missing aim/forward direction");
        }
        return false;
    }
    const float dirLen = std::sqrt(dir.x * dir.x + dir.z * dir.z);
    if (dirLen < 1e-4f)
        return false;
    const float halfWidth = exitHysteresis ? kRifleAutoTeammateExitHalfWidth : kRifleAutoTeammateHalfWidth;
    const float maxDistSq = exitHysteresis ? kRifleAutoTeammateExitRangeSq : kRifleAutoTeammateRangeSq;
    const Vec3 p = g_origin(self);
    for (int i = 0; i < g_snapshotAlliesUsed; ++i) {
        const SnapshotAlly& ally = g_snapshotAllies[i];
        if (!ally.human || ally.human == self)
            continue;
        const float dx = ally.pos.x - p.x;
        const float dz = ally.pos.z - p.z;
        if (dx * dx + dz * dz > maxDistSq)
            continue;
        const float along = (dir.x * dx + dir.z * dz) / dirLen;
        if (along <= 0.05f)
            continue;
        const float lateral = std::fabs(dir.x * dz - dir.z * dx) / dirLen;
        if (lateral <= halfWidth)
            return true;
    }
    return false;
}

bool HasVisibleActiveThreat(const void* self, bool includeAimCone)
{
    if (!self || !g_origin.Resolved() || g_snapshotActiveEnemyCount == 0)
        return false;
    Vec3 dir{};
    const bool hasDir = includeAimCone && GetRifleAutoDirection(self, &dir);
    const float dirLen = hasDir ? std::sqrt(dir.x * dir.x + dir.z * dir.z) : 0.0f;
    constexpr float kAimConeCos = 0.90630779f; // 25 deg
    constexpr float kAimConeRangeSq = 18.0f * 18.0f;
    constexpr int kMaxCandidates = 8;
    struct Candidate {
        const SnapshotEnemy* enemy;
        float distSq;
    };
    Candidate candidates[kMaxCandidates];
    int count = 0;
    const Vec3 p = g_origin(self);
    for (int i = 0; i < g_snapshotEnemiesUsed; ++i) {
        const SnapshotEnemy& e = g_snapshotEnemies[i];
        if (e.surrendered)
            continue;
        const float dx = e.pos.x - p.x;
        const float dz = e.pos.z - p.z;
        const float distSq = dx * dx + dz * dz;
        bool eligible = distSq <= g_closeExitSq;
        if (!eligible && hasDir && distSq >= 1e-6f && distSq <= kAimConeRangeSq &&
            (dir.x * dx + dir.z * dz) / (dirLen * std::sqrt(distSq)) >= kAimConeCos) {
            eligible = true;
        }
        if (!eligible)
            continue;
        if (count < kMaxCandidates) {
            candidates[count++] = {&e, distSq};
        } else {
            int farthest = 0;
            for (int j = 1; j < count; ++j) {
                if (candidates[j].distSq > candidates[farthest].distSq)
                    farthest = j;
            }
            if (distSq < candidates[farthest].distSq)
                candidates[farthest] = {&e, distSq};
        }
    }
    for (int i = 0; i < count; ++i) {
        if (HasLineOfSightFrom(p, candidates[i].enemy->human, candidates[i].enemy->pos))
            return true;
    }
    return false;
}

bool HasSurrenderedTargetInFront(const void* self, bool exitHysteresis)
{
    if (!self || g_snapshotSurrenderedCount == 0 || !g_origin.Resolved())
        return false;
    const Vec3 p = g_origin(self);
    Vec3 fwd{};
    if (!GetRifleAutoDirection(self, &fwd))
        return false;
    const float fwdLen = std::sqrt(fwd.x * fwd.x + fwd.z * fwd.z);
    if (fwdLen < 1e-4f)
        return false;
    const float facingDot = exitHysteresis ? 0.8660254f : kSurrenderFacingDot; // 30 deg exit / 20 deg enter
    const float maxDistSq = exitHysteresis ? g_closeExitSq : g_closeRangeSq;
    for (int i = 0; i < g_snapshotEnemiesUsed; ++i) {
        const SnapshotEnemy& e = g_snapshotEnemies[i];
        if (!e.surrendered)
            continue;
        const float dx = e.pos.x - p.x;
        const float dz = e.pos.z - p.z;
        const float distSq = dx * dx + dz * dz;
        if (distSq < 1e-6f || distSq > maxDistSq)
            continue;
        const float dist = std::sqrt(distSq);
        if ((fwd.x * dx + fwd.z * dz) / (fwdLen * dist) < facingDot)
            continue;
        if (HasLineOfSightFrom(p, e.human, e.pos))
            return true;
    }
    return false;
}

bool IsWindowActionType(int type)
{
    return (g_actionJumpThroughWindow.Resolved() &&
            type == static_cast<int>(g_actionJumpThroughWindow.Get())) ||
           (g_actionWindowClear.Resolved() &&
            type == static_cast<int>(g_actionWindowClear.Get()));
}

WindowLatch* FindWindowLatch(const void* human)
{
    if (!human)
        return nullptr;
    for (WindowLatch& latch : g_windowLatch) {
        if (latch.valid && latch.human == human)
            return &latch;
    }
    return nullptr;
}

void RememberWindowLatch(const void* human, const Vec3& pos)
{
    WindowLatch* target = FindWindowLatch(human);
    if (!target) {
        for (WindowLatch& latch : g_windowLatch) {
            if (!latch.valid || g_frameSerial - latch.lastFrame > 120) {
                target = &latch;
                break;
            }
        }
    }
    if (!target)
        return;
    target->human = human;
    target->pos = pos;
    target->lastFrame = g_frameSerial;
    target->valid = true;
}

bool IsNearPoint(const Vec3& a, const Vec3& b)
{
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    const float dy = a.y - b.y;
    return dx * dx + dz * dz <= 1.44f && std::fabs(dy) <= 1.5f;
}

void RefreshWindowLatchForHuman(const void* human, const Vec3& p)
{
    if (WindowLatch* existing = FindWindowLatch(human)) {
        if (!IsNearPoint(p, existing->pos)) {
            existing->valid = false;
            existing->human = nullptr;
        } else {
            existing->lastFrame = g_frameSerial;
        }
    }
    if (g_doorWindowActionCount == 0)
        return;
    const uint32_t id = g_entityId.Resolved() ? g_entityId(human) : 0;
    for (int i = 0; i < g_doorWindowActionCount; ++i) {
        const DoorWindowActionMarker& marker = g_doorWindowActions[i];
        if (!IsWindowActionType(marker.actionType))
            continue;
        const bool owned = id != 0 && marker.ownerId == id;
        if (!owned && !IsNearPoint(p, marker.origin))
            continue;
        RememberWindowLatch(human, marker.origin);
        return;
    }
}

bool HasWindowLatchNear(const void* human, const Vec3& p)
{
    WindowLatch* latch = FindWindowLatch(human);
    if (!latch)
        return false;
    if (!IsNearPoint(p, latch->pos)) {
        latch->valid = false;
        latch->human = nullptr;
        return false;
    }
    latch->lastFrame = g_frameSerial;
    return true;
}

bool HasDoorWindowActionMarker(const void* human, bool exitHysteresis)
{
    if (!human || !g_origin.Resolved())
        return false;
    const Vec3 p = g_origin(human);
    Vec3 fwd{};
    const bool hasForward = GetRifleAutoDirection(human, &fwd);
    const float fwdLen = hasForward ? std::sqrt(fwd.x * fwd.x + fwd.z * fwd.z) : 0.0f;
    const uint32_t id = g_entityId.Resolved() ? g_entityId(human) : 0;
    for (int i = 0; i < g_doorWindowActionCount; ++i) {
        const DoorWindowActionMarker& marker = g_doorWindowActions[i];
        const bool owned = id != 0 && marker.ownerId == id;
        const float dx = marker.origin.x - p.x;
        const float dz = marker.origin.z - p.z;
        const float dy = marker.origin.y - p.y;
        const float distSq = dx * dx + dz * dz;
        const bool near = distSq <= 1.44f && std::fabs(dy) <= 1.5f;
        if (!owned && !near)
            continue;
        const bool matched = exitHysteresis || !hasForward || distSq <= 1e-4f ||
                             (fwd.x * dx + fwd.z * dz) / (fwdLen * std::sqrt(distSq)) >= 0.0f;
        if (!matched)
            continue;
        if (IsWindowActionType(marker.actionType))
            RememberWindowLatch(human, marker.origin);
        return true;
    }
    return exitHysteresis && HasWindowLatchNear(human, p);
}

bool RifleAutoFiring(const void* human)
{
    if (!human)
        return false;
    if (g_justFiredWeapon.Resolved() && g_justFiredWeapon(human))
        return true;
    if (g_usingBlindfire.Resolved() && g_usingBlindfire(human))
        return true;
    if (CurrentCommandIs(human, g_cmdShoot) || CurrentCommandIs(human, g_cmdSuppression))
        return true;
    const bool ads = g_isAimingDownSights.Resolved() && g_isAimingDownSights(human);
    return HasVisibleActiveThreat(human, ads);
}
} // namespace

const StanceSetInfo* GetRifleStanceSet(const void* human)
{
    if (g_rifleStyle == RifleStyle::Off)
        return nullptr;
    if (g_rifleStyle == RifleStyle::Port)
        return TrySet(kRiflePort);
    if (g_rifleStyle == RifleStyle::Random && human && StyleBit(human, 3)) {
        if (const StanceSetInfo* port = TrySet(kRiflePort))
            return port;
    }
    return TrySet(kRifleHip);
}

const StanceSetInfo* GetRifleAutoStanceSet(const void* human, bool exitHysteresis, RifleAutoReason* reasonOut)
{
    if (reasonOut)
        *reasonOut = RifleAutoReason::None;
    if (g_mode == RetentionMode::Off || g_rifleStyle != RifleStyle::Auto || !human)
        return nullptr;
    if (!g_isCrouched.Resolved()) {
        if (!g_loggedRifleAutoMissingCrouch) {
            g_loggedRifleAutoMissingCrouch = true;
            if (g_api)
                g_api->Log("rifleStyle 'auto' disabled: missing Human_Client::m_isCrouched");
        }
        return nullptr;
    }
    const bool crouched = g_isCrouched(human);
    if (g_origin.Resolved())
        RefreshWindowLatchForHuman(human, g_origin(human));
    if (RifleAutoFiring(human)) {
        if (reasonOut)
            *reasonOut = RifleAutoReason::Firing;
        return nullptr;
    }
    if (HasSurrenderedTargetInFront(human, exitHysteresis)) {
        if (reasonOut)
            *reasonOut = RifleAutoReason::Hvt;
        return TrySet(kRifleHip);
    }
    if (HasTeammateInMuzzleLine(human, exitHysteresis)) {
        if (reasonOut)
            *reasonOut = RifleAutoReason::Teammate;
        return crouched ? TrySet(kRifleHip) : TrySet(kRiflePort);
    }
    if (HasDoorWindowActionMarker(human, exitHysteresis)) {
        if (reasonOut)
            *reasonOut = RifleAutoReason::DoorWindow;
        return crouched ? TrySet(kRifleHip) : TrySet(kRiflePort);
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
    const SnapshotEnemy* best = nullptr;
    float bestDistSq = 2.8f * 2.8f;
    for (int i = 0; i < g_snapshotEnemiesUsed; ++i) {
        const SnapshotEnemy& enemy = g_snapshotEnemies[i];
        if (g_health(enemy.human) <= 0.0f)
            continue;
        if (g_hiddenInFOW.Resolved() && g_hiddenInFOW(enemy.human))
            continue;
        const Vec3& q = enemy.pos;
        const float dx = q.x - p.x;
        const float dz = q.z - p.z;
        const float distSq = dx * dx + dz * dz;
        if (distSq < bestDistSq && HasLineOfSightFrom(p, enemy.human, q)) {
            bestDistSq = distSq;
            best = &enemy;
        }
    }
    if (!best) {
        state->human = nullptr;
        state->startMs = 0;
        state->endMs = 0;
        state->started = false;
        return false;
    }
    const Vec3& q = best->pos;
    const Vec3 aim{q.x - p.x, (q.y + 1.0f) - (p.y + 1.8f), q.z - p.z};
    const float len = std::sqrt(aim.x * aim.x + aim.y * aim.y + aim.z * aim.z);
    if (len < 1e-4f)
        return false;
    dir->x = aim.x / len;
    dir->y = aim.y / len;
    dir->z = aim.z / len;
    if (!g_loggedPostPushAim) {
        g_loggedPostPushAim = true;
        DebugLog("post-push aim active");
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

bool IsRifleFamilyHashed(const HashedString& hs)
{
    // Exact match only: shotgun/rpg/crowbar sets inherit rifle but keep vanilla support.
    return hs.m_hash != 0 && hs.m_hash == g_rifleHash;
}

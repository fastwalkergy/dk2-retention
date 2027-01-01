#include "line_of_fire/LineOfFireSensor.h"

#include <cmath>

#include "line_of_fire/LineOfFireBindings.h"

namespace {
constexpr float kEyeHeight = 1.8f;
constexpr float kChestHeight = 1.0f;
constexpr float kBlockRadius = 0.5f;
constexpr float kBlockRadiusSq = kBlockRadius * kBlockRadius;
constexpr float kHumanClearRadiusSq = 0.35f * 0.35f;
constexpr float kMinProjection = 0.05f;
constexpr float kMaxProjection = 0.95f;

struct Line2 {
    float ax = 0.0f;
    float az = 0.0f;
    float dx = 0.0f;
    float dz = 0.0f;
    float lenSq = 0.0f;
};

Line2 MakeLine(const LofVec3& from, const LofVec3& to)
{
    Line2 line;
    line.ax = from.x;
    line.az = from.z;
    line.dx = to.x - from.x;
    line.dz = to.z - from.z;
    line.lenSq = line.dx * line.dx + line.dz * line.dz;
    return line;
}

bool IsNonShootable(const void* human)
{
    if (!LofIsAlive(human))
        return false;
    if (LofIsGoodGuy(human))
        return true;
    if (LofIsBadGuy(human))
        return LofIsSurrenderedOrControlable(human);
    return true;
}

bool LineBlockedByNonShootable(const Line2& line, const LofVec3& shotOrigin, const void* shooter,
                               const void* target, int8_t* preferredSideOut)
{
    if (line.lenSq < 1e-6f)
        return false;
    const float len = std::sqrt(line.lenSq);
    const float lx = -line.dz / len;
    const float lz = line.dx / len;
    bool blocked = false;
    float lateralSum = 0.0f;
    LofHumanIter it;
    if (LofBeginHumans(&it)) {
        void* other = nullptr;
        int guard = 0;
        while (LofNextHuman(&it, &other) && guard++ < 4096) {
            if (!other || other == shooter || other == target || !IsNonShootable(other))
                continue;
            const LofVec3 p = LofOrigin(other);
            if (std::fabs(p.y - shotOrigin.y) > 1.5f)
                continue;
            const float px = p.x - line.ax;
            const float pz = p.z - line.az;
            const float t = (px * line.dx + pz * line.dz) / line.lenSq;
            if (t < kMinProjection || t > kMaxProjection)
                continue;
            const float cx = px - line.dx * t;
            const float cz = pz - line.dz * t;
            if (cx * cx + cz * cz > kBlockRadiusSq)
                continue;
            blocked = true;
            lateralSum += px * lx + pz * lz;
        }
    }
    if (preferredSideOut)
        *preferredSideOut = lateralSum >= 0.0f ? -1 : 1;
    return blocked;
}

bool CandidateNearHuman(const LofVec3& candidate, const void* shooter)
{
    LofHumanIter it;
    if (!LofBeginHumans(&it))
        return false;
    void* other = nullptr;
    int guard = 0;
    while (LofNextHuman(&it, &other) && guard++ < 4096) {
        if (!other || other == shooter || !LofIsAlive(other))
            continue;
        const LofVec3 p = LofOrigin(other);
        const float dx = p.x - candidate.x;
        const float dz = p.z - candidate.z;
        if (std::fabs(p.y - candidate.y) <= 1.5f && dx * dx + dz * dz < kHumanClearRadiusSq)
            return true;
    }
    return false;
}

bool FindForwardBlocker(const LofVec3& origin, const LofVec3& fwd, const void* shooter, const void* target,
                        void** blockerOut, LofVec3* blockerPosOut)
{
    if (blockerOut)
        *blockerOut = nullptr;
    const float len = std::sqrt(fwd.x * fwd.x + fwd.z * fwd.z);
    if (len < 0.2f)
        return false;
    const float fx = fwd.x / len;
    const float fz = fwd.z / len;
    const float lx = -fz;
    const float lz = fx;
    float bestT = 12.0f + 1.0f;
    void* best = nullptr;
    LofVec3 bestPos{};
    LofHumanIter it;
    if (!LofBeginHumans(&it))
        return false;
    void* other = nullptr;
    int guard = 0;
    while (LofNextHuman(&it, &other) && guard++ < 4096) {
        if (!other || other == shooter || other == target || !IsNonShootable(other))
            continue;
        const LofVec3 p = LofOrigin(other);
        if (std::fabs(p.y - origin.y) > 1.5f)
            continue;
        const float px = p.x - origin.x;
        const float pz = p.z - origin.z;
        const float t = px * fx + pz * fz;
        if (t < 0.4f || t > 12.0f || t >= bestT)
            continue;
        const float lateral = std::fabs(px * lx + pz * lz);
        if (lateral > kBlockRadius)
            continue;
        bestT = t;
        best = other;
        bestPos = p;
    }
    if (!best)
        return false;
    if (blockerOut)
        *blockerOut = best;
    if (blockerPosOut)
        *blockerPosOut = bestPos;
    return true;
}

void* FindHostileBehindBlocker(const LofVec3& origin, const LofVec3& blockerPos, const void* shooter)
{
    void* best = nullptr;
    float bestDistSq = 30.0f * 30.0f;
    const LofVec3 eye{origin.x, origin.y + kEyeHeight, origin.z};
    LofHumanIter it;
    if (!LofBeginHumans(&it))
        return nullptr;
    void* other = nullptr;
    int guard = 0;
    while (LofNextHuman(&it, &other) && guard++ < 4096) {
        if (!other || other == shooter || !LofIsAlive(other) || !LofIsBadGuy(other) ||
            LofIsSurrenderedOrControlable(other))
            continue;
        const LofVec3 p = LofOrigin(other);
        if (std::fabs(p.y - origin.y) > 2.0f)
            continue;
        const float dx = p.x - origin.x;
        const float dz = p.z - origin.z;
        const float distSq = dx * dx + dz * dz;
        if (distSq < 1.0f || distSq > 30.0f * 30.0f || distSq >= bestDistSq)
            continue;
        const Line2 segment = MakeLine(origin, p);
        if (segment.lenSq < 1e-4f)
            continue;
        const float bx = blockerPos.x - segment.ax;
        const float bz = blockerPos.z - segment.az;
        const float t = (bx * segment.dx + bz * segment.dz) / segment.lenSq;
        if (t < kMinProjection || t > kMaxProjection)
            continue;
        const float cx = bx - segment.dx * t;
        const float cz = bz - segment.dz * t;
        if (cx * cx + cz * cz > kBlockRadiusSq)
            continue;
        const LofVec3 chest{p.x, p.y + kChestHeight, p.z};
        if (!LofHasLineOfSight(eye, chest, other))
            continue;
        best = other;
        bestDistSq = distSq;
    }
    return best;
}
} // namespace

bool LofReadSnapshot(void* shooter, void* target, LofSnapshot* out)
{
    if (!out)
        return false;
    *out = LofSnapshot{};
    if (!LofCanDetect() || !shooter || !target || shooter == target)
        return true;

    if (!LofIsAlive(shooter) || !LofIsGoodGuy(shooter) || LofIsSurrenderedOrControlable(shooter))
        return true;
    if (!LofIsAlive(target) || !LofIsBadGuy(target) || LofIsSurrenderedOrControlable(target))
        return true;

    const LofVec3 from = LofOrigin(shooter);
    const LofVec3 to = LofOrigin(target);
    const LofVec3 eye{from.x, from.y + kEyeHeight, from.z};
    const LofVec3 chest{to.x, to.y + kChestHeight, to.z};
    if (!LofHasLineOfSight(eye, chest, target)) {
        out->targetState = LofTargetState::EnvironmentBlocked;
        return true;
    }

    const Line2 line = MakeLine(from, to);
    int8_t preferredSide = 1;
    if (LineBlockedByNonShootable(line, from, shooter, target, &preferredSide)) {
        out->targetState = LofTargetState::FriendlyBlocked;
        out->preferredSide = preferredSide;
        out->blockers = 1;
    } else {
        out->targetState = LofTargetState::Clear;
    }

    bool moving = true;
    bool standing = false;
    const bool movementOk = LofMovementState(shooter, &moving, &standing);
    out->canAct = LofCanAct() && movementOk && standing && !moving && !LofActionBlockedByState(shooter);
    return true;
}

bool LofReadSituation(void* shooter, void* hookTarget, void** targetOut, LofSnapshot* out)
{
    if (!out)
        return false;
    *out = LofSnapshot{};
    if (targetOut)
        *targetOut = nullptr;
    if (!LofCanDetect() || !shooter)
        return false;
    if (!LofIsAlive(shooter) || !LofIsGoodGuy(shooter) || LofIsSurrenderedOrControlable(shooter))
        return true;

    const bool hookTargetValid = hookTarget && LofHumanExists(hookTarget) && LofIsAlive(hookTarget) &&
                                 LofIsBadGuy(hookTarget) && !LofIsSurrenderedOrControlable(hookTarget);
    if (hookTargetValid) {
        if (targetOut)
            *targetOut = hookTarget;
        return LofReadSnapshot(shooter, hookTarget, out);
    }

    const LofVec3 origin = LofOrigin(shooter);
    const LofVec3 fwd = LofForward(shooter);
    void* blocker = nullptr;
    LofVec3 blockerPos{};
    if (!FindForwardBlocker(origin, fwd, shooter, nullptr, &blocker, &blockerPos))
        return true;

    void* hostile = FindHostileBehindBlocker(origin, blockerPos, shooter);
    if (hostile) {
        if (targetOut)
            *targetOut = hostile;
        return LofReadSnapshot(shooter, hostile, out);
    }

    out->targetState = LofTargetState::FriendlyOnly;
    out->blockers = 1;
    return true;
}

bool LofFindSidestep(void* shooter, void* target, int8_t preferredSide, LofVec3* out)
{
    if (!shooter || !target || !out || !LofCanAct())
        return false;

    const LofVec3 from = LofOrigin(shooter);
    const LofVec3 to = LofOrigin(target);
    const Line2 line = MakeLine(from, to);
    const float len = std::sqrt(line.lenSq);
    if (len < 0.25f)
        return false;
    const float lx = -line.dz / len;
    const float lz = line.dx / len;
    const LofVec3 chest{to.x, to.y + kChestHeight, to.z};

    const int8_t sideA = preferredSide >= 0 ? 1 : -1;
    const int8_t sides[2] = {sideA, static_cast<int8_t>(-sideA)};
    constexpr float kDistances[2] = {0.65f, 1.0f};
    const LofVec3 shooterEye{from.x, from.y + kEyeHeight, from.z};

    for (float dist : kDistances) {
        for (int8_t side : sides) {
            LofVec3 candidate{from.x + lx * side * dist, from.y, from.z + lz * side * dist};
            if (CandidateNearHuman(candidate, shooter))
                continue;
            const LofVec3 candidateEye{candidate.x, candidate.y + kEyeHeight, candidate.z};
            if (!LofHasLineOfSight(shooterEye, candidateEye, shooter))
                continue;
            if (!LofHasMovementPath(LofVec3{from.x, from.y + 0.9f, from.z},
                                    LofVec3{candidate.x, candidate.y + 0.9f, candidate.z}, shooter))
                continue;
            const Line2 candidateLine = MakeLine(candidate, to);
            if (LineBlockedByNonShootable(candidateLine, candidate, shooter, target, nullptr))
                continue;
            if (!LofHasLineOfSight(candidateEye, chest, target))
                continue;
            *out = candidate;
            return true;
        }
    }
    return false;
}

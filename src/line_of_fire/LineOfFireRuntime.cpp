#include "line_of_fire/LineOfFireRuntime.h"

#include <cstdint>

#include "line_of_fire/LineOfFireAction.h"
#include "line_of_fire/LineOfFireBindings.h"
#include "line_of_fire/LineOfFirePolicy.h"
#include "line_of_fire/LineOfFireSensor.h"

namespace {
constexpr int kMaxUnits = 16; // Fixed slot table; assumes controllable squad size stays below 16.
constexpr uint32_t kThrottleEvals = 6;
constexpr uint32_t kFinishCooldown = 90;
constexpr uint32_t kAbortCooldown = 300;
constexpr uint32_t kNoSpotCooldown = 120;
constexpr uint32_t kGuardRetryTicks = 30;

struct LofUnitState {
    void* human = nullptr;
    void* target = nullptr;
    LofPolicyState policy;
    uint32_t tick = 0;
    uint32_t nextEvalTick = 0;
    uint32_t guardRetryTick = 0;
    int8_t preferredSide = 1;
    bool guardedByUs = false;
};

LofUnitState g_units[kMaxUnits];
const DK2ML_API* g_lofApi = nullptr;
bool g_initialized = false;
bool g_waypointHookInstalled = false;
bool g_loggedStart = false;
bool g_loggedFinish = false;
bool g_loggedAbort = false;
bool g_loggedGuard = false;
bool g_loggedGuardRelease = false;
bool g_loggedEval = false;
bool g_loggedReached = false;
bool g_loggedGuardSkip = false;

LofUnitState* FindState(void* human)
{
    for (LofUnitState& state : g_units) {
        if (state.human == human && human)
            return &state;
    }
    return nullptr;
}

LofUnitState* AcquireState(void* human)
{
    for (LofUnitState& state : g_units) {
        if (!state.human) {
            state = LofUnitState{};
            state.human = human;
            return &state;
        }
    }
    for (LofUnitState& state : g_units) {
        if (state.human && !LofHumanExists(state.human)) {
            state = LofUnitState{};
            state.human = human;
            return &state;
        }
    }
    return nullptr;
}

void ResetState(LofUnitState* state)
{
    if (!state)
        return;
    *state = LofUnitState{};
}

void LogOnce(bool& flag, const char* message)
{
    if (flag || !g_lofApi)
        return;
    flag = true;
    g_lofApi->Log("%s", message);
}

void ClearGuard(LofUnitState* state)
{
    if (!state || !state->guardedByUs || !state->human)
        return;
    if (LofWeaponReadyOrRaising(state->human)) {
        state->guardedByUs = false;
        return;
    }
    if (!LofWeaponGuarded(state->human)) {
        state->guardedByUs = false;
        return;
    }
    if (LofSetWeaponGuard(state->human, false)) {
        state->guardedByUs = false;
        LogOnce(g_loggedGuardRelease, "line-of-fire: friendly cleared; weapon restored");
    }
}

void AbortAndCooldown(LofUnitState* state, uint32_t now, uint32_t cooldown)
{
    if (!state)
        return;
    const bool wasActive = state->policy.phase == LofPhase::Repositioning;
    ClearGuard(state);
    state->policy = LofPolicyState{};
    state->target = nullptr;
    state->preferredSide = 1;
    state->guardRetryTick = 0;
    state->policy.cooldownUntil = now + cooldown;
    if (wasActive)
        LogOnce(g_loggedAbort, "line-of-fire: reposition abandoned; vanilla fire discipline retained");
}

void FinishAndCooldown(LofUnitState* state, uint32_t now)
{
    if (!state)
        return;
    ClearGuard(state);
    state->policy = LofPolicyState{};
    state->target = nullptr;
    state->preferredSide = 1;
    state->guardRetryTick = 0;
    state->policy.cooldownUntil = now + kFinishCooldown;
    LogOnce(g_loggedFinish, "line-of-fire: firing line clear; vanilla engagement restored");
}

bool TryReposition(LofUnitState* state, void* shooter, void* target, int8_t side, uint32_t now)
{
    LofVec3 destination{};
    if (!LofFindSidestep(shooter, target, side, &destination)) {
        state->policy.cooldownUntil = now + kNoSpotCooldown;
        state->nextEvalTick = now + kNoSpotCooldown;
        return false;
    }
    if (!LofAppendSidestep(shooter, destination)) {
        state->policy.cooldownUntil = now + kNoSpotCooldown;
        state->nextEvalTick = now + kNoSpotCooldown;
        return false;
    }
    state->target = target;
    state->preferredSide = side;
    state->policy.phase = LofPhase::Repositioning;
    state->policy.sawMoving = 0;
    state->policy.evals = 0;
    state->nextEvalTick = 0;
    LogOnce(g_loggedStart, "line-of-fire: friendly blocking target; attempting short sidestep");
    return true;
}

void ApplyFriendlyOnlyGuard(LofUnitState* state, void* shooter, uint32_t now)
{
    if (!state || !LofCanGuard())
        return;
    const bool currentlyGuarded = LofWeaponGuarded(shooter);
    if (currentlyGuarded) {
        if (state->guardedByUs)
            state->guardRetryTick = 0;
        return;
    }
    if (LofIsSuppressed(shooter) || LofIsBlindfiring(shooter))
        return;
    if (now < state->guardRetryTick)
        return;
    state->guardRetryTick = now + kGuardRetryTicks;
    if (LofSetWeaponGuard(shooter, true)) {
        if (!state->guardedByUs) {
            state->guardedByUs = true;
            LogOnce(g_loggedGuard, "line-of-fire: friendly in line, no hostile behind; lowering weapon");
        }
    } else {
        LogOnce(g_loggedGuardSkip, "line-of-fire: friendly line detected; guard not applied");
    }
}
} // namespace

void LofRuntimeInit(const DK2ML_API* api, bool waypointHookInstalled)
{
    g_lofApi = api;
    g_waypointHookInstalled = waypointHookInstalled;
    g_initialized = api != nullptr;
    g_loggedStart = false;
    g_loggedFinish = false;
    g_loggedAbort = false;
    g_loggedGuard = false;
    g_loggedGuardRelease = false;
    g_loggedEval = false;
    g_loggedReached = false;
    g_loggedGuardSkip = false;
    for (LofUnitState& state : g_units)
        state = LofUnitState{};
}

void LofOnPlayerWaypointRequest(void* human)
{
    if (!human)
        return;
    LofUnitState* state = FindState(human);
    if (!state)
        return;
    if (state->policy.phase == LofPhase::Repositioning) {
        state->policy = LofPolicyState{};
        state->target = nullptr;
        state->preferredSide = 1;
        state->guardRetryTick = 0;
        state->policy.cooldownUntil = state->tick + kAbortCooldown;
        LogOnce(g_loggedAbort, "line-of-fire: player command override; reposition abandoned");
    }
    if (state->guardedByUs)
        ClearGuard(state);
}

void LofOnBrainThink(void* shooter, void* firearmTarget)
{
    if (!g_initialized || !shooter || !LofCanDetect())
        return;
    LogOnce(g_loggedReached, "line-of-fire: server update reached");
    if (!LofIsGoodGuy(shooter))
        return;

    const bool shooterValid = LofIsAlive(shooter) && !LofIsSurrenderedOrControlable(shooter);
    if (!shooterValid) {
        if (LofUnitState* state = FindState(shooter)) {
            ClearGuard(state);
            ResetState(state);
        }
        return;
    }

    LofUnitState* state = FindState(shooter);
    if (!state) {
        state = AcquireState(shooter);
        if (!state)
            return;
    }

    LogOnce(g_loggedEval, "line-of-fire: evaluation active");
    const uint32_t now = ++state->tick;
    if (state->policy.phase == LofPhase::Repositioning) {
        if (!state->target || !LofHumanExists(state->target) || !LofIsAlive(state->target) ||
            !LofIsBadGuy(state->target) || LofIsSurrenderedOrControlable(state->target)) {
            AbortAndCooldown(state, now, kFinishCooldown);
            return;
        }

        bool moving = false;
        bool standing = false;
        if (!LofMovementState(shooter, &moving, &standing)) {
            AbortAndCooldown(state, now, kAbortCooldown);
            return;
        }
        if (LofActionBlockedByState(shooter)) {
            AbortAndCooldown(state, now, kAbortCooldown);
            return;
        }
        if (moving)
            state->policy.sawMoving = 1;

        ++state->policy.evals;
        LofSnapshot snapshot{};
        const bool arrived = !moving && standing && state->policy.evals >= 3;
        if (arrived) {
            if (!LofReadSnapshot(shooter, state->target, &snapshot)) {
                AbortAndCooldown(state, now, kAbortCooldown);
                return;
            }
        } else {
            snapshot.targetState = LofTargetState::FriendlyBlocked;
        }

        LofPolicyInput input{};
        input.targetState = snapshot.targetState;
        input.actionAvailable = true;
        input.canAct = snapshot.canAct || arrived;
        input.moving = moving;
        input.standing = standing;
        input.everMoved = state->policy.sawMoving != 0;
        input.now = now;
        const LofDecision decision = LofDecide(state->policy, input);
        if (decision == LofDecision::Finish) {
            FinishAndCooldown(state, now);
        } else if (decision == LofDecision::RetryReposition) {
            const int8_t nextSide = static_cast<int8_t>(-state->preferredSide);
            state->policy.attempts = 1;
            if (!TryReposition(state, shooter, state->target, nextSide, now))
                AbortAndCooldown(state, now, kAbortCooldown);
        } else if (decision == LofDecision::Abort) {
            AbortAndCooldown(state, now, kAbortCooldown);
        }
        return;
    }

    if (now < state->nextEvalTick)
        return;
    state->nextEvalTick = now + kThrottleEvals;

    void* target = nullptr;
    LofSnapshot snapshot{};
    if (!LofReadSituation(shooter, firearmTarget ? LofTargetHumanOf(firearmTarget) : nullptr, &target, &snapshot))
        return;

    if (snapshot.targetState == LofTargetState::FriendlyOnly) {
        ApplyFriendlyOnlyGuard(state, shooter, now);
        return;
    }
    if (state->guardedByUs) {
        ClearGuard(state);
        if (state->guardedByUs)
            return;
    }

    if (snapshot.targetState != LofTargetState::FriendlyBlocked || !target)
        return;
    if (!LofCanAct() || !g_waypointHookInstalled || !snapshot.canAct)
        return;
    if (LofCooldownActive(now, state->policy.cooldownUntil))
        return;

    LofPolicyInput input{};
    input.targetState = snapshot.targetState;
    input.actionAvailable = true;
    input.canAct = snapshot.canAct;
    input.standing = true;
    input.moving = false;
    input.everMoved = false;
    input.now = now;
    if (LofDecide(state->policy, input) != LofDecision::BeginReposition)
        return;
    if (!TryReposition(state, shooter, target, snapshot.preferredSide, now))
        state->policy.phase = LofPhase::Idle;
}

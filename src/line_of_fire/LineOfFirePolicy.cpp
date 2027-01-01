#include "line_of_fire/LineOfFirePolicy.h"

namespace {
constexpr uint32_t kMaxRepositionEvals = 180;
constexpr uint32_t kArrivalMinEvals = 3;
constexpr uint32_t kStartTimeoutEvals = 60;
}

bool LofCooldownActive(uint32_t now, uint32_t cooldownUntil)
{
    return static_cast<int32_t>(now - cooldownUntil) < 0;
}

LofDecision LofDecide(const LofPolicyState& state, const LofPolicyInput& input)
{
    if (state.phase == LofPhase::Idle) {
        if (input.targetState != LofTargetState::FriendlyBlocked)
            return LofDecision::HoldVanilla;
        if (!input.actionAvailable || !input.canAct)
            return LofDecision::HoldVanilla;
        if (LofCooldownActive(input.now, state.cooldownUntil))
            return LofDecision::HoldVanilla;
        return LofDecision::BeginReposition;
    }

    if (input.targetState == LofTargetState::None || input.targetState == LofTargetState::EnvironmentBlocked)
        return LofDecision::Abort;
    if (input.targetState == LofTargetState::Clear)
        return LofDecision::Finish;

    if (state.evals > kMaxRepositionEvals)
        return LofDecision::Abort;

    if (!input.everMoved) {
        if (state.evals >= kStartTimeoutEvals) {
            if (state.attempts == 0)
                return LofDecision::RetryReposition;
            return LofDecision::Abort;
        }
        return LofDecision::HoldVanilla;
    }

    if (!input.moving && input.standing && state.evals >= kArrivalMinEvals) {
        if (state.attempts == 0)
            return LofDecision::RetryReposition;
        return LofDecision::Abort;
    }
    return LofDecision::HoldVanilla;
}

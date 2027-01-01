#pragma once

#include <cstdint>

struct LofVec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

enum class LofTargetState : uint8_t {
    None = 0,
    EnvironmentBlocked = 1,
    FriendlyBlocked = 2,
    Clear = 3,
    FriendlyOnly = 4
};

enum class LofPhase : uint8_t { Idle = 0, Repositioning = 1 };

enum class LofDecision : uint8_t { HoldVanilla = 0, BeginReposition = 1, RetryReposition = 2, Finish = 3, Abort = 4 };

struct LofPolicyState {
    LofPhase phase = LofPhase::Idle;
    uint8_t attempts = 0;
    uint8_t sawMoving = 0;
    uint32_t evals = 0;
    uint32_t cooldownUntil = 0;
};

struct LofPolicyInput {
    LofTargetState targetState = LofTargetState::None;
    bool actionAvailable = false;
    bool canAct = false;
    bool moving = false;
    bool standing = false;
    bool everMoved = false;
    uint32_t now = 0;
};

LofDecision LofDecide(const LofPolicyState& state, const LofPolicyInput& input);
bool LofCooldownActive(uint32_t now, uint32_t cooldownUntil);

#pragma once

#include "line_of_fire/LineOfFireTypes.h"

struct LofSnapshot {
    LofTargetState targetState = LofTargetState::None;
    bool canAct = false;
    int8_t preferredSide = 1;
    int8_t blockers = 0;
};

bool LofReadSnapshot(void* shooter, void* target, LofSnapshot* out);
bool LofReadSituation(void* shooter, void* hookTarget, void** targetOut, LofSnapshot* out);
bool LofFindSidestep(void* shooter, void* target, int8_t preferredSide, LofVec3* out);

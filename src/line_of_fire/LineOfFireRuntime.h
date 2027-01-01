#pragma once

#include "dk2ml.h"

void LofRuntimeInit(const DK2ML_API* api, bool waypointHookInstalled);
void LofOnBrainThink(void* shooter, void* firearmTarget);
void LofOnPlayerWaypointRequest(void* human);

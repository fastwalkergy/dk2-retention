#include "line_of_fire/LineOfFireHook.h"

#include <cstdint>

#include "dk2ml.hpp"
#include "line_of_fire/LineOfFireBindings.h"
#include "line_of_fire/LineOfFireRuntime.h"

namespace {
int LofHumanUpdatePreHook(DK2ML_Regs* regs, void*)
{
    void* human = reinterpret_cast<void*>(dk2ml::Arg<uint64_t>(regs, 0));
    if (human) {
        void* brain = LofBrainOfHuman(human);
        LofOnBrainThink(human, brain ? LofBrainTargetOf(brain) : nullptr);
    }
    return DK2ML_CALL_ORIGINAL;
}

int LofWaypointPreHook(DK2ML_Regs* regs, void*)
{
    void* human = reinterpret_cast<void*>(dk2ml::Arg<uint64_t>(regs, 0));
    LofOnPlayerWaypointRequest(human);
    return DK2ML_CALL_ORIGINAL;
}
} // namespace

bool LofInstallHook(const DK2ML_API* api)
{
    if (!api)
        return false;
    LofLogDisabledOnce(api);
    if (!LofCanDetect())
        return false;

    void* updateTarget = LofHumanUpdateHookTarget();
    if (!updateTarget) {
        api->Log("line-of-fire: disabled, Human_Server::Update symbol unavailable");
        return false;
    }
    if (!dk2ml::Hook(api, updateTarget, LofHumanUpdatePreHook)) {
        api->Log("line-of-fire: disabled, failed to hook Human_Server::Update");
        return false;
    }

    bool waypointHookInstalled = false;
    void* waypointTarget = LofWaypointHookTarget();
    if (waypointTarget && dk2ml::Hook(api, waypointTarget, LofWaypointPreHook)) {
        waypointHookInstalled = true;
    } else {
        api->Log("line-of-fire: player command hook unavailable; reposition action disabled");
    }

    LofRuntimeInit(api, waypointHookInstalled);
    api->Log("line-of-fire: hooks active (waypoint hook %s)", waypointHookInstalled ? "installed" : "unavailable");
    return true;
}

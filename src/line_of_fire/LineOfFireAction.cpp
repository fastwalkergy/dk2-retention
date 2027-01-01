#include "line_of_fire/LineOfFireAction.h"

#include "line_of_fire/LineOfFireBindings.h"

bool LofAppendSidestep(void* shooter, const LofVec3& destination)
{
    if (!shooter || !LofCanAct())
        return false;
    return LofAppendWaypoint(shooter, destination);
}

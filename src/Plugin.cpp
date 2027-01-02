// Close Retention: at very close range a trooper's pistol is held close to the chest (pistol_retention animation
// set); otherwise the weapon's original animation set stays. Runtime only: no equipment XML, no weapon template edits.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <exception>

#include "BuildTime.h"
#include "game/Game.h"
#include "gameplay/Hooks.h"
#include "gameplay/Settings.h"
#include "gameplay/Stance.h"

DK2ML_PLUGIN_MANIFEST(1, "Close Retention - CQB Stance", PLUGIN_VERSION, "", "", 116);

extern "C" DK2ML_EXPORT int DK2ML_PluginInit(const DK2ML_API* api, const DK2ML_PluginInfo* info)
{
    if (!api)
        return 1;
    g_api = api;
    try {
        if (!dk2ml::ResolveAll(api))
            return 1;

        InitStanceHashes();
        InitExcludedSets();
        LoadSettings(info);

        const int hookResult = InstallHooks(api);
        if (hookResult != 0)
            return hookResult;

        RegisterSettingsOptions(api);
        g_ready = true;
        api->Log("ready (%s, built %s)", PLUGIN_VERSION, PLUGIN_BUILD_TIME);
        return 0;
    } catch (const std::exception& e) {
        g_ready = false;
        api->Log("plugin init failed: %s", e.what());
        return 5;
    } catch (...) {
        g_ready = false;
        api->Log("plugin init failed: unknown exception");
        return 5;
    }
}

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "dk2ml.hpp"

enum class RetentionMode { Auto, Always, Off };
enum class MeleeStyle { Random, Fist, Whip, Off };
enum class PoseStyle { Classic, V2 };
enum class RifleStyle { Off, Hip, Port, Random, Auto };

extern RetentionMode g_mode;
extern MeleeStyle g_meleeStyle;
extern PoseStyle g_poseStyle;
extern RifleStyle g_rifleStyle;
extern float g_meleeChance;
extern bool g_postPushAim;
extern bool g_wallCover;
extern bool g_surrenderedAim;
extern bool g_teammateClearance;
extern bool g_debugLog;
extern float g_closeRangeSq;
extern float g_closeExitSq;
extern std::vector<uint32_t> g_excludedSets;
extern std::vector<uint32_t> g_excludedWeapons;
extern std::wstring g_settingsFile;

void InitExcludedSets();
void LoadSettings(const DK2ML_PluginInfo* info);
void RegisterSettingsOptions(const DK2ML_API* api);
bool IsExcludedWeapon(const void* equip);
void DebugLog(const char* fmt, ...);

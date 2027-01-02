#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")

#include <cstdint>
#include <cstdarg>
#include <cstdio>
#include <cwchar>
#include <string>
#include <vector>

#include "game/Game.h"
#include "gameplay/Settings.h"

RetentionMode g_mode = RetentionMode::Auto;
MeleeStyle g_meleeStyle = MeleeStyle::Random;
PoseStyle g_poseStyle = PoseStyle::V2;
RifleStyle g_rifleStyle = RifleStyle::Off;
float g_meleeChance = 100.0f;
bool g_postPushAim = true;
bool g_wallCover = true;
bool g_surrenderedAim = true;
bool g_teammateClearance = true;
bool g_debugLog = false;
float g_closeRangeSq = 2.0f * 2.0f;
float g_closeExitSq = 2.3f * 2.3f;
std::vector<uint32_t> g_excludedSets;
std::vector<uint32_t> g_excludedWeapons;
std::wstring g_settingsFile;

namespace {
float g_closeRangeMeters = 2.0f;
float g_rangeHysteresisMeters = 0.3f;

// Mirrors for dk2ml CHOICE options, which always store an int index.
int g_modeChoice = 0;  // Auto, Always, Off
int g_poseChoice = 0;  // V2, Classic
int g_meleeChoice = 0; // Random, Push-off, Swing, Off
int g_rifleChoice = 0; // Off, Hip, Port, Random, Auto
int g_optionButtonPlaceholder = 0;

float ReadRange(const wchar_t* key, const wchar_t* defaultText, float fallback, float minValue, float maxValue)
{
    wchar_t buf[64];
    buf[0] = 0;
    GetPrivateProfileStringW(L"retention", key, L"", buf, 64, g_settingsFile.c_str());
    if (buf[0] == 0) {
        WritePrivateProfileStringW(L"retention", key, defaultText, g_settingsFile.c_str());
        return fallback;
    }
    float value = static_cast<float>(wcstod(buf, nullptr));
    if (!(value >= minValue))
        value = fallback;
    if (value > maxValue)
        value = maxValue;
    return value;
}

bool ReadBool(const wchar_t* key, const wchar_t* defaultText, bool fallback)
{
    wchar_t buf[32];
    buf[0] = 0;
    GetPrivateProfileStringW(L"retention", key, L"", buf, 32, g_settingsFile.c_str());
    if (buf[0] == 0) {
        WritePrivateProfileStringW(L"retention", key, defaultText, g_settingsFile.c_str());
        return fallback;
    }
    if (_wcsicmp(buf, L"true") == 0 || _wcsicmp(buf, L"1") == 0 || _wcsicmp(buf, L"on") == 0 ||
        _wcsicmp(buf, L"yes") == 0)
        return true;
    if (_wcsicmp(buf, L"false") == 0 || _wcsicmp(buf, L"0") == 0 || _wcsicmp(buf, L"off") == 0 ||
        _wcsicmp(buf, L"no") == 0)
        return false;
    return fallback;
}

float ReadPercent(const wchar_t* key, const wchar_t* defaultText, float fallback)
{
    wchar_t buf[32];
    buf[0] = 0;
    GetPrivateProfileStringW(L"retention", key, L"", buf, 32, g_settingsFile.c_str());
    if (buf[0] == 0) {
        WritePrivateProfileStringW(L"retention", key, defaultText, g_settingsFile.c_str());
        return fallback;
    }
    wchar_t* end = nullptr;
    const float value = wcstof(buf, &end);
    if (end == buf || value < 0.0f || value > 100.0f)
        return fallback;
    return value;
}

float ClampFloat(float value, float low, float high)
{
    if (!(value >= low))
        return low;
    if (value > high)
        return high;
    return value;
}

void ApplyRangeSettings()
{
    const float closeRange = g_closeRangeMeters;
    const float hysteresis = g_rangeHysteresisMeters > 0.0f ? g_rangeHysteresisMeters : 0.0f;
    const float closeExit = closeRange + hysteresis;
    g_closeRangeSq = closeRange * closeRange;
    g_closeExitSq = closeExit * closeExit;
}

void SyncOptionMirrorsFromGlobals()
{
    g_modeChoice = g_mode == RetentionMode::Always ? 1 : g_mode == RetentionMode::Off ? 2 : 0;
    g_poseChoice = g_poseStyle == PoseStyle::Classic ? 1 : 0;
    g_meleeChoice = g_meleeStyle == MeleeStyle::Fist ? 1
                    : g_meleeStyle == MeleeStyle::Whip ? 2
                    : g_meleeStyle == MeleeStyle::Off ? 3
                                                      : 0;
    g_rifleChoice = g_rifleStyle == RifleStyle::Hip ? 1
                    : g_rifleStyle == RifleStyle::Port ? 2
                    : g_rifleStyle == RifleStyle::Random ? 3
                    : g_rifleStyle == RifleStyle::Auto ? 4
                                                       : 0;
}

void SyncGlobalsFromMirrors()
{
    g_mode = g_modeChoice == 1 ? RetentionMode::Always : g_modeChoice == 2 ? RetentionMode::Off : RetentionMode::Auto;
    g_poseStyle = g_poseChoice == 1 ? PoseStyle::Classic : PoseStyle::V2;
    g_meleeStyle = g_meleeChoice == 1 ? MeleeStyle::Fist
                   : g_meleeChoice == 2 ? MeleeStyle::Whip
                   : g_meleeChoice == 3 ? MeleeStyle::Off
                                        : MeleeStyle::Random;
    g_rifleStyle = g_rifleChoice == 1 ? RifleStyle::Hip
                   : g_rifleChoice == 2 ? RifleStyle::Port
                   : g_rifleChoice == 3 ? RifleStyle::Random
                   : g_rifleChoice == 4 ? RifleStyle::Auto
                                        : RifleStyle::Off;
}

void SaveKey(const wchar_t* key, const wchar_t* value)
{
    if (!g_settingsFile.empty())
        WritePrivateProfileStringW(L"retention", key, value, g_settingsFile.c_str());
}

void SaveFloatKey(const wchar_t* key, float value, const wchar_t* format)
{
    wchar_t buf[64];
    swprintf_s(buf, 64, format, value);
    SaveKey(key, buf);
}

void SaveBoolKey(const wchar_t* key, bool value)
{
    SaveKey(key, value ? L"true" : L"false");
}

void OnOptionChanged(const DK2ML_Option* option, void*)
{
    if (!option || !option->value)
        return;
    void* value = option->value;
    SyncGlobalsFromMirrors();
    if (value == &g_modeChoice) {
        const wchar_t* text = g_modeChoice == 1 ? L"always" : g_modeChoice == 2 ? L"off" : L"auto";
        SaveKey(L"mode", text);
    } else if (value == &g_closeRangeMeters) {
        g_closeRangeMeters = ClampFloat(g_closeRangeMeters, 0.1f, 15.0f);
        ApplyRangeSettings();
        SaveFloatKey(L"closeRangeMeters", g_closeRangeMeters, L"%.2f");
    } else if (value == &g_rangeHysteresisMeters) {
        g_rangeHysteresisMeters = ClampFloat(g_rangeHysteresisMeters, 0.0f, 3.0f);
        ApplyRangeSettings();
        SaveFloatKey(L"rangeHysteresisMeters", g_rangeHysteresisMeters, L"%.2f");
    } else if (value == &g_poseChoice) {
        SaveKey(L"poseStyle", g_poseChoice == 1 ? L"classic" : L"v2");
    } else if (value == &g_meleeChoice) {
        const wchar_t* text = g_meleeChoice == 1 ? L"fist"
                               : g_meleeChoice == 2 ? L"whip"
                               : g_meleeChoice == 3 ? L"off"
                                                    : L"random";
        SaveKey(L"meleeStyle", text);
    } else if (value == &g_meleeChance) {
        g_meleeChance = ClampFloat(g_meleeChance, 0.0f, 100.0f);
        SaveFloatKey(L"meleeChance", g_meleeChance, L"%.0f");
    } else if (value == &g_postPushAim) {
        SaveBoolKey(L"postPushAim", g_postPushAim);
    } else if (value == &g_wallCover) {
        SaveBoolKey(L"wallCover", g_wallCover);
    } else if (value == &g_surrenderedAim) {
        SaveBoolKey(L"surrenderedAim", g_surrenderedAim);
    } else if (value == &g_teammateClearance) {
        SaveBoolKey(L"teammateClearance", g_teammateClearance);
    } else if (value == &g_debugLog) {
        SaveBoolKey(L"debugLog", g_debugLog);
    } else if (value == &g_rifleChoice) {
        const wchar_t* text = g_rifleChoice == 1 ? L"hip"
                               : g_rifleChoice == 2 ? L"port"
                               : g_rifleChoice == 3 ? L"random"
                               : g_rifleChoice == 4 ? L"auto"
                                                    : L"off";
        SaveKey(L"rifleStyle", text);
    }
}

void OnOpenSettingsFolder(const DK2ML_Option*, void*)
{
    if (g_settingsFile.empty())
        return;
    std::wstring folder = g_settingsFile;
    const size_t slash = folder.find_last_of(L"\\/");
    if (slash == std::wstring::npos)
        return;
    folder.resize(slash);
    const HINSTANCE result = ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(result) <= 32 && g_api)
        g_api->Log("settings: could not open folder %ls (error %lld)", folder.c_str(),
                   static_cast<long long>(reinterpret_cast<INT_PTR>(result)));
}

void OnReloadSettings(const DK2ML_Option*, void*)
{
    LoadSettings(nullptr);
    if (g_api)
        g_api->Log("settings reloaded from file");
}

bool AddRawOption(const DK2ML_API* api, DK2ML_Option& option)
{
    if (api->AddOption(&option) == DK2ML_OK)
        return true;
    if (g_api)
        g_api->Log("settings UI: AddOption failed for '%s'", option.label ? option.label : "?");
    return false;
}

bool AddHeader(const DK2ML_API* api, const char* label)
{
    DK2ML_Option option{};
    option.structSize = sizeof(option);
    option.type = DK2ML_OPTION_HEADER;
    option.label = label;
    return AddRawOption(api, option);
}

bool AddBoolOption(const DK2ML_API* api, const char* label, const char* tooltip, bool* value)
{
    DK2ML_Option option{};
    option.structSize = sizeof(option);
    option.type = DK2ML_OPTION_BOOL;
    option.label = label;
    option.tooltip = tooltip;
    option.value = value;
    option.onChange = OnOptionChanged;
    return AddRawOption(api, option);
}

bool AddFloatOption(const DK2ML_API* api, const char* label, const char* tooltip, float* value, float minValue,
                    float maxValue, const char* format)
{
    DK2ML_Option option{};
    option.structSize = sizeof(option);
    option.type = DK2ML_OPTION_FLOAT;
    option.label = label;
    option.tooltip = tooltip;
    option.value = value;
    option.min = minValue;
    option.max = maxValue;
    option.format = format;
    option.onChange = OnOptionChanged;
    return AddRawOption(api, option);
}

bool AddChoiceOption(const DK2ML_API* api, const char* label, const char* tooltip, int* value,
                     const char* const* choices, int choiceCount)
{
    DK2ML_Option option{};
    option.structSize = sizeof(option);
    option.type = DK2ML_OPTION_CHOICE;
    option.label = label;
    option.tooltip = tooltip;
    option.value = value;
    option.choices = choices;
    option.choiceCount = choiceCount;
    option.onChange = OnOptionChanged;
    return AddRawOption(api, option);
}

bool AddButtonOption(const DK2ML_API* api, const char* label, const char* tooltip,
                     void (*onChange)(const DK2ML_Option*, void*))
{
    DK2ML_Option option{};
    option.structSize = sizeof(option);
    option.type = DK2ML_OPTION_BUTTON;
    option.label = label;
    option.tooltip = tooltip;
    option.value = &g_optionButtonPlaceholder;
    option.onChange = onChange;
    return AddRawOption(api, option);
}
} // namespace

void DebugLog(const char* fmt, ...)
{
    if (!g_debugLog || !g_api || !fmt)
        return;
    char buffer[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    buffer[sizeof(buffer) - 1] = '\0';
    g_api->Log("%s", buffer);
}

void InitExcludedSets()
{
    g_excludedSets.clear();
    for (const char* name : {"pistol_shield", "shield", "melee"}) {
        g_excludedSets.push_back(Fnv1a(name));
    }
}

bool IsExcludedWeapon(const void* equip)
{
    if (!equip || g_excludedWeapons.empty() || !g_equipName.Resolved())
        return false;
    const uint32_t hash = g_equipName(equip).m_hash;
    for (uint32_t e : g_excludedWeapons) {
        if (e == hash)
            return true;
    }
    return false;
}

void LoadSettings(const DK2ML_PluginInfo* info)
{
    (void)info;
    g_excludedWeapons.clear();
    const wchar_t* configDir = g_api->GetConfigDir();
    if (configDir && *configDir) {
        g_settingsFile = configDir;
        g_settingsFile += L"settings.ini";
    }
    if (g_settingsFile.empty()) {
        SyncOptionMirrorsFromGlobals();
        ApplyRangeSettings();
        return;
    }
    if (GetFileAttributesW(g_settingsFile.c_str()) == INVALID_FILE_ATTRIBUTES) {
        WritePrivateProfileStringW(L"retention", L"excludeWeapons", L"", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"closeRangeMeters", L"2.0", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"rangeHysteresisMeters", L"0.3", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"mode", L"auto", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"meleeStyle", L"random", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"poseStyle", L"v2", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"rifleStyle", L"off", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"meleeChance", L"100", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"postPushAim", L"true", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"wallCover", L"true", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"surrenderedAim", L"true", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"teammateClearance", L"true", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"debugLog", L"false", g_settingsFile.c_str());
    }

    wchar_t buf[2048];
    buf[0] = 0;
    GetPrivateProfileStringW(L"retention", L"excludeWeapons", L"", buf, 2048, g_settingsFile.c_str());
    std::wstring text(buf);
    size_t start = 0;
    while (start <= text.size()) {
        size_t sep = text.find_first_of(L"|;", start);
        std::wstring item = text.substr(start, sep == std::wstring::npos ? std::wstring::npos : sep - start);
        while (!item.empty() && (item.front() == L' ' || item.front() == L'\t'))
            item.erase(item.begin());
        while (!item.empty() && (item.back() == L' ' || item.back() == L'\t'))
            item.pop_back();
        if (!item.empty()) {
            const uint32_t hash = Fnv1aUtf8(item.c_str());
            if (hash)
                g_excludedWeapons.push_back(hash);
        }
        if (sep == std::wstring::npos)
            break;
        start = sep + 1;
    }

    g_closeRangeMeters = ReadRange(L"closeRangeMeters", L"2.0", 2.0f, 0.1f, 15.0f);
    const float hysteresis = ReadRange(L"rangeHysteresisMeters", L"0.3", 0.3f, -0.1f, 3.0f);
    g_rangeHysteresisMeters = hysteresis > 0.0f ? hysteresis : 0.0f;
    ApplyRangeSettings();

    wchar_t modeBuf[32];
    GetPrivateProfileStringW(L"retention", L"mode", L"", modeBuf, 32, g_settingsFile.c_str());
    if (modeBuf[0] == 0) {
        WritePrivateProfileStringW(L"retention", L"mode", L"auto", g_settingsFile.c_str());
        wcscpy_s(modeBuf, L"auto");
    }
    if (_wcsicmp(modeBuf, L"always") == 0 || _wcsicmp(modeBuf, L"preview") == 0 || _wcsicmp(modeBuf, L"on") == 0)
        g_mode = RetentionMode::Always;
    else if (_wcsicmp(modeBuf, L"off") == 0 || _wcsicmp(modeBuf, L"disabled") == 0)
        g_mode = RetentionMode::Off;
    else
        g_mode = RetentionMode::Auto;

    wchar_t meleeBuf[32];
    GetPrivateProfileStringW(L"retention", L"meleeStyle", L"", meleeBuf, 32, g_settingsFile.c_str());
    if (meleeBuf[0] == 0) {
        WritePrivateProfileStringW(L"retention", L"meleeStyle", L"random", g_settingsFile.c_str());
        wcscpy_s(meleeBuf, L"random");
    }
    if (_wcsicmp(meleeBuf, L"whip") == 0 || _wcsicmp(meleeBuf, L"right") == 0 || _wcsicmp(meleeBuf, L"swing") == 0)
        g_meleeStyle = MeleeStyle::Whip;
    else if (_wcsicmp(meleeBuf, L"fist") == 0 || _wcsicmp(meleeBuf, L"left") == 0 || _wcsicmp(meleeBuf, L"push") == 0)
        g_meleeStyle = MeleeStyle::Fist;
    else if (_wcsicmp(meleeBuf, L"off") == 0 || _wcsicmp(meleeBuf, L"none") == 0 ||
             _wcsicmp(meleeBuf, L"disabled") == 0)
        g_meleeStyle = MeleeStyle::Off;
    else
        g_meleeStyle = MeleeStyle::Random;

    g_meleeChance = ReadPercent(L"meleeChance", L"100", 100.0f);

    wchar_t poseBuf[32];
    GetPrivateProfileStringW(L"retention", L"poseStyle", L"", poseBuf, 32, g_settingsFile.c_str());
    if (poseBuf[0] == 0) {
        WritePrivateProfileStringW(L"retention", L"poseStyle", L"v2", g_settingsFile.c_str());
        wcscpy_s(poseBuf, L"v2");
    }
    if (_wcsicmp(poseBuf, L"classic") == 0 || _wcsicmp(poseBuf, L"lock") == 0)
        g_poseStyle = PoseStyle::Classic;
    else
        g_poseStyle = PoseStyle::V2;

    wchar_t rifleBuf[32];
    GetPrivateProfileStringW(L"retention", L"rifleStyle", L"", rifleBuf, 32, g_settingsFile.c_str());
    if (rifleBuf[0] == 0) {
        WritePrivateProfileStringW(L"retention", L"rifleStyle", L"off", g_settingsFile.c_str());
        wcscpy_s(rifleBuf, L"off");
    }
    if (_wcsicmp(rifleBuf, L"hip") == 0)
        g_rifleStyle = RifleStyle::Hip;
    else if (_wcsicmp(rifleBuf, L"port") == 0)
        g_rifleStyle = RifleStyle::Port;
    else if (_wcsicmp(rifleBuf, L"random") == 0)
        g_rifleStyle = RifleStyle::Random;
    else if (_wcsicmp(rifleBuf, L"auto") == 0)
        g_rifleStyle = RifleStyle::Auto;
    else
        g_rifleStyle = RifleStyle::Off;

    g_postPushAim = ReadBool(L"postPushAim", L"true", true);
    g_wallCover = ReadBool(L"wallCover", L"true", true);
    g_surrenderedAim = ReadBool(L"surrenderedAim", L"true", true);
    g_teammateClearance = ReadBool(L"teammateClearance", L"true", true);
    g_debugLog = ReadBool(L"debugLog", L"false", false);
    SyncOptionMirrorsFromGlobals();

    const char* modeName = g_mode == RetentionMode::Always ? "always"
                           : g_mode == RetentionMode::Off ? "off"
                                                          : "auto";
    const char* meleeName = g_meleeStyle == MeleeStyle::Whip ? "whip"
                            : g_meleeStyle == MeleeStyle::Fist ? "fist"
                            : g_meleeStyle == MeleeStyle::Off ? "off"
                                                              : "random";
    const char* poseName = g_poseStyle == PoseStyle::Classic ? "classic" : "v2";
    const char* rifleName = g_rifleStyle == RifleStyle::Hip ? "hip"
                            : g_rifleStyle == RifleStyle::Port ? "port"
                            : g_rifleStyle == RifleStyle::Random ? "random"
                            : g_rifleStyle == RifleStyle::Auto ? "auto"
                                                               : "off";
    g_api->Log("settings: %zu excluded weapon(s), close %.2f m, hysteresis %.2f m, mode %s, "
               "melee %s (%.0f%%), pose %s, rifle %s, postPushAim %s, wallCover %s, surrenderedAim %s, "
               "teammateClearance %s, debugLog %s, file %ls",
               g_excludedWeapons.size(), g_closeRangeMeters, g_rangeHysteresisMeters, modeName, meleeName,
               g_meleeChance, poseName, rifleName, g_postPushAim ? "on" : "off", g_wallCover ? "on" : "off",
               g_surrenderedAim ? "on" : "off", g_teammateClearance ? "on" : "off",
               g_debugLog ? "on" : "off",
               g_settingsFile.empty() ? L"<none>" : g_settingsFile.c_str());
    if (g_rifleStyle == RifleStyle::Port)
        g_api->Log("rifleStyle 'port': using shoulder-high port profile");
    else if (g_rifleStyle == RifleStyle::Random)
        g_api->Log("rifleStyle 'random': picking hip or port per trooper");
    else if (g_rifleStyle == RifleStyle::Auto)
        g_api->Log("rifleStyle 'auto': vanilla default; teammate/HVT/door-window action stance");
}

void RegisterSettingsOptions(const DK2ML_API* api)
{
    if (!api || !api->AddOption) {
        if (g_api)
            g_api->Log("settings UI unavailable: loader has no AddOption");
        return;
    }
    static const char* const kModeChoices[] = {"Auto", "Always", "Off"};
    static const char* const kPoseChoices[] = {"V2", "Classic"};
    static const char* const kMeleeChoices[] = {"Random", "Push-off", "Swing", "Off"};
    static const char* const kRifleChoices[] = {"Off", "Hip (waist)", "Port (shoulder)", "Random", "Auto"};
    int added = 0;
    added += AddHeader(api, "Close Retention settings");
    added += AddHeader(api, "Stance");
    added += AddChoiceOption(api, "Retention mode", "Distance-based trigger, forced on for preview, or fully disabled.",
                             &g_modeChoice, kModeChoices, 3);
    added += AddFloatOption(api, "Trigger distance",
                            "Visible enemies with a clear line of sight within this distance trigger the retention "
                            "stance (0.1 to 15 m).",
                            &g_closeRangeMeters, 0.1f, 15.0f, "%.1f m");
    added += AddFloatOption(api, "Exit hysteresis",
                            "Extra distance before leaving the retention stance; prevents flicker when an enemy "
                            "hovers at the edge (0 to 3 m).",
                            &g_rangeHysteresisMeters, 0.0f, 3.0f, "%.2f m");
    added += AddChoiceOption(api, "Stance style",
                             "V2 keeps the shoulders flat and elbows relaxed; Classic is the older tighter pose kept "
                             "as a fallback.",
                             &g_poseChoice, kPoseChoices, 2);
    added += AddHeader(api, "Melee and follow-up");
    added += AddChoiceOption(api, "Melee style",
                             "Left-hand melee while retaining the stance: Random picks push-off or swing per "
                             "trooper; Push-off and Swing force that variant; Off uses the vanilla melee.",
                             &g_meleeChoice, kMeleeChoices, 4);
    added += AddFloatOption(api, "Melee chance",
                            "Percent chance per trooper to use the custom left-hand melee instead of the vanilla "
                            "melee (0 to 100).",
                            &g_meleeChance, 0.0f, 100.0f, "%.0f %%");
    added += AddBoolOption(api, "Post-push aim follow-up",
                           "After a melee push, briefly keep the muzzle aimed at the nearest visible hostile. This "
                           "only changes the aim; it does not change suppression, stun or damage.",
                           &g_postPushAim);
    added += AddHeader(api, "Aim and clearance");
    added += AddBoolOption(api, "Surrendered-target muzzle control",
                           "With no active hostile nearby, point the muzzle slightly downward at the best "
                           "surrendered or controllable target in front, including regular enemies surrendered by "
                           "effects such as Light Blind.",
                           &g_surrenderedAim);
    added += AddBoolOption(api, "Teammate muzzle clearance",
                           "When a teammate enters the muzzle line, smoothly lower and turn the muzzle away until "
                           "the teammate clears.",
                           &g_teammateClearance);
    added += AddBoolOption(api, "Wall and doorway compact stance",
                           "Near walls and doorways, use a tighter gun-side hold to keep the muzzle clear. Requires "
                           "the V2 stance style.",
                           &g_wallCover);
    added += AddHeader(api, "Rifle retention");
    added += AddChoiceOption(api, "Rifle style",
                             "Retention pose for rifles and SMGs with the exact rifle animation set. Hip lowers "
                             "the rifle to the waist; Port raises it to a shoulder-high port stance. Random picks "
                             "Hip or Port per trooper. Auto keeps vanilla by default. A teammate in the muzzle lane "
                             "within 2 m uses Port while standing (Hip while crouched); a nearby surrendered or "
                             "controllable target in front overrides this and uses Hip; standing at a door or window "
                             "action marker uses Port (Hip while crouched). While firing, aiming down sights at a "
                             "visible active hostile, or with a close visible active hostile, it returns to vanilla. "
                             "Default: Off.",
                             &g_rifleChoice, kRifleChoices, 5);
    added += AddHeader(api, "Settings file");
    added += AddButtonOption(api, "Open settings folder",
                             "Open the folder containing settings.ini, where weapon exclusions and all other "
                             "settings can also be edited.",
                             OnOpenSettingsFolder);
    added += AddButtonOption(api, "Reload settings file",
                             "Read settings.ini again and apply the values immediately, including weapon exclusions "
                             "edited by hand.",
                             OnReloadSettings);
    added += AddHeader(api, "Debug");
    added += AddBoolOption(api, "Debug logging",
                           "Write detailed Close Retention event logs to dk2ml.log (stance transitions with trooper "
                           "id and trigger reason, equipment set swaps). Off by default; errors and warnings are "
                           "always logged.",
                           &g_debugLog);
    if (added == 0 && g_api)
        g_api->Log("settings UI: no options registered");
}

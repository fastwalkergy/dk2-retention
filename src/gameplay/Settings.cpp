#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "game/Game.h"
#include "gameplay/Settings.h"

RetentionMode g_mode = RetentionMode::Auto;
MeleeStyle g_meleeStyle = MeleeStyle::Random;
PoseStyle g_poseStyle = PoseStyle::V2;
float g_meleeChance = 100.0f;
bool g_postPushAim = true;
bool g_wallCover = true;
bool g_surrenderedAim = true;
bool g_teammateClearance = true;
float g_closeRangeSq = 2.0f * 2.0f;
float g_closeExitSq = 2.3f * 2.3f;
std::vector<uint32_t> g_excludedSets;
std::vector<uint32_t> g_excludedWeapons;
std::wstring g_settingsFile;

namespace {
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
    if (!(value > minValue))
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
} // namespace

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
    const wchar_t* configDir = g_api->GetConfigDir();
    if (configDir && *configDir) {
        g_settingsFile = configDir;
        g_settingsFile += L"settings.ini";
    }
    if (g_settingsFile.empty())
        return;
    if (GetFileAttributesW(g_settingsFile.c_str()) == INVALID_FILE_ATTRIBUTES) {
        WritePrivateProfileStringW(L"retention", L"excludeWeapons", L"", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"closeRangeMeters", L"2.0", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"rangeHysteresisMeters", L"0.3", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"mode", L"auto", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"meleeStyle", L"random", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"poseStyle", L"v2", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"meleeChance", L"100", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"postPushAim", L"true", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"wallCover", L"true", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"surrenderedAim", L"true", g_settingsFile.c_str());
        WritePrivateProfileStringW(L"retention", L"teammateClearance", L"true", g_settingsFile.c_str());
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

    const float closeRange = ReadRange(L"closeRangeMeters", L"2.0", 2.0f, 0.1f, 15.0f);
    const float hysteresis = ReadRange(L"rangeHysteresisMeters", L"0.3", 0.3f, -0.1f, 3.0f);
    const float closeExit = closeRange + (hysteresis > 0.0f ? hysteresis : 0.0f);
    g_closeRangeSq = closeRange * closeRange;
    g_closeExitSq = closeExit * closeExit;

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

    g_postPushAim = ReadBool(L"postPushAim", L"true", true);
    g_wallCover = ReadBool(L"wallCover", L"true", true);
    g_surrenderedAim = ReadBool(L"surrenderedAim", L"true", true);
    g_teammateClearance = ReadBool(L"teammateClearance", L"true", true);

    const char* modeName = g_mode == RetentionMode::Always ? "always"
                           : g_mode == RetentionMode::Off ? "off"
                                                          : "auto";
    const char* meleeName = g_meleeStyle == MeleeStyle::Whip ? "whip"
                            : g_meleeStyle == MeleeStyle::Fist ? "fist"
                            : g_meleeStyle == MeleeStyle::Off ? "off"
                                                              : "random";
    const char* poseName = g_poseStyle == PoseStyle::Classic ? "classic" : "v2";
    g_api->Log("settings: %zu excluded weapon(s), close %.2f m, hysteresis %.2f m, mode %s, "
               "melee %s (%.0f%%), pose %s, postPushAim %s, wallCover %s, surrenderedAim %s, "
               "teammateClearance %s, file %ls",
               g_excludedWeapons.size(), closeRange, hysteresis, modeName, meleeName, g_meleeChance,
               poseName, g_postPushAim ? "on" : "off", g_wallCover ? "on" : "off",
               g_surrenderedAim ? "on" : "off", g_teammateClearance ? "on" : "off",
               g_settingsFile.empty() ? L"<none>" : g_settingsFile.c_str());
}

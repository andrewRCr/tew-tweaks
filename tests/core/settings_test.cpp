// SPDX-License-Identifier: MIT

// settings_test.cpp: tests of reading TEW_Tweaks.ini (core/settings.cpp)
//
//   settings_test.exe [case ...]

#include "core/settings.cpp"

#include "../fakes.h"
#include "arc-modkit/test.h"

using namespace tew;
using modkit::test::check;

static void settings_read_extra_base() {
    wchar_t tmp[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(path, MAX_PATH, L"%lstew_tweaks_settings_test.ini", tmp);
    struct {
        const wchar_t *value;
        int want;
    } values[] = {{L"off", 0}, {L"0", 0}, {L"OFF", 0}, {L"casual_survival", 1}, {L"1", 1}, {L"all", 2},
                  {L"2", 2},   {L"All", 2}, {L"", 1}, {L"3", 1}, {L"everything", 1}, {nullptr, 1}};
    for (const auto &v : values) {
        DeleteFileW(path);
        if (v.value) WritePrivateProfileStringW(L"stamina", L"extra_base", v.value, path);
        else WritePrivateProfileStringW(L"main", L"log", L"1", path);
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, path);
        char what[96];
        snprintf(what, sizeof what, "stamina: extra_base=%ls reads as %s", v.value ? v.value : L"(none)",
                 STAMINA_NAMES[v.want]);
        check(read_settings(path).stamina == v.want, what);
    }
    DeleteFileW(path);
}

static void settings_read_toward_edge() {
    wchar_t tmp[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(path, MAX_PATH, L"%lstew_tweaks_settings_test.ini", tmp);
    struct {
        const wchar_t *key, *value;
        float want;
    } values[] = {{L"toward_edge", L"30", 30}, {L"toward_edge", L"0", 0}, {L"toward_edge", L"500", 360},
                  {L"toward_edge", L"-5", 0},  {L"toward_edge", L"x", 62}, {L"raise", L"10", 62},
                  {nullptr, nullptr, 62}};
    for (const auto &v : values) {
        DeleteFileW(path);
        if (v.key) WritePrivateProfileStringW(L"hud", v.key, v.value, path);
        else WritePrivateProfileStringW(L"main", L"log", L"1", path);
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, path);
        float got = read_settings(path).hud_toward_edge;
        char what[96];
        snprintf(what, sizeof what, "hud: %ls=%ls reads as %.0f (want %.0f)", v.key ? v.key : L"(none)",
                 v.value ? v.value : L"", got, v.want);
        check(close_to(got, v.want), what);
    }
    DeleteFileW(path);
}

// the camera settings and the log level held to their ranges; 0 or less turns a field of view off
static void settings_read_camera_ranges() {
    wchar_t tmp[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(path, MAX_PATH, L"%lstew_tweaks_settings_test.ini", tmp);
    struct {
        const wchar_t *section, *key, *value;
        float want;
    } values[] = {{L"fov", L"fov", L"90", 90},         {L"fov", L"fov", L"0", 0},
                  {L"fov", L"fov", L"-10", 0},        {L"fov", L"fov", L"20", 40},
                  {L"fov", L"fov", L"200", 120},      {L"fov", L"fov", L"x", 78},
                  {L"fov", L"aim_fov", L"50", 50},    {L"fov", L"aim_fov", L"0", 0},
                  {L"fov", L"aim_fov", L"10", 30},    {L"fov", L"aim_fov", L"150", 120},
                  {L"fov", L"aim_distance", L"40", 40}, {L"fov", L"aim_distance", L"0", 0},
                  {L"fov", L"aim_distance", L"-5", 0},  {L"fov", L"aim_distance", L"300", 85},
                  {L"fov", L"safe_haven_camera", L"match", 2}, {L"fov", L"safe_haven_camera", L"off", 0},
                  {L"fov", L"safe_haven_camera", L"closer", 1}, {L"fov", L"safe_haven_camera", L"50", 1}, {L"main", L"log", L"2", 2},          {L"main", L"log", L"7", 2},
                  {L"main", L"log", L"-1", 0},         {nullptr, nullptr, nullptr, 0}};
    for (const auto &v : values) {
        DeleteFileW(path);
        if (v.key) WritePrivateProfileStringW(v.section, v.key, v.value, path);
        else WritePrivateProfileStringW(L"hud", L"position", L"top_left", path);
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, path);
        Settings s = read_settings(path);
        if (!v.key) {  // a file without them: the shipped values
            check(close_to(s.fov, 78) && close_to(s.aim_fov, 68) && close_to(s.aim_distance, 25) && s.safe_haven_camera == 1 && s.log == 1,
                  "fov, aim_fov, aim_distance and log missing read as 78, 68, 25 and 1");
            continue;
        }
        float got = !wcscmp(v.key, L"fov")       ? s.fov
                    : !wcscmp(v.key, L"aim_fov") ? s.aim_fov
                    : !wcscmp(v.key, L"safe_haven_camera") ? (float)s.safe_haven_camera
                    : !wcscmp(v.key, L"log")     ? (float)s.log
                                                 : s.aim_distance;
        char what[96];
        snprintf(what, sizeof what, "%ls=%ls reads as %.0f (want %.0f)", v.key, v.value, got, v.want);
        check(close_to(got, v.want), what);
    }
    DeleteFileW(path);
}

static void settings_read_grab_drain_30fps() {
    wchar_t tmp[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(path, MAX_PATH, L"%lstew_tweaks_settings_test.ini", tmp);
    struct {
        const wchar_t *value;
        bool want;
    } values[] = {{L"1", true}, {L"0", false}, {nullptr, true}};
    for (const auto &v : values) {
        DeleteFileW(path);
        if (v.value) WritePrivateProfileStringW(L"fixes", L"grab_drain_30fps", v.value, path);
        else WritePrivateProfileStringW(L"main", L"log", L"1", path);
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, path);
        bool got = read_settings(path).grab_drain_30fps;
        char what[80];
        snprintf(what, sizeof what, "fixes: grab_drain_30fps=%ls reads as %d (want %d)", v.value ? v.value : L"(none)",
                 got, v.want);
        check(got == v.want, what);
    }
    DeleteFileW(path);
}

static void settings_crosshair_follows_the_gun_unless_disabled() {
    wchar_t tmp[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(path, MAX_PATH, L"%lstew_tweaks_crosshair_test.ini", tmp);
    DeleteFileW(path);
    WritePrivateProfileStringW(L"hud", L"position", L"top_left", path);
    check(read_settings(path).hide_crosshair_when_gun_lowered, "an existing ini with no crosshair setting enables it");
    WritePrivateProfileStringW(L"hud", L"hide_crosshair_when_gun_lowered", L"0", path);
    check(!read_settings(path).hide_crosshair_when_gun_lowered, "zero keeps the game's crosshair");
    WritePrivateProfileStringW(L"hud", L"hide_crosshair_when_gun_lowered", L"1", path);
    check(read_settings(path).hide_crosshair_when_gun_lowered, "one follows the gun posture");
    DeleteFileW(path);
}

static void settings_read_trigger_buffer_ms() {
    wchar_t tmp[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(path, MAX_PATH, L"%lstew_tweaks_settings_test.ini", tmp);
    struct {
        const wchar_t *value;
        int want;
    } values[] = {{L"150", 150}, {L"0", 0}, {L"80", 80}, {L"-20", 0}, {L"900", 500}, {L"x", 0}, {nullptr, 150}};
    for (const auto &v : values) {
        DeleteFileW(path);
        if (v.value) WritePrivateProfileStringW(L"gunplay", L"trigger_buffer_ms", v.value, path);
        else WritePrivateProfileStringW(L"main", L"log", L"1", path);
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, path);
        int got = read_settings(path).trigger_buffer_ms;
        char what[96];
        snprintf(what, sizeof what, "gunplay: trigger_buffer_ms=%ls reads as %d (want %d)",
                 v.value ? v.value : L"(none)", got, v.want);
        check(got == v.want, what);
    }
    DeleteFileW(path);
}

static void settings_read_extra_base_accuracy() {
    wchar_t tmp[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(path, MAX_PATH, L"%lstew_tweaks_settings_test.ini", tmp);
    struct {
        const wchar_t *value;
        int want;
    } values[] = {{L"off", 0}, {L"0", 0}, {L"OFF", 0}, {L"casual_survival", 1}, {L"1", 1}, {L"all", 2},
                  {L"2", 2},   {L"All", 2}, {L"", 1}, {L"3", 1}, {L"everything", 1}, {nullptr, 1}};
    for (const auto &v : values) {
        DeleteFileW(path);
        if (v.value) WritePrivateProfileStringW(L"gunplay", L"extra_base_accuracy", v.value, path);
        else WritePrivateProfileStringW(L"main", L"log", L"1", path);
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, path);
        char what[96];
        snprintf(what, sizeof what, "gunplay: extra_base_accuracy=%ls reads as %s", v.value ? v.value : L"(none)",
                 ACCURACY_NAMES[v.want]);
        check(read_settings(path).extra_base_accuracy == v.want, what);
    }
    DeleteFileW(path);
}

static const modkit::test::Case CASES[] = {
    CASE(settings_read_extra_base),
    CASE(settings_read_toward_edge),
    CASE(settings_read_camera_ranges),
    CASE(settings_read_grab_drain_30fps),
    CASE(settings_read_trigger_buffer_ms),
    CASE(settings_read_extra_base_accuracy),
    CASE(settings_crosshair_follows_the_gun_unless_disabled),
};

int main(int argc, char **argv) { return modkit::test::run(CASES, argc, argv); }

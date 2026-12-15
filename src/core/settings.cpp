// SPDX-License-Identifier: MIT

// settings.cpp: reading TEW_Tweaks.ini

#include "core/settings.h"

#include "arc-modkit/ini.h"

namespace tew {

// a field of view: 0 or less is off (0); anything else is held to lo..FOV_MAX
static float fov_in(float v, float lo) {
    if (!(v > 0.0f)) return 0.0f;
    if (v < lo) return lo;
    return v > FOV_MAX ? FOV_MAX : v;
}

Settings read_settings(const wchar_t *path) {
    using namespace modkit::ini;
    static const wchar_t *const positions[] = {L"top_left", L"bottom_right"};
    static const wchar_t *const boost_modes[] = {L"off", L"casual_survival", L"all"};
    Settings s;
    s.fov = fov_in(get_float(path, L"fov", L"fov", s.fov), FOV_MIN);
    s.aim_fov = fov_in(get_float(path, L"fov", L"aim_fov", s.aim_fov), AIM_FOV_MIN);
    s.aim_distance = get_float(path, L"fov", L"aim_distance", s.aim_distance);
    if (!(s.aim_distance >= 0.0f)) s.aim_distance = 0.0f;
    if (s.aim_distance > AIM_DISTANCE_MAX) s.aim_distance = AIM_DISTANCE_MAX;
    static const wchar_t *const cameras[] = {L"off", L"closer", L"match"};
    s.safe_haven_camera = get_choice(path, L"fov", L"safe_haven_camera", cameras, 3, s.safe_haven_camera);
    s.hud_toward_edge = get_float(path, L"hud", L"toward_edge", s.hud_toward_edge);
    if (!(s.hud_toward_edge >= 0.0f)) s.hud_toward_edge = 0.0f;
    if (s.hud_toward_edge > 360.0f) s.hud_toward_edge = 360.0f;
    s.hud_position = get_choice(path, L"hud", L"position", positions, 2, 0);
    s.hide_crosshair_when_gun_lowered = get_int(path, L"hud", L"hide_crosshair_when_gun_lowered", s.hide_crosshair_when_gun_lowered) != 0;
    s.fullscreen_scope = get_int(path, L"hud", L"fullscreen_scope", s.fullscreen_scope) != 0;
    // off, casual_survival or all, or 0, 1 or 2; anything else is the default, casual_survival
    s.stamina = get_choice(path, L"stamina", L"extra_base", boost_modes, 3, 1);
    s.grab_drain_30fps = get_int(path, L"fixes", L"grab_drain_30fps", s.grab_drain_30fps) != 0;
    s.trigger_buffer_ms = get_int(path, L"gunplay", L"trigger_buffer_ms", s.trigger_buffer_ms);
    if (s.trigger_buffer_ms < 0) s.trigger_buffer_ms = 0;
    if (s.trigger_buffer_ms > 500) s.trigger_buffer_ms = 500;
    s.extra_base_accuracy = get_choice(path, L"gunplay", L"extra_base_accuracy", boost_modes, 3, 1);
    s.log = get_int(path, L"main", L"log", s.log);
    if (s.log < 0) s.log = 0;
    if (s.log > 2) s.log = 2;
    return s;
}

}  // namespace tew

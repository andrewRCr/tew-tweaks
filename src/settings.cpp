// SPDX-License-Identifier: MIT

// settings.cpp: reading TEW_Tweaks.ini.
#include "settings.hpp"

#include "modkit/ini.hpp"

namespace tew {

Settings read_settings(const wchar_t *path) {
    using namespace modkit::ini;
    static const wchar_t *const positions[] = {L"top_left", L"bottom_right"};
    static const wchar_t *const stamina[] = {L"off", L"casual_survival", L"all"};
    Settings s;
    s.fov = get_float(path, L"fov", L"fov", s.fov);
    s.aim_fov = get_float(path, L"fov", L"aim_fov", s.aim_fov);
    s.aim_distance = get_float(path, L"fov", L"aim_distance", s.aim_distance);
    s.hud_toward_edge = get_float(path, L"hud", L"toward_edge", s.hud_toward_edge);
    if (!(s.hud_toward_edge >= 0.0f)) s.hud_toward_edge = 0.0f;
    if (s.hud_toward_edge > 360.0f) s.hud_toward_edge = 360.0f;
    s.hud_position = get_choice(path, L"hud", L"position", positions, 2, 0);
    s.fullscreen_scope = get_int(path, L"hud", L"fullscreen_scope", s.fullscreen_scope) != 0;
    // off, casual_survival or all, or 0, 1 or 2; anything else is the default, casual_survival.
    s.stamina = get_choice(path, L"stamina", L"extra_base", stamina, 3, 1);
    s.grab_drain_30fps = get_int(path, L"fixes", L"grab_drain_30fps", s.grab_drain_30fps) != 0;
    s.trigger_buffer_ms = get_int(path, L"gunplay", L"trigger_buffer_ms", s.trigger_buffer_ms);
    if (s.trigger_buffer_ms < 0) s.trigger_buffer_ms = 0;
    if (s.trigger_buffer_ms > 500) s.trigger_buffer_ms = 500;
    s.log = get_int(path, L"main", L"log", 1);
    return s;
}

}  // namespace tew

// SPDX-License-Identifier: MIT

// settings.hpp: TEW_Tweaks.ini, read once at start-up into one struct that each feature is given.
#pragma once

#include <wchar.h>

namespace tew {

/// [hud] position's names, by value.
inline constexpr const char *HUD_POSITIONS[2] = {"top_left", "bottom_right"};
/// [stamina] extra_base's names, by value.
inline constexpr const char *STAMINA_NAMES[3] = {"off", "casual_survival", "all"};

/// Every setting, as read from the ini; the defaults are the shipped ini's.
struct Settings {
    float fov = 78.0f;              ///< [fov] fov: the standard view, horizontal degrees; 0 = as the game has it
    float aim_fov = 68.0f;          ///< [fov] aim_fov: a gun aim, horizontal degrees; 0 = as the game has it
    float aim_distance = 25.0f;     ///< [fov] aim_distance: added to the aim camera's distance
    float hud_toward_edge = 62.0f;  ///< [hud] toward_edge: up at top_left, down at bottom_right; layout units, 0 to 360
    int hud_position = 0;           ///< [hud] position: 0 top_left, 1 bottom_right
    bool fullscreen_scope = true;   ///< [hud] fullscreen_scope
    int stamina = 1;                ///< [stamina] extra_base: 0 off, 1 Casual and Survival, 2 every difficulty
    bool grab_drain_30fps = true;   ///< [fixes] grab_drain_30fps: a grab's drain at its 30 fps speed at any frame rate
    int trigger_buffer_ms = 150;    ///< [gunplay] trigger_buffer_ms: fire held this long after an early release; 0 off
    int log = 1;                    ///< [main] log: 0 none, 1 start-up and first uses, 2 everything
};

/// The settings in the ini at path; anything missing or unreadable keeps its default.
Settings read_settings(const wchar_t *path);

}  // namespace tew

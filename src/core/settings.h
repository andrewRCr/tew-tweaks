// SPDX-License-Identifier: MIT

// settings.h: TEW_Tweaks.ini, read once at start-up into one struct that each feature is given

#pragma once

#include <wchar.h>

namespace tew {

/// [hud] position's names, by value
inline constexpr const char *HUD_POSITIONS[2] = {"top_left", "bottom_right"};
/// [fov] safe_haven_camera's names, by value
inline constexpr const char *SAFE_HAVEN_CAMERAS[3] = {"off", "closer", "match"};
/// [stamina] extra_base's names, by value
inline constexpr const char *STAMINA_NAMES[3] = {"off", "casual_survival", "all"};
/// [gunplay] extra_base_accuracy's names, by value
inline constexpr const char *ACCURACY_NAMES[3] = {"off", "casual_survival", "all"};

/// [fov] fov's range in horizontal degrees: the game's own views run from 48 (the gun aim) to 80 (ladders), and much
/// past 120 the picture stretches at the screen's edges
inline constexpr float FOV_MIN = 40.0f, FOV_MAX = 120.0f;
/// [fov] aim_fov's lowest, above the game's rifle scopes (7 and 20), which are left alone; its highest is FOV_MAX
inline constexpr float AIM_FOV_MIN = 30.0f;
/// [fov] aim_distance's highest: the aim camera then sits as far back as the standard view's (95 to the gun aim's 10)
inline constexpr float AIM_DISTANCE_MAX = 85.0f;

/// every setting, as read from the ini; the defaults are the shipped ini's
struct Settings {
    float fov = 78.0f;              ///< [fov] fov: the standard view, horizontal degrees; 0 off, else 40 to 120
    float aim_fov = 68.0f;          ///< [fov] aim_fov: a gun aim, horizontal degrees; 0 off, else 30 to 120
    float aim_distance = 25.0f;     ///< [fov] aim_distance: added to the aim camera's distance; 0 off, up to 85
    int safe_haven_camera = 1;             ///< [fov] safe_haven_camera: 0 off, 1 closer, 2 match
    float hud_toward_edge = 62.0f;  ///< [hud] toward_edge: up at top_left, down at bottom_right; layout units, 0 to 360
    int hud_position = 0;           ///< [hud] position: 0 top_left, 1 bottom_right
    bool fullscreen_scope = true;   ///< [hud] fullscreen_scope
    bool hide_crosshair_when_gun_lowered = true;  ///< [hud] hide_crosshair_when_gun_lowered: hide the reticle while the gun is lowered
    int stamina = 1;                ///< [stamina] extra_base: 0 off, 1 Casual and Survival, 2 every difficulty
    bool grab_drain_30fps = true;   ///< [fixes] grab_drain_30fps: a grab's drain at its 30 fps speed at any frame rate
    int trigger_buffer_ms = 150;    ///< [gunplay] trigger_buffer_ms: fire held this long after an early release; 0 off
    int extra_base_accuracy = 1;    ///< [gunplay] extra_base_accuracy: 0 off, 1 Casual and Survival, 2 every difficulty
    int log = 1;                    ///< [main] log: 0 none, 1 start-up and first uses, 2 everything (0 to 2)
};

/// the settings in the ini at path; anything missing or unreadable keeps its default
Settings read_settings(const wchar_t *path);

}  // namespace tew

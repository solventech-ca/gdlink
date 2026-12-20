/**
 * VibrationExecutor
 *
 * Triggers gamepad haptic feedback via Input singleton.
 */

#include "vibration_executor.h"
#include "../core/brick_schema.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(VibrationExecutor) {
    s.id("vibration")
            .name("Vibration")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("System")
            .menu_slot(306)
            .icon("Joypad");
    s.menu_tooltip("Plays a rumble pattern on a gamepad for feedback such as an impact.");
    s.prop_option("target", "Gamepad", { "Gamepad", "Handheld" })
            .label("Target")
            .tooltip(
                    "Gamepad: rumble a connected controller. Handheld: vibrate the phone (Android native + Web via navigator.vibrate). iOS Safari does not support web vibration.");
    s.prop_int("device_id", 0)
            .label("Device")
            .tooltip("Gamepad device ID (0 = first connected gamepad)")
            .visible_if("target", "Gamepad");
    s.prop_option("pattern", "Pulse", { "Pulse", "Continuous" })
            .label("Pattern")
            .tooltip("Pulse: fire once per activation | Continuous: re-trigger every tick while gate is active");
    s.prop_float("intensity", 0.5)
            .label("Intensity")
            .tooltip("Vibration strength (0.0-1.0). Ignored when Target=Handheld (browser/OS controls amplitude).")
            .min(0.0)
            .max(1.0)
            .visible_if("target", "Gamepad")
            .pack_group("vib");
    s.prop_float("duration", 0.2)
            .label("Duration")
            .tooltip("How long to vibrate in seconds")
            .min(0.0)
            .max(10.0)
            .pack_group("vib");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log vibration dispatch to console (controlled by ladybug button)")
            .hidden();
}

void VibrationExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &VibrationExecutor::execute);
}

VibrationExecutor::VibrationExecutor() { set_brick_type(TYPE_EXECUTOR); }

void VibrationExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Dictionary props = get_properties();

    String target = props.get("target", "Gamepad").operator String();
    int device_id = (int)props.get("device_id", 0);
    String pattern = props.get("pattern", "Pulse").operator String();
    double intensity = (double)props.get("intensity", 0.5);
    double duration = (double)props.get("duration", 0.2);
    bool verbose = props.get("verbose", false).operator bool();

    if (target == "Handheld") {
        // Phone / mobile-browser vibration. Godot routes this to
        // navigator.vibrate() on web exports and to the OS vibrator on Android.
        // intensity is ignored by the platform API — duration controls amplitude
        // perceptually. We pass duration in milliseconds.
        Input::get_singleton()->vibrate_handheld((int)(duration * 1000.0));
    } else {
        Input::get_singleton()->start_joy_vibration(device_id, intensity, intensity, duration);
    }

    if (verbose) {
        UtilityFunctions::print("[Vibration] ", get_name(), " | ", target, " | ", pattern, " | device=", device_id,
                " intensity=", String::num(intensity, 2), " dur=", String::num(duration, 2));
    }
}

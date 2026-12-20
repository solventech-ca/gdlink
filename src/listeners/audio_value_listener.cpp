#include "audio_value_listener.h"
#include "../core/brick_schema.h"
#include "audio_value_math.h"
#include "listener_output_utils.h"

#include <godot_cpp/classes/audio_server.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

GDLINK_BRICK_SCHEMA(AudioValueListener) {
    s.id("audio_value")
            .name("Audio Value")
            .category(LogicBrick::TYPE_LISTENER)
            .menu("Input")
            .menu_slot(206)
            .icon("AudioBus");
    s.dimension("Shared")
            .hosts({ "Node2D", "Node3D", "Control" })
            .menu_tooltip(
                    "Reads the peak level of an audio bus into a Local or Global variable. Use a dedicated bus to measure one sound source.");
    s.prop_string("bus_name", "Master")
            .label("Audio Bus")
            .tooltip(
                    "Reads the peak level of this audio bus. Route one player to a dedicated bus to isolate that source.");
    s.prop_option("scope", "Local", { "Local", "Global" })
            .label("Scope")
            .tooltip("Where the normalized level is written.");
    s.prop_variable("variable_name", "audio_level")
            .label("Variable")
            .tooltip("Receives the smoothed audio level in the range 0 to 1.")
            .variable_scope_property("scope");
    s.prop_float("min_db", -60.0)
            .label("Min dB")
            .tooltip("Peak dB at or below this maps to zero. Keep below Max dB.")
            .min(-120.0)
            .max(23.0)
            .step(1.0);
    s.prop_float("max_db", 0.0)
            .label("Max dB")
            .tooltip("Peak dB at or above this maps to one. Keep above Min dB.")
            .min(-119.0)
            .max(24.0)
            .step(1.0);
    s.prop_float("sensitivity", 1.0)
            .label("Sensitivity")
            .tooltip(String::utf8("Multiplies the normalized peak before smoothing, then clamps it to 0\xe2\x80\x93"
                                  "1."))
            .min(0.0)
            .max(10.0)
            .step(0.05);
    s.prop_float("smoothing_seconds", 0.15)
            .label("Smoothing (s)")
            .tooltip(
                    "Time constant for frame-rate-independent exponential smoothing. Zero follows the peak immediately.")
            .min(0.0)
            .max(5.0)
            .step(0.01);
    s.prop_float("threshold", 0.05)
            .label("Threshold")
            .tooltip("Listener is active when the smoothed value is greater than or equal to this level.")
            .min(0.0)
            .max(1.0)
            .step(0.01);
    s.prop_bool("invert", false)
            .label("Invert")
            .tooltip("Invert the listener output (True becomes False, False becomes True)");
}

void AudioValueListener::_bind_methods() {
    ClassDB::bind_method(D_METHOD("evaluate"), &AudioValueListener::evaluate);
    ClassDB::bind_method(D_METHOD("get_smoothed_value"), &AudioValueListener::get_smoothed_value);
}

AudioValueListener::AudioValueListener() { set_brick_type(TYPE_LISTENER); }

void AudioValueListener::_cache_context() {
    if (_runtime_node) { return; }
    Node *manager = Object::cast_to<Node>(get_parent());
    if (manager) {
        _runtime_node = manager->get_parent();
        if (_runtime_node) { _game_object = _runtime_node->get_parent(); }
    }
}

bool AudioValueListener::evaluate() {
    _cache_context();
    const Dictionary props = get_properties();
    String bus_name = props.get("bus_name", "Master").operator String().strip_edges();
    if (bus_name.is_empty()) { bus_name = "Master"; }
    String output_name = props.get("variable_name", "audio_level").operator String().strip_edges();
    if (output_name.is_empty()) { output_name = "audio_level"; }
    const bool global = props.get("scope", "Local").operator String() == "Global";
    const double minimum_db = props.get("min_db", -60.0).operator double();
    const double maximum_db = props.get("max_db", 0.0).operator double();
    const double sensitivity = props.get("sensitivity", 1.0).operator double();
    const double time_constant = props.get("smoothing_seconds", 0.15).operator double();
    const double threshold = props.get("threshold", 0.05).operator double();

    AudioServer *audio = AudioServer::get_singleton();
    const int bus_index = audio ? audio->get_bus_index(StringName(bus_name)) : -1;
    if (bus_index < 0) {
        // An invalid bus must not leave stale sound values driving a light.
        _smoothed_value = 0.0;
        gdlink_store_listener_value(_runtime_node, _game_object, global, output_name, _smoothed_value);
        if (!_missing_bus_warned) {
            UtilityFunctions::push_warning(
                    vformat("[GDLink Audio Value] Bus '%s' is unavailable; writing zero.", bus_name));
            _missing_bus_warned = true;
        }
        return false;
    }

    double peak_db = -INFINITY;
    const int channels = audio->get_bus_channels(bus_index);
    for (int channel = 0; channel < channels; ++channel) {
        peak_db = std::max(peak_db, static_cast<double>(audio->get_bus_peak_volume_left_db(bus_index, channel)));
        peak_db = std::max(peak_db, static_cast<double>(audio->get_bus_peak_volume_right_db(bus_index, channel)));
    }

    const double target = gdlink_audio_value::normalize_db(peak_db, minimum_db, maximum_db, sensitivity);
    // LogicBrickManager invokes one tick at its configured rate, which may not be 60 Hz.
    Node *manager = Object::cast_to<Node>(get_parent());
    const double tick_rate = manager && manager->has_method("get_tick_rate")
            ? static_cast<double>(manager->call("get_tick_rate"))
            : 60.0;
    const double delta = tick_rate > 0.0 ? 1.0 / tick_rate : 1.0 / 60.0;
    _smoothed_value = gdlink_audio_value::smooth(_smoothed_value, target, delta, time_constant);
    gdlink_store_listener_value(_runtime_node, _game_object, global, output_name, _smoothed_value);
    return gdlink_audio_value::is_active(_smoothed_value, threshold);
}

double AudioValueListener::get_smoothed_value() const { return _smoothed_value; }

void AudioValueListener::_on_tick() { set_state(evaluate() ? STATE_ACTIVE : STATE_INACTIVE); }

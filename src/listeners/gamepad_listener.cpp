/**
 * GamepadListener
 */

#include "gamepad_listener.h"
#include "../core/brick_schema.h"
#include "listener_output_utils.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <vector>

using namespace godot;

GDLINK_BRICK_SCHEMA(GamepadListener) {
    s.id("gamepad")
            .name("Gamepad")
            .category(LogicBrick::TYPE_LISTENER)
            .menu("Input")
            .menu_slot(204)
            .icon("Joypad")
            .open_prefix("sim_");
    s.menu_tooltip(
            "Reacts to gamepad buttons, sticks, directional pads, and triggers. Set a threshold for analog inputs.");
    s.prop_int("device", 0).label("Device").tooltip("Gamepad device ID (0-7, -1 for any)").min(-1).max(7);
    s.prop_option("input_type", "Button", { "Button", "Axis", "D-Pad", "Trigger" })
            .label("Input Type")
            .tooltip("Type of input");
    s.prop_option("button", "A", { "A", "B", "X", "Y", "LB", "RB", "Start", "Select", "LS", "RS", "L3", "R3" })
            .label("Button")
            .tooltip("[Button] Which button")
            .visible_if("input_type", "Button");
    s.prop_option("axis", "Left Stick X", { "Left Stick X", "Left Stick Y", "Right Stick X", "Right Stick Y" })
            .label("Axis")
            .tooltip("[Axis] Which analog stick")
            .visible_if("input_type", "Axis");
    s.prop_option("dpad", "Up", { "Up", "Down", "Left", "Right" })
            .label("D-Pad")
            .tooltip("D-Pad direction to listen for when the input type is D-Pad.")
            .visible_if("input_type", "D-Pad");
    s.prop_option("trigger", "LT", { "LT", "RT" })
            .label("Trigger")
            .tooltip("[Trigger] Left or Right trigger")
            .visible_if("input_type", "Trigger");
    s.prop_option("event_type", "Press", { "Press", "Release", "Hold" })
            .label("Event")
            .tooltip("When to fire: edge press, edge release, or continuous hold/threshold-active")
            .visible_if("input_type", gdl_array({ "Button", "Axis", "D-Pad", "Trigger" }));
    s.prop_option("axis_direction", "Positive", { "Positive", "Negative", "Any" })
            .label("Direction")
            .tooltip("[Axis] Which direction to detect")
            .visible_if("input_type", "Axis");
    s.prop_float("axis_threshold", 0.5)
            .label("Threshold")
            .tooltip("[Axis/Trigger] Minimum value to trigger")
            .min(0.0)
            .max(1.0)
            .visible_if("input_type", gdl_array({ "Axis", "Trigger" }));
    s.prop_float("dead_zone", 0.2)
            .label("Dead Zone")
            .tooltip("Ignore input below this value")
            .min(0.0)
            .max(1.0)
            .visible_if("input_type", gdl_array({ "Axis", "Trigger" }));
    s.prop_bool("expose_input_value", false)
            .label("Expose Value")
            .tooltip("[Axis/Trigger] Write the raw analog value into a variable every tick")
            .visible_if("input_type", gdl_array({ "Axis", "Trigger" }));
    s.prop_variable("expose_variable_name", "")
            .label("Variable")
            .tooltip("[Axis/Trigger] Variable that receives the analog value")
            .visible_if("expose_input_value", true)
            .visible_if("input_type", gdl_array({ "Axis", "Trigger" }))
            .variable_scope_property("expose_scope");
    s.prop_option("expose_scope", "Local", { "Local", "Global" })
            .label("Scope")
            .tooltip("Where exposed variables are written (shared by both exposure blocks below)");
    s.prop_bool("expose_gamepad_data", false)
            .label("Expose Data")
            .tooltip(
                    "Write device id, input type, code, value, and active flag into variables when the listener fires");
    s.prop_variable("expose_device_var", "")
            .label("Device Var")
            .tooltip("Variable that receives the device id")
            .visible_if("expose_gamepad_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_type_var", "")
            .label("Type Var")
            .tooltip("Variable that receives the input type")
            .visible_if("expose_gamepad_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_code_var", "")
            .label("Code Var")
            .tooltip("Variable that receives the input code")
            .visible_if("expose_gamepad_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_value_var", "")
            .label("Value Var")
            .tooltip("Variable that receives the input value")
            .visible_if("expose_gamepad_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_active_var", "")
            .label("Active Var")
            .tooltip("Variable that receives whether the input is active")
            .visible_if("expose_gamepad_data", true)
            .variable_scope_property("expose_scope");
    s.prop_string("expose_prefix", "gamepad")
            .label("Expose Prefix")
            .tooltip("Compatibility fallback when explicit output variables are empty")
            .hidden();
    s.prop_bool("invert", false).label("Invert").tooltip("Trigger when NOT pressed/moved");
    s.prop_bool("simulate_if_unavailable", false)
            .label("Simulate")
            .tooltip("Use simulated input when the device is unavailable")
            .hidden();
}

namespace {

String make_state_key(int64_t device, const String &category, int code, const String &suffix = String()) {
    String key = String::num_int64(device) + "_" + category + "_" + String::num_int64(code);
    if (!suffix.is_empty()) { key += "_" + suffix; }
    return key;
}

bool evaluate_axis_state(float axis_value, const String &direction, float threshold) {
    if (direction == "Positive") { return axis_value > threshold; }
    if (direction == "Negative") { return axis_value < -threshold; }
    return Math::abs(axis_value) > threshold;
}

void store_scoped_input_value(
        Node *runtime_node, Node *target, const String &scope, const String &variable_name, const Variant &value) {
    if (variable_name.is_empty()) { return; }

    if (scope == "Global") {
        if (!runtime_node) { return; }
        Node *globals = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
        if (globals && globals->has_method("set_variable")) { globals->call("set_variable", variable_name, value); }
        return;
    }

    if (!target) { return; }
    Dictionary local_vars = target->get_meta("local_variables", Dictionary()).operator Dictionary();
    local_vars[variable_name] = value;
    target->set_meta("local_variables", local_vars);
}

void expose_gamepad_payload(Node *runtime_node, Node *target, bool use_global_scope, const Dictionary &props,
        int64_t device, const String &input_type, const String &code, double value, bool active) {
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_device_var", "expose_prefix", "device", "gamepad"), device);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_type_var", "expose_prefix", "type", "gamepad"), input_type);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_code_var", "expose_prefix", "code", "gamepad"), code);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_value_var", "expose_prefix", "value", "gamepad"), value);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_active_var", "expose_prefix", "active", "gamepad"), active);
}

} // namespace

void GamepadListener::_bind_methods() {
    ClassDB::bind_method(D_METHOD("evaluate"), &GamepadListener::evaluate);
    ClassDB::bind_method(D_METHOD("reset_state"), &GamepadListener::reset_state);
}

GamepadListener::GamepadListener() { set_brick_type(TYPE_LISTENER); }

// Constant Mapping

JoyButton GamepadListener::get_button_constant(const String &name) {
    if (name == "A") return JOY_BUTTON_A;
    if (name == "B") return JOY_BUTTON_B;
    if (name == "X") return JOY_BUTTON_X;
    if (name == "Y") return JOY_BUTTON_Y;
    if (name == "LB") return JOY_BUTTON_LEFT_SHOULDER;
    if (name == "RB") return JOY_BUTTON_RIGHT_SHOULDER;
    if (name == "Start") return JOY_BUTTON_START;
    if (name == "Select") return JOY_BUTTON_BACK;
    if (name == "LS" || name == "L3") return JOY_BUTTON_LEFT_STICK;
    if (name == "RS" || name == "R3") return JOY_BUTTON_RIGHT_STICK;
    return JOY_BUTTON_A;
}

JoyAxis GamepadListener::get_axis_constant(const String &name) {
    if (name == "Left Stick X") return JOY_AXIS_LEFT_X;
    if (name == "Left Stick Y") return JOY_AXIS_LEFT_Y;
    if (name == "Right Stick X") return JOY_AXIS_RIGHT_X;
    if (name == "Right Stick Y") return JOY_AXIS_RIGHT_Y;
    return JOY_AXIS_LEFT_X;
}

JoyButton GamepadListener::get_dpad_constant(const String &name) {
    if (name == "Up") return JOY_BUTTON_DPAD_UP;
    if (name == "Down") return JOY_BUTTON_DPAD_DOWN;
    if (name == "Left") return JOY_BUTTON_DPAD_LEFT;
    if (name == "Right") return JOY_BUTTON_DPAD_RIGHT;
    return JOY_BUTTON_DPAD_UP;
}

JoyAxis GamepadListener::get_trigger_constant(const String &name) {
    if (name == "LT") return JOY_AXIS_TRIGGER_LEFT;
    if (name == "RT") return JOY_AXIS_TRIGGER_RIGHT;
    return JOY_AXIS_TRIGGER_LEFT;
}

// Core Evaluation

bool GamepadListener::evaluate() {
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) {
            _cached_runtime_node = cpp_mgr->get_parent();
            if (_cached_runtime_node) { _cached_game_object = _cached_runtime_node->get_parent(); }
        }
    }

    int64_t configured_device = get_property("device").operator int64_t();
    String input_type = get_property("input_type").operator String();
    if (input_type.is_empty()) { input_type = "Button"; }
    String event_type = get_property("event_type").operator String();
    if (event_type.is_empty()) { event_type = "Press"; }
    bool invert = get_property("invert").operator bool();

    Input *input = Input::get_singleton();
    if (!input) { return false; }

    std::vector<int64_t> devices_to_check;
    if (configured_device < 0) {
        PackedInt32Array connected = input->get_connected_joypads();
        devices_to_check.reserve(connected.size());
        for (int i = 0; i < connected.size(); i++) { devices_to_check.push_back((int64_t)connected[i]); }
    } else {
        devices_to_check.push_back(configured_device);
    }

    if (devices_to_check.empty()) { return false != invert; }

    bool verbose = get_property("verbose").operator bool();
    String verbose_payload;
    bool verbose_treat_hold = false;
    bool expose_input_value = get_property("expose_input_value").operator bool();
    String expose_variable_name = get_property("expose_variable_name").operator String();
    String expose_scope = get_property("expose_scope").operator String();
    bool expose_variable_debug = get_property("expose_variable_name_var_debug").operator bool();
    if (expose_scope.is_empty()) { expose_scope = "Local"; }
    bool expose_from_any_first_device = (configured_device < 0);

    // Broader gamepad payload exposure (writes prefixed variables on fire)
    bool expose_gamepad = get_property("expose_gamepad_data").operator bool();
    int64_t payload_device = 0;
    String payload_code = "";
    double payload_value = 0.0;
    bool payload_active = false;
    bool has_payload = false;

    if (get_property("simulate_if_unavailable").operator bool()) {
        bool sim_active = get_property("sim_active").operator bool();
        String sim_code = get_property("sim_code").operator String();
        if (sim_code.is_empty()) {
            sim_code = input_type == "Button" ? get_property("button").operator String() : input_type;
        }
        double sim_value = get_property("sim_value").get_type() == Variant::NIL
                ? (sim_active ? 1.0 : 0.0)
                : get_property("sim_value").operator double();

        if (expose_input_value && !expose_variable_name.is_empty()) {
            store_scoped_input_value(
                    _cached_runtime_node, _cached_game_object, expose_scope, expose_variable_name, sim_value);
        }
        bool simulated_result = sim_active != invert;
        if (simulated_result && expose_gamepad) {
            expose_gamepad_payload(_cached_runtime_node, _cached_game_object, expose_scope == "Global",
                    get_properties(), configured_device, input_type, sim_code, sim_value, sim_active);
        }
        return simulated_result;
    }

    auto evaluate_for_device = [&](int64_t device, bool allow_value_expose) -> bool {
        bool device_result = false;

        if (input_type == "Button") {
            String button_name = get_property("button").operator String();
            if (button_name.is_empty()) { button_name = "A"; }
            JoyButton button_const = get_button_constant(button_name);
            bool is_pressed = input->is_joy_button_pressed(device, button_const);

            // Edge detection using per-instance state
            String state_key = make_state_key(device, "button", (int)button_const);
            bool was_pressed = input_states.has(state_key) ? input_states[state_key] : false;

            if (event_type == "Press") {
                device_result = is_pressed && !was_pressed;
            } else if (event_type == "Release") {
                device_result = !is_pressed && was_pressed;
            } else if (event_type == "Hold") {
                device_result = is_pressed;
            }

            input_states[state_key] = is_pressed;
            if (device_result && verbose_payload.is_empty()) {
                verbose_payload = vformat("device=%d type=Button button=%s event=%s", device, button_name, event_type);
                verbose_treat_hold = (event_type == "Hold");
            }
            if (device_result && !has_payload) {
                payload_device = device;
                payload_code = button_name;
                payload_value = is_pressed ? 1.0 : 0.0;
                payload_active = is_pressed;
                has_payload = true;
            }
        } else if (input_type == "Axis") {
            String axis_name = get_property("axis").operator String();
            if (axis_name.is_empty()) { axis_name = "Left Stick X"; }
            JoyAxis axis_const = get_axis_constant(axis_name);
            float axis_value = input->get_joy_axis(device, axis_const);

            float dead_zone = get_property("dead_zone").operator double();
            if (dead_zone <= 0.0) { dead_zone = 0.2; }
            float threshold = get_property("axis_threshold").operator double();
            if (threshold <= 0.0) { threshold = 0.5; }
            String direction = get_property("axis_direction").operator String();
            if (direction.is_empty()) { direction = "Positive"; }

            if (Math::abs(axis_value) < dead_zone) { axis_value = 0.0f; }

            if (expose_input_value && allow_value_expose) {
                store_scoped_input_value(
                        _cached_runtime_node, _cached_game_object, expose_scope, expose_variable_name, axis_value);
                if (expose_variable_debug && !expose_variable_name.is_empty()) {
                    LogicBrick::log_variable_debug(_cached_runtime_node, this, "expose_variable_name", expose_scope,
                            expose_variable_name, axis_value, false, "write");
                }
            }

            bool is_active = evaluate_axis_state(axis_value, direction, threshold);
            String state_key = make_state_key(device, "axis", (int)axis_const, direction);
            bool was_active = input_states.has(state_key) ? input_states[state_key] : false;

            if (event_type == "Press") {
                device_result = is_active && !was_active;
            } else if (event_type == "Release") {
                device_result = !is_active && was_active;
            } else {
                device_result = is_active;
            }

            input_states[state_key] = is_active;
            if (device_result && verbose_payload.is_empty()) {
                verbose_payload = vformat("device=%d type=Axis axis=%s value=%.2f dir=%s event=%s threshold=%.2f",
                        device, axis_name, axis_value, direction, event_type, threshold);
                verbose_treat_hold = (event_type == "Hold");
            }
            if (device_result && !has_payload) {
                payload_device = device;
                payload_code = axis_name;
                payload_value = axis_value;
                payload_active = is_active;
                has_payload = true;
            }
        } else if (input_type == "Trigger") {
            String trigger_name = get_property("trigger").operator String();
            if (trigger_name.is_empty()) { trigger_name = "LT"; }
            JoyAxis trigger_const = get_trigger_constant(trigger_name);
            float trigger_value = input->get_joy_axis(device, trigger_const);

            float dead_zone = get_property("dead_zone").operator double();
            if (dead_zone <= 0.0) { dead_zone = 0.1; }
            float threshold = get_property("axis_threshold").operator double();
            if (threshold <= 0.0) { threshold = 0.5; }

            // Normalize DirectInput range (-1 to 1) to XInput range (0 to 1)
            if (trigger_value < 0.0f) { trigger_value = (trigger_value + 1.0f) / 2.0f; }
            if (trigger_value < dead_zone) { trigger_value = 0.0f; }

            if (expose_input_value && allow_value_expose) {
                store_scoped_input_value(
                        _cached_runtime_node, _cached_game_object, expose_scope, expose_variable_name, trigger_value);
                if (expose_variable_debug && !expose_variable_name.is_empty()) {
                    LogicBrick::log_variable_debug(_cached_runtime_node, this, "expose_variable_name", expose_scope,
                            expose_variable_name, trigger_value, false, "write");
                }
            }

            bool is_active = trigger_value > threshold;
            String state_key = make_state_key(device, "trigger", (int)trigger_const);
            bool was_active = input_states.has(state_key) ? input_states[state_key] : false;

            if (event_type == "Press") {
                device_result = is_active && !was_active;
            } else if (event_type == "Release") {
                device_result = !is_active && was_active;
            } else {
                device_result = is_active;
            }

            input_states[state_key] = is_active;
            if (device_result && verbose_payload.is_empty()) {
                verbose_payload = vformat("device=%d type=Trigger trigger=%s value=%.2f event=%s threshold=%.2f",
                        device, trigger_name, trigger_value, event_type, threshold);
                verbose_treat_hold = (event_type == "Hold");
            }
            if (device_result && !has_payload) {
                payload_device = device;
                payload_code = trigger_name;
                payload_value = trigger_value;
                payload_active = is_active;
                has_payload = true;
            }
        } else if (input_type == "D-Pad") {
            String dpad_dir = get_property("dpad").operator String();
            if (dpad_dir.is_empty()) { dpad_dir = "Up"; }
            JoyButton dpad_const = get_dpad_constant(dpad_dir);
            bool dpad_pressed = input->is_joy_button_pressed(device, dpad_const);

            // Edge detection for D-Pad
            String state_key = make_state_key(device, "dpad", (int)dpad_const);
            bool was_pressed = input_states.has(state_key) ? input_states[state_key] : false;

            if (event_type == "Press") {
                device_result = dpad_pressed && !was_pressed;
            } else if (event_type == "Release") {
                device_result = !dpad_pressed && was_pressed;
            } else if (event_type == "Hold") {
                device_result = dpad_pressed;
            }

            input_states[state_key] = dpad_pressed;
            if (device_result && verbose_payload.is_empty()) {
                verbose_payload = vformat("device=%d type=DPad dir=%s event=%s", device, dpad_dir, event_type);
                verbose_treat_hold = (event_type == "Hold");
            }
            if (device_result && !has_payload) {
                payload_device = device;
                payload_code = dpad_dir;
                payload_value = dpad_pressed ? 1.0 : 0.0;
                payload_active = dpad_pressed;
                has_payload = true;
            }
        }

        return device_result;
    };

    bool triggered = false;
    for (int i = 0; i < (int)devices_to_check.size(); i++) {
        int64_t device = devices_to_check[(size_t)i];
        bool allow_value_expose = !expose_from_any_first_device || i == 0;
        if (evaluate_for_device(device, allow_value_expose)) { triggered = true; }
    }

    bool final_triggered = triggered != invert;
    if (final_triggered && expose_gamepad && has_payload) {
        expose_gamepad_payload(_cached_runtime_node, _cached_game_object, expose_scope == "Global", get_properties(),
                payload_device, input_type, payload_code, payload_value, payload_active);
    }

    if (verbose) {
        if (triggered) {
            bool should_log = true;
            if (verbose_treat_hold) {
                if (verbose_hold_active) {
                    should_log = false;
                } else {
                    verbose_hold_active = true;
                }
            } else {
                verbose_hold_active = false;
            }

            if (should_log) {
                String label = String(get_name());
                String msg = vformat("[Gamepad] %s | %s", label, verbose_payload);
                UtilityFunctions::print(msg);
            }
        } else {
            verbose_hold_active = false;
        }
    }

    return triggered != invert;
}

void GamepadListener::reset_state() {
    input_states.clear();
    verbose_hold_active = false;
}

void GamepadListener::_on_tick() {
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) {
            _cached_runtime_node = cpp_mgr->get_parent();
            if (_cached_runtime_node) { _cached_game_object = _cached_runtime_node->get_parent(); }
        }
    }
    if (evaluate()) {
        set_state(STATE_ACTIVE);
    } else {
        set_state(STATE_INACTIVE);
    }
}

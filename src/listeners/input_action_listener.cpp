/**
 * InputActionListener: see input_action_listener.h.
 */

#include "input_action_listener.h"
#include "../core/brick_schema.h"
#include "listener_output_utils.h"

#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_map.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(InputActionListener) {
    s.id("input_action")
            .name("Input Action")
            .category(LogicBrick::TYPE_LISTENER)
            .menu("Input")
            .menu_slot(200)
            .icon("InputEventAction");
    s.menu_tooltip(
            "Reacts to an action from Project Settings > Input Map (for example \"jump\"). Players can rebind it, and one action can take keys, mouse and gamepad together.");
    s.prop("action", "option", "ui_accept")
            .label("Action")
            .tooltip(
                    "The action from Project Settings > Input Map. Add your own actions there (for example jump, move_left) and bind keys, mouse or gamepad to them.")
            .hint("action_options", true);
    s.prop_option("trigger_mode", "While Held", { "While Held", "On Press", "On Release" })
            .label("Trigger")
            .tooltip(
                    "While Held stays active while the action is pressed. On Press or On Release reacts once to that change.");
    s.prop_bool("exact_match", false)
            .label("Exact")
            .tooltip("Only react when no extra modifier keys are held (Shift+Space does not count as Space)");
    s.prop_bool("invert", false).label("Invert").tooltip("Trigger when the action is NOT pressed");
    s.prop_bool("expose_action_data", false)
            .label("Expose Data")
            .tooltip("Write the action's strength and pressed state into variables when the listener fires");
    s.prop_option("expose_scope", "Local", { "Local", "Global" })
            .label("Expose Scope")
            .tooltip("Where exposed action variables are written")
            .visible_if("expose_action_data", true);
    s.prop_variable("expose_strength_var", "")
            .label("Strength Var")
            .tooltip(
                    "Variable that receives the action strength (0 to 1; analog sticks and triggers give values in between)")
            .visible_if("expose_action_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_pressed_var", "")
            .label("Pressed Var")
            .tooltip("Variable that receives whether the action is currently pressed")
            .visible_if("expose_action_data", true)
            .variable_scope_property("expose_scope");
}

void InputActionListener::_bind_methods() {
    ClassDB::bind_method(D_METHOD("evaluate"), &InputActionListener::evaluate);
    ClassDB::bind_method(D_METHOD("reset_state"), &InputActionListener::reset_state);
}

InputActionListener::InputActionListener() { set_brick_type(TYPE_LISTENER); }

bool InputActionListener::evaluate() {
    const StringName action = StringName(get_property("action").operator String().strip_edges());
    String trigger_mode = get_property("trigger_mode").operator String();
    if (trigger_mode.is_empty()) trigger_mode = "While Held";
    const bool exact = get_property("exact_match").operator bool();
    const bool invert = get_property("invert").operator bool();

    Input *input = Input::get_singleton();
    InputMap *map = InputMap::get_singleton();
    if (!input || !map || String(action).is_empty()) return invert;
    if (!map->has_action(action)) {
        if (_warned_action != String(action)) {
            _warned_action = action;
            UtilityFunctions::push_warning(
                    vformat("GDLink Input Action: no action '%s' in Project Settings > Input Map.", action));
        }
        return invert;
    }

    // A tap that went down and up between two ticks: the latch counted it.
    _latch.step_action(action, exact);
    const bool currently_pressed = input->is_action_pressed(action, exact);

    bool is_triggered = false;
    if (trigger_mode == "On Press") {
        is_triggered = (currently_pressed && !was_pressed) || _latch.pressed;
    } else if (trigger_mode == "On Release") {
        is_triggered = (!currently_pressed && was_pressed) || _latch.released;
    } else {
        is_triggered = currently_pressed || _latch.pressed;
    }
    was_pressed = currently_pressed;

    if (get_property("verbose").operator bool()) {
        const bool treat_as_hold = (trigger_mode == "While Held");
        bool should_log = false;
        if (is_triggered) {
            if (!treat_as_hold || !verbose_hold_active) {
                should_log = true;
                verbose_hold_active = treat_as_hold;
            }
        } else if (treat_as_hold && !currently_pressed) {
            verbose_hold_active = false;
        }
        if (should_log) {
            const String label = String(get_name());
            LogicBrick::verbose_log(Object::cast_to<Node>(get_parent()), label,
                    vformat("[Input Action] %s | action=%s mode=%s strength=%.2f", label, action, trigger_mode,
                            input->get_action_strength(action, exact)));
        }
    }

    const bool final_result = invert ? !is_triggered : is_triggered;
    if (final_result && get_property("expose_action_data").operator bool()) {
        const bool global = get_property("expose_scope").operator String() == "Global";
        const Dictionary props = get_properties();
        const String strength_var = String(props.get("expose_strength_var", "")).strip_edges();
        const String pressed_var = String(props.get("expose_pressed_var", "")).strip_edges();
        if (!strength_var.is_empty()) {
            gdlink_store_listener_value(_cached_runtime_node, _cached_game_object, global, strength_var,
                    input->get_action_strength(action, exact));
        }
        if (!pressed_var.is_empty()) {
            gdlink_store_listener_value(
                    _cached_runtime_node, _cached_game_object, global, pressed_var, currently_pressed);
        }
    }
    return final_result;
}

void InputActionListener::reset_state() {
    const StringName action = StringName(get_property("action").operator String().strip_edges());
    Input *input = Input::get_singleton();
    InputMap *map = InputMap::get_singleton();
    const bool exact = get_property("exact_match").operator bool();
    was_pressed = input && map && !String(action).is_empty() && map->has_action(action) &&
            input->is_action_pressed(action, exact);
    verbose_hold_active = false;
    _latch.reset();
}

void InputActionListener::_on_tick() {
    if (!_cached_runtime_node) {
        if (Node *cpp_mgr = Object::cast_to<Node>(get_parent())) {
            _cached_runtime_node = cpp_mgr->get_parent();
            if (_cached_runtime_node) _cached_game_object = _cached_runtime_node->get_parent();
        }
    }
    set_state(evaluate() ? STATE_ACTIVE : STATE_INACTIVE);
}

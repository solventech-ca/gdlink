/**
 * PropertyListener
 */

#include "property_listener.h"
#include "../core/brick_schema.h"
#include "../core/runtime_tick.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/variant.hpp>
#include <godot_cpp/variant/transform2d.hpp>
#include <godot_cpp/variant/transform3d.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(PropertyListener) {
    s.id("variable_listener")
            .name("Variable")
            .category(LogicBrick::TYPE_LISTENER)
            .menu("Logic")
            .menu_slot(401)
            .icon("Variant");
    s.dimension("Shared")
            .hosts({ "Node2D", "Node3D", "Control" })
            .menu_tooltip(
                    "Compares a Local or Global variable against a value and activates when the comparison is true.");
    s.prop_option("scope", "Global", { "Global", "Local" })
            .label("Scope")
            .tooltip("Global: Check shared variables. Local: Check this node's variables");
    s.prop_variable("property_name", "")
            .label("Var Name")
            .tooltip("Variable to check (Timer dicts and the reserved Global '_system_time' supported)")
            .variable_scope_property("scope");
    s.prop_option("timer_field", "",
             { "", "elapsed_seconds", "remaining_seconds", "duration_seconds", "is_running", "is_paused", "is_finished",
                     "hour", "minute", "second", "unix_time", "year", "month", "day", "formatted", "hms", "hm",
                     "position", "rotation", "scale", "origin", "basis_x", "basis_y", "basis_z" })
            .label("Field")
            .tooltip(
                    "Optional Dictionary/Transform subfield. Timer dicts: elapsed/remaining/etc. _system_time: formatted/hms/hm/hour/minute/second/etc. Transform2D/3D: position/rotation/scale/origin/basis axes.");
    s.prop_option("comparison", "Equal",
             { "Equal", "Not Equal", "Greater", "Less", "Greater or Equal", "Less or Equal", "In Range", "Is Empty",
                     "Is Not Empty" })
            .label("Test")
            .tooltip("Type of comparison to perform");
    s.prop_string("value", "")
            .label("Value")
            .tooltip("Value to compare against")
            .visible_if("comparison",
                    gdl_array({ "Equal", "Not Equal", "Greater", "Less", "Greater or Equal", "Less or Equal" }));
    s.prop_float("range_min", 0.0)
            .label("Min")
            .tooltip("In Range: lower bound (inclusive)")
            .visible_if("comparison", "In Range");
    s.prop_float("range_max", 0.0)
            .label("Max")
            .tooltip("In Range: upper bound (inclusive)")
            .visible_if("comparison", "In Range");
    s.prop_bool("consume", false)
            .label("Consume")
            .tooltip(
                    "Clear the variable after this listener fires, so one write is matched exactly once. Executors in the firing tick still see the value; it is gone from the next tick. Use with several Equal listeners to route one Random result to exactly one chain.");
    s.prop_bool("invert", false)
            .label("Invert")
            .tooltip("Invert the listener output (True becomes False, False becomes True)");
}

void VariableListenerConfig::parse(const Dictionary &p_props) {
    scope = p_props.get("scope", "Global").operator String();
    global = scope == "Global";
    property_name = p_props.get("property_name", "").operator String();
    property_meta = StringName(property_name);
    nested = property_name.contains(".");
    if (nested) property_path = NodePath(property_name);
    test_value = p_props.get("value", "");
    const String c = p_props.get("comparison", "Equal").operator String();
    comparison = c == "Equal"         ? EQUAL
            : c == "Not Equal"        ? NOT_EQUAL
            : c == "Greater"          ? GREATER
            : c == "Less"             ? LESS
            : c == "Greater or Equal" ? GREATER_OR_EQUAL
            : c == "Less or Equal"    ? LESS_OR_EQUAL
            : c == "In Range"         ? IN_RANGE
            : c == "Is Empty"         ? IS_EMPTY
            : c == "Is Not Empty"     ? IS_NOT_EMPTY
                                      : OTHER;
    invert = p_props.get("invert", false).operator bool();
    variable_debug = p_props.get("property_name_var_debug", false).operator bool();
    timer_field = p_props.get("timer_field", "").operator String();
    range_min = (double)p_props.get("range_min", 0.0);
    range_max = (double)p_props.get("range_max", 0.0);
    consume = p_props.get("consume", false).operator bool();
}

void PropertyListener::_bind_methods() { ClassDB::bind_method(D_METHOD("evaluate"), &PropertyListener::evaluate); }

PropertyListener::PropertyListener() {
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
    set_brick_type(TYPE_LISTENER);
}

PropertyListener::~PropertyListener() {
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
}

// Type Conversion

Variant PropertyListener::convert_value(const Variant &value_input, Variant::Type target_type) {
    if (value_input.get_type() == target_type) { return value_input; }
    if (value_input.get_type() == Variant::NIL) { return Variant(); }

    switch (target_type) {
        case Variant::BOOL: {
            if (value_input.get_type() == Variant::STRING) {
                String lower = value_input.operator String().to_lower();
                if (lower == "true" || lower == "1" || lower == "yes") return true;
                if (lower == "false" || lower == "0" || lower == "no") return false;
                return false;
            }
            return (bool)value_input;
        }
        case Variant::INT: return (int64_t)value_input;
        case Variant::FLOAT: return (double)value_input;
        case Variant::STRING: return value_input.stringify();
        default: break;
    }
    return value_input;
}

// Core Evaluation

bool PropertyListener::evaluate() {
    if (!_cached_runtime_node || !_cached_game_object) { return false; }

    // Configuration from brick properties, parsed when they change.
    VariableListenerConfig &c = const_cast<VariableListenerConfig &>(_config.get(this));
    const GDLinkTickKeys &k = GDLinkRuntimeTick::keys();
    const String &scope = c.scope;
    const String &property_name = c.property_name;
    const bool invert = c.invert;
    const bool variable_debug = c.variable_debug;

    if (property_name.is_empty()) { return false; }

    Variant current_value;
    bool found = false;

    if (c.global) {
        // Check global variables system (an absolute path: there is a node exactly when has_node would say so)
        Node *globals = _cached_runtime_node->get_node_or_null(k.globals_path);
        if (!globals) { return invert; }
        // Call has_variable and get_variable on GDLinkGlobals
        bool has_var = globals->call(k.has_variable, property_name).operator bool();
        if (!has_var) { return false; }
        current_value = globals->call(k.get_variable, property_name);
        found = true;
    } else {
        // Local scope — check game object (parent of runtime)
        Node *parent = _cached_game_object;

        // Check for nested property (contains ".")
        if (c.nested) {
            current_value = parent->get_indexed(c.property_path);
            found = true;
        } else {
            // Check direct metadata
            if (parent->has_meta(c.property_meta)) {
                current_value = parent->get_meta(c.property_meta);
                found = true;
            }
            // Fallback: Check local variables stored in metadata
            else if (parent->has_meta(k.local_variables)) {
                Dictionary local_vars = parent->get_meta(k.local_variables).operator Dictionary();
                if (local_vars.has(property_name)) {
                    current_value = local_vars[property_name];
                    found = true;
                }
            }
        }
    }

    if (!found) {
        if (variable_debug) {
            LogicBrick::log_variable_debug(
                    _cached_runtime_node, this, "property_name", scope, property_name, Variant(), true);
        }
        return false;
    }
    if (variable_debug) {
        LogicBrick::log_variable_debug(
                _cached_runtime_node, this, "property_name", scope, property_name, current_value, false);
    }

    // Dictionary / Transform subfield extraction.
    // The serialized key remains timer_field for compatibility, but the UI now
    // presents it as a generic Field selector.
    const String &timer_field = c.timer_field;
    if (current_value.get_type() == Variant::DICTIONARY && !timer_field.is_empty()) {
        Dictionary dict = current_value.operator Dictionary();
        bool is_timer = dict.has("mode") && dict.has("elapsed_seconds");
        if (timer_field == "remaining_seconds" && is_timer) {
            double dur = (double)dict.get("duration_seconds", 0.0);
            double el = (double)dict.get("elapsed_seconds", 0.0);
            current_value = Math::max(dur - el, 0.0);
        } else if (timer_field == "is_running") {
            current_value = (bool)dict.get("running", false);
        } else if (timer_field == "is_paused") {
            current_value = (bool)dict.get("paused", false);
        } else if (timer_field == "is_finished" && is_timer) {
            String mode = dict.get("mode", "Count Up").operator String();
            double dur = (double)dict.get("duration_seconds", 0.0);
            double el = (double)dict.get("elapsed_seconds", 0.0);
            bool running = (bool)dict.get("running", false);
            current_value = (mode == "Count Down") ? (el >= dur && !running) : false;
        } else if (dict.has(timer_field)) {
            current_value = dict[timer_field];
        }
    } else if (current_value.get_type() == Variant::TRANSFORM2D && !timer_field.is_empty()) {
        Transform2D transform = current_value.operator Transform2D();
        if (timer_field == "position" || timer_field == "origin") {
            current_value = transform.get_origin();
        } else if (timer_field == "rotation") {
            current_value = transform.get_rotation();
        } else if (timer_field == "scale") {
            current_value = transform.get_scale();
        }
    } else if (current_value.get_type() == Variant::TRANSFORM3D && !timer_field.is_empty()) {
        Transform3D transform = current_value.operator Transform3D();
        if (timer_field == "position" || timer_field == "origin") {
            current_value = transform.get_origin();
        } else if (timer_field == "rotation") {
            current_value = transform.get_basis().get_euler();
        } else if (timer_field == "scale") {
            current_value = transform.get_basis().get_scale();
        } else if (timer_field == "basis_x") {
            current_value = transform.get_basis().get_column(0);
        } else if (timer_field == "basis_y") {
            current_value = transform.get_basis().get_column(1);
        } else if (timer_field == "basis_z") {
            current_value = transform.get_basis().get_column(2);
        }
    }

    // Is Empty — true if string len 0, array len 0, dict empty, or null.
    if (c.comparison == VariableListenerConfig::IS_EMPTY) {
        bool empty = false;
        Variant::Type t = current_value.get_type();
        if (t == Variant::NIL)
            empty = true;
        else if (t == Variant::STRING)
            empty = current_value.operator String().is_empty();
        else if (t == Variant::ARRAY)
            empty = current_value.operator Array().is_empty();
        else if (t == Variant::DICTIONARY)
            empty = current_value.operator Dictionary().is_empty();
        return empty != invert;
    }
    if (c.comparison == VariableListenerConfig::IS_NOT_EMPTY) {
        bool empty = false;
        Variant::Type t = current_value.get_type();
        if (t == Variant::NIL)
            empty = true;
        else if (t == Variant::STRING)
            empty = current_value.operator String().is_empty();
        else if (t == Variant::ARRAY)
            empty = current_value.operator Array().is_empty();
        else if (t == Variant::DICTIONARY)
            empty = current_value.operator Dictionary().is_empty();
        return (!empty) != invert;
    }
    // In Range — numeric: range_min <= current <= range_max
    if (c.comparison == VariableListenerConfig::IN_RANGE) {
        const double rmin = c.range_min;
        const double rmax = c.range_max;
        double cur = 0.0;
        Variant::Type tc = current_value.get_type();
        if (tc == Variant::INT || tc == Variant::FLOAT)
            cur = (double)current_value;
        else if (current_value.stringify().is_valid_float())
            cur = current_value.stringify().to_float();
        else
            return false != invert;
        return (cur >= rmin && cur <= rmax) != invert;
    }

    // Convert test_value to same type as current_value
    if (c.typed_for != current_value.get_type()) {
        c.typed_test = convert_value(c.test_value, current_value.get_type());
        c.typed_for = current_value.get_type();
    }
    const Variant &typed_test = c.typed_test;

    // Equality comparisons
    if (c.comparison == VariableListenerConfig::EQUAL) {
        return (current_value == typed_test) != invert;
    } else if (c.comparison == VariableListenerConfig::NOT_EQUAL) {
        return (current_value != typed_test) != invert;
    }

    // Numeric comparisons
    double num_current = 0.0;
    double num_test = 0.0;
    bool can_compare = false;

    Variant::Type type_cur = current_value.get_type();
    Variant::Type type_test = typed_test.get_type();

    if ((type_cur == Variant::INT || type_cur == Variant::FLOAT) &&
            (type_test == Variant::INT || type_test == Variant::FLOAT)) {
        num_current = (double)current_value;
        num_test = (double)typed_test;
        can_compare = true;
    } else {
        // Try converting string representations
        String s_current = current_value.stringify();
        String s_test = typed_test.stringify();
        if (s_current.is_valid_float() && s_test.is_valid_float()) {
            num_current = s_current.to_float();
            num_test = s_test.to_float();
            can_compare = true;
        }
    }

    if (can_compare) {
        if (c.comparison == VariableListenerConfig::GREATER) return (num_current > num_test) != invert;
        if (c.comparison == VariableListenerConfig::LESS) return (num_current < num_test) != invert;
        if (c.comparison == VariableListenerConfig::GREATER_OR_EQUAL) return (num_current >= num_test) != invert;
        if (c.comparison == VariableListenerConfig::LESS_OR_EQUAL) return (num_current <= num_test) != invert;
    }

    return false != invert;
}

void PropertyListener::_on_tick() {
    // Cache parent chain on first use
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) {
            _cached_runtime_node = cpp_mgr->get_parent();
            if (_cached_runtime_node) { _cached_game_object = _cached_runtime_node->get_parent(); }
        }
    }

    const VariableListenerConfig &c = _config.get(this);
    const String scope = c.scope;
    const String property_name = c.property_name;
    const bool consume = c.consume;

    if (_consume_pending) {
        _clear_variable(scope, property_name);
        _consume_pending = false;
    }

    bool result = evaluate();
    if (result && consume && !property_name.is_empty() && !property_name.contains(".")) { _consume_pending = true; }
    set_state(result ? STATE_ACTIVE : STATE_INACTIVE);
}

void PropertyListener::_clear_variable(const String &scope, const String &property_name) {
    if (!_cached_runtime_node || !_cached_game_object || property_name.is_empty()) return;
    if (scope == "Global") {
        Node *globals = _cached_runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
        if (globals && globals->has_method("delete_variable")) { globals->call("delete_variable", property_name); }
        return;
    }
    Node *parent = _cached_game_object;
    if (parent->has_meta(property_name)) { parent->remove_meta(property_name); }
    if (parent->has_meta("local_variables")) {
        Dictionary local_vars = parent->get_meta("local_variables").operator Dictionary();
        if (local_vars.has(property_name)) {
            local_vars.erase(property_name);
            parent->set_meta("local_variables", local_vars);
        }
    }
}

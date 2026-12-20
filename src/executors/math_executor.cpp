/**
 * MathExecutor
 */

#include "math_executor.h"
#include "../core/brick_schema.h"
#include "../core/value_parse.h"

#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <limits>

using namespace godot;

GDLINK_BRICK_SCHEMA(MathExecutor) {
    s.id("math").name("Math").category(LogicBrick::TYPE_EXECUTOR).menu("Logic").menu_slot(503).icon("Curve");
    s.dimension("Shared")
            .hosts({ "Node2D", "Node3D", "Control" })
            .menu_tooltip("Calculates with numbers, vectors, or arrays and works with Local or Global variables.");
    s.prop_option("scope", "Global", { "Global", "Local" })
            .label("Scope")
            .tooltip("Global: Modify shared variables. Local: Modify this node's variables");
    s.prop_variable("property_name", "")
            .label("Variable")
            .tooltip("Variable to modify")
            .variable_scope_property("scope");
    s.prop_option("input_mode", "Current Variable", { "Current Variable", "Source Variable" })
            .label("Input")
            .tooltip(
                    "Current Variable: operate on the destination variable. Source Variable: read one variable and write the result into another.");
    s.prop_option("source_scope", "Local", { "Global", "Local" })
            .label("Src Scope")
            .tooltip("Source variable scope when Input is Source Variable")
            .visible_if("input_mode", "Source Variable");
    s.prop_variable("source_variable", "")
            .label("Source Var")
            .tooltip("Variable to read before applying the math operation")
            .visible_if("input_mode", "Source Variable")
            .variable_scope_property("source_scope");
    s.prop_option("value_type", "Number", { "Number", "Vector2", "Vector3", "Array", "Timer" })
            .label("Type")
            .tooltip(
                    "Value type. Math handles numbers, vectors, array numeric/index operations, and Timer variable time adjustments.");
    s.prop_option("operation", "Add",
             { "Add", "Subtract", "Multiply", "Divide", "Modulo", "Set", "Clamp", "Sin", "Cos", "Tan", "Sqrt", "Abs",
                     "Floor", "Ceil", "Round" })
            .label("Operation")
            .tooltip("Math operation to perform on the variable")
            .visible_if("value_type", "Number");
    s.prop_float("value", 0.0)
            .label("Value")
            .tooltip("Value to use in the operation")
            .visible_if("operation", gdl_array({ "Add", "Subtract", "Multiply", "Divide", "Modulo", "Set" }))
            .visible_if("value_type", "Number")
            .hint("no_vl", true);
    s.prop_option("conversion_preset", "None", { "None", "M/S to KM/H", "M/S to MPH" })
            .label("Preset")
            .tooltip("Optional post-operation unit conversion for numeric results")
            .visible_if("value_type", "Number");
    s.prop_option("operation_vec", "Set",
             { "Set", "Add", "Subtract", "Multiply", "Scale", "Normalize", "Abs", "Floor", "Ceil", "Round" })
            .label("Operation")
            .tooltip(
                    "Choose how to change the destination vector. Scale multiplies by one number. Multiply uses a separate multiplier for each component.")
            .visible_if("value_type", gdl_array({ "Vector2", "Vector3" }));
    s.prop("vec2_value", "vector2", Variant(Vector2(0.0, 0.0)))
            .label("Value")
            .tooltip("X and Y values to assign, add, subtract, or multiply component by component.")
            .visible_if("operation_vec", gdl_array({ "Set", "Add", "Subtract", "Multiply" }))
            .visible_if("value_type", "Vector2");
    s.prop("vec3_value", "vector3", Variant(Vector3(0.0, 0.0, 0.0)))
            .label("Value")
            .tooltip("X, Y, and Z values to assign, add, subtract, or multiply component by component.")
            .visible_if("operation_vec", gdl_array({ "Set", "Add", "Subtract", "Multiply" }))
            .visible_if("value_type", "Vector3");
    s.prop_float("scale_value", 1.0)
            .label("Scalar")
            .tooltip("Scalar multiplier for Scale operation")
            .min(-999999.0)
            .max(999999.0)
            .visible_if("operation_vec", "Scale")
            .visible_if("value_type", gdl_array({ "Vector2", "Vector3" }));
    s.prop_option("operation_array", "Length", { "Length", "Get At", "Set At", "Sum", "Average", "Min", "Max" })
            .label("Operation")
            .tooltip(
                    "Length counts array elements. Get At reads one Index. Set At writes one typed value. Sum adds numeric entries. Average is Sum divided by numeric entry count. Min/Max find the lowest/highest numeric entry. Aggregates skip text/items.")
            .visible_if("value_type", "Array");
    s.prop_int("array_index", 0)
            .label("Index")
            .tooltip("Index used by Get At / Set At")
            .min(0)
            .max(999999)
            .visible_if("operation_array", gdl_array({ "Get At", "Set At" }))
            .visible_if("value_type", "Array");
    s.prop_option("array_set_value_type", "Float",
             { "Integer", "Float", "Boolean", "String", "Vector2", "Vector3", "Color", "Array" })
            .label("Value Type")
            .tooltip("Literal value type written by Array Set At")
            .visible_if("operation_array", "Set At")
            .visible_if("value_type", "Array");
    s.prop_int("array_int_value", 0)
            .label("Integer")
            .tooltip("Integer value written by Set At")
            .visible_if("array_set_value_type", "Integer")
            .visible_if("operation_array", "Set At")
            .visible_if("value_type", "Array");
    s.prop_float("array_numeric_value", 0.0)
            .label("Float")
            .tooltip("Float value written by Set At")
            .visible_if("array_set_value_type", "Float")
            .visible_if("operation_array", "Set At")
            .visible_if("value_type", "Array");
    s.prop_bool("array_bool_value", false)
            .label("Boolean")
            .tooltip("Boolean value written by Set At")
            .visible_if("array_set_value_type", "Boolean")
            .visible_if("operation_array", "Set At")
            .visible_if("value_type", "Array");
    s.prop_string("array_text_value", "")
            .label("Text")
            .tooltip("String/resource path written by Set At")
            .visible_if("array_set_value_type", "String")
            .visible_if("operation_array", "Set At")
            .visible_if("value_type", "Array");
    s.prop("array_vector2_value", "vector2", Variant(Vector2(0.0, 0.0)))
            .label("Vector2")
            .tooltip("Vector2 value written by Set At")
            .visible_if("array_set_value_type", "Vector2")
            .visible_if("operation_array", "Set At")
            .visible_if("value_type", "Array");
    s.prop("array_vector3_value", "vector3", Variant(Vector3(0.0, 0.0, 0.0)))
            .label("Vector3")
            .tooltip("Vector3 value written by Set At")
            .visible_if("array_set_value_type", "Vector3")
            .visible_if("operation_array", "Set At")
            .visible_if("value_type", "Array");
    s.prop("array_color_value", "color", Variant(Color(1.0, 1.0, 1.0, 1.0)))
            .label("Color")
            .tooltip("Color value written by Set At")
            .visible_if("array_set_value_type", "Color")
            .visible_if("operation_array", "Set At")
            .visible_if("value_type", "Array");
    s.prop_string("array_literal_value", "[]")
            .label("Array")
            .tooltip("Array literal written with Godot/JSON-style syntax, for example [1, \"res://audio.wav\"]")
            .visible_if("array_set_value_type", "Array")
            .visible_if("operation_array", "Set At")
            .visible_if("value_type", "Array");
    s.prop_bool("use_clamp", false)
            .label("Clamp")
            .tooltip("Apply min/max constraints after operation")
            .visible_if("value_type", "Number");
    s.prop_float("min_value", 0.0)
            .label("Min")
            .tooltip("Minimum allowed value")
            .min(-999999.0)
            .max(999999.0)
            .visible_if("use_clamp", true)
            .visible_if("value_type", "Number");
    s.prop_float("max_value", 100.0)
            .label("Max")
            .tooltip("Maximum allowed value")
            .min(-999999.0)
            .max(999999.0)
            .visible_if("use_clamp", true)
            .visible_if("value_type", "Number");
    s.prop_option("timer_operation", "Add Seconds",
             { "Add Seconds", "Subtract Seconds", "Set Elapsed", "Set Duration", "Reset" })
            .label("Operation")
            .tooltip("Timer dictionary field to modify")
            .visible_if("value_type", "Timer");
    s.prop_float("timer_value_seconds", 0.0)
            .label("Seconds")
            .tooltip("Value in seconds for the timer operation")
            .min(-999999.0)
            .max(999999.0)
            .step(0.1)
            .visible_if(
                    "timer_operation", gdl_array({ "Add Seconds", "Subtract Seconds", "Set Elapsed", "Set Duration" }))
            .visible_if("value_type", "Timer");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log Math operations (controlled by ladybug button)")
            .hidden();
    s.prop_bool("min_enabled", true).label("Min On").tooltip("Apply the minimum").hidden();
    s.prop_bool("max_enabled", true).label("Max On").tooltip("Apply the maximum").hidden();
}

namespace {

double numeric_variant_to_double(const Variant &value) {
    switch (value.get_type()) {
        case Variant::INT: return (double)(int64_t)value;
        case Variant::FLOAT: return (double)value;
        case Variant::BOOL: return ((bool)value) ? 1.0 : 0.0;
        default: return 0.0;
    }
}

bool try_variant_to_double(const Variant &value, double &out_value) {
    switch (value.get_type()) {
        case Variant::INT: out_value = (double)(int64_t)value; return true;
        case Variant::FLOAT: out_value = (double)value; return true;
        case Variant::BOOL: out_value = value.operator bool() ? 1.0 : 0.0; return true;
        case Variant::STRING: {
            String text = value.operator String();
            if (text.is_valid_int() || text.is_valid_float()) {
                out_value = text.to_float();
                return true;
            }
            return false;
        }
        default: return false;
    }
}

Variant get_array_set_literal(const Dictionary &props) {
    String value_type = props.get("array_set_value_type", "Float").operator String();
    if (value_type == "Integer") { return props.get("array_int_value", 0); }
    if (value_type == "Float" || value_type == "Number") { return props.get("array_numeric_value", 0.0); }
    if (value_type == "Boolean") { return props.get("array_bool_value", false); }
    if (value_type == "String") { return props.get("array_text_value", ""); }
    if (value_type == "Vector2") { return props.get("array_vector2_value", Variant(Vector2())); }
    if (value_type == "Vector3") { return props.get("array_vector3_value", Variant(Vector3())); }
    if (value_type == "Color") { return props.get("array_color_value", Variant(Color(1, 1, 1, 1))); }
    if (value_type == "Array") {
        return ValueParse::array_literal(props.get("array_literal_value", "[]").operator String());
    }
    return props.get("array_numeric_value", 0.0);
}

Dictionary get_local_constraints(Node *target, const String &name) {
    Dictionary empty;
    if (!target) { return empty; }
    Variant meta = target->get_meta("local_var_constraints", Dictionary());
    if (meta.get_type() != Variant::DICTIONARY) { return empty; }
    Dictionary constraints = meta.operator Dictionary();
    if (constraints.has(name)) {
        Variant entry = constraints[name];
        if (entry.get_type() == Variant::DICTIONARY) { return entry.operator Dictionary(); }
    }
    return empty;
}

void set_local_constraints(Node *target, const String &name, const Variant &min_value, const Variant &max_value) {
    if (!target) { return; }
    bool has_min = min_value.get_type() != Variant::NIL;
    bool has_max = max_value.get_type() != Variant::NIL;
    if (!has_min && !has_max) { return; }
    Dictionary constraints = target->get_meta("local_var_constraints", Dictionary()).operator Dictionary();
    Dictionary entry;
    if (has_min) { entry["min"] = min_value; }
    if (has_max) { entry["max"] = max_value; }
    constraints[name] = entry;
    target->set_meta("local_var_constraints", constraints);
}

Dictionary get_global_constraints(Node *globals, const String &name) {
    if (!globals || !globals->has_method("get_constraints")) { return Dictionary(); }
    Variant constraints = globals->call("get_constraints", name);
    if (constraints.get_type() == Variant::DICTIONARY) { return constraints.operator Dictionary(); }
    return Dictionary();
}

void set_global_constraints(Node *globals, const String &name, const Variant &min_value, const Variant &max_value) {
    if (!globals || !globals->has_method("set_constraints")) { return; }
    bool has_min = min_value.get_type() != Variant::NIL;
    bool has_max = max_value.get_type() != Variant::NIL;
    if (!has_min && !has_max) { return; }
    Array args;
    args.push_back(name);
    args.push_back(min_value);
    args.push_back(max_value);
    // In memory only: persisting saved project.godot (ProjectSettings.save) on every execution, writing the game's
    // live global values into the project file - a demo's zoom left cam_distance at 1.0 for the next run.
    args.push_back(false);
    globals->callv("set_constraints", args);
}

double clamp_scalar(double value, bool has_min, double min_value, bool has_max, double max_value) {
    if (has_min && value < min_value) { value = min_value; }
    if (has_max && value > max_value) { value = max_value; }
    return value;
}

Variant clamp_variant(const Variant &value, Variant::Type type, bool has_min, double min_value, bool has_max,
        double max_value, bool prefer_int) {
    if (!has_min && !has_max) { return value; }
    Variant result = value;
    if (type == Variant::VECTOR2) {
        Vector2 v = value.operator Vector2();
        v.x = clamp_scalar(v.x, has_min, min_value, has_max, max_value);
        v.y = clamp_scalar(v.y, has_min, min_value, has_max, max_value);
        result = v;
    } else if (type == Variant::VECTOR3) {
        Vector3 v = value.operator Vector3();
        v.x = clamp_scalar(v.x, has_min, min_value, has_max, max_value);
        v.y = clamp_scalar(v.y, has_min, min_value, has_max, max_value);
        v.z = clamp_scalar(v.z, has_min, min_value, has_max, max_value);
        result = v;
    } else if (type == Variant::VECTOR4) {
        Vector4 v = value.operator Vector4();
        v.x = clamp_scalar(v.x, has_min, min_value, has_max, max_value);
        v.y = clamp_scalar(v.y, has_min, min_value, has_max, max_value);
        v.z = clamp_scalar(v.z, has_min, min_value, has_max, max_value);
        v.w = clamp_scalar(v.w, has_min, min_value, has_max, max_value);
        result = v;
    } else {
        double scalar = value;
        scalar = clamp_scalar(scalar, has_min, min_value, has_max, max_value);
        result = prefer_int ? Variant((int)Math::round(scalar)) : Variant(scalar);
    }
    return result;
}

bool read_scoped_value(Node *runtime_node, Node *target, const String &scope, const String &property_name,
        Variant &out_value, bool create_if_missing, const Variant &default_value, Node **out_globals = nullptr) {
    if (!runtime_node || !target || property_name.is_empty()) { return false; }

    if (scope == "Global") {
        Node *globals_node = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
        if (out_globals) { *out_globals = globals_node; }
        if (!globals_node) { return false; }
        bool has_value = globals_node->has_method("has_variable") &&
                globals_node->call("has_variable", property_name).operator bool();
        if (!has_value && create_if_missing && globals_node->has_method("set_variable")) {
            globals_node->call("set_variable", property_name, default_value);
            has_value = true;
        }
        if (!has_value || !globals_node->has_method("get_variable")) { return false; }
        out_value = globals_node->call("get_variable", property_name);
        return out_value.get_type() != Variant::NIL;
    }

    if (property_name.contains(".")) {
        out_value = target->get_indexed(NodePath(property_name));
        if (out_value.get_type() == Variant::NIL && create_if_missing) { out_value = default_value; }
        return out_value.get_type() != Variant::NIL;
    }

    Dictionary local_vars = target->get_meta("local_variables", Dictionary()).operator Dictionary();
    if (!local_vars.has(property_name)) {
        if (!create_if_missing) { return false; }
        local_vars[property_name] = default_value;
        target->set_meta("local_variables", local_vars);
    }
    out_value = local_vars.get(property_name, default_value);
    return out_value.get_type() != Variant::NIL;
}

void write_scoped_value(Node *runtime_node, Node *target, const String &scope, const String &property_name,
        const Variant &value, Node *globals_node = nullptr) {
    if (!runtime_node || !target || property_name.is_empty()) { return; }

    if (scope == "Global") {
        if (!globals_node) { globals_node = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals")); }
        if (globals_node && globals_node->has_method("set_variable")) {
            globals_node->call("set_variable", property_name, value);
        }
        return;
    }

    if (property_name.contains(".")) {
        target->set_indexed(NodePath(property_name), value);
        return;
    }

    Dictionary local_vars = target->get_meta("local_variables", Dictionary()).operator Dictionary();
    local_vars[property_name] = LogicBrick::clamp_local_value(target, property_name, value);
    target->set_meta("local_variables", local_vars);
}

double get_conversion_multiplier(const String &preset) {
    if (preset == "M/S to KM/H") { return 3.6; }
    if (preset == "M/S to MPH") { return 2.237; }
    return 0.0;
}

String get_conversion_multiplier_text(const String &preset) {
    if (preset == "M/S to KM/H") { return "3.6"; }
    if (preset == "M/S to MPH") { return "2.237"; }
    return "";
}

String format_log_number(double value) {
    String text = String::num(value, 3);
    while (text.contains(".") && text.ends_with("0")) { text = text.substr(0, text.length() - 1); }
    if (text.ends_with(".")) { text += "0"; }
    return text;
}

} // namespace

void MathExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &MathExecutor::execute);
}

MathExecutor::MathExecutor() { set_brick_type(TYPE_EXECUTOR); }

// Convert raw value to numeric -- handles string, bool, vector string parsing
Variant MathExecutor::coerce_value(const Variant &raw) {
    Variant::Type t = raw.get_type();
    if (t == Variant::VECTOR2 || t == Variant::VECTOR3 || t == Variant::VECTOR4 || t == Variant::INT ||
            t == Variant::FLOAT) {
        return raw;
    }
    if (t == Variant::BOOL) { return raw.operator bool() ? 1.0 : 0.0; }
    if (t == Variant::STRING) {
        String s = raw.operator String();
        if (s.begins_with("Vector")) {
            bool ok = false;
            Variant parsed = ValueParse::parse(s, ok);
            if (ok) return parsed;
        }
        return s.to_float();
    }
    return (double)raw;
}

void MathExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *target = runtime_node->get_parent();
    if (!target) return;

    Dictionary props = get_properties();

    String property_name = props.get("property_name", String("")).operator String();
    if (property_name.is_empty()) return;

    String value_type = props.get("value_type", "Number").operator String();
    String operation = props.get("operation", "Add").operator String();
    Variant value = coerce_value(props.get("value", 0.0));
    if (value_type == "Vector2") {
        operation = props.get("operation_vec", "Set").operator String();
        value = props.get("vec2_value", Variant(Vector2()));
    } else if (value_type == "Vector3") {
        operation = props.get("operation_vec", "Set").operator String();
        value = props.get("vec3_value", Variant(Vector3()));
    } else if (value_type == "Array") {
        operation = props.get("operation_array", "Length").operator String();
        value = get_array_set_literal(props);
    } else if (value_type == "Timer") {
        // Timer operations handled below after read_scoped_value
    } else if (value_type != "Number" && !value_type.is_empty()) {
        return;
    }
    String scope = props.get("scope", "Global").operator String();
    String input_mode = props.get("input_mode", "Current Variable").operator String();
    String source_scope = props.get("source_scope", "Local").operator String();
    String source_variable = props.get("source_variable", String("")).operator String();
    String conversion_preset = props.get("conversion_preset", "None").operator String();
    int array_index = int(props.get("array_index", 0));
    bool verbose = props.get("verbose", false).operator bool();
    bool destination_debug = props.get("property_name_var_debug", false).operator bool() ||
            props.get("variable_var_debug", false).operator bool();
    bool source_debug = props.get("source_variable_var_debug", false).operator bool();

    bool use_clamp = props.get("use_clamp", false).operator bool();
    bool clamp_requested = use_clamp || operation == "Clamp";
    // Per-endpoint switches (each endpoint of the range can be turned off).
    bool has_brick_min = props.get("min_enabled", true).operator bool();
    bool has_brick_max = props.get("max_enabled", true).operator bool();
    double brick_min_value = has_brick_min ? (double)props.get("min_value", 0.0) : 0.0;
    double brick_max_value = has_brick_max ? (double)props.get("max_value", 100.0) : 0.0;

    // -- Read current value --
    Variant current_value;
    Node *globals_node = nullptr;
    Variant default_destination = Variant(0.0);
    if (value_type == "Array" && (operation == "Set At" || input_mode != "Source Variable")) {
        default_destination = Variant(Array());
    }
    if (!read_scoped_value(
                runtime_node, target, scope, property_name, current_value, true, default_destination, &globals_node)) {
        if (destination_debug) {
            LogicBrick::log_variable_debug(runtime_node, this, "property_name", scope, property_name, Variant(), true);
        }
        return;
    }
    if (destination_debug) {
        LogicBrick::log_variable_debug(runtime_node, this, "property_name", scope, property_name, current_value, false);
    }

    // Type guard
    Variant op_base = current_value;
    if (input_mode == "Source Variable" && !source_variable.is_empty()) {
        if (!read_scoped_value(runtime_node, target, source_scope, source_variable, op_base, false, Variant())) {
            if (source_debug) {
                LogicBrick::log_variable_debug(
                        runtime_node, this, "source_variable", source_scope, source_variable, Variant(), true);
            }
            return;
        }
        if (source_debug) {
            LogicBrick::log_variable_debug(
                    runtime_node, this, "source_variable", source_scope, source_variable, op_base, false);
        }
    }

    if (value_type == "Array") {
        if (op_base.get_type() != Variant::ARRAY) { return; }

        Array array_value = op_base.operator Array();
        Variant new_value = current_value;
        bool has_numeric = false;
        int numeric_count = 0;
        double numeric_total = 0.0;
        double numeric_min = 0.0;
        double numeric_max = 0.0;

        if (operation == "Length") {
            new_value = array_value.size();
        } else if (operation == "Get At") {
            if (array_index >= 0 && array_index < array_value.size()) { new_value = array_value[array_index]; }
        } else if (operation == "Set At") {
            if (array_index >= 0) {
                if (array_index < array_value.size()) {
                    array_value[array_index] = value;
                } else if (array_index == array_value.size()) {
                    array_value.push_back(value);
                }
                new_value = array_value;
            }
        } else {
            for (int i = 0; i < array_value.size(); i++) {
                double element_value = 0.0;
                if (!try_variant_to_double(array_value[i], element_value)) { continue; }
                if (!has_numeric) {
                    numeric_min = element_value;
                    numeric_max = element_value;
                    has_numeric = true;
                } else {
                    numeric_min = element_value < numeric_min ? element_value : numeric_min;
                    numeric_max = element_value > numeric_max ? element_value : numeric_max;
                }
                numeric_total += element_value;
                numeric_count += 1;
            }

            if (operation == "Sum") {
                new_value = numeric_total;
            } else if (operation == "Average") {
                if (numeric_count > 0) { new_value = numeric_total / (double)numeric_count; }
            } else if (operation == "Min") {
                if (has_numeric) { new_value = numeric_min; }
            } else if (operation == "Max") {
                if (has_numeric) { new_value = numeric_max; }
            }
        }

        write_scoped_value(runtime_node, target, scope, property_name, new_value, globals_node);
        if (destination_debug) {
            LogicBrick::log_variable_debug(
                    runtime_node, this, "property_name", scope, property_name, new_value, false, "write");
        }

        if (verbose && runtime_node) {
            uint64_t now = Time::get_singleton()->get_ticks_msec();
            String label = String(get_name());
            if (label.is_empty()) { label = property_name; }
            String meta_key = "_gdlink_math_verbose_" + label;
            uint64_t last = runtime_node->has_meta(meta_key) ? (uint64_t)runtime_node->get_meta(meta_key) : 0;
            if (last == 0 || now - last >= 1000) {
                runtime_node->set_meta(meta_key, now);
                String msg = vformat("[Math] %s | %s -> var=%s", label, operation, UtilityFunctions::str(new_value));
                LogicBrick::verbose_log(runtime_node, label, msg);
            }
        }
        return;
    }

    // -- Timer operations --
    if (value_type == "Timer") {
        String timer_op = props.get("timer_operation", "Add Seconds").operator String();
        double timer_seconds = (double)props.get("timer_value_seconds", 0.0);

        // Current value must be a Timer dictionary
        if (current_value.get_type() != Variant::DICTIONARY) {
            return;  // Variable is not a Timer dict — safe no-op
        }
        Dictionary timer_dict = current_value.operator Dictionary();
        double elapsed = (double)timer_dict.get("elapsed_seconds", Variant(0.0));

        if (timer_op == "Add Seconds") {
            elapsed = elapsed + timer_seconds;
        } else if (timer_op == "Subtract Seconds") {
            elapsed = MAX(0.0, elapsed - timer_seconds);
        } else if (timer_op == "Set Elapsed") {
            elapsed = timer_seconds;
        } else if (timer_op == "Set Duration") {
            timer_dict["duration_seconds"] = timer_seconds;
        } else if (timer_op == "Reset") {
            elapsed = 0.0;
        }
        timer_dict["elapsed_seconds"] = elapsed;

        write_scoped_value(runtime_node, target, scope, property_name, timer_dict, globals_node);
        if (destination_debug) {
            LogicBrick::log_variable_debug(
                    runtime_node, this, "property_name", scope, property_name, timer_dict, false, "write");
        }
        if (verbose) {
            UtilityFunctions::print(vformat(
                    "[Math] %s | Timer %s %.2fs -> elapsed=%.3fs", get_name(), timer_op, timer_seconds, elapsed));
        }
        return;
    }

    Variant::Type ct = op_base.get_type();
    if (ct != Variant::FLOAT && ct != Variant::INT && ct != Variant::BOOL && ct != Variant::VECTOR2 &&
            ct != Variant::VECTOR3 && ct != Variant::VECTOR4) {
        return;
    }

    Variant::Type dest_type = current_value.get_type();
    if (dest_type != Variant::FLOAT && dest_type != Variant::INT && dest_type != Variant::BOOL &&
            dest_type != Variant::VECTOR2 && dest_type != Variant::VECTOR3 && dest_type != Variant::VECTOR4) {
        return;
    }

    if (ct == Variant::BOOL) {
        op_base = op_base.operator bool() ? 1.0 : 0.0;
        ct = Variant::FLOAT;
    }
    if (dest_type == Variant::BOOL) {
        current_value = current_value.operator bool() ? 1.0 : 0.0;
        dest_type = Variant::FLOAT;
    }

    bool is_vec = (ct == Variant::VECTOR2 || ct == Variant::VECTOR3 || ct == Variant::VECTOR4);
    bool numeric_constraints_supported = (dest_type == Variant::FLOAT || dest_type == Variant::INT);
    bool prefer_int = (dest_type == Variant::INT);
    bool local_variable_target = (scope != "Global" && !property_name.contains("."));

    Dictionary active_constraints;
    if (numeric_constraints_supported) {
        if (scope == "Global") {
            active_constraints = get_global_constraints(globals_node, property_name);
        } else if (local_variable_target) {
            active_constraints = get_local_constraints(target, property_name);
        }
    }

    if (clamp_requested && numeric_constraints_supported) {
        Variant min_variant;
        Variant max_variant;
        if (has_brick_min) {
            double min_for_store = brick_min_value;
            min_variant = prefer_int ? Variant((int)Math::round(min_for_store)) : Variant(min_for_store);
        }
        if (has_brick_max) {
            double max_for_store = brick_max_value;
            max_variant = prefer_int ? Variant((int)Math::round(max_for_store)) : Variant(max_for_store);
        }
        bool has_any = min_variant.get_type() != Variant::NIL || max_variant.get_type() != Variant::NIL;
        if (has_any) {
            if (scope == "Global" && globals_node) {
                set_global_constraints(globals_node, property_name, min_variant, max_variant);
                active_constraints = get_global_constraints(globals_node, property_name);
            } else if (local_variable_target) {
                set_local_constraints(target, property_name, min_variant, max_variant);
                active_constraints = get_local_constraints(target, property_name);
            }
        }
    }

    // -- Apply operation --
    Variant new_value = op_base;
    bool r_valid = false;

    if (operation == "Add") {
        Variant::evaluate(Variant::OP_ADD, op_base, value, new_value, r_valid);
    } else if (operation == "Subtract") {
        Variant::evaluate(Variant::OP_SUBTRACT, op_base, value, new_value, r_valid);
    } else if (operation == "Multiply") {
        Variant::evaluate(Variant::OP_MULTIPLY, op_base, value, new_value, r_valid);
    } else if (operation == "Divide") {
        if (!is_vec && (double)value == 0.0) {
            // no-op: division by zero
        } else {
            Variant::evaluate(Variant::OP_DIVIDE, op_base, value, new_value, r_valid);
        }
    } else if (operation == "Modulo") {
        if (!is_vec && (double)value != 0.0) { new_value = Math::fmod((double)op_base, (double)value); }
    } else if (operation == "Set") {
        new_value = input_mode == "Source Variable" && !source_variable.is_empty() ? op_base : value;
    } else if (operation == "Clamp") {
        if (!is_vec) {
            new_value = CLAMP((double)op_base, brick_min_value, brick_max_value);
        } else if (ct == Variant::VECTOR3) {
            Vector3 v = op_base.operator Vector3();
            new_value = v.clamp(Vector3(brick_min_value, brick_min_value, brick_min_value),
                    Vector3(brick_max_value, brick_max_value, brick_max_value));
        } else if (ct == Variant::VECTOR2) {
            Vector2 v = op_base.operator Vector2();
            new_value = v.clamp(Vector2(brick_min_value, brick_min_value), Vector2(brick_max_value, brick_max_value));
        } else if (ct == Variant::VECTOR4) {
            Vector4 v = op_base.operator Vector4();
            new_value = v.clamp(Vector4(brick_min_value, brick_min_value, brick_min_value, brick_min_value),
                    Vector4(brick_max_value, brick_max_value, brick_max_value, brick_max_value));
        }
    } else if (operation == "Sin") {
        if (!is_vec) new_value = Math::sin((double)op_base);
    } else if (operation == "Cos") {
        if (!is_vec) new_value = Math::cos((double)op_base);
    } else if (operation == "Tan") {
        if (!is_vec) new_value = Math::tan((double)op_base);
    } else if (operation == "Sqrt") {
        if (!is_vec) new_value = Math::sqrt(Math::abs((double)op_base));
    } else if (operation == "Abs") {
        if (!is_vec)
            new_value = Math::abs((double)op_base);
        else if (ct == Variant::VECTOR3)
            new_value = op_base.operator Vector3().abs();
        else if (ct == Variant::VECTOR2)
            new_value = op_base.operator Vector2().abs();
    } else if (operation == "Floor") {
        if (!is_vec)
            new_value = Math::floor((double)op_base);
        else if (ct == Variant::VECTOR3)
            new_value = op_base.operator Vector3().floor();
        else if (ct == Variant::VECTOR2)
            new_value = op_base.operator Vector2().floor();
    } else if (operation == "Ceil") {
        if (!is_vec)
            new_value = Math::ceil((double)op_base);
        else if (ct == Variant::VECTOR3)
            new_value = op_base.operator Vector3().ceil();
        else if (ct == Variant::VECTOR2)
            new_value = op_base.operator Vector2().ceil();
    } else if (operation == "Round") {
        if (!is_vec)
            new_value = Math::round((double)op_base);
        else if (ct == Variant::VECTOR3)
            new_value = op_base.operator Vector3().round();
        else if (ct == Variant::VECTOR2)
            new_value = op_base.operator Vector2().round();
        else if (ct == Variant::VECTOR4)
            new_value = op_base.operator Vector4().round();
    } else if (operation == "Scale") {
        if (ct == Variant::VECTOR2) {
            new_value = op_base.operator Vector2() * (double)props.get("scale_value", 1.0);
        } else if (ct == Variant::VECTOR3) {
            new_value = op_base.operator Vector3() * (double)props.get("scale_value", 1.0);
        } else if (ct == Variant::VECTOR4) {
            new_value = op_base.operator Vector4() * (double)props.get("scale_value", 1.0);
        }
    } else if (operation == "Normalize") {
        if (ct == Variant::VECTOR2) {
            Vector2 vec = op_base.operator Vector2();
            new_value = vec.length() <= 0.000001 ? vec : vec.normalized();
        } else if (ct == Variant::VECTOR3) {
            Vector3 vec = op_base.operator Vector3();
            new_value = vec.length() <= 0.000001 ? vec : vec.normalized();
        } else if (ct == Variant::VECTOR4) {
            Vector4 vec = op_base.operator Vector4();
            new_value = vec.length() <= 0.000001 ? vec : vec.normalized();
        }
    }

    double conversion_multiplier = get_conversion_multiplier(conversion_preset);
    if (conversion_multiplier > 0.0 &&
            (new_value.get_type() == Variant::FLOAT || new_value.get_type() == Variant::INT ||
                    new_value.get_type() == Variant::BOOL)) {
        new_value = numeric_variant_to_double(new_value) * conversion_multiplier;
    }

    bool has_constraint_min = false;
    bool has_constraint_max = false;
    double constraint_min = 0.0;
    double constraint_max = 0.0;

    if (numeric_constraints_supported) {
        if (active_constraints.has("min")) {
            has_constraint_min = true;
            constraint_min = (double)active_constraints["min"];
        }
        if (active_constraints.has("max")) {
            has_constraint_max = true;
            constraint_max = (double)active_constraints["max"];
        }
    }

    if (numeric_constraints_supported && (has_constraint_min || has_constraint_max)) {
        new_value = clamp_variant(new_value, dest_type, has_constraint_min, constraint_min, has_constraint_max,
                constraint_max, prefer_int);
    } else if (clamp_requested && (has_brick_min || has_brick_max)) {
        new_value = clamp_variant(
                new_value, dest_type, has_brick_min, brick_min_value, has_brick_max, brick_max_value, prefer_int);
    }

    // -- Write back --
    write_scoped_value(runtime_node, target, scope, property_name, new_value, globals_node);
    if (destination_debug) {
        LogicBrick::log_variable_debug(
                runtime_node, this, "property_name", scope, property_name, new_value, false, "write");
    }

    if (verbose && runtime_node) {
        uint64_t now = Time::get_singleton()->get_ticks_msec();
        String label = String(get_name());
        if (label.is_empty()) { label = property_name; }
        String meta_key = "_gdlink_math_verbose_" + label;
        uint64_t last = runtime_node->has_meta(meta_key) ? (uint64_t)runtime_node->get_meta(meta_key) : 0;
        if (last == 0 || now - last >= 1000) {
            runtime_node->set_meta(meta_key, now);
            String value_text;
            if (new_value.get_type() == Variant::FLOAT || new_value.get_type() == Variant::INT ||
                    new_value.get_type() == Variant::BOOL) {
                value_text = format_log_number(numeric_variant_to_double(new_value));
            } else {
                value_text = UtilityFunctions::str(new_value);
            }
            String msg;
            String multiplier_text = get_conversion_multiplier_text(conversion_preset);
            if (!multiplier_text.is_empty() &&
                    (new_value.get_type() == Variant::FLOAT || new_value.get_type() == Variant::INT ||
                            new_value.get_type() == Variant::BOOL)) {
                msg = vformat("[Math] %s | Multiply %s -> var=%s", label, multiplier_text, value_text);
            } else {
                msg = vformat("[Math] %s | %s -> var=%s", label, operation, value_text);
            }
            LogicBrick::verbose_log(runtime_node, label, msg);
        }
    }
}

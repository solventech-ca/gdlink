/**
 * PropertyExecutor (Variable Executor)
 *
 * Modes:
 *   Variable: Assign, Add, Subtract, Multiply, Divide, Toggle, Copy
 *   Get Physics Property: sample supported native physics data into a variable
 * Scopes: Local (node metadata) or Global (/root/GDLinkGlobals)
 */

#include "property_executor.h"
#include "../core/brick_schema.h"
#include "../core/node_lookup.h"
#include "../core/value_parse.h"

#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/vehicle_body3d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(PropertyExecutor) {
    s.id("variable_executor")
            .name("Variable")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Logic")
            .menu_slot(502)
            .icon("Variant");
    s.dimension("Shared")
            .hosts({ "Node2D", "Node3D", "Control" })
            .menu_tooltip(
                    "Writes or edits Local or Global variables, including vector components, array elements, and supported physics values.");
    s.prop_option("mode", "Variable", { "Variable", "Get Physics Property" })
            .label("Mode")
            .tooltip(
                    "Variable: assign/toggle/copy a variable. Get Physics Property: sample native physics data into a variable.");
    s.prop_option("scope", "Local", { "Global", "Local" })
            .label("Scope")
            .tooltip("Where to store or modify the variable");
    s.prop_variable("property_name", "")
            .label("Variable")
            .tooltip("Destination variable")
            .variable_scope_property("scope");
    s.prop_option("operation", "Assign",
             { "Assign", "Add", "Subtract", "Multiply", "Divide", "Toggle", "Copy", "Append", "Backspace", "Clear",
                     "Push", "Pop", "Insert At", "Remove At", "Set At", "Get At", "Length", "Contains", "Set Component",
                     "Get Component" })
            .label("Operation")
            .tooltip("Variable operation to perform. Variable handles string, vector and array edits.")
            .visible_if("mode", "Variable");
    s.prop_option("value_type", "Auto", { "Auto", "String", "Number", "Boolean", "Vector2", "Vector3", "Array" })
            .label("Value Type")
            .tooltip("Value type for direct edits. Auto guesses the type from the text.")
            .visible_if("mode", "Variable")
            .visible_if("operation",
                    gdl_array({ "Assign", "Add", "Subtract", "Multiply", "Divide", "Copy", "Append", "Push",
                            "Insert At", "Set At", "Contains", "Set Component" }));
    s.prop_string("value", "")
            .label("Text")
            .tooltip("Literal string value. Auto guesses the type from the text.")
            .visible_if("mode", "Variable")
            .visible_if("operation",
                    gdl_array({ "Assign", "Add", "Subtract", "Multiply", "Divide", "Copy", "Append", "Push",
                            "Insert At", "Set At", "Contains" }))
            .visible_if("value_type", gdl_array({ "Auto", "String" }));
    s.prop_float("numeric_value", 0.0)
            .label("Number")
            .tooltip("Literal numeric value")
            .visible_if("mode", "Variable")
            .visible_if("operation",
                    gdl_array({ "Assign", "Add", "Subtract", "Multiply", "Divide", "Push", "Insert At", "Set At",
                            "Contains", "Set Component" }))
            .visible_if("value_type", "Number");
    s.prop_bool("bool_value", false)
            .label("Boolean")
            .tooltip("Literal boolean value")
            .visible_if("mode", "Variable")
            .visible_if("operation", gdl_array({ "Assign", "Copy", "Push", "Insert At", "Set At", "Contains" }))
            .visible_if("value_type", "Boolean");
    s.prop("vector2_value", "vector2", Variant(Vector2(0.0, 0.0)))
            .label("Vector2")
            .tooltip("Literal Vector2 value")
            .visible_if("mode", "Variable")
            .visible_if("operation", gdl_array({ "Assign", "Copy", "Push", "Insert At", "Set At" }))
            .visible_if("value_type", "Vector2");
    s.prop("vector3_value", "vector3", Variant(Vector3(0.0, 0.0, 0.0)))
            .label("Vector3")
            .tooltip("Literal Vector3 value")
            .visible_if("mode", "Variable")
            .visible_if("operation", gdl_array({ "Assign", "Copy", "Push", "Insert At", "Set At" }))
            .visible_if("value_type", "Vector3");
    s.prop_string("array_value", "[]")
            .label("Array")
            .tooltip("Array literal written with Godot/JSON-style syntax, for example [1, 2, 3]")
            .visible_if("mode", "Variable")
            .visible_if("operation", gdl_array({ "Assign", "Copy", "Push", "Insert At", "Set At", "Contains" }))
            .visible_if("value_type", "Array");
    s.prop_int("array_index", 0)
            .label("Index")
            .tooltip("Array index used by Insert/Remove/Set/Get")
            .min(0)
            .max(999999)
            .visible_if("mode", "Variable")
            .visible_if("operation", gdl_array({ "Insert At", "Remove At", "Set At", "Get At" }));
    s.prop_option("vector_component", "X", { "X", "Y", "Z" })
            .label("Component")
            .tooltip("Vector component to read or write (Vector2/Vector3 only)")
            .visible_if("mode", "Variable")
            .visible_if("operation", gdl_array({ "Set Component", "Get Component" }))
            .visible_if("value_type", gdl_array({ "Auto", "Vector2", "Vector3" }));
    s.prop_option("timer_component", "elapsed_seconds",
             { "elapsed_seconds", "duration_seconds", "running", "paused", "mode", "format" })
            .label("Field")
            .tooltip("Timer dictionary field to read or write")
            .visible_if("mode", "Variable")
            .visible_if("operation", gdl_array({ "Set Component", "Get Component" }))
            .visible_if("value_type", "Timer");
    s.prop_float("timer_component_float", 0.0)
            .label("Seconds")
            .tooltip("Float value for elapsed_seconds / duration_seconds")
            .min(0.0)
            .max(999999.0)
            .step(0.1)
            .visible_if("mode", "Variable")
            .visible_if("operation", "Set Component")
            .visible_if("timer_component", gdl_array({ "elapsed_seconds", "duration_seconds" }))
            .visible_if("value_type", "Timer");
    s.prop_bool("timer_component_bool", false)
            .label("Value")
            .tooltip("Bool value for running / paused fields")
            .visible_if("mode", "Variable")
            .visible_if("operation", "Set Component")
            .visible_if("timer_component", gdl_array({ "running", "paused" }))
            .visible_if("value_type", "Timer");
    s.prop_string("timer_component_string", "")
            .label("Value")
            .tooltip("String value for mode / format fields")
            .visible_if("mode", "Variable")
            .visible_if("operation", "Set Component")
            .visible_if("timer_component", gdl_array({ "mode", "format" }))
            .visible_if("value_type", "Timer");
    s.prop_variable("result_property_name", "")
            .label("Result Var")
            .tooltip(
                    "Optional variable that receives query/pop/component results. Leave empty to reuse the main variable.")
            .visible_if("mode", "Variable")
            .visible_if("operation", gdl_array({ "Pop", "Get At", "Length", "Contains", "Get Component" }))
            .variable_scope_property("scope");
    s.prop_string("text_mask", "")
            .label("Mask")
            .tooltip("Optional display mask. Use # for each character slot, for example ###-### or ####-###.")
            .visible_if("mode", "Variable");
    s.prop_variable("formatted_property_name", "")
            .label("Fmt Var")
            .tooltip("Optional second variable that stores the masked display string")
            .visible_if("mode", "Variable")
            .variable_scope_property("scope");
    s.prop_string("target_node", "")
            .label("Target Node")
            .tooltip("Relative node path or node name to sample. Leave empty to sample the owner.")
            .visible_if("mode", "Get Physics Property");
    s.prop_option("physics_property", "linear_velocity", { "linear_velocity" })
            .label("Property")
            .tooltip("Native physics property to sample")
            .visible_if("mode", "Get Physics Property");
    s.prop_option("physics_read_mode", "Magnitude", { "Magnitude" })
            .label("Read")
            .tooltip("How to reduce the sampled physics value before storing it")
            .visible_if("mode", "Get Physics Property");
}

namespace {

bool read_scoped_value(
        Node *target, Node *runtime_node, const String &scope, const String &property_name, Variant &out_value) {
    if (!target || !runtime_node || property_name.is_empty()) { return false; }

    if (scope == "Global") {
        Node *globals_node = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
        if (!globals_node || !globals_node->has_method("get_variable")) { return false; }
        out_value = globals_node->call("get_variable", property_name);
        return out_value.get_type() != Variant::NIL;
    }

    Dictionary local_vars = target->get_meta("local_variables", Dictionary()).operator Dictionary();
    if (!local_vars.has(property_name)) { return false; }
    out_value = local_vars[property_name];
    return true;
}

void store_scoped_value(
        Node *target, Node *runtime_node, const String &scope, const String &property_name, const Variant &value) {
    if (!target || !runtime_node || property_name.is_empty()) { return; }

    if (scope == "Global") {
        Node *globals_node = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
        if (globals_node && globals_node->has_method("set_variable")) {
            globals_node->call("set_variable", property_name, value);
        }
        return;
    }

    Dictionary local_vars = target->get_meta("local_variables", Dictionary()).operator Dictionary();
    local_vars[property_name] = LogicBrick::clamp_local_value(target, property_name, value);
    target->set_meta("local_variables", local_vars);
}

Variant convert_smart_literal(const String &val_str) {
    if (val_str.to_lower() == "true") return true;
    if (val_str.to_lower() == "false") return false;
    if (val_str.is_valid_int()) return val_str.to_int();
    if (val_str.is_valid_float()) return val_str.to_float();
    return val_str;
}

Variant get_typed_literal(const Dictionary &props) {
    String value_type = props.get("value_type", "Auto").operator String();
    if (value_type == "Number") { return props.get("numeric_value", props.get("value", 0.0)); }
    if (value_type == "Boolean") { return props.get("bool_value", false); }
    if (value_type == "Vector2") { return props.get("vector2_value", Variant(Vector2())); }
    if (value_type == "Vector3") { return props.get("vector3_value", Variant(Vector3())); }
    if (value_type == "Array") {
        const Variant value = props.get("array_value", "[]");
        if (value.get_type() == Variant::ARRAY) { return Array(value).duplicate(true); }
        return ValueParse::array_literal(value.operator String());
    }
    if (value_type == "String") { return props.get("value", ""); }
    return convert_smart_literal(UtilityFunctions::str(props.get("value", "")));
}

Variant read_physics_property(Node *source, const String &physics_property, const String &read_mode, bool &ok) {
    ok = false;
    if (!source || physics_property != "linear_velocity") { return Variant(); }

    Vector3 velocity;
    if (VehicleBody3D *vehicle = Object::cast_to<VehicleBody3D>(source)) {
        velocity = vehicle->get_linear_velocity();
        ok = true;
    } else if (RigidBody3D *rigid_body = Object::cast_to<RigidBody3D>(source)) {
        velocity = rigid_body->get_linear_velocity();
        ok = true;
    }

    if (!ok) { return Variant(); }

    if (read_mode == "Magnitude") { return velocity.length(); }

    return velocity;
}

String strip_text_mask_literals(const String &value, const String &mask) {
    String clean_mask = mask.strip_edges();
    if (clean_mask.is_empty()) { return value; }

    String output;
    for (int i = 0; i < value.length(); i++) {
        char32_t value_char = value.unicode_at(i);
        bool is_literal = false;
        for (int j = 0; j < clean_mask.length(); j++) {
            char32_t mask_char = clean_mask.unicode_at(j);
            if (mask_char != '#' && value_char == mask_char) {
                is_literal = true;
                break;
            }
        }
        if (!is_literal) { output += String::chr(value_char); }
    }
    return output;
}

} // namespace

void PropertyExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &PropertyExecutor::execute);
}

PropertyExecutor::PropertyExecutor() { set_brick_type(TYPE_EXECUTOR); }

Variant PropertyExecutor::convert_smart_value(const String &val_str) {
    if (val_str.to_lower() == "true") return true;
    if (val_str.to_lower() == "false") return false;
    if (val_str.is_valid_int()) return val_str.to_int();
    if (val_str.is_valid_float()) return val_str.to_float();
    return val_str;
}

bool PropertyExecutor::is_truthy(const Variant &value) {
    switch (value.get_type()) {
        case Variant::BOOL: return value.operator bool();
        case Variant::INT: return value.operator int64_t() != 0;
        case Variant::FLOAT: return Math::abs((double)value) > 0.000001;
        case Variant::STRING: {
            String text = value.operator String().strip_edges().to_lower();
            return !(text.is_empty() || text == "0" || text == "false" || text == "off");
        }
        case Variant::NIL: return false;
        default: return true;
    }
}

Variant PropertyExecutor::safe_add(const Variant &a, const Variant &b) {
    Variant::Type ta = a.get_type();
    Variant::Type tb = b.get_type();
    if ((ta == Variant::INT || ta == Variant::FLOAT) && (tb == Variant::INT || tb == Variant::FLOAT)) {
        bool r_valid = false;
        Variant result;
        Variant::evaluate(Variant::OP_ADD, a, b, result, r_valid);
        return r_valid ? result : a;
    }
    if (ta == Variant::STRING) { return a.operator String() + UtilityFunctions::str(b); }
    return a;
}

Variant PropertyExecutor::safe_arithmetic(const Variant &a, const Variant &b, Variant::Operator op) {
    Variant::Type ta = a.get_type();
    Variant::Type tb = b.get_type();
    if ((ta == Variant::INT || ta == Variant::FLOAT) && (tb == Variant::INT || tb == Variant::FLOAT)) {
        if (op == Variant::OP_DIVIDE && (double)b == 0.0) return a;
        bool r_valid = false;
        Variant result;
        Variant::evaluate(op, a, b, result, r_valid);
        return r_valid ? result : a;
    }
    return a;
}

int PropertyExecutor::count_text_mask_slots(const String &mask) {
    int slots = 0;
    for (int i = 0; i < mask.length(); i++) {
        if (mask.unicode_at(i) == '#') { slots += 1; }
    }
    return slots;
}

String PropertyExecutor::apply_text_mask(const String &raw_value, const String &mask) {
    String clean_mask = mask.strip_edges();
    if (clean_mask.is_empty()) { return raw_value; }

    String output;
    int raw_index = 0;
    for (int i = 0; i < clean_mask.length(); i++) {
        char32_t ch = clean_mask.unicode_at(i);
        if (ch == '#') {
            if (raw_index >= raw_value.length()) { break; }
            output += String::chr(raw_value.unicode_at(raw_index));
            raw_index += 1;
            continue;
        }

        if (!output.is_empty() && raw_index < raw_value.length()) { output += String::chr(ch); }
    }
    return output;
}

void PropertyExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *target = runtime_node->get_parent();
    if (!target) return;

    Dictionary props = get_properties();

    String property_name = props.get("property_name", "").operator String();
    if (property_name.is_empty()) return;
    bool variable_debug = props.get("property_name_var_debug", false).operator bool();

    String mode = props.get("mode", "Variable").operator String();
    String scope = props.get("scope", "Local").operator String();
    if (mode == "Get Physics Property") {
        String target_node = props.get("target_node", "").operator String();
        String physics_property = props.get("physics_property", "linear_velocity").operator String();
        String physics_read_mode = props.get("physics_read_mode", "Magnitude").operator String();

        Node *sample_target = target_node.is_empty() ? target : NodeLookup::find_host_first(target_node, target);
        bool ok = false;
        Variant sampled_value = read_physics_property(sample_target, physics_property, physics_read_mode, ok);
        if (!ok) { return; }

        store_scoped_value(target, runtime_node, scope, property_name, sampled_value);
        if (variable_debug) {
            LogicBrick::log_variable_debug(
                    runtime_node, this, "property_name", scope, property_name, sampled_value, false, "write");
        }
        return;
    }

    String operation = props.get("operation", "Assign").operator String();
    String value_str = UtilityFunctions::str(props.get("value", ""));
    String text_mask = props.get("text_mask", "").operator String();
    String formatted_property_name = props.get("formatted_property_name", "").operator String();
    String result_property_name = props.get("result_property_name", "").operator String();
    String vector_component = props.get("vector_component", "X").operator String();
    int array_index = int(props.get("array_index", 0));

    Variant param_val = get_typed_literal(props);

    // 1. Get current value
    Variant current_val;
    Node *globals_node = nullptr;

    if (scope == "Global") {
        globals_node = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
        if (globals_node) { current_val = globals_node->call("get_variable", property_name); }
    } else {
        Dictionary local_vars = target->get_meta("local_variables", Dictionary()).operator Dictionary();
        if (local_vars.has(property_name)) { current_val = local_vars.get(property_name, Variant()); }
    }
    if (variable_debug) {
        LogicBrick::log_variable_debug(runtime_node, this, "property_name", scope, property_name, current_val,
                current_val.get_type() == Variant::NIL);
    }

    // Default initialization if null
    if (current_val.get_type() == Variant::NIL) {
        if (operation == "Push" || operation == "Pop" || operation == "Insert At" || operation == "Remove At" ||
                operation == "Set At" || operation == "Get At" || operation == "Length" || operation == "Contains") {
            current_val = Array();
        } else if (operation == "Set Component" || operation == "Get Component") {
            current_val = Vector3(0, 0, 0);
        } else if (param_val.get_type() == Variant::BOOL) {
            current_val = false;
        } else if (param_val.get_type() == Variant::VECTOR2) {
            current_val = Vector2(0, 0);
        } else if (param_val.get_type() == Variant::VECTOR3) {
            current_val = Vector3(0, 0, 0);
        } else if (param_val.get_type() == Variant::ARRAY) {
            current_val = Array();
        } else if (param_val.get_type() == Variant::STRING) {
            current_val = String("");
        } else {
            current_val = 0;
        }
    }

    // 2. Calculate new value
    Variant new_val = current_val;
    Variant query_result;
    bool has_query_result = false;

    if (operation == "Assign" || operation == "Copy") {
        new_val = param_val;
    } else if (operation == "Add") {
        new_val = safe_add(current_val, param_val);
    } else if (operation == "Append") {
        String current_text = UtilityFunctions::str(current_val);
        current_text = strip_text_mask_literals(current_text, text_mask);
        String append_text = UtilityFunctions::str(props.get("value", ""));
        String combined = current_text + append_text;
        int max_slots = count_text_mask_slots(text_mask);
        if (max_slots > 0 && combined.length() > max_slots) { combined = combined.substr(0, max_slots); }
        new_val = combined;
    } else if (operation == "Backspace") {
        String current_text = UtilityFunctions::str(current_val);
        current_text = strip_text_mask_literals(current_text, text_mask);
        if (!current_text.is_empty()) { current_text = current_text.substr(0, current_text.length() - 1); }
        new_val = current_text;
    } else if (operation == "Clear") {
        new_val = current_val.get_type() == Variant::ARRAY ? Variant(Array()) : Variant(String(""));
    } else if (operation == "Subtract") {
        new_val = safe_arithmetic(current_val, param_val, Variant::OP_SUBTRACT);
    } else if (operation == "Multiply") {
        new_val = safe_arithmetic(current_val, param_val, Variant::OP_MULTIPLY);
    } else if (operation == "Divide") {
        new_val = safe_arithmetic(current_val, param_val, Variant::OP_DIVIDE);
    } else if (operation == "Toggle") {
        if (current_val.get_type() == Variant::BOOL) {
            new_val = !current_val.operator bool();
        } else if (current_val.get_type() == Variant::INT) {
            new_val = (current_val.operator int64_t() != 0) ? 0 : 1;
        }
    } else if (operation == "Push") {
        Array array_value = current_val.get_type() == Variant::ARRAY ? current_val.operator Array() : Array();
        array_value.push_back(param_val);
        new_val = array_value;
    } else if (operation == "Pop") {
        Array array_value = current_val.get_type() == Variant::ARRAY ? current_val.operator Array() : Array();
        if (!array_value.is_empty()) {
            query_result = array_value[array_value.size() - 1];
            has_query_result = true;
            array_value.remove_at(array_value.size() - 1);
        }
        new_val = array_value;
    } else if (operation == "Insert At") {
        Array array_value = current_val.get_type() == Variant::ARRAY ? current_val.operator Array() : Array();
        int insert_index = CLAMP(array_index, 0, array_value.size());
        array_value.insert(insert_index, param_val);
        new_val = array_value;
    } else if (operation == "Remove At") {
        Array array_value = current_val.get_type() == Variant::ARRAY ? current_val.operator Array() : Array();
        if (array_index >= 0 && array_index < array_value.size()) { array_value.remove_at(array_index); }
        new_val = array_value;
    } else if (operation == "Set At") {
        Array array_value = current_val.get_type() == Variant::ARRAY ? current_val.operator Array() : Array();
        if (array_index >= 0) {
            if (array_index < array_value.size()) {
                array_value[array_index] = param_val;
            } else if (array_index == array_value.size()) {
                array_value.push_back(param_val);
            }
        }
        new_val = array_value;
    } else if (operation == "Get At") {
        Array array_value = current_val.get_type() == Variant::ARRAY ? current_val.operator Array() : Array();
        if (array_index >= 0 && array_index < array_value.size()) {
            query_result = array_value[array_index];
            has_query_result = true;
        }
    } else if (operation == "Length") {
        Array array_value = current_val.get_type() == Variant::ARRAY ? current_val.operator Array() : Array();
        query_result = array_value.size();
        has_query_result = true;
    } else if (operation == "Contains") {
        Array array_value = current_val.get_type() == Variant::ARRAY ? current_val.operator Array() : Array();
        query_result = array_value.has(param_val);
        has_query_result = true;
    } else if (operation == "Set Component") {
        if (current_val.get_type() == Variant::DICTIONARY) {
            // Timer dictionary component set
            String comp = props.get("timer_component", "elapsed_seconds").operator String();
            Dictionary d = current_val.operator Dictionary();
            if (comp == "running" || comp == "paused") {
                d[comp] = props.get("timer_component_bool", false).operator bool();
            } else if (comp == "elapsed_seconds" || comp == "duration_seconds") {
                d[comp] = (double)props.get("timer_component_float", 0.0);
            } else {
                d[comp] = props.get("timer_component_string", "").operator String();
            }
            new_val = d;
        } else {
            double component_value = (double)props.get("numeric_value", 0.0);
            if (current_val.get_type() == Variant::VECTOR2) {
                Vector2 vec = current_val.operator Vector2();
                if (vector_component == "X") vec.x = component_value;
                if (vector_component == "Y") vec.y = component_value;
                new_val = vec;
            } else if (current_val.get_type() == Variant::VECTOR3) {
                Vector3 vec = current_val.operator Vector3();
                if (vector_component == "X") vec.x = component_value;
                if (vector_component == "Y") vec.y = component_value;
                if (vector_component == "Z") vec.z = component_value;
                new_val = vec;
            }
        }
    } else if (operation == "Get Component") {
        if (current_val.get_type() == Variant::DICTIONARY) {
            // Timer dictionary component get
            String comp = props.get("timer_component", "elapsed_seconds").operator String();
            query_result = current_val.operator Dictionary().get(comp, Variant());
            has_query_result = true;
        } else if (current_val.get_type() == Variant::VECTOR2) {
            Vector2 vec = current_val.operator Vector2();
            query_result = vector_component == "Y" ? Variant(vec.y) : Variant(vec.x);
            has_query_result = true;
        } else if (current_val.get_type() == Variant::VECTOR3) {
            Vector3 vec = current_val.operator Vector3();
            if (vector_component == "Y")
                query_result = vec.y;
            else if (vector_component == "Z")
                query_result = vec.z;
            else
                query_result = vec.x;
            has_query_result = true;
        }
    }

    // 3. Store value
    bool overwrite_main_with_query = has_query_result && result_property_name.is_empty() &&
            (operation == "Get At" || operation == "Length" || operation == "Contains" || operation == "Get Component");
    store_scoped_value(target, runtime_node, scope, property_name, overwrite_main_with_query ? query_result : new_val);
    if (!formatted_property_name.is_empty() && formatted_property_name != property_name) {
        String formatted_value =
                apply_text_mask(UtilityFunctions::str(overwrite_main_with_query ? query_result : new_val), text_mask);
        store_scoped_value(target, runtime_node, scope, formatted_property_name, formatted_value);
        if (variable_debug) {
            LogicBrick::log_variable_debug(runtime_node, this, "formatted_property_name", scope,
                    formatted_property_name, formatted_value, false, "write");
        }
    }
    if (has_query_result && !result_property_name.is_empty()) {
        store_scoped_value(target, runtime_node, scope, result_property_name, query_result);
        if (variable_debug) {
            LogicBrick::log_variable_debug(runtime_node, this, "result_property_name", scope, result_property_name,
                    query_result, false, "write");
        }
    }
    if (variable_debug) {
        LogicBrick::log_variable_debug(runtime_node, this, "property_name", scope, property_name,
                overwrite_main_with_query ? query_result : new_val, false, "write");
    }
}

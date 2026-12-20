/**
 * PrintExecutor
 *
 * Writes the message to the console, with an optional timestamp, template tokens
 * ({name}, {position}, {velocity}, {speed}, {mouse_pos}, {mouse_delta}) and a variable's value.
 */

#include "print_executor.h"
#include "../core/brick_schema.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(PrintExecutor) {
    s.id("print")
            .name("PRINT")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Logic")
            .menu_slot(510)
            .menu_separator()
            .icon("Debug");
    s.menu_tooltip("Writes a message or value to the console when activated. Use it to debug a graph.");
    s.prop_string("message", "Debug Output").label("Message").tooltip("Text to print to the Output panel");
    s.prop_bool("include_timestamp", false)
            .label("Timestamp")
            .tooltip("Start the line with the seconds since the game started");
    s.prop_variable("variable_name", "")
            .label("Variable")
            .tooltip("Optional: also print this variable's value")
            .variable_scope_property("scope");
    s.prop_option("scope", "Global", { "Global", "Local" })
            .label("Scope")
            .tooltip("Read the variable from global or local variables");
}

void PrintExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &PrintExecutor::execute);
}

PrintExecutor::PrintExecutor() { set_brick_type(TYPE_EXECUTOR); }

static String format_vector2(const Vector2 &v) {
    return String("(") + UtilityFunctions::snapped(v.x, 0.1).operator String() + ", " +
            UtilityFunctions::snapped(v.y, 0.1).operator String() + ")";
}

static Variant target_velocity(Node *target) {
    Variant velocity = target->get("linear_velocity");
    return velocity.get_type() == Variant::NIL ? target->get("velocity") : velocity;
}

static String substitute_tokens(String text, Node *runtime_node, Node *target) {
    if (target) {
        if (text.contains("{position}")) {
            text = text.replace("{position}", UtilityFunctions::str(target->get("position")));
        }
        if (text.contains("{name}")) { text = text.replace("{name}", target->get_name()); }
        if (text.contains("{velocity}")) {
            text = text.replace("{velocity}", UtilityFunctions::str(target_velocity(target)));
        }
        if (text.contains("{speed}")) {
            Variant velocity = target_velocity(target);
            if (velocity.get_type() == Variant::VECTOR3) {
                text = text.replace(
                        "{speed}", UtilityFunctions::snapped(((Vector3)velocity).length(), 0.01).operator String());
            } else if (velocity.get_type() == Variant::VECTOR2) {
                text = text.replace(
                        "{speed}", UtilityFunctions::snapped(((Vector2)velocity).length(), 0.01).operator String());
            }
        }
    }
    if (text.contains("{mouse_pos}") || text.contains("{mouse_delta}")) {
        Variant state = runtime_node->get("mouse_state");
        if (state.get_type() == Variant::DICTIONARY) {
            Dictionary mouse_state = state;
            // World coordinates in 2D; screen coordinates until the runtime has filled them in.
            Vector2 position = mouse_state.get("mouse_position_world_2d", Vector2());
            if (position == Vector2()) { position = mouse_state.get("mouse_position", Vector2()); }
            text = text.replace("{mouse_pos}", format_vector2(position));
            text = text.replace("{mouse_delta}", format_vector2(mouse_state.get("mouse_delta", Vector2())));
        }
    }
    return text;
}

// Returns the variable's value, or a short reason it could not be read.
static Variant read_variable(Node *runtime_node, Node *target, const String &name, bool local, bool &missing) {
    missing = true;
    if (local) {
        if (!target || !target->has_meta("local_variables")) { return String("NO LOCAL VARS"); }
        Dictionary local_vars = target->get_meta("local_variables");
        if (!local_vars.has(name)) { return String("NOT FOUND"); }
        missing = false;
        return local_vars[name];
    }
    Node *globals = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
    if (!globals) { return String("GLOBALS NOT AVAILABLE"); }
    if (!globals->call("has_variable", name).operator bool()) { return String("NOT FOUND"); }
    missing = false;
    return globals->call("get_variable", name);
}

void PrintExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *target = runtime_node->get_parent();
    Dictionary props = get_properties();

    String output;
    if (props.get("include_timestamp", false).operator bool()) {
        double seconds = Time::get_singleton()->get_ticks_msec() / 1000.0;
        output += String("[") + UtilityFunctions::snapped(seconds, 0.001).operator String() + "] ";
    }
    output += substitute_tokens(props.get("message", "").operator String(), runtime_node, target);

    String variable_name = props.get("variable_name", "").operator String();
    if (!variable_name.is_empty()) {
        String scope = props.get("scope", "Global").operator String();
        bool missing = false;
        Variant value = read_variable(runtime_node, target, variable_name, scope == "Local", missing);
        if (props.get("variable_name_var_debug", false).operator bool()) {
            LogicBrick::log_variable_debug(runtime_node, this, "variable_name", scope, variable_name, value, missing);
        }
        output += String(" | ") + variable_name + "=" + UtilityFunctions::str(value);
    }

    UtilityFunctions::print(output);
}

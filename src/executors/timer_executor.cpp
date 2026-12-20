/**
 * TimerExecutor - controls a Timer variable.
 */

#include "timer_executor.h"
#include "../core/brick_schema.h"

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(TimerExecutor) {
    s.id("timer").name("Timer").category(LogicBrick::TYPE_EXECUTOR).menu("System").menu_slot(309).icon("Time");
    s.dimension("Shared")
            .hosts({ "Node2D", "Node3D", "Control" })
            .menu_tooltip("Starts, stops, pauses, resumes, resets, or captures a value from a Timer variable.");
    s.prop_option("operation", "Start", { "Start", "Stop", "Pause", "Resume", "Reset", "Capture" })
            .label("Operation")
            .tooltip("Timer operation to perform when this brick activates");
    s.prop_option("scope", "Local", { "Local", "Global" }).label("Scope").tooltip("Where the Timer variable lives");
    s.prop_variable("timer_variable", "")
            .label("Timer")
            .tooltip("Timer variable to control")
            .variable_scope_property("scope");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log the timer command to console (controlled by ladybug button)")
            .hidden();
}

namespace {

Dictionary normalize_timer_state(const Variant &value) {
    Dictionary timer_state;
    timer_state["mode"] = "Count Up";
    timer_state["format"] = "MM:SS";
    timer_state["duration_seconds"] = 10.0;
    timer_state["elapsed_seconds"] = 0.0;
    timer_state["running"] = false;
    timer_state["paused"] = false;
    timer_state["capture_elapsed_seconds"] = 0.0;
    timer_state["capture_previous_elapsed_seconds"] = 0.0;
    timer_state["capture_token"] = 0;

    if (value.get_type() != Variant::DICTIONARY) { return timer_state; }

    Dictionary src = value.operator Dictionary();
    timer_state["mode"] = src.get("mode", "Count Up").operator String() == "Count Down" ? "Count Down" : "Count Up";
    timer_state["format"] = src.get("format", "MM:SS").operator String();
    timer_state["duration_seconds"] = Math::max((double)src.get("duration_seconds", 10.0), 0.0);
    timer_state["elapsed_seconds"] = Math::max((double)src.get("elapsed_seconds", 0.0), 0.0);
    timer_state["running"] = src.get("running", false).operator bool();
    timer_state["paused"] = src.get("paused", false).operator bool();
    timer_state["capture_elapsed_seconds"] = Math::max((double)src.get("capture_elapsed_seconds", 0.0), 0.0);
    timer_state["capture_previous_elapsed_seconds"] =
            Math::max((double)src.get("capture_previous_elapsed_seconds", 0.0), 0.0);
    timer_state["capture_token"] = int64_t(src.get("capture_token", 0));
    return timer_state;
}

Variant read_scoped_value(Node *runtime_node, Node *target, const String &scope, const String &name, bool &found) {
    found = false;
    if (!runtime_node || !target || name.is_empty()) { return Variant(); }

    if (scope == "Global") {
        Node *globals = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
        if (!globals || !globals->has_method("get_variable")) { return Variant(); }
        Variant value = globals->call("get_variable", name);
        if (value.get_type() == Variant::NIL) { return Variant(); }
        found = true;
        return value;
    }

    Dictionary local_vars = target->get_meta("local_variables", Dictionary()).operator Dictionary();
    if (!local_vars.has(name)) { return Variant(); }
    found = true;
    return local_vars[name];
}

void write_scoped_value(
        Node *runtime_node, Node *target, const String &scope, const String &name, const Variant &value) {
    if (!runtime_node || !target || name.is_empty()) { return; }

    if (scope == "Global") {
        Node *globals = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
        if (globals && globals->has_method("set_variable")) { globals->call("set_variable", name, value); }
        return;
    }

    Dictionary local_vars = target->get_meta("local_variables", Dictionary()).operator Dictionary();
    local_vars[name] = value;
    target->set_meta("local_variables", local_vars);
}

} // namespace

void TimerExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &TimerExecutor::execute);
}

TimerExecutor::TimerExecutor() { set_brick_type(TYPE_EXECUTOR); }

void TimerExecutor::execute(Node *runtime_node) {
    if (!runtime_node) { return; }

    Node *target = runtime_node->get_parent();
    if (!target) { return; }

    Dictionary props = get_properties();
    String operation = props.get("operation", "Start").operator String();
    String scope = props.get("scope", "Local").operator String();
    String timer_variable = props.get("timer_variable", "").operator String();
    bool verbose = props.get("verbose", false).operator bool();

    if (timer_variable.is_empty()) {
        if (verbose) {
            UtilityFunctions::print("[Timer] ", get_name(), " | ", operation, " | ERROR: no Timer variable selected");
        }
        return;
    }

    bool found = false;
    Dictionary timer_state =
            normalize_timer_state(read_scoped_value(runtime_node, target, scope, timer_variable, found));
    if (!found) {
        if (verbose) {
            UtilityFunctions::print(
                    "[Timer] ", get_name(), " | ", operation, " | ERROR: missing Timer variable=", timer_variable);
        }
        return;
    }

    if (operation == "Start") {
        timer_state["running"] = true;
        timer_state["paused"] = false;
    } else if (operation == "Stop") {
        timer_state["running"] = false;
        timer_state["paused"] = false;
    } else if (operation == "Pause") {
        timer_state["running"] = false;
        timer_state["paused"] = true;
    } else if (operation == "Resume") {
        timer_state["running"] = true;
        timer_state["paused"] = false;
    } else if (operation == "Reset") {
        timer_state["elapsed_seconds"] = 0.0;
        timer_state["running"] = false;
        timer_state["paused"] = false;
        timer_state["capture_elapsed_seconds"] = 0.0;
        timer_state["capture_previous_elapsed_seconds"] = 0.0;
        timer_state["capture_token"] = 0;
    } else if (operation == "Capture") {
        timer_state["capture_previous_elapsed_seconds"] = timer_state.get("capture_elapsed_seconds", 0.0);
        timer_state["capture_elapsed_seconds"] = timer_state.get("elapsed_seconds", 0.0);
        timer_state["capture_token"] = int64_t(timer_state.get("capture_token", 0)) + 1;
    }

    write_scoped_value(runtime_node, target, scope, timer_variable, timer_state);

    if (verbose) { UtilityFunctions::print("[Timer] ", get_name(), " | ", operation, " | variable=", timer_variable); }
}

/**
 * GDScriptGate: see gdscript_gate.h.
 */

#include "gdscript_gate.h"
#include "../core/brick_schema.h"
#include "../core/path_policy.h"

#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(GDScriptGate) {
    s.id("gdscript").name("GDScript").category(LogicBrick::TYPE_GATE).menu("Logic").menu_slot(203).icon("Script");
    s.menu_tooltip("Passes when a function in one of this project's GDScript files returns true.");
    s.prop_string("script_path", "")
            .label("Script Path")
            .tooltip(
                    "A .gd file in this project, e.g. res://scripts/ai_logic.gd. The script must extend RefCounted. Only res:// .gd files are loaded; other paths are refused and the gate stays false. Cannot be bound to a variable.")
            .hint("no_vl", true);
    s.prop_string("function_name", "evaluate")
            .label("Function Name")
            .tooltip(
                    "Function in that script to call, with no arguments; its return value decides the gate. Cannot be bound to a variable.")
            .hint("no_vl", true);
}

void GDScriptGate::_bind_methods() {
    ClassDB::bind_method(D_METHOD("evaluate", "input_states"), &GDScriptGate::evaluate);
}

GDScriptGate::GDScriptGate() { set_brick_type(TYPE_GATE); }

bool GDScriptGate::_evaluate_script_path(const String &p_raw_path, const String &p_function) {
    if (p_raw_path.strip_edges().is_empty()) {
        GDLinkPathPolicy::warn_once("[GDScriptGate] Script Path", "", "Script Path is empty; the gate stays false");
        return false;
    }
    // Project scripts only: res://**.gd (GDLink 2.0 path rule). Refused paths warn once and keep the gate false.
    String path, path_error;
    if (!GDLinkPathPolicy::resolve_script_path(p_raw_path, path, path_error)) {
        GDLinkPathPolicy::warn_once("[GDScriptGate] Script Path", p_raw_path, path_error);
        return false;
    }
    const String function = p_function.strip_edges().is_empty() ? String("evaluate") : p_function.strip_edges();
    if (!function.is_valid_ascii_identifier()) {
        GDLinkPathPolicy::warn_once(
                "[GDScriptGate] Function Name", function, "not a function name; the gate stays false");
        return false;
    }

    // Rebuild the instance only if the path changed.
    if (path != _cached_path || !_script_instance.is_valid()) {
        _script_instance.unref();
        _cached_path = "";

        if (!ResourceLoader::get_singleton()->exists(path)) {
            GDLinkPathPolicy::warn_once("[GDScriptGate] Script Path", path, "script not found; the gate stays false");
            return false;
        }
        Ref<Script> script = ResourceLoader::get_singleton()->load(path, "Script");
        if (!script.is_valid()) {
            GDLinkPathPolicy::warn_once(
                    "[GDScriptGate] Script Path", path, "could not load the script; the gate stays false");
            return false;
        }
        Ref<RefCounted> instance;
        instance.instantiate();
        instance->set_script(script);
        _script_instance = instance;
        _cached_path = path;
    }

    if (!_script_instance->has_method(function)) {
        GDLinkPathPolicy::warn_once("[GDScriptGate] Function Name", path + ":" + function,
                "the script has no such function; the gate stays false");
        return false;
    }
    return _script_instance->call(function).operator bool();
}

bool GDScriptGate::evaluate(const Array &input_states) {
    return _evaluate_script_path(
            get_property("script_path").operator String(), get_property("function_name").operator String());
}

void GDScriptGate::_on_tick() {
    // No-op: evaluation is triggered by LogicBrickManager.
}

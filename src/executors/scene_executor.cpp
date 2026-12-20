/**
 * SceneExecutor
 *
 * Modes: Load Scene, Reload Current, Quit Game
 *
 * Load Scene: changes to the specified scene file (no-op if path is empty).
 * Reload Current: reloads the current active scene (deferred).
 * Quit Game: terminates the application.
 */

#include "scene_executor.h"
#include "../core/brick_schema.h"
#include "../core/path_policy.h"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(SceneExecutor) {
    s.id("scene").name("Scene").category(LogicBrick::TYPE_EXECUTOR).menu("System").menu_slot(311).icon("PackedScene");
    s.dimension("Shared")
            .hosts({ "Node2D", "Node3D", "Control" })
            .menu_tooltip("Loads or changes scenes for level transitions, menus, and overlays.");
    s.prop_option("mode", "Load Scene", { "Load Scene", "Reload Current", "Quit Game" })
            .label("Mode")
            .tooltip("Scene operation to perform");
    s.prop_string("scene_path", "")
            .label("Scene Path")
            .tooltip("Path to scene file (e.g. res://scenes/level2.tscn).")
            .visible_if("mode", "Load Scene");
    s.prop_bool("verbose", false).label("Verbose").tooltip("Log scene operation to console for debugging").hidden();
}

void SceneExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "context_node"), &SceneExecutor::execute);
}

SceneExecutor::SceneExecutor() { set_brick_type(TYPE_EXECUTOR); }

void SceneExecutor::execute(Node *context_node) {
    if (!context_node) return;

    SceneTree *tree = context_node->get_tree();
    if (!tree) return;

    Dictionary props = get_properties();
    String mode = props.get("mode", "Load Scene").operator String();
    String scene_path = props.get("scene_path", "").operator String();
    bool verbose = props.get("verbose", false).operator bool();
    String label = String(get_name());

    if (mode == "Load Scene") {
        if (verbose) {
            if (scene_path.is_empty()) {
                UtilityFunctions::print(vformat("[Scene] %s | Load Scene | path=(no-op)", label));
            } else {
                UtilityFunctions::print(vformat("[Scene] %s | Load Scene | path=%s", label, scene_path));
            }
        }
        if (scene_path.is_empty()) return;
        String resolved, error;
        if (!GDLinkPathPolicy::resolve_resource_path(scene_path, resolved, error)) {
            GDLinkPathPolicy::warn_once("Scene", scene_path, error);
            return;
        }
        tree->call_deferred("change_scene_to_file", resolved);
    } else if (mode == "Reload Current") {
        if (verbose) { UtilityFunctions::print(vformat("[Scene] %s | Reload Current", label)); }
        tree->call_deferred("reload_current_scene");
    } else if (mode == "Quit Game") {
        if (verbose) { UtilityFunctions::print(vformat("[Scene] %s | Quit Game", label)); }
        tree->quit();
    }
}

void SceneExecutor::_on_tick() {
    // Executor activation handled by runtime
}

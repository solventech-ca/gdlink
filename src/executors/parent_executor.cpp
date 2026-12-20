/**
 * ParentExecutor
 *
 * Modes: Set Parent, Remove Parent
 * Supports global transform preservation for Node2D/Node3D.
 */

#include "parent_executor.h"
#include "../core/brick_schema.h"
#include "../core/node_lookup.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/node3d.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(ParentExecutor) {
    s.id("parent").name("Parent").category(LogicBrick::TYPE_EXECUTOR).menu("System").menu_slot(303).icon("Reparent");
    s.dimension("Shared").menu_tooltip(
            "Changes an object's place in the scene tree by reparenting or attaching it to another object.");
    s.prop_option("mode", "Set Parent", { "Set Parent", "Remove Parent" })
            .label("Mode")
            .tooltip("Set Parent: Reparent to target node. Remove Parent: Move to scene root");
    s.prop_string("target_name", "")
            .label("Target")
            .tooltip("Name or path of the new parent node (for Set Parent mode)");
    s.prop_bool("keep_global_transform", true)
            .label("Keep Transform")
            .tooltip("Preserve world position/rotation after reparenting");
}

void ParentExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &ParentExecutor::execute);
}

ParentExecutor::ParentExecutor() { set_brick_type(TYPE_EXECUTOR); }

void ParentExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *target = runtime_node->get_parent();
    if (!target) return;

    Dictionary props = get_properties();
    String mode = props.get("mode", "Set Parent").operator String();
    bool keep_transform = props.get("keep_global_transform", true).operator bool();

    if (mode == "Set Parent") {
        String target_name = props.get("target_name", "").operator String();
        if (target_name.is_empty()) return;

        Node *new_parent = NodeLookup::find_host_first(target_name, target);
        if (!new_parent) return;

        // Don't reparent to same parent
        Node *current_parent = target->get_parent();
        if (current_parent == new_parent) return;

        // Save global transform before reparenting
        Transform3D saved_3d;
        Vector2 saved_2d_pos;
        Node3D *n3d = Object::cast_to<Node3D>(target);
        Node2D *n2d = Object::cast_to<Node2D>(target);

        if (keep_transform && n3d) saved_3d = n3d->get_global_transform();
        if (keep_transform && n2d) saved_2d_pos = n2d->get_global_position();

        // Reparent (direct, not deferred — transform must be set immediately after)
        if (current_parent) { current_parent->remove_child(target); }
        new_parent->add_child(target, true);  // keep a readable name on a name clash

        // Restore global transform
        if (keep_transform && n3d) n3d->set_global_transform(saved_3d);
        if (keep_transform && n2d) n2d->set_global_position(saved_2d_pos);

    } else if (mode == "Remove Parent") {
        SceneTree *tree = runtime_node->get_tree();
        if (!tree) return;

        Node *scene_root = tree->get_current_scene();
        if (!scene_root) scene_root = Object::cast_to<Node>(tree->get_root());
        if (!scene_root) return;

        Node *current_parent = target->get_parent();
        if (!current_parent || current_parent == scene_root) return;

        // Save global transform
        Transform3D saved_3d;
        Vector2 saved_2d_pos;
        Node3D *n3d = Object::cast_to<Node3D>(target);
        Node2D *n2d = Object::cast_to<Node2D>(target);

        if (keep_transform && n3d) saved_3d = n3d->get_global_transform();
        if (keep_transform && n2d) saved_2d_pos = n2d->get_global_position();

        current_parent->remove_child(target);
        scene_root->add_child(target, true);  // keep a readable name on a name clash

        if (keep_transform && n3d) n3d->set_global_transform(saved_3d);
        if (keep_transform && n2d) n2d->set_global_position(saved_2d_pos);
    }
}

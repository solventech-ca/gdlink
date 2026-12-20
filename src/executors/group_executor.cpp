/**
 * GroupExecutor
 *
 * Operations: Add to Group, Remove from Group, Hide Group, Show Group,
 *             Suspend Physics, Resume Physics, Call Method
 */

#include "group_executor.h"
#include "../core/brick_schema.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/static_body3d.hpp>
#include <godot_cpp/classes/rigid_body2d.hpp>
#include <godot_cpp/classes/character_body2d.hpp>
#include <godot_cpp/classes/static_body2d.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(GroupExecutor) {
    s.id("group").name("Group").category(LogicBrick::TYPE_EXECUTOR).menu("Logic").menu_slot(508).icon("Group");
    s.menu_tooltip("Adds or removes objects from Godot groups and performs actions on groups of objects.");
    s.prop_option("operation", "Add to Group",
             { "Add to Group", "Remove from Group", "Hide Group", "Show Group", "Suspend Physics", "Resume Physics",
                     "Call Method" })
            .label("Operation")
            .tooltip(
                    "Changes membership, shows or hides members, suspends or resumes their physics, or calls a method on the group.");
    s.prop_string("group_name", "").label("Group Name").tooltip("Godot group name (e.g., 'enemies', 'collectibles')");
    s.prop_string("target_object", "self")
            .label("Target Object")
            .tooltip("Object to add/remove (self = owner, or name/path)");
    s.prop_string("method_name", "")
            .label("Method Name")
            .tooltip(
                    "[Call Method] Function to call on all group members. Cannot be bound to a variable, so a save file or the player never picks which function runs.")
            .hint("no_vl", true);
    s.prop_string("method_arg", "").label("Method Arg").tooltip("[Call Method] Optional argument (as string)");
    s.prop_option("arg_type", "String", { "String", "Integer", "Float", "Boolean" })
            .label("Arg Type")
            .tooltip("Type of the method argument")
            .hint("option_aliases",
                    gdl_dict({ { "int", "Integer" }, { "float", "Float" }, { "bool", "Boolean" },
                            { "string", "String" } }))
            .hidden();
}

void GroupExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &GroupExecutor::execute);
}

GroupExecutor::GroupExecutor() { set_brick_type(TYPE_EXECUTOR); }

void GroupExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *target = runtime_node->get_parent();
    if (!target) return;

    Dictionary props = get_properties();

    String operation = props.get("operation", "Add to Group").operator String();
    String group_name = props.get("group_name", "").operator String();

    if (group_name.is_empty()) return;

    if (operation == "Add to Group") {
        if (!target->is_in_group(group_name)) { target->add_to_group(group_name); }
    } else if (operation == "Remove from Group") {
        if (target->is_in_group(group_name)) { target->remove_from_group(group_name); }
    } else if (operation == "Hide Group" || operation == "Show Group") {
        bool visible = (operation == "Show Group");
        SceneTree *tree = runtime_node->get_tree();
        if (!tree) return;

        TypedArray<Node> nodes = tree->get_nodes_in_group(group_name);
        for (int i = 0; i < nodes.size(); i++) {
            Node *node = Object::cast_to<Node>(nodes[i]);
            if (!node) continue;
            CanvasItem *ci = Object::cast_to<CanvasItem>(node);
            Node3D *n3d = Object::cast_to<Node3D>(node);
            if (ci)
                ci->set_visible(visible);
            else if (n3d)
                n3d->set_visible(visible);
        }
    } else if (operation == "Suspend Physics" || operation == "Resume Physics") {
        bool enabled = (operation == "Resume Physics");
        SceneTree *tree = runtime_node->get_tree();
        if (!tree) return;

        TypedArray<Node> nodes = tree->get_nodes_in_group(group_name);
        for (int i = 0; i < nodes.size(); i++) {
            Node *node = Object::cast_to<Node>(nodes[i]);
            if (!node) continue;

            RigidBody3D *rb3 = Object::cast_to<RigidBody3D>(node);
            if (rb3) {
                rb3->set_freeze_enabled(!enabled);
                continue;
            }

            CharacterBody3D *cb3 = Object::cast_to<CharacterBody3D>(node);
            if (cb3) {
                cb3->set_process_mode(enabled ? Node::PROCESS_MODE_INHERIT : Node::PROCESS_MODE_DISABLED);
                continue;
            }

            StaticBody3D *sb3 = Object::cast_to<StaticBody3D>(node);
            if (sb3) {
                sb3->set_process_mode(enabled ? Node::PROCESS_MODE_INHERIT : Node::PROCESS_MODE_DISABLED);
                continue;
            }

            RigidBody2D *rb2 = Object::cast_to<RigidBody2D>(node);
            if (rb2) {
                rb2->set_freeze_enabled(!enabled);
                continue;
            }

            CharacterBody2D *cb2 = Object::cast_to<CharacterBody2D>(node);
            if (cb2) {
                cb2->set_process_mode(enabled ? Node::PROCESS_MODE_INHERIT : Node::PROCESS_MODE_DISABLED);
                continue;
            }

            StaticBody2D *sb2 = Object::cast_to<StaticBody2D>(node);
            if (sb2) {
                sb2->set_process_mode(enabled ? Node::PROCESS_MODE_INHERIT : Node::PROCESS_MODE_DISABLED);
                continue;
            }
        }
    } else if (operation == "Call Method") {
        String method_name = props.get("method_name", "").operator String().strip_edges();
        if (!method_name.is_valid_ascii_identifier()) return;  // a plain function name, nothing else

        SceneTree *tree = runtime_node->get_tree();
        if (!tree) return;

        String method_arg = props.get("method_arg", "").operator String();
        if (!method_arg.is_empty()) {
            String arg_type = props.get("arg_type", "String").operator String();
            Variant arg_val;
            if (arg_type == "int" || arg_type == "Integer") {
                arg_val = method_arg.to_int();
            } else if (arg_type == "float" || arg_type == "Float") {
                arg_val = method_arg.to_float();
            } else if (arg_type == "bool" || arg_type == "Boolean") {
                arg_val = (method_arg.to_lower() == "true");
            } else {
                arg_val = method_arg;
            }
            tree->call_group(group_name, method_name, arg_val);
        } else {
            tree->call_group(group_name, method_name);
        }
    }
}

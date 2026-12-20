/**
 * VisibilityExecutor
 *
 * Sets visibility on Node3D, Node2D, or Control nodes.
 * Supports recursive child visibility.
 */

#include "visibility_executor.h"
#include "../core/brick_schema.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/control.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(VisibilityExecutor) {
    s.id("visibility")
            .name("Visibility")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Visuals")
            .menu_slot(203)
            .menu_separator()
            .icon("GuiVisibilityVisible");
    s.dimension("Shared")
            .hosts({ "Node2D", "Node3D", "Control" })
            .host_labelled()
            .menu_tooltip("Shows or hides an object and can apply the same visibility to its children.");
    s.prop_bool("visible", true).label("Vis").tooltip("Show (True) or hide (False) the object");
    s.prop_bool("recursive", false).label("Recur").tooltip("If True, also show/hide all child nodes");
}

void VisibilityExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &VisibilityExecutor::execute);
}

VisibilityExecutor::VisibilityExecutor() { set_brick_type(TYPE_EXECUTOR); }

static void set_node_visible(Node *node, bool visible_val) {
    Node3D *n3d = Object::cast_to<Node3D>(node);
    Node2D *n2d = Object::cast_to<Node2D>(node);
    Control *ctrl = Object::cast_to<Control>(node);

    if (n3d)
        n3d->set_visible(visible_val);
    else if (n2d)
        n2d->set_visible(visible_val);
    else if (ctrl)
        ctrl->set_visible(visible_val);
}

void VisibilityExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *target = runtime_node->get_parent();
    if (!target) return;

    Dictionary props = get_properties();
    bool visible_val = props.get("visible", true).operator bool();
    bool recursive = props.get("recursive", false).operator bool();

    set_node_visible(target, visible_val);

    if (recursive) {
        for (int i = 0; i < target->get_child_count(); i++) { set_node_visible(target->get_child(i), visible_val); }
    }
}

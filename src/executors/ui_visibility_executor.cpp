/**
 * UIVisibilityExecutor
 *
 * Shows/hides UI Control elements.
 * Operations: Show, Hide, Toggle
 * Supports recursive visibility on child Controls.
 */

#include "ui_visibility_executor.h"
#include "../core/brick_schema.h"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/control.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(UIVisibilityExecutor) {
    s.id("ui_visibility")
            .name("UI Visibility")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("UI")
            .menu_slot(403)
            .icon("GuiVisibilityVisible");
    s.hosts({ "Control" }).remote_target().menu_tooltip("Shows, hides, or toggles specified Godot Control nodes.");
    s.prop_string("target_ui", "").label("Target UI").tooltip("Path to Control node");
    s.prop_option("operation", "Toggle", { "Show", "Hide", "Toggle" })
            .label("Operation")
            .tooltip("Show makes the target visible. Hide makes it invisible. Toggle reverses its current visibility.");
    s.prop_bool("recursive", false).label("Recursive").tooltip("Apply to all children");
}

void UIVisibilityExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &UIVisibilityExecutor::execute);
}

UIVisibilityExecutor::UIVisibilityExecutor() { set_brick_type(TYPE_EXECUTOR); }

static void set_visibility_recursive(Node *node, bool visible) {
    Control *ctrl = Object::cast_to<Control>(node);
    if (ctrl) ctrl->set_visible(visible);
    for (int i = 0; i < node->get_child_count(); i++) { set_visibility_recursive(node->get_child(i), visible); }
}

void UIVisibilityExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *context = runtime_node->get_parent();
    if (!context) return;

    Dictionary props = get_properties();
    String target_ui = props.get("target_ui", "").operator String();
    String operation = props.get("operation", "Toggle").operator String();
    bool recursive = props.get("recursive", false).operator bool();

    Node *target = nullptr;
    if (target_ui.is_empty()) {
        target = context;
    } else {
        target = context->get_node_or_null(NodePath(target_ui));
    }
    if (!target) return;

    Control *ctrl = Object::cast_to<Control>(target);
    if (!ctrl) return;

    if (operation == "Show") {
        ctrl->set_visible(true);
    } else if (operation == "Hide") {
        ctrl->set_visible(false);
    } else if (operation == "Toggle") {
        ctrl->set_visible(!ctrl->is_visible());
    }

    if (recursive) { set_visibility_recursive(ctrl, ctrl->is_visible()); }
}

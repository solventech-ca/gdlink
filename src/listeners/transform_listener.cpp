/**
 * TransformListener
 *
 * Compares the transform each tick (no NOTIFICATION_TRANSFORM_CHANGED proxy). The cost is negligible,
 * and comparing global_transform also catches movement of a parent.
 */

#include "transform_listener.h"
#include "../core/brick_schema.h"
#include "listener_output_utils.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/node3d.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(TransformListener) {
    s.id("transform")
            .name("Transform")
            .category(LogicBrick::TYPE_LISTENER)
            .menu("Physics")
            .menu_slot(305)
            .icon("Transform3D");
    s.menu_tooltip(
            "Watches a node's position, rotation, or scale and reacts when changes match the selected threshold.");
    s.dimension("Shared").host_labelled();
    s.prop_string("target_node", "Self").label("Target").tooltip("Node to monitor (Self or NodeName)");
    s.prop_option("mode", "Any Change", { "Any Change", "Threshold", "Axis Specific" })
            .label("Mode")
            .tooltip(
                    "Any Change reacts to changes in the selected transform, Threshold compares their size, and Axis Specific checks the chosen axis.");
    s.prop_option("space", "Global", { "Global", "Local" }).label("Space").tooltip("Coordinate space to evaluate in");
    s.prop_float("threshold", 0.01).label("Threshold").tooltip("Minimum delta to trigger").min(0.0).max(1000.0);
    s.prop_option("axis", "All", { "All", "X", "Y", "Z" })
            .label("Axis")
            .tooltip("[Axis Specific] Axis to monitor")
            .hint("options_2d", gdl_array({ "All", "X", "Y" }));
    s.prop_bool("expose_transform_data", false)
            .label("Expose Data")
            .tooltip("Write position and rotation values into variables when the listener fires");
    s.prop_option("expose_scope", "Local", { "Local", "Global" })
            .label("Expose Scope")
            .tooltip("Where exposed transform variables are written")
            .visible_if("expose_transform_data", true);
    s.prop_variable("expose_position_var", "")
            .label("Position Var")
            .tooltip("Variable that receives target position")
            .visible_if("expose_transform_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_rotation_var", "")
            .label("Rotation Var")
            .tooltip("Variable that receives target rotation")
            .visible_if("expose_transform_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_scale_var", "")
            .label("Scale Var")
            .tooltip("Variable that receives target scale")
            .visible_if("expose_transform_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_x_var", "")
            .label("X Var")
            .tooltip("Variable that receives position X")
            .visible_if("expose_transform_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_y_var", "")
            .label("Y Var")
            .tooltip("Variable that receives position Y")
            .visible_if("expose_transform_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_z_var", "")
            .label("Z Var")
            .tooltip("Variable that receives position Z")
            .visible_if("expose_transform_data", true)
            .variable_scope_property("expose_scope")
            .hint("hide_in_2d", true);
    s.prop_variable("expose_rot_x_var", "")
            .label("Rot X Var")
            .tooltip("Variable that receives rotation X")
            .visible_if("expose_transform_data", true)
            .variable_scope_property("expose_scope")
            .hint("hide_in_2d", true);
    s.prop_variable("expose_rot_y_var", "")
            .label("Rot Y Var")
            .tooltip("Variable that receives rotation Y")
            .visible_if("expose_transform_data", true)
            .variable_scope_property("expose_scope")
            .hint("hide_in_2d", true);
    s.prop_variable("expose_rot_z_var", "")
            .label("Rot Z Var")
            .tooltip("Variable that receives rotation Z")
            .visible_if("expose_transform_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_scale_x_var", "")
            .label("Scale X Var")
            .tooltip("Variable that receives scale X")
            .visible_if("expose_transform_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_scale_y_var", "")
            .label("Scale Y Var")
            .tooltip("Variable that receives scale Y")
            .visible_if("expose_transform_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_scale_z_var", "")
            .label("Scale Z Var")
            .tooltip("Variable that receives scale Z")
            .visible_if("expose_transform_data", true)
            .variable_scope_property("expose_scope")
            .hint("hide_in_2d", true);
    s.prop_string("expose_prefix", "transform")
            .label("Expose Prefix")
            .tooltip("Compatibility fallback when explicit output variables are empty")
            .hidden();
    s.prop_bool("invert", false).label("Invert").tooltip("Invert the listener output").hidden();
}

namespace {

void expose_transform_data(Node *runtime_node, Node *target, bool use_global_scope, const Dictionary &props,
        const Vector3 &position, const Vector3 &rotation, const Vector3 &scale) {
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_position_var", "expose_prefix", "position", "transform"),
            position);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_rotation_var", "expose_prefix", "rotation", "transform"),
            rotation);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_scale_var", "expose_prefix", "scale", "transform"), scale);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_x_var", "expose_prefix", "x", "transform"), position.x);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_y_var", "expose_prefix", "y", "transform"), position.y);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_z_var", "expose_prefix", "z", "transform"), position.z);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_rot_x_var", "expose_prefix", "rot_x", "transform"), rotation.x);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_rot_y_var", "expose_prefix", "rot_y", "transform"), rotation.y);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_rot_z_var", "expose_prefix", "rot_z", "transform"), rotation.z);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_scale_x_var", "expose_prefix", "scale_x", "transform"), scale.x);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_scale_y_var", "expose_prefix", "scale_y", "transform"), scale.y);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_scale_z_var", "expose_prefix", "scale_z", "transform"), scale.z);
}

} // namespace

void TransformListener::_bind_methods() { ClassDB::bind_method(D_METHOD("evaluate"), &TransformListener::evaluate); }

TransformListener::TransformListener() {
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
    _has_last_transform = false;
    _last_origin = Vector3();
    _last_rotation = Vector3();
    _last_scale = Vector3(1.0, 1.0, 1.0);
    set_brick_type(TYPE_LISTENER);
}

TransformListener::~TransformListener() {
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
}

bool TransformListener::evaluate() {
    if (!_cached_runtime_node) return false;

    Dictionary props = get_properties();

    // Target node resolution
    String target_path = props.get("target_node", "Self").operator String();
    Node *target = nullptr;

    if (target_path.is_empty() || target_path == "Self") {
        target = _cached_game_object;
    } else {
        target = _cached_runtime_node->get_node_or_null(NodePath(target_path));
    }

    if (!target) return false;

    Node3D *t3d = Object::cast_to<Node3D>(target);
    Node2D *t2d = Object::cast_to<Node2D>(target);
    if (!t3d && !t2d) return false;

    String mode = props.get("mode", "Any Change").operator String();
    double threshold = props.get("threshold", 0.01).operator double();
    String space = props.get("space", "Global").operator String();
    String axis_filter = props.get("axis", "All").operator String();
    bool invert = props.get("invert", false).operator bool();
    bool expose_transform = props.get("expose_transform_data", false).operator bool();
    bool expose_global = props.get("expose_scope", "Local").operator String() == "Global";

    // Read current transform
    Vector3 current_origin;
    Vector3 current_rotation;
    Vector3 current_scale;

    if (t3d) {
        Transform3D t = (space == "Global") ? t3d->get_global_transform() : t3d->get_transform();
        current_origin = t.origin;
        current_rotation = t.basis.get_euler() * (180.0 / Math::PI);
        current_scale = t.basis.get_scale();
    } else {
        if (space == "Global") {
            Vector2 gp = t2d->get_global_position();
            current_origin = Vector3(gp.x, gp.y, 0.0);
            current_rotation = Vector3(0, 0, Math::rad_to_deg(t2d->get_global_rotation()));
            Vector2 gs = t2d->get_global_scale();
            current_scale = Vector3(gs.x, gs.y, 1.0);
        } else {
            Vector2 lp = t2d->get_position();
            current_origin = Vector3(lp.x, lp.y, 0.0);
            current_rotation = Vector3(0, 0, Math::rad_to_deg(t2d->get_rotation()));
            Vector2 ls = t2d->get_scale();
            current_scale = Vector3(ls.x, ls.y, 1.0);
        }
    }

    bool triggered = false;

    if (!_has_last_transform) {
        // First frame: always trigger
        triggered = true;
    } else {
        if (mode == "Any Change") {
            if (threshold <= 0.0) {
                triggered = true;
            } else {
                triggered = current_origin.distance_to(_last_origin) > threshold ||
                        current_rotation.distance_to(_last_rotation) > threshold ||
                        current_scale.distance_to(_last_scale) > threshold;
            }
        } else if (mode == "Threshold") {
            triggered = current_origin.distance_to(_last_origin) > threshold ||
                    current_rotation.distance_to(_last_rotation) > threshold ||
                    current_scale.distance_to(_last_scale) > threshold;
        } else if (mode == "Axis Specific") {
            Vector3 delta = (current_origin - _last_origin).abs();
            if (axis_filter == "X") {
                triggered = delta.x > threshold;
            } else if (axis_filter == "Y") {
                triggered = delta.y > threshold;
            } else if (axis_filter == "Z") {
                triggered = delta.z > threshold;
            } else { // "All"
                triggered = delta.length() > threshold;
            }
        }
    }

    if (triggered) {
        _last_origin = current_origin;
        _last_rotation = current_rotation;
        _last_scale = current_scale;
        _has_last_transform = true;
    }

    bool final_result = invert ? !triggered : triggered;
    if (final_result && expose_transform) {
        expose_transform_data(_cached_runtime_node, _cached_game_object, expose_global, props, current_origin,
                current_rotation, current_scale);
    }
    return final_result;
}

void TransformListener::_on_tick() {
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) {
            _cached_runtime_node = Object::cast_to<Node>(cpp_mgr->get_parent());
            if (_cached_runtime_node) { _cached_game_object = _cached_runtime_node->get_parent(); }
        }
    }

    set_state(evaluate() ? STATE_ACTIVE : STATE_INACTIVE);
}

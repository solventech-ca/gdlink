/**
 * Transform2DExecutor
 *
 * Handles both Node2D and Control targets.
 * Controls always use local space (no global_position etc.)
 */

#include "transform2d_executor.h"
#include "../core/brick_schema.h"
#include "../core/node_lookup.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/classes/property_tweener.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <godot_cpp/classes/os.hpp>
#include "executor_helpers.h"
#include "transform_core.h"

using namespace godot;

GDLINK_BRICK_SCHEMA(Transform2DExecutor) {
    s.id("transform_2d")
            .name("Transform2D")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Visuals")
            .menu_slot(201)
            .icon("Transform2D");
    s.menu_tooltip("Sets or animates a 2D object's position, rotation, and scale.");
    s.dimension("2D").hosts({ "Node2D", "Control" });
    s.prop_option("operation", "Animate", { "Set", "Animate", "Ping-Pong" })
            .label("Mode")
            .tooltip(
                    "Set applies the change immediately. Animate moves to the target over Duration. Ping-Pong moves back and forth.");
    s.prop_option("space", "Local", { "Local", "Global" })
            .label("Space")
            .tooltip("Local uses the target node relative to its parent. Global uses world coordinates.");
    s.prop_string("target_node", "")
            .label("Acts On")
            .tooltip(
                    "Node this brick changes. Empty = this node. A child name or path (Model, Model/Head) changes that part, so one graph can drive the whole hierarchy. Must be a Node2D or Control.");
    s.prop_float("duration", 0.5)
            .label("Dur")
            .tooltip("Animation duration in seconds (0.0 = instant)")
            .min(0.0)
            .max(60.0)
            .visible_if("operation", gdl_array({ "Animate", "Ping-Pong" }))
            .pack_group("anim");
    s.prop_option("trans_type", "Linear",
             { "Linear", "Sine", "Quad", "Cubic", "Quart", "Quint", "Expo", "Elastic", "Circ", "Bounce", "Back",
                     "Spring" })
            .label("Trans")
            .tooltip("Tween transition type")
            .visible_if("operation", gdl_array({ "Animate", "Ping-Pong" }))
            .pack_group("anim2");
    s.prop_option("tween_ease", "InOut", { "In", "Out", "InOut", "OutIn" })
            .label("Ease")
            .tooltip(
                    "Choose where the transition curve applies. In applies it at the start, Out at the end, and InOut or OutIn combines both.")
            .visible_if("operation", gdl_array({ "Animate", "Ping-Pong" }))
            .pack_group("anim2");
    s.prop_bool("enable_loc", false)
            .label("Location")
            .tooltip("Enable Position control")
            .pack_group("ch_loc")
            .hint("force_new_row", true);
    s.prop_option("loc_target", "Value", { "Value", "Node" })
            .label("Dest")
            .tooltip(
                    "Value: move by/to the Target vector. Node: move to a named node's position (a marker). Node mode is always Absolute.")
            .visible_if("enable_loc", true)
            .pack_group("ch_loc");
    s.prop_string("loc_target_node", "")
            .label("Node")
            .tooltip("Marker node: a node name (searched from the scene root), a relative path, or an absolute path")
            .visible_if("enable_loc", true)
            .visible_if("loc_target", "Node");
    s.prop_option("loc_mode", "Relative", { "Relative", "Absolute" })
            .label("Mode")
            .tooltip(
                    "Relative offsets the current position by Target. Absolute moves to the Target coordinates in the selected space.")
            .visible_if("enable_loc", true)
            .visible_if("loc_target", "Value")
            .pack_group("ch_loc");
    s.prop_option("loc_axes", "All", { "All", "X", "Y" })
            .label("Axis")
            .tooltip(
                    "Only the selected position axes change. The other position coordinates keep their current values.")
            .visible_if("enable_loc", true)
            .pack_group("ch_loc");
    s.prop("target_loc", "vector2", Variant(Vector2(0.0, 0.0)))
            .label("Target")
            .tooltip("Position in the selected space, or an offset from the current position when using Relative mode.")
            .visible_if("enable_loc", true)
            .visible_if("loc_target", "Value");
    s.prop_bool("enable_rot", false)
            .label("Rotation")
            .tooltip("Enable Rotation control")
            .pack_group("ch_rot")
            .hint("force_new_row", true);
    s.prop_option("rot_mode", "Relative", { "Relative", "Absolute" })
            .label("Mode")
            .tooltip(
                    "Relative adds the specified angles to the current rotation. Absolute sets the angles in the selected space.")
            .visible_if("enable_rot", true)
            .pack_group("ch_rot");
    s.prop_float("target_rot", 0.0)
            .label("Angle")
            .tooltip("Target rotation (Degrees)")
            .visible_if("enable_rot", true)
            .pack_group("rot");
    s.prop_bool("rot_continuous", false)
            .label("Continuous")
            .tooltip("Spin continuously (Relative mode only)")
            .visible_if("enable_rot", true)
            .pack_group("rot");
    s.prop_bool("enable_scale", false)
            .label("Scale")
            .tooltip("Enable Scale control")
            .pack_group("ch_scl")
            .hint("force_new_row", true);
    s.prop_option("scale_mode", "Relative", { "Relative", "Absolute" })
            .label("Mode")
            .tooltip(
                    "Relative multiplies the current scale by Target (1 keeps the size, 2 doubles it). Absolute uses Target as the new scale.")
            .visible_if("enable_scale", true)
            .pack_group("ch_scl");
    s.prop_option("scale_axes", "All", { "All", "X", "Y" })
            .label("Axis")
            .tooltip("Only the selected scale axes change. The other scale components keep their current values.")
            .visible_if("enable_scale", true)
            .pack_group("ch_scl");
    s.prop("target_scale", "vector2", Variant(Vector2(1.0, 1.0)))
            .label("Scale")
            .tooltip(
                    "New scale per axis in Absolute mode, or a multiplier per axis in Relative mode. A multiplier of 1 keeps the current size.")
            .visible_if("enable_scale", true);
}

void Transform2DExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &Transform2DExecutor::execute);
}

Transform2DExecutor::Transform2DExecutor() { set_brick_type(TYPE_EXECUTOR); }

void Transform2DExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *parent = runtime_node->get_parent();
    if (!parent) return;

    const gdlink::Transform2DConfig &c = config_cache.get(this);

    // Which node this brick changes. "" / "self" = the host; otherwise a child of the host first
    // ("Sprite", "Arm/Hand"), then the usual lookup (absolute path, current scene, root).
    const String &target_node_id = c.target_node;
    Node *target_node = gdlink::find_brick_target(parent, target_node_id);
    Node2D *target_2d = Object::cast_to<Node2D>(target_node);
    Control *target_ctrl = Object::cast_to<Control>(target_node);
    if (!target_2d && !target_ctrl) {
        // Debug builds only (editor runs, debug exports): release games never log.
        if (target_node != parent && warned_missing_target != target_node_id && OS::get_singleton()->is_debug_build()) {
            warned_missing_target = target_node_id;
            UtilityFunctions::push_warning(vformat(
                    "[Transform2D] '%s': target node '%s' not found under the host or the scene, or not a Node2D/Control; the brick does nothing until it exists",
                    String(get_name()), target_node_id));
        }
        return;
    }
    warned_missing_target = String();

    bool enable_loc = c.enable_loc;
    bool loc_relative = c.loc_relative;
    Vector2 target_loc = c.target_loc;
    const bool enable_rot = c.enable_rot;
    const double target_rot = c.target_rot;
    const bool enable_scale = c.enable_scale;
    const Vector2 &target_scale_val = c.target_scale;

    // Controls always use local space
    bool use_global = (c.global && target_2d && !target_ctrl);

    if (enable_loc && c.loc_from_node) {
        // Destination can be a Node2D marker instead of a typed vector. A marker is a place, so the
        // location channel becomes Absolute.
        if (gdlink::marker_position(c.loc_target_node, parent, target_2d, use_global, target_loc)) {
            loc_relative = false;
        } else {
            // Debug builds only: release games never log.
            if (OS::get_singleton()->is_debug_build())
                UtilityFunctions::push_warning(vformat(
                        "[Transform2D] loc_target Node '%s' not found or not a Node2D; location channel skipped",
                        c.loc_target_node));
            enable_loc = false;
        }
    }

    // Verbose logging
    if (c.verbose) {
        String label = String(get_name());
        String msg = vformat("[Transform2D] %s%s | %s %s | loc=%s rot=%s scl=%s dur=%.2f", label,
                target_node == parent ? String() : String(" -> ") + String(target_node->get_name()), c.operation_name,
                c.space_name, enable_loc ? vformat("(%.1f,%.1f)", target_loc.x, target_loc.y) : String("off"),
                enable_rot ? vformat("%.1f", target_rot) : String("off"),
                enable_scale ? vformat("(%.1f,%.1f)", target_scale_val.x, target_scale_val.y) : String("off"),
                c.duration);
        LogicBrick::verbose_log(runtime_node, label, msg);
    }

    // Read current
    Vector2 current_loc;
    double current_rot_val;
    Vector2 current_scale;

    if (target_2d) {
        current_loc = use_global ? target_2d->get_global_position() : target_2d->get_position();
        current_rot_val = use_global ? target_2d->get_global_rotation() : target_2d->get_rotation();
        current_scale = use_global ? target_2d->get_global_scale() : target_2d->get_scale();
    } else {
        current_loc = target_ctrl->get_position();
        current_rot_val = target_ctrl->get_rotation();
        current_scale = target_ctrl->get_scale();
    }

    // Calculate final values
    const Vector2 final_loc =
            enable_loc ? gdlink::offset_or_set(current_loc, target_loc, c.loc_axes, loc_relative) : current_loc;

    double final_rot_val = current_rot_val;
    if (enable_rot) {
        double rot_rad = Math::deg_to_rad(target_rot);
        if (c.rot_relative) {
            final_rot_val = current_rot_val + rot_rad;
        } else {
            final_rot_val = rot_rad;
        }
    }

    const Vector2 final_scale = enable_scale
            ? gdlink::multiply_or_set(current_scale, target_scale_val, c.scale_axes, c.scale_relative)
            : current_scale;

    // Property name helpers
    String loc_prop = use_global ? "global_position" : "position";
    String rot_prop = use_global ? "global_rotation" : "rotation";
    String scl_prop = use_global ? "global_scale" : "scale";

    // Execute
    Node *node_target = target_2d ? (Node *)target_2d : (Node *)target_ctrl;

    if (c.operation == gdlink::TRANSFORM_SET) {
        if (enable_loc) node_target->set(loc_prop, final_loc);
        if (enable_rot) node_target->set(rot_prop, final_rot_val);
        if (enable_scale) node_target->set(scl_prop, final_scale);
    } else if (c.operation == gdlink::TRANSFORM_ANIMATE || c.operation == gdlink::TRANSFORM_PING_PONG) {
        // One tween at a time per node; see claim_tween_slot. Infinite tweens (rot_continuous,
        // Ping-Pong) never emit finished, which is correct: they are still running.
        String meta_key = "_transform2d_tween";
        if (!gdlink::claim_tween_slot(node_target, meta_key, (int64_t)get_instance_id())) { return; }

        Ref<Tween> tween = runtime_node->create_tween();
        gdlink::hold_tween_slot(node_target, meta_key, tween, (int64_t)get_instance_id());

        gdlink::tween_transform(tween, node_target, c.operation == gdlink::TRANSFORM_PING_PONG, c.duration, c.trans,
                c.ease, { enable_loc, NodePath(loc_prop), current_loc, final_loc },
                { enable_rot, NodePath(rot_prop), current_rot_val, final_rot_val },
                { enable_scale, NodePath(scl_prop), current_scale, final_scale },
                c.spins() ? Variant(final_rot_val - current_rot_val) : Variant());
    }
}

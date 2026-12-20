/**
 * Transform3DExecutor
 */

#include "transform3d_executor.h"
#include "../core/brick_schema.h"
#include "../core/node_lookup.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/classes/property_tweener.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/classes/physics_server3d.hpp>

#include <godot_cpp/classes/os.hpp>
#include "executor_helpers.h"
#include "transform_core.h"

using namespace godot;

GDLINK_BRICK_SCHEMA(Transform3DExecutor) {
    s.id("transform_3d")
            .name("Transform3D")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Visuals")
            .menu_slot(202)
            .icon("Transform3D");
    s.menu_tooltip("Sets or animates a 3D object's position, rotation, and scale.");
    s.dimension("3D");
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
                    "Node this brick changes. Empty = this node. A child name or path (Model, Model/Head) changes that part, so one graph can drive the whole hierarchy. Must be a Node3D.");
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
    s.prop_option("loc_axes", "All", { "All", "X", "Y", "Z", "X,Y", "X,Z", "Y,Z" })
            .label("Axis")
            .tooltip(
                    "Only the selected position axes change. The other position coordinates keep their current values.")
            .visible_if("enable_loc", true)
            .pack_group("ch_loc");
    s.prop("target_loc", "vector3", Variant(Vector3(0.0, 0.0, 0.0)))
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
    s.prop_option("rot_axes", "All", { "All", "X", "Y", "Z", "X,Y", "X,Z", "Y,Z" })
            .label("Axis")
            .tooltip("Only the selected rotation axes change. The other rotation components keep their current values.")
            .visible_if("enable_rot", true)
            .pack_group("ch_rot");
    s.prop("target_rot", "vector3", Variant(Vector3(0.0, 0.0, 0.0)))
            .label("Angles")
            .tooltip("Target rotation (Degrees)")
            .visible_if("enable_rot", true);
    s.prop_bool("rot_continuous", false)
            .label("Continuous")
            .tooltip("Spin continuously (Relative mode only)")
            .visible_if("enable_rot", true);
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
    s.prop_option("scale_axes", "All", { "All", "X", "Y", "Z", "X,Y", "X,Z", "Y,Z" })
            .label("Axis")
            .tooltip("Only the selected scale axes change. The other scale components keep their current values.")
            .visible_if("enable_scale", true)
            .pack_group("ch_scl");
    s.prop("target_scale", "vector3", Variant(Vector3(1.0, 1.0, 1.0)))
            .label("Target")
            .tooltip(
                    "New scale per axis in Absolute mode, or a multiplier per axis in Relative mode. A multiplier of 1 keeps the current size.")
            .visible_if("enable_scale", true);
}

void Transform3DExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &Transform3DExecutor::execute);
}

Transform3DExecutor::Transform3DExecutor() { set_brick_type(TYPE_EXECUTOR); }

void Transform3DExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *parent = runtime_node->get_parent();
    const gdlink::Transform3DConfig &c = config_cache.get(this);

    // Which node this brick changes. "" / "self" = the host; otherwise a child of the host first
    // ("Model", "Model/Head"), then the usual lookup (absolute path, current scene, root).
    Node3D *target = Object::cast_to<Node3D>(parent);
    const String &target_node_id = c.target_node;
    if (parent && !target_node_id.is_empty() && target_node_id != "self") {
        target = Object::cast_to<Node3D>(gdlink::find_brick_target(parent, target_node_id));
        if (!target) {
            // Debug builds only (editor runs, debug exports): release games never log.
            if (warned_missing_target != target_node_id && OS::get_singleton()->is_debug_build()) {
                warned_missing_target = target_node_id;
                UtilityFunctions::push_warning(vformat(
                        "[Transform3D] '%s': target node '%s' not found under the host or the scene, or not a Node3D; the brick does nothing until it exists",
                        String(get_name()), target_node_id));
            }
            return;
        }
        warned_missing_target = String();
    }
    if (!target) return;

    bool enable_loc = c.enable_loc;
    bool loc_relative = c.loc_relative;
    Vector3 target_loc = c.target_loc;
    const bool enable_rot = c.enable_rot;
    const Vector3 &target_rot = c.target_rot;
    const bool enable_scale = c.enable_scale;
    const Vector3 &target_scale_val = c.target_scale;

    const bool is_global = c.global;

    if (enable_loc && c.loc_from_node) {
        // Destination can be a Node3D marker instead of a typed vector (see Transform2D).
        if (gdlink::marker_position(c.loc_target_node, parent, target, is_global, target_loc)) {
            loc_relative = false;
        } else {
            // Debug builds only: release games never log.
            if (OS::get_singleton()->is_debug_build())
                UtilityFunctions::push_warning(vformat(
                        "[Transform3D] loc_target Node '%s' not found or not a Node3D; location channel skipped",
                        c.loc_target_node));
            enable_loc = false;
        }
    }

    // Verbose logging
    if (c.verbose) {
        String label = String(get_name());
        String msg = vformat("[Transform3D] %s%s | %s %s | loc=%s rot=%s scl=%s dur=%.2f", label,
                target == parent ? String() : String(" -> ") + String(target->get_name()), c.operation_name,
                c.space_name,
                enable_loc ? vformat("(%.1f,%.1f,%.1f)", target_loc.x, target_loc.y, target_loc.z) : String("off"),
                enable_rot ? vformat("(%.1f,%.1f,%.1f)", target_rot.x, target_rot.y, target_rot.z) : String("off"),
                enable_scale ? vformat("(%.1f,%.1f,%.1f)", target_scale_val.x, target_scale_val.y, target_scale_val.z)
                             : String("off"),
                c.duration);
        LogicBrick::verbose_log(runtime_node, label, msg);
    }

    // Calculate final values
    Vector3 current_loc = is_global ? target->get_global_position() : target->get_position();
    const Vector3 final_loc =
            enable_loc ? gdlink::offset_or_set(current_loc, target_loc, c.loc_axes, loc_relative) : current_loc;

    Vector3 current_rot = is_global ? target->get_global_rotation() : target->get_rotation();
    const Vector3 target_rot_rad(
            Math::deg_to_rad(target_rot.x), Math::deg_to_rad(target_rot.y), Math::deg_to_rad(target_rot.z));
    const Vector3 final_rot =
            enable_rot ? gdlink::offset_or_set(current_rot, target_rot_rad, c.rot_axes, c.rot_relative) : current_rot;

    // Node3D has no "global_scale" property in Godot 4; read via global_transform.basis
    Vector3 current_scale = is_global ? target->get_global_transform().get_basis().get_scale() : target->get_scale();
    const Vector3 final_scale = enable_scale
            ? gdlink::multiply_or_set(current_scale, target_scale_val, c.scale_axes, c.scale_relative)
            : current_scale;

    // Execute
    if (c.operation == gdlink::TRANSFORM_SET) {
        // Teleporting a RigidBody3D by writing its transform directly fights the physics
        // server: the body keeps its velocity, and the solver resolves the sudden overlap by
        // shoving neighbours apart -- a reset of stacked props ends up bouncing and drifting
        // instead of snapping home. Go through the physics server and clear momentum so a
        // "Set" on a rigid body means what it says. Frozen bodies are left alone; they are
        // already kinematic and the ordinary node write is correct for them.
        RigidBody3D *rb_target = Object::cast_to<RigidBody3D>(target);
        if (rb_target && !rb_target->is_freeze_enabled()) {
            Transform3D want = rb_target->get_global_transform();
            if (enable_loc) want.origin = final_loc;
            if (enable_rot) want.basis = Basis::from_euler(final_rot).scaled(want.basis.get_scale());
            if (enable_scale) want.basis = want.basis.orthonormalized().scaled(final_scale);
            PhysicsServer3D *ps = PhysicsServer3D::get_singleton();
            if (ps) {
                RID rid = rb_target->get_rid();
                ps->body_set_state(rid, PhysicsServer3D::BODY_STATE_TRANSFORM, want);
                ps->body_set_state(rid, PhysicsServer3D::BODY_STATE_LINEAR_VELOCITY, Vector3());
                ps->body_set_state(rid, PhysicsServer3D::BODY_STATE_ANGULAR_VELOCITY, Vector3());
                return;
            }
        }
        if (enable_loc) {
            if (is_global)
                target->set_global_position(final_loc);
            else
                target->set_position(final_loc);
        }
        if (enable_rot) {
            if (is_global)
                target->set_global_rotation(final_rot);
            else
                target->set_rotation(final_rot);
        }
        if (enable_scale) {
            if (is_global) {
                // Node3D has no global_scale property; reconstruct global_transform with new scale
                Transform3D gt = target->get_global_transform();
                Basis rot_only = gt.get_basis().orthonormalized();
                target->set_global_transform(Transform3D(rot_only.scaled(final_scale), gt.get_origin()));
            } else {
                target->set_scale(final_scale);
            }
        }
    } else if (c.operation == gdlink::TRANSFORM_ANIMATE || c.operation == gdlink::TRANSFORM_PING_PONG) {
        // One tween at a time per node; see claim_tween_slot. Infinite tweens (rot_continuous,
        // Ping-Pong) never emit finished, which is correct: they are still running.
        String meta_key = "_transform3d_tween";
        if (!gdlink::claim_tween_slot(target, meta_key, (int64_t)get_instance_id())) { return; }

        Ref<Tween> tween = runtime_node->create_tween();
        gdlink::hold_tween_slot(target, meta_key, tween, (int64_t)get_instance_id());

        gdlink::tween_transform(tween, target, c.operation == gdlink::TRANSFORM_PING_PONG, c.duration, c.trans, c.ease,
                { enable_loc, NodePath(is_global ? "global_position" : "position"), current_loc, final_loc },
                { enable_rot, NodePath(is_global ? "global_rotation" : "rotation"), current_rot, final_rot },
                // Node3D has no global_scale property: scale is always tweened in local space.
                { enable_scale, NodePath("scale"), current_scale, final_scale },
                c.spins() ? Variant(final_rot - current_rot) : Variant());
    }
}

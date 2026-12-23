/**
 * TrackToExecutor
 *
 * Rotates the owner node to face a target node.
 * 3D: Uses looking_at() + Basis correction + optional SLERP interpolation.
 * 2D: Uses Vector2.angle() + optional lerp_angle.
 *
 * Track axes: -Z (default), +Z, +X, -X, +Y, -Y. Legacy editor spellings X/Y/Z map to +X/+Y/+Z;
 * "Y (Up)" (an older editor default) and unknown values map to -Z, which is what they always ran as.
 */

#include "track_to_executor.h"
#include "../core/brick_schema.h"
#include "../core/node_lookup.h"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(TrackToExecutor) {
    s.id("track_to")
            .name("Track To")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Movement")
            .menu_slot(109)
            .icon("CameraAttributes");
    s.menu_tooltip("Continuously turns an object to face a target object or world position.");
    s.dimension("Shared").host_labelled();
    s.prop_option("target_mode", "Object", { "Object", "Position" })
            .label("Target Mode")
            .tooltip("Track a named object or a world-space position");
    s.prop_string("target_object", "")
            .label("Target")
            .tooltip("Object to track/face")
            .visible_if("target_mode", "Object");
    s.prop("target_position", "vector3", Variant(Vector3(0.0, 0.0, 0.0)))
            .label("Target Position")
            .tooltip("World-space point to track/face")
            .visible_if("target_mode", "Position")
            .hint("stack_axes", true)
            .hint("whole_vector_binding", true);
    s.prop_option("track_axis", "-Z", { "-Z", "+Z", "+X", "-X", "+Y", "-Y" })
            .label("Axis")
            .tooltip("Which local axis points at the target. -Z = Godot forward, +Z = models that face +Z")
            .pack_group("axis_spd")
            .hint("option_aliases", gdl_dict({ { "X", "+X" }, { "Y", "+Y" }, { "Y (Up)", "-Z" }, { "Z", "+Z" } }));
    s.prop_float("tracking_speed", 0.0)
            .label("Speed")
            .tooltip(
                    "Zero turns to the target instantly. Positive values smooth the turn, with higher values tracking faster.")
            .pack_group("axis_spd");
}

namespace {

Vector3 vector3_from_track_value(const Variant &value) {
    if (value.get_type() == Variant::VECTOR3) { return value; }
    if (value.get_type() == Variant::VECTOR2) {
        Vector2 v2 = value;
        return Vector3(v2.x, v2.y, 0.0);
    }
    if (value.get_type() == Variant::DICTIONARY) {
        Dictionary d = value;
        return Vector3((double)d.get("x", 0.0), (double)d.get("y", 0.0), (double)d.get("z", 0.0));
    }
    return Vector3();
}

bool read_track_target_variable(
        Node *runtime_node, Node *context, bool global_scope, const String &variable_name, Variant &out_value) {
    if (!runtime_node || !context || variable_name.is_empty()) { return false; }
    if (global_scope) {
        Node *globals = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
        if (!globals || !globals->has_method("get_variable")) { return false; }
        out_value = globals->call("get_variable", variable_name);
        return out_value.get_type() != Variant::NIL;
    }

    Dictionary local_vars = context->get_meta("local_variables", Dictionary()).operator Dictionary();
    if (!local_vars.has(variable_name)) { return false; }
    out_value = local_vars[variable_name];
    return true;
}

String normalize_track_axis(const String &track_axis) {
    if (track_axis == "+X" || track_axis == "X") return "+X";
    if (track_axis == "+Y" || track_axis == "Y") return "+Y";
    if (track_axis == "+Z" || track_axis == "Z") return "+Z";
    if (track_axis == "-X" || track_axis == "-Y") return track_axis;
    return "-Z";
}

Basis get_track_axis_correction_3d(const String &track_axis) {
    Basis correction;
    if (track_axis == "+Z") {
        correction = Basis(Vector3(0, 1, 0), Math::PI);
    } else if (track_axis == "+X") {
        correction = Basis(Vector3(0, 1, 0), Math::PI / 2.0);
    } else if (track_axis == "-X") {
        correction = Basis(Vector3(0, 1, 0), -Math::PI / 2.0);
    } else if (track_axis == "+Y") {
        correction = Basis(Vector3(1, 0, 0), -Math::PI / 2.0);
    } else if (track_axis == "-Y") {
        correction = Basis(Vector3(1, 0, 0), Math::PI / 2.0);
    }
    return correction;
}

double apply_track_axis_correction_2d(double angle_to_target, const String &track_axis) {
    if (track_axis == "-X") { return angle_to_target + Math::PI; }
    if (track_axis == "+Y") { return angle_to_target - Math::PI / 2.0; }
    if (track_axis == "-Y") { return angle_to_target + Math::PI / 2.0; }
    return angle_to_target;
}

} // namespace

void TrackToExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &TrackToExecutor::execute);
}

TrackToExecutor::TrackToExecutor() { set_brick_type(TYPE_EXECUTOR); }

void TrackToExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *context = runtime_node->get_parent();
    if (!context) return;

    Dictionary props = get_properties();
    String target_mode = props.get("target_mode", "Object").operator String();
    String target_name = props.get("target_object", "").operator String();
    Vector3 target_position = vector3_from_track_value(props.get("target_position", Vector3()));
    bool target_position_var_mode = props.get("target_position_var_mode", false).operator bool();
    String target_position_var_name = props.get("target_position_var_name", "").operator String();
    bool target_position_var_scope = props.get("target_position_var_scope", false).operator bool();
    double tracking_speed = (double)props.get("tracking_speed", 0.0);
    String track_axis = normalize_track_axis(props.get("track_axis", "-Z").operator String());

    Node3D *ctx3d = Object::cast_to<Node3D>(context);
    Node2D *ctx2d = Object::cast_to<Node2D>(context);

    Node *target_node = nullptr;
    if (target_mode != "Position") {
        if (target_name.is_empty()) return;
        target_node = NodeLookup::find_scene_first(target_name, context, true);
        if (!target_node) {
            // Debug builds only (editor runs, debug exports): release games never log (no recon leak).
            if (warned_missing_target != target_name && OS::get_singleton()->is_debug_build()) {
                warned_missing_target = target_name;
                UtilityFunctions::push_warning(vformat(
                        "[Track To] '%s': target '%s' not found under the current scene, the host or the tree root; the brick does nothing until it exists",
                        String(get_name()), target_name));
            }
            return;
        }
        warned_missing_target = String();
    } else if (target_position_var_mode && !target_position_var_name.is_empty()) {
        Variant variable_target;
        if (!read_track_target_variable(
                    runtime_node, context, target_position_var_scope, target_position_var_name, variable_target)) {
            return;
        }
        target_position = vector3_from_track_value(variable_target);
    }

    if (ctx3d) {
        Vector3 target_pos = target_position;
        if (target_mode != "Position") {
            Node3D *tgt3d = Object::cast_to<Node3D>(target_node);
            if (!tgt3d) return;
            target_pos = tgt3d->get_global_position();
        }
        if (ctx3d->get_global_position().distance_to(target_pos) <= 0.0001) { return; }

        // Axis correction basis
        Basis correction = get_track_axis_correction_3d(track_axis);

        Transform3D current_transform = ctx3d->get_global_transform();
        Transform3D target_transform = current_transform.looking_at(target_pos, Vector3(0, 1, 0));
        target_transform.basis = target_transform.basis * correction;

        if (tracking_speed <= 0.0) {
            ctx3d->set_global_transform(target_transform);
        } else {
            double delta = LogicBrick::logic_tick_delta(runtime_node);  // Track To runs once per logic tick
            Quaternion current_quat = Quaternion(current_transform.basis);
            Quaternion target_quat = Quaternion(target_transform.basis);
            Quaternion interpolated = current_quat.slerp(target_quat, tracking_speed * delta);

            Transform3D result = ctx3d->get_global_transform();
            result.basis = Basis(interpolated);
            ctx3d->set_global_transform(result);
        }
        return;
    }

    if (ctx2d) {
        Vector2 target_pos = Vector2(target_position.x, target_position.y);
        if (target_mode != "Position") {
            Node2D *tgt2d = Object::cast_to<Node2D>(target_node);
            if (!tgt2d) return;
            target_pos = tgt2d->get_global_position();
        }
        Vector2 current_pos = ctx2d->get_global_position();
        if (current_pos.distance_to(target_pos) <= 0.0001) { return; }
        double angle_to_target = (target_pos - current_pos).angle();

        // 2D axis correction
        angle_to_target = apply_track_axis_correction_2d(angle_to_target, track_axis);

        if (tracking_speed <= 0.0) {
            ctx2d->set_global_rotation(angle_to_target);
        } else {
            double delta = LogicBrick::logic_tick_delta(runtime_node);  // Track To runs once per logic tick
            double current_rot = ctx2d->get_global_rotation();
            ctx2d->set_global_rotation(
                    Math::lerp_angle((double)current_rot, (double)angle_to_target, (double)(tracking_speed * delta)));
        }
    }
}

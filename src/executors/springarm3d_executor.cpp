/**
 * SpringArm3DExecutor
 *
 * Controls SpringArm3D length/collision settings and optional detached
 * smoothing follow using the authored local offset from the parent.
 */

#include "springarm3d_executor.h"
#include "../core/brick_schema.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/spring_arm3d.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/classes/sphere_shape3d.hpp>
#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters3d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/quaternion.hpp>
#include <godot_cpp/variant/transform3d.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(SpringArm3DExecutor) {
    s.id("spring_arm_3d")
            .name("SpringArm3D")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("System")
            .menu_slot(302)
            .icon("SpringArm3D");
    s.menu_tooltip("Adjusts a SpringArm3D node's length or collision settings, for example to control camera zoom.");
    s.dimension("3D");
    s.prop_float("spring_length", 2.0)
            .label("Length")
            .tooltip("Maximum arm length when unobstructed")
            .min(0.0)
            .max(1000.0)
            .step(0.01)
            .pack_group("spring_core");
    s.prop_float("margin", 0.01)
            .label("Margin")
            .tooltip("Offset from collision point to avoid clipping")
            .min(0.0)
            .max(10.0)
            .step(0.01)
            .pack_group("spring_core");
    s.prop_int("collision_mask", 1)
            .label("Mask")
            .tooltip("Raw physics layer bitmask used by SpringArm3D collision checks")
            .min(0)
            .max(int64_t(2147483647));
    s.prop_option("on_ground", "Shorten", { "Shorten", "Tilt Up" })
            .label("On Ground")
            .tooltip(
                    "When the ground (an upward-facing surface) is between the arm and its end. Shorten: the arm pulls in as for any obstacle. Tilt Up: the arm keeps its length and lifts just enough to stay above the ground, so pitching down further tilts the view up. Walls still shorten it. Needs Keep Level or Smoothing (the detached arm).");
    s.prop_float("tilt_up_limit", 12.0)
            .label("Tilt Up Limit")
            .tooltip(
                    "Tilt Up: the most the view looks up above the horizon (degrees) when the camera rests on the ground and the orbit pitches further down. Past about 20 the character leaves the bottom of the picture.")
            .min(0.0)
            .max(89.0)
            .step(1.0)
            .visible_if("on_ground", "Tilt Up");
    s.prop_bool("enable_smoothing", false)
            .label("Smoothing")
            .tooltip("Enable detached positional catch-up smoothing")
            .pack_group("spring_toggle");
    s.prop_bool("keep_level", false)
            .label("Keep Level")
            .tooltip(
                    "Keep the camera upright: the arm follows a level copy of the Level Pivot (world up, same heading), so it doesn't tilt when the character climbs a wall, walks on a ceiling or hangs from a web. Runs the arm detached (Top Level).")
            .pack_group("spring_toggle");
    s.prop_string("level_node", "")
            .label("Level Pivot")
            .tooltip(
                    "Path from this arm to the node whose tilt is dropped - usually the yaw pivot the mouse turns (e.g. ../..). Empty = the arm's parent. Nodes between the pivot and the arm (a pitch pivot) keep their rotation.")
            .visible_if("keep_level", true);
    s.prop_option("smoothing_mode", "Location", { "Location", "Rotation", "Both" })
            .label("Smooth Mode")
            .tooltip(
                    "Which follow channels interpolate while detached. Unselected channels snap to the authored follow transform.")
            .visible_if("enable_smoothing", true)
            .pack_group("spring_mode");
    s.prop_option("rotation_follow_mode", "Absolute", { "Absolute", "Additive" })
            .label("Rot Follow")
            .tooltip(
                    "When smoothing rotation, choose whether the spring arm owns rotation outright or preserves extra local look input on top of the follow pose.")
            .visible_if("enable_smoothing", true)
            .visible_if("smoothing_mode", gdl_array({ "Rotation", "Both" }))
            .pack_group("spring_rot");
    s.prop_float("smoothing_speed", 5.0)
            .label("Smooth Spd")
            .tooltip("Catch-up speed when smoothing is enabled")
            .min(0.0)
            .max(100.0)
            .step(0.1)
            .visible_if("enable_smoothing", true)
            .pack_group("spring_speed");
    s.prop_bool("auto_top_level", true)
            .label("Auto TopLvl")
            .tooltip("Temporarily enable Top Level at runtime so the arm can lag behind its parent")
            .visible_if("enable_smoothing", true)
            .pack_group("spring_flags");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip(
                    "Log SpringArm3D target, hit length, compression, and smoothing state (controlled by ladybug button)")
            .hidden();
}

namespace {

const char *SPRINGARM_OWNER_META_KEY = "_gdlink_springarm_owner";
const char *SPRINGARM_LAST_TRIGGER_META_KEY = "_gdlink_springarm_last_trigger";
const char *SPRINGARM_ORIGINAL_TOP_LEVEL_META_KEY = "_gdlink_springarm_original_top_level";
const char *SPRINGARM_LOCAL_TRANSFORM_META_KEY = "_gdlink_springarm_local_transform";
const char *SPRINGARM_AUTO_TOP_LEVEL_META_KEY = "_gdlink_springarm_auto_top_level";
const char *SPRINGARM_ADDITIVE_ROTATION_META_KEY = "_gdlink_springarm_additive_rotation";
const char *SPRINGARM_LAST_APPLIED_ROTATION_META_KEY = "_gdlink_springarm_last_applied_rotation";
const char *SPRINGARM_LAST_VERBOSE_FRAME_META_KEY = "_gdlink_springarm_last_verbose";
const char *SPRINGARM_LAST_VERBOSE_TARGET_META_KEY = "_gdlink_springarm_last_target";
const char *SPRINGARM_LAST_VERBOSE_HIT_META_KEY = "_gdlink_springarm_last_hit";
const char *SPRINGARM_LAST_VERBOSE_COMPRESSED_META_KEY = "_gdlink_springarm_last_compressed";
const char *SPRINGARM_LAST_VERBOSE_MODE_META_KEY = "_gdlink_springarm_last_mode";
const char *SPRINGARM_LAST_VERBOSE_ROTATION_FOLLOW_META_KEY = "_gdlink_springarm_last_rotation_follow";
const char *SPRINGARM_WARN_NOT_SPRING_META_KEY = "_gdlink_springarm_warn_not_spring";
const char *SPRINGARM_WARN_PARENT_META_KEY = "_gdlink_springarm_warn_parent";
const char *SPRINGARM_WARN_SMOOTHING_META_KEY = "_gdlink_springarm_warn_smoothing";
const char *SPRINGARM_WARN_LEVEL_NODE_META_KEY = "_gdlink_springarm_warn_level_node";

enum class SpringArmSmoothMode {
    LOCATION,
    ROTATION,
    BOTH,
};

enum class SpringArmRotationFollowMode {
    ABSOLUTE,
    ADDITIVE,
};

String format_number(double value) {
    String text = String::num(value, 2);
    while (text.contains(".") && text.ends_with("0")) { text = text.substr(0, text.length() - 1); }
    if (text.ends_with(".")) { text += "0"; }
    return text;
}

SpringArmSmoothMode parse_smoothing_mode(const Dictionary &props) {
    String mode = props.get("smoothing_mode", String("Location")).operator String();
    if (mode == "Rotation") { return SpringArmSmoothMode::ROTATION; }
    if (mode == "Both" || mode == "Location + Rotation") { return SpringArmSmoothMode::BOTH; }
    return SpringArmSmoothMode::LOCATION;
}

String smoothing_mode_to_string(SpringArmSmoothMode mode) {
    switch (mode) {
        case SpringArmSmoothMode::ROTATION: return "Rotation";
        case SpringArmSmoothMode::BOTH: return "Both";
        case SpringArmSmoothMode::LOCATION:
        default: return "Location";
    }
}

SpringArmRotationFollowMode parse_rotation_follow_mode(const Dictionary &props) {
    String mode = props.get("rotation_follow_mode", String("Absolute")).operator String();
    if (mode == "Additive") { return SpringArmRotationFollowMode::ADDITIVE; }
    return SpringArmRotationFollowMode::ABSOLUTE;
}

String rotation_follow_mode_to_string(SpringArmRotationFollowMode mode) {
    switch (mode) {
        case SpringArmRotationFollowMode::ADDITIVE: return "Additive";
        case SpringArmRotationFollowMode::ABSOLUTE:
        default: return "Absolute";
    }
}

void verbose_warn_once(Node *target, Node *runtime_node, const String &label, const char *meta_key,
        const String &message, bool verbose) {
    if (!verbose || !target) { return; }
    if (target->has_meta(meta_key)) { return; }
    target->set_meta(meta_key, true);
    LogicBrick::verbose_log(runtime_node, label, message);
}

Dictionary get_local_constraints(Node *target, const String &name) {
    Dictionary empty;
    if (!target || !target->has_meta("local_var_constraints")) { return empty; }
    Variant meta = target->get_meta("local_var_constraints", Dictionary());
    if (meta.get_type() != Variant::DICTIONARY) { return empty; }
    Dictionary constraints = meta.operator Dictionary();
    if (!constraints.has(name)) { return empty; }
    Variant entry = constraints[name];
    if (entry.get_type() != Variant::DICTIONARY) { return empty; }
    return entry.operator Dictionary();
}

Dictionary get_global_constraints(Node *runtime_node, const String &name) {
    if (!runtime_node) { return Dictionary(); }
    Node *globals = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
    if (!globals || !globals->has_method("get_constraints")) { return Dictionary(); }
    Variant constraints = globals->call("get_constraints", name);
    if (constraints.get_type() != Variant::DICTIONARY) { return Dictionary(); }
    return constraints.operator Dictionary();
}

double clamp_with_constraints(double value, const Dictionary &constraints) {
    double result = value;
    if (constraints.has("min")) { result = MAX(result, (double)constraints.get("min", result)); }
    if (constraints.has("max")) { result = MIN(result, (double)constraints.get("max", result)); }
    return result;
}

double resolve_target_length(Node *runtime_node, SpringArm3D *target, const Dictionary &props) {
    double target_length = MAX(0.0, (double)props.get("spring_length", 2.0));
    if (!target) { return target_length; }

    if (!props.get("spring_length_var_mode", false).operator bool()) { return target_length; }

    String var_name = props.get("spring_length_var_name", String()).operator String();
    if (var_name.is_empty()) { return target_length; }

    bool is_global = props.get("spring_length_var_scope", false).operator bool();
    Dictionary constraints =
            is_global ? get_global_constraints(runtime_node, var_name) : get_local_constraints(target, var_name);
    target_length = clamp_with_constraints(target_length, constraints);
    return MAX(0.0, target_length);
}

void clear_runtime_state(SpringArm3D *target) {
    if (!target) { return; }
    if (target->has_meta(SPRINGARM_OWNER_META_KEY)) { target->remove_meta(SPRINGARM_OWNER_META_KEY); }
    if (target->has_meta(SPRINGARM_LAST_TRIGGER_META_KEY)) { target->remove_meta(SPRINGARM_LAST_TRIGGER_META_KEY); }
    if (target->has_meta(SPRINGARM_ORIGINAL_TOP_LEVEL_META_KEY)) {
        target->remove_meta(SPRINGARM_ORIGINAL_TOP_LEVEL_META_KEY);
    }
    if (target->has_meta(SPRINGARM_LOCAL_TRANSFORM_META_KEY)) {
        target->remove_meta(SPRINGARM_LOCAL_TRANSFORM_META_KEY);
    }
    if (target->has_meta(SPRINGARM_AUTO_TOP_LEVEL_META_KEY)) { target->remove_meta(SPRINGARM_AUTO_TOP_LEVEL_META_KEY); }
    if (target->has_meta(SPRINGARM_ADDITIVE_ROTATION_META_KEY)) {
        target->remove_meta(SPRINGARM_ADDITIVE_ROTATION_META_KEY);
    }
    if (target->has_meta(SPRINGARM_LAST_APPLIED_ROTATION_META_KEY)) {
        target->remove_meta(SPRINGARM_LAST_APPLIED_ROTATION_META_KEY);
    }
}

void restore_top_level(SpringArm3D *target) {
    if (!target) { return; }
    bool should_restore = target->has_meta(SPRINGARM_AUTO_TOP_LEVEL_META_KEY) &&
            target->get_meta(SPRINGARM_AUTO_TOP_LEVEL_META_KEY, false).operator bool();
    if (should_restore) {
        bool original_top_level = target->get_meta(SPRINGARM_ORIGINAL_TOP_LEVEL_META_KEY, false).operator bool();
        target->set_as_top_level(original_top_level);
    }
    clear_runtime_state(target);
}

void maybe_log_verbose(SpringArm3D *target, Node *runtime_node, const String &label, double target_length,
        double hit_length, bool compressed, bool smoothing, bool top_level, SpringArmSmoothMode smoothing_mode,
        SpringArmRotationFollowMode rotation_follow_mode, bool verbose) {
    if (!verbose || !target) { return; }

    int64_t now = Engine::get_singleton()->get_physics_frames();
    int64_t last_log = target->has_meta(SPRINGARM_LAST_VERBOSE_FRAME_META_KEY)
            ? (int64_t)target->get_meta(SPRINGARM_LAST_VERBOSE_FRAME_META_KEY, (int64_t)-999)
            : (int64_t)-999;
    double last_target = target->has_meta(SPRINGARM_LAST_VERBOSE_TARGET_META_KEY)
            ? (double)target->get_meta(SPRINGARM_LAST_VERBOSE_TARGET_META_KEY, target_length)
            : target_length;
    double last_hit = target->has_meta(SPRINGARM_LAST_VERBOSE_HIT_META_KEY)
            ? (double)target->get_meta(SPRINGARM_LAST_VERBOSE_HIT_META_KEY, hit_length)
            : hit_length;
    bool last_compressed = target->has_meta(SPRINGARM_LAST_VERBOSE_COMPRESSED_META_KEY)
            ? target->get_meta(SPRINGARM_LAST_VERBOSE_COMPRESSED_META_KEY, compressed).operator bool()
            : compressed;
    String mode_name = smoothing_mode_to_string(smoothing_mode);
    String rotation_follow_name = rotation_follow_mode_to_string(rotation_follow_mode);
    String last_mode = target->has_meta(SPRINGARM_LAST_VERBOSE_MODE_META_KEY)
            ? target->get_meta(SPRINGARM_LAST_VERBOSE_MODE_META_KEY, mode_name).operator String()
            : mode_name;
    String last_rotation_follow = target->has_meta(SPRINGARM_LAST_VERBOSE_ROTATION_FOLLOW_META_KEY)
            ? target->get_meta(SPRINGARM_LAST_VERBOSE_ROTATION_FOLLOW_META_KEY, rotation_follow_name).operator String()
            : rotation_follow_name;

    bool changed = Math::abs(target_length - last_target) > 0.01 || Math::abs(hit_length - last_hit) > 0.01 ||
            compressed != last_compressed || mode_name != last_mode || rotation_follow_name != last_rotation_follow;
    if (!changed && now - last_log < 60) { return; }

    String message = vformat(
            "[SpringArm3D] %s | target=%s hit=%s compressed=%s smoothing=%s top_level=%s smooth_mode=%s rotation_follow=%s",
            label, format_number(target_length), format_number(hit_length), compressed ? "true" : "false",
            smoothing ? "true" : "false", top_level ? "true" : "false", mode_name, rotation_follow_name);
    LogicBrick::verbose_log(runtime_node, label, message);

    target->set_meta(SPRINGARM_LAST_VERBOSE_FRAME_META_KEY, now);
    target->set_meta(SPRINGARM_LAST_VERBOSE_TARGET_META_KEY, target_length);
    target->set_meta(SPRINGARM_LAST_VERBOSE_HIT_META_KEY, hit_length);
    target->set_meta(SPRINGARM_LAST_VERBOSE_COMPRESSED_META_KEY, compressed);
    target->set_meta(SPRINGARM_LAST_VERBOSE_MODE_META_KEY, mode_name);
    target->set_meta(SPRINGARM_LAST_VERBOSE_ROTATION_FOLLOW_META_KEY, rotation_follow_name);
}

// Keep Level: the follow pose is rebuilt from a level copy of the pivot node, so the arm and camera stay upright while
// the character's own up turns onto a wall, a ceiling or a web. The level copy is the pivot turned by the smallest
// rotation that brings its up back to world up: its heading is kept, whichever local axis the model treats as its
// front. Upside down (up within 0.8 deg of world down) it is rolled back round its own Z axis, which keeps the heading
// too. Everything between the pivot and the arm (a pitch node, the mouse tilt) is kept.
Transform3D level_follow_transform(Node3D *pivot, const Transform3D &desired) {
    const Vector3 up(0, 1, 0);
    Transform3D pg = pivot->get_global_transform();
    Basis pb = pg.basis.orthonormalized();
    Vector3 pu = pb.get_column(1);
    double d = pu.dot(up);
    Basis swing;
    if (d < -0.9999) {
        swing = Basis(pb.get_column(2).normalized(), Math::PI);
    } else {
        Vector3 axis = pu.cross(up);
        double s = axis.length();
        if (s > 1e-6) { swing = Basis(axis / s, Math::atan2(s, d)); }
    }
    Basis level = (swing * pb).orthonormalized();
    // desired relative to the pivot, re-expressed in the level pivot frame
    Transform3D rel = Transform3D(pb, pg.origin).affine_inverse() * desired;
    return Transform3D(level, pg.origin) * rel;
}

// On Ground "Tilt Up": the arm placed so its full-length end (the camera) rests above the ground at its full distance
// from the pivot, behind it the way the orbit faces. The camera looks at the pivot, tilted up by as much as the orbit
// is pitched below the ground - up to Tilt Up Limit above the horizon (12 deg by default keeps the character in the
// picture). Only an upward facing surface (ground, a branch top) between the arm and its end counts. Tilt Up Limit is
// how far above the horizon the view may look; 12 deg is the default. The camera keeps the arm's own roll, so a camera
// standing on a wall with its character stays on the wall.
Transform3D ground_tilt(
        SpringArm3D *target, const Transform3D &arm, double length, double margin, uint32_t mask, double max_tilt) {
    Ref<World3D> world = target->get_world_3d();
    if (world.is_null() || !world->get_direct_space_state() || length <= 0.0) { return arm; }
    PhysicsDirectSpaceState3D *space = world->get_direct_space_state();
    TypedArray<RID> exclude;
    Vector3 dir = arm.basis.get_column(2).normalized();
    Vector3 end = arm.origin + dir * length;
    Dictionary hit = space->intersect_ray(PhysicsRayQueryParameters3D::create(arm.origin, end, mask, exclude));
    if (hit.is_empty() || ((Vector3)hit["normal"]).y < 0.6) {
        return arm;   // clear, or a wall: the arm's own collision handles it
    }
    // Room above the ground for the arm's own collision shape (else, moved, it still touched the ground and pulled in).
    double shape_r = 0.0;
    Ref<SphereShape3D> sphere = target->get_shape();
    if (sphere.is_valid()) shape_r = sphere->get_radius();
    double room = MAX(margin, 0.01) + MAX(shape_r, 0.05) + 0.04;
    Dictionary below = space->intersect_ray(PhysicsRayQueryParameters3D::create(
            Vector3(end.x, arm.origin.y + 0.5, end.z), Vector3(end.x, end.y - 1.0, end.z), mask, exclude));
    double ground_y = below.is_empty() ? ((Vector3)hit["position"]).y : ((Vector3)below["position"]).y;
    double cam_y = ground_y + room;
    if (end.y >= cam_y) { return arm; }
    double dy = arm.origin.y - cam_y;
    Vector3 h(dir.x, 0.0, dir.z);
    if (h.length() < 1e-3 || Math::abs(dy) >= length) {
        Transform3D lifted = arm;
        lifted.origin.y += CLAMP(cam_y - end.y, 0.0, length);  // looking straight down: just lift it
        return lifted;
    }
    Vector3 cam = arm.origin + h.normalized() * Math::sqrt(length * length - dy * dy);
    cam.y = cam_y;
    Vector3 to_pivot = (arm.origin - cam).normalized();
    Vector3 wanted = -dir;  // where the orbit's pitch would have it look
    double extra = to_pivot.angle_to(wanted);
    // the limit is how far the view looks above the horizon, so the tilt adds only what is left after looking at the
    // pivot (the camera rests below it, so that already looks a little up)
    double pivot_elev = Math::asin(CLAMP(to_pivot.y, -1.0, 1.0));
    double tilt = MIN(extra, MAX(max_tilt - pivot_elev, 0.0));
    Vector3 axis = to_pivot.cross(wanted);
    Vector3 look = (axis.length() > 1e-5 && tilt > 1e-4) ? to_pivot.rotated(axis.normalized(), tilt) : to_pivot;
    Vector3 roll_up = arm.basis.get_column(1).normalized();
    if (Math::abs(roll_up.dot(look.normalized())) > 0.999) roll_up = Vector3(0, 1, 0);
    Basis b = Basis::looking_at(look, roll_up).scaled(arm.basis.get_scale());
    return Transform3D(b, cam + look * length);
}

void apply_springarm(SpringArm3D *target, Node *runtime_node, const Dictionary &props, const String &label) {
    if (!target) { return; }

    const bool verbose = props.get("verbose", false).operator bool();
    const bool enable_smoothing = props.get("enable_smoothing", false).operator bool();
    const bool keep_level = props.get("keep_level", false).operator bool();
    const bool follow_active = enable_smoothing || keep_level;
    // Keep Level needs the detached (top level) arm: it must not inherit the character's tilt.
    const bool auto_top_level = keep_level || props.get("auto_top_level", true).operator bool();
    const SpringArmSmoothMode smoothing_mode = parse_smoothing_mode(props);
    const SpringArmRotationFollowMode rotation_follow_mode = parse_rotation_follow_mode(props);
    const double smoothing_speed = MAX(0.0, (double)props.get("smoothing_speed", 5.0));
    const double margin = MAX(0.0, (double)props.get("margin", 0.01));
    const uint32_t collision_mask = (uint32_t)MAX((int64_t)0, (int64_t)props.get("collision_mask", (int64_t)1));
    const double target_length = resolve_target_length(runtime_node, target, props);

    target->set_length((float)target_length);
    target->set_margin((float)margin);
    target->set_collision_mask(collision_mask);

    const int64_t cur_frame = Engine::get_singleton()->get_physics_frames();
    const bool owner_changed = String(target->get_meta(SPRINGARM_OWNER_META_KEY, "")) != label;
    target->set_meta(SPRINGARM_OWNER_META_KEY, label);
    target->set_meta(SPRINGARM_LAST_TRIGGER_META_KEY, cur_frame);

    Node3D *parent3d = Object::cast_to<Node3D>(target->get_parent());
    bool top_level_active = target->is_set_as_top_level();

    if (follow_active) {
        if (!parent3d) {
            verbose_warn_once(target, runtime_node, label, SPRINGARM_WARN_PARENT_META_KEY,
                    vformat("[SpringArm3D] %s | smoothing skipped: parent is not Node3D", label), verbose);
        } else {
            if (!target->has_meta(SPRINGARM_LOCAL_TRANSFORM_META_KEY) || owner_changed) {
                Transform3D local_follow =
                        parent3d->get_global_transform().affine_inverse() * target->get_global_transform();
                target->set_meta(SPRINGARM_LOCAL_TRANSFORM_META_KEY, local_follow);
                target->remove_meta(SPRINGARM_ADDITIVE_ROTATION_META_KEY);
                target->remove_meta(SPRINGARM_LAST_APPLIED_ROTATION_META_KEY);
            }

            if (auto_top_level && !target->has_meta(SPRINGARM_ORIGINAL_TOP_LEVEL_META_KEY)) {
                target->set_meta(SPRINGARM_ORIGINAL_TOP_LEVEL_META_KEY, target->is_set_as_top_level());
                target->set_meta(SPRINGARM_AUTO_TOP_LEVEL_META_KEY, true);
                target->set_as_top_level(true);
                top_level_active = true;
            } else if (!auto_top_level && !target->is_set_as_top_level()) {
                verbose_warn_once(target, runtime_node, label, SPRINGARM_WARN_SMOOTHING_META_KEY,
                        vformat("[SpringArm3D] %s | smoothing inactive: Top Level required or enable Auto Top-Level",
                                label),
                        verbose);
            }

            if (target->is_set_as_top_level() && target->has_meta(SPRINGARM_LOCAL_TRANSFORM_META_KEY)) {
                Transform3D local_follow =
                        target->get_meta(SPRINGARM_LOCAL_TRANSFORM_META_KEY, Transform3D()).operator Transform3D();
                Transform3D desired_transform = parent3d->get_global_transform() * local_follow;
                if (keep_level) {
                    String level_path = props.get("level_node", String("")).operator String();
                    Node3D *pivot = level_path.is_empty()
                            ? parent3d
                            : Object::cast_to<Node3D>(target->get_node_or_null(NodePath(level_path)));
                    if (pivot) {
                        desired_transform = level_follow_transform(pivot, desired_transform);
                    } else {
                        verbose_warn_once(target, runtime_node, label, SPRINGARM_WARN_LEVEL_NODE_META_KEY,
                                vformat("[SpringArm3D] %s | Keep Level: Level Pivot '%s' is not a Node3D", label,
                                        level_path),
                                verbose);
                    }
                }
                Transform3D current_transform = target->get_global_transform();
                double delta = LogicBrick::logic_tick_delta(runtime_node);  // smoothing over one logic tick
                double weight = smoothing_speed <= 0.0 ? 1.0 : CLAMP(smoothing_speed * delta, 0.0, 1.0);

                bool smooth_location = enable_smoothing &&
                        (smoothing_mode == SpringArmSmoothMode::LOCATION ||
                                smoothing_mode == SpringArmSmoothMode::BOTH);
                bool smooth_rotation = enable_smoothing &&
                        (smoothing_mode == SpringArmSmoothMode::ROTATION ||
                                smoothing_mode == SpringArmSmoothMode::BOTH);

                Vector3 next_position = smooth_location
                        ? current_transform.origin.lerp(desired_transform.origin, weight)
                        : desired_transform.origin;

                Basis current_basis = current_transform.basis.orthonormalized();
                Basis desired_basis = desired_transform.basis.orthonormalized();
                Vector3 current_scale = current_transform.basis.get_scale();
                Vector3 desired_scale = desired_transform.basis.get_scale();
                Quaternion desired_rotation(desired_basis);

                if (smooth_rotation && rotation_follow_mode == SpringArmRotationFollowMode::ADDITIVE) {
                    Quaternion current_rotation(current_basis);
                    Quaternion additive_rotation;

                    if (!target->has_meta(SPRINGARM_ADDITIVE_ROTATION_META_KEY)) {
                        additive_rotation = desired_rotation.inverse() * current_rotation;
                    } else {
                        additive_rotation = target->get_meta(SPRINGARM_ADDITIVE_ROTATION_META_KEY, Quaternion())
                                                    .operator Quaternion();
                        Quaternion last_applied_rotation = target->has_meta(SPRINGARM_LAST_APPLIED_ROTATION_META_KEY)
                                ? target->get_meta(SPRINGARM_LAST_APPLIED_ROTATION_META_KEY, current_rotation)
                                          .operator Quaternion()
                                : current_rotation;
                        Quaternion external_delta = last_applied_rotation.inverse() * current_rotation;
                        additive_rotation = additive_rotation * external_delta;
                    }

                    additive_rotation.normalize();
                    desired_rotation = desired_rotation * additive_rotation;
                    desired_rotation.normalize();
                    target->set_meta(SPRINGARM_ADDITIVE_ROTATION_META_KEY, additive_rotation);
                }

                Quaternion next_rotation =
                        smooth_rotation ? Quaternion(current_basis).slerp(desired_rotation, weight) : desired_rotation;
                Vector3 next_scale = smooth_rotation ? current_scale.lerp(desired_scale, weight) : desired_scale;

                Transform3D next_transform = current_transform;
                next_transform.origin = next_position;
                next_transform.basis = Basis(next_rotation).scaled(next_scale);
                // On Ground: Tilt Up (the camera stays at its distance and tilts up instead of sliding in): when
                // the arm's full-length end would be under the ground, the camera rests on the ground at its full
                // distance from the pivot and the arm keeps its direction, so pitching further down tilts the view up.
                // Walls (and anything not facing up) still shorten the arm.
                if (props.get("on_ground", String("Shorten")).operator String() == "Tilt Up") {
                    double max_tilt = Math::deg_to_rad(CLAMP((double)props.get("tilt_up_limit", 12.0), 0.0, 89.0));
                    next_transform =
                            ground_tilt(target, next_transform, target_length, margin, collision_mask, max_tilt);
                }
                target->set_global_transform(next_transform);
                target->set_meta(
                        SPRINGARM_LAST_APPLIED_ROTATION_META_KEY, Quaternion(next_transform.basis.orthonormalized()));
                top_level_active = true;
            }
        }
    } else {
        restore_top_level(target);
        top_level_active = target->is_set_as_top_level();
    }

    double hit_length = target->get_hit_length();
    bool compressed = hit_length + 0.01 < target_length;
    maybe_log_verbose(target, runtime_node, label, target_length, hit_length, compressed, follow_active,
            top_level_active, smoothing_mode, rotation_follow_mode, verbose);
}

}  // namespace

void SpringArm3DExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &SpringArm3DExecutor::execute);
}

SpringArm3DExecutor::SpringArm3DExecutor() { set_brick_type(TYPE_EXECUTOR); }

void SpringArm3DExecutor::execute(Node *runtime_node) {
    if (!runtime_node) { return; }

    Node *target_node = runtime_node->get_parent();
    if (!target_node) { return; }

    const bool verbose = get_properties().get("verbose", false).operator bool();
    SpringArm3D *target = Object::cast_to<SpringArm3D>(target_node);
    const String label = String(get_name());
    if (!target) {
        verbose_warn_once(target_node, runtime_node, label, SPRINGARM_WARN_NOT_SPRING_META_KEY,
                vformat("[SpringArm3D] %s | parent is not SpringArm3D", label), verbose);
        return;
    }

    apply_springarm(target, runtime_node, get_properties(), label);
}

void SpringArm3DExecutor::_on_tick() {
    Node *manager = get_parent();
    if (!manager) { return; }

    Node *runtime_node = manager->get_parent();
    if (!runtime_node) { return; }

    SpringArm3D *target = Object::cast_to<SpringArm3D>(runtime_node->get_parent());
    if (!target) { return; }

    String owner = target->get_meta(SPRINGARM_OWNER_META_KEY, "").operator String();
    if (owner != String(get_name())) { return; }

    int64_t cur_frame = Engine::get_singleton()->get_physics_frames();
    int64_t last_trigger = target->get_meta(SPRINGARM_LAST_TRIGGER_META_KEY, (int64_t)-999).operator int64_t();
    if (cur_frame > last_trigger) { restore_top_level(target); }
}

void SpringArm3DExecutor::_notification(int p_what) {
    LogicBrick::_notification(p_what);
    if (p_what != NOTIFICATION_EXIT_TREE) { return; }

    Node *manager = get_parent();
    if (!manager) { return; }

    Node *runtime_node = manager->get_parent();
    if (!runtime_node) { return; }

    SpringArm3D *target = Object::cast_to<SpringArm3D>(runtime_node->get_parent());
    if (!target) { return; }

    String owner = target->get_meta(SPRINGARM_OWNER_META_KEY, "").operator String();
    if (owner == String(get_name())) { restore_top_level(target); }
}

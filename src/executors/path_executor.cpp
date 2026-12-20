/**
 * PathExecutor
 *
 * Follows Path3D/Path2D nodes with continuous or snap-to-points movement.
 * Loop modes: Loop, Once, Ping-Pong, Manual
 * Features: auto-orientation, tilt/banking, platform velocity,
 *           trigger actions (Start/Stop/Toggle Direction), easing functions.
 *
 * State stored as metadata on target node:
 *   gdlink_path_progress, gdlink_path_dir, gdlink_path_running,
 *   gdlink_path_snap_progress, gdlink_path_snap_start_pos, gdlink_path_current_target
 */

#include "path_executor.h"
#include "../core/brick_schema.h"
#include "../core/node_lookup.h"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/path3d.hpp>
#include <godot_cpp/classes/path2d.hpp>
#include <godot_cpp/classes/curve3d.hpp>
#include <godot_cpp/classes/curve2d.hpp>
#include <godot_cpp/classes/static_body3d.hpp>
#include <godot_cpp/classes/animatable_body3d.hpp>
#include <godot_cpp/classes/static_body2d.hpp>
#include <godot_cpp/classes/animatable_body2d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

using namespace godot;

GDLINK_BRICK_SCHEMA(PathExecutor) {
    s.id("path")
            .name("Path")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Movement")
            .menu_slot(104)
            .menu_separator()
            .icon("Curve3D");
    s.dimension("Shared")
            .host_labelled()
            .menu_icons("Curve2D", "Curve3D")
            .menu_tooltip(
                    "Moves an object along a Path2D or Path3D. Choose how it loops, aligns to the path, or moves to a point.");
    s.prop_string("path_node", "")
            .label("Path Node")
            .tooltip(
                    "Shared 2D/3D path node. Use Path2D or PathFollow2D on 2D hosts, Path3D or PathFollow3D on 3D hosts.");
    s.prop_option("trigger_action", "Always Run", { "Always Run", "Start", "Stop", "Toggle Direction" })
            .label("Action")
            .tooltip(
                    "Always Run: follow the path (this brick does the moving). Stop: pause this object's Always Run path. Start: resume it. Toggle Direction: reverse it");
    s.prop_option("position_mode", "Continuous", { "Continuous", "Absolute" })
            .label("Position")
            .tooltip("Continuous: Move based on speed. Absolute: Set position directly via progress")
            .visible_if("trigger_action", "Always Run");
    s.prop_float("progress", 0.0)
            .label("Progress")
            .tooltip("Normalized position on curve (0.0 = start, 1.0 = end)")
            .min(0.0)
            .max(1.0)
            .visible_if("position_mode", "Absolute")
            .visible_if("trigger_action", "Always Run");
    s.prop_float("movement_speed", 5.0)
            .label("Speed")
            .tooltip("Movement speed (units/sec)")
            .min(-1000.0)
            .max(1000.0)
            .visible_if("trigger_action", "Always Run")
            .pack_group("movement");
    s.prop_option("loop_mode", "Loop", { "Once", "Loop", "Ping-Pong", "Manual" })
            .label("Loop")
            .tooltip("Behavior when reaching the end of the path. Manual: No auto-reverse, use Toggle Direction action")
            .visible_if("trigger_action", "Always Run")
            .pack_group("movement");
    s.prop_option("follow_mode", "Smooth", { "Smooth", "Snap to Points" })
            .label("Follow")
            .tooltip("Follow the smooth curve or snap directly to control points")
            .visible_if("trigger_action", "Always Run");
    s.prop_int("target_point", 0)
            .label("Target Pt")
            .tooltip("Target curve point index (0-based)")
            .min(0)
            .max(999)
            .visible_if("follow_mode", "Snap to Points")
            .visible_if("trigger_action", "Always Run");
    s.prop_option("snap_ease", "Linear", { "Linear", "Ease In", "Ease Out", "Ease In-Out" })
            .label("Ease")
            .tooltip("Easing curve for point-to-point movement")
            .visible_if("follow_mode", "Snap to Points")
            .visible_if("trigger_action", "Always Run");
    s.prop_bool("auto_orient", false)
            .label("Auto Orient")
            .tooltip("Rotate to face path direction")
            .visible_if("trigger_action", "Always Run")
            .pack_group("orient");
    s.prop_option("orient_axis", "+Z (Forward)",
             { "+X (Right)", "-X (Left)", "+Y (Up)", "-Y (Down)", "+Z (Forward)", "-Z (Back)" })
            .label("Axis")
            .tooltip("Forward axis to align to path")
            .visible_if("auto_orient", true)
            .visible_if("trigger_action", "Always Run")
            .pack_group("orient")
            .hint("option_aliases", gdl_dict({ { "-Y (Up)", "-Y (Down)" }, { "+Y (Down)", "+Y (Up)" } }));
    s.prop_option("orient_space", "Local", { "Local", "Global" })
            .label("Space")
            .tooltip("Orientation coordinate space")
            .visible_if("auto_orient", true)
            .visible_if("trigger_action", "Always Run")
            .pack_group("orient");
    s.prop_float("orient_speed", 10.0)
            .label("Orient Spd")
            .tooltip("Rotation interpolation speed (0 = instant)")
            .min(0.0)
            .max(100.0)
            .visible_if("auto_orient", true)
            .visible_if("trigger_action", "Always Run");
    s.prop_float("tilt", 0.0)
            .label("Tilt")
            .tooltip("Banking/rolling rotation around path tangent (degrees)")
            .min(-180.0)
            .max(180.0)
            .visible_if("trigger_action", "Always Run");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log path progress, mode, and position each tick (throttled)")
            .hidden();
}

void PathExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &PathExecutor::execute);
}

PathExecutor::PathExecutor() { set_brick_type(TYPE_EXECUTOR); }

// --- Easing functions ---
static double ease_linear(double t) { return t; }
static double ease_in(double t) { return t * t; }
static double ease_out(double t) { return 1.0 - (1.0 - t) * (1.0 - t); }
static double ease_in_out(double t) {
    if (t < 0.5) return 2.0 * t * t;
    return 1.0 - Math::pow(-2.0 * t + 2.0, 2.0) / 2.0;
}

static double apply_ease(double t, gdlink::PathConfig::Ease ease_type) {
    switch (ease_type) {
        case gdlink::PathConfig::EASE_IN: return ease_in(t);
        case gdlink::PathConfig::EASE_OUT: return ease_out(t);
        case gdlink::PathConfig::EASE_IN_OUT: return ease_in_out(t);
        default: return ease_linear(t);
    }
}

// --- Platform velocity helper ---
// Keeps progress on a path of length p_length (> 0): Loop wraps, Ping-Pong turns around, anything else clamps.
static void wrap_progress(gdlink::PathConfig::Loop p_loop_mode, double p_length, double &r_progress, double &r_dir) {
    if (p_loop_mode == gdlink::PathConfig::LOOP) {
        r_progress = Math::fposmod(r_progress, p_length);
        return;
    }
    if (r_progress > p_length) {
        r_progress = p_length;
        if (p_loop_mode == gdlink::PathConfig::PING_PONG) r_dir = -1.0;
    } else if (r_progress < 0.0) {
        r_progress = 0.0;
        if (p_loop_mode == gdlink::PathConfig::PING_PONG) r_dir = 1.0;
    }
}

static const char *PATH_PREV_POS_META = "gdlink_path_prev_pos";
// The bank (Tilt) applied last tick: taken off before the host is turned again, so the bank is a fixed angle on top of
// the host's own orientation instead of adding up every tick.
static const char *PATH_TILT_META = "gdlink_path_tilt";
static const char *PATH_LINEAR_VEL_META = "gdlink_path_linear_velocity";

// --- 3D Orientation ---
static void apply_orientation_3d(Node3D *owner, Vector3 direction, Vector3 up_vec,
        gdlink::PathConfig::OrientAxis orient_axis, double orient_speed, bool orient_global, double delta) {
    if (direction.is_zero_approx()) return;

    Vector3 flat_dir = direction;
    Vector3 used_up = up_vec;

    if (orient_global) {
        flat_dir.y = 0;
        if (flat_dir.is_zero_approx()) return;
        flat_dir = flat_dir.normalized();
        used_up = Vector3(0, 1, 0);
    }

    // Build target basis looking along flat_dir
    Basis target_basis = Basis::looking_at(flat_dir, used_up);

    // Apply axis offset
    if (orient_axis == gdlink::PathConfig::AXIS_NEG_X) {
        target_basis = target_basis * Basis(Vector3(0, 1, 0), Math::PI / 2.0);
    } else if (orient_axis == gdlink::PathConfig::AXIS_POS_X) {
        target_basis = target_basis * Basis(Vector3(0, 1, 0), -Math::PI / 2.0);
    } else if (orient_axis == gdlink::PathConfig::AXIS_NEG_Y) {
        target_basis = target_basis * Basis(Vector3(1, 0, 0), Math::PI / 2.0);
    } else if (orient_axis == gdlink::PathConfig::AXIS_POS_Y) {
        target_basis = target_basis * Basis(Vector3(1, 0, 0), -Math::PI / 2.0);
    } else if (orient_axis == gdlink::PathConfig::AXIS_POS_Z || orient_axis == gdlink::PathConfig::AXIS_DEFAULT) {
        target_basis = target_basis * Basis(Vector3(0, 1, 0), Math::PI);
    }
    // -Z: no offset needed

    // Turn the host, keeping its size: the rotation is worked out without scale and the scale put back.
    Transform3D t = owner->get_global_transform();
    const Vector3 scale = t.basis.get_scale();
    Basis turned = target_basis;
    if (orient_speed > 0.0) {
        Quaternion current_q(t.basis.orthonormalized());
        Quaternion target_q(target_basis);
        double weight = Math::min(1.0, orient_speed * delta);
        turned = Basis(current_q.slerp(target_q, weight));
    }
    t.basis = turned.scaled_local(scale);
    owner->set_global_transform(t);
}

// --- 2D Orientation ---
static void apply_orientation_2d(Node2D *owner, Vector2 direction, gdlink::PathConfig::OrientAxis orient_axis,
        double orient_speed, double delta) {
    if (direction.is_zero_approx()) return;

    double target_angle = direction.angle();

    // Axis offset
    if (orient_axis == gdlink::PathConfig::AXIS_NEG_X) {
        target_angle += Math::PI;
    } else if (orient_axis == gdlink::PathConfig::AXIS_POS_Y) {
        target_angle -= Math::PI / 2.0;
    } else if (orient_axis == gdlink::PathConfig::AXIS_NEG_Y) {
        target_angle += Math::PI / 2.0;
    }
    // +X (and not saved): no offset

    if (orient_speed > 0.0) {
        owner->set_global_rotation(
                Math::lerp_angle((double)owner->get_global_rotation(), (double)target_angle, orient_speed * delta));
    } else {
        owner->set_global_rotation(target_angle);
    }
}

// --- One core for 2D and 3D ---
// The traits name a dimension's types and do what really differs: sampling the curve and turning the host along it.

struct Path3DTraits {
    using Vec = Vector3;
    using Owner = Node3D;
    using PathNode = Path3D;
    using Curve = Curve3D;
    using StaticBody = StaticBody3D;
    using AnimatableBody = AnimatableBody3D;
    static constexpr const char *LOG_TAG = "Path3D";

    static String format_position(const Vec &p) { return vformat("(%.1f,%.1f,%.1f)", p.x, p.y, p.z); }

    // Smooth follow: place the host at `progress` on the curve, then Auto Orient and Tilt. `heading` is -1 while the
    // host travels toward the start of the path.
    static void place(Owner *owner, PathNode *path_node, const Ref<Curve> &curve, double progress, double heading,
            double /*path_length*/, const gdlink::PathConfig &c, double delta) {
        Transform3D sample = curve->sample_baked_with_rotation(progress, true, true);
        const Transform3D path_xform = path_node->get_global_transform();
        owner->set_global_position(path_xform.xform(sample.origin));
        if (owner->has_meta(PATH_TILT_META)) {
            const Basis last_bank = owner->get_meta(PATH_TILT_META);
            Transform3D t = owner->get_global_transform();
            t.basis = last_bank.transposed() * t.basis;  // a pure rotation: its transpose undoes it
            owner->set_global_transform(t);
            owner->remove_meta(PATH_TILT_META);
        }

        // The sample is in the path's own space: its tangent (-Z) and up turn with the path node.
        Vector3 forward = path_xform.basis.xform(-sample.basis.get_column(2));
        if (heading < 0.0) forward = -forward;
        if (c.auto_orient) {
            if (!forward.is_zero_approx()) {
                Vector3 up = path_xform.basis.xform(sample.basis.get_column(1));
                apply_orientation_3d(owner, forward, up, c.orient_axis, c.orient_speed, c.orient_global, delta);
            }
        }

        // Tilt/banking: roll around the direction of travel
        if (Math::abs(c.tilt_deg) > 0.001 && !forward.is_zero_approx()) {
            const Basis bank(forward.normalized(), c.tilt_deg * (Math::PI / 180.0));
            Transform3D t = owner->get_global_transform();
            t.basis = bank * t.basis;
            owner->set_global_transform(t);
            owner->set_meta(PATH_TILT_META, bank);
        }
    }
};

struct Path2DTraits {
    using Vec = Vector2;
    using Owner = Node2D;
    using PathNode = Path2D;
    using Curve = Curve2D;
    using StaticBody = StaticBody2D;
    using AnimatableBody = AnimatableBody2D;
    static constexpr const char *LOG_TAG = "Path2D";

    static String format_position(const Vec &p) { return vformat("(%.1f,%.1f)", p.x, p.y); }

    static void place(Owner *owner, PathNode *path_node, const Ref<Curve> &curve, double progress, double heading,
            double path_length, const gdlink::PathConfig &c, double delta) {
        Vector2 local_pos = curve->sample_baked(progress);
        const Transform2D path_xform = path_node->get_global_transform();
        owner->set_global_position(path_xform.xform(local_pos));
        if (owner->has_meta(PATH_TILT_META)) {
            owner->set_global_rotation(owner->get_global_rotation() - (double)owner->get_meta(PATH_TILT_META));
            owner->remove_meta(PATH_TILT_META);
        }

        // Auto-orient: the tangent from here to 1 unit further on (from 1 unit back at the very end), in world space
        if (c.auto_orient) {
            Vector2 from = local_pos;
            Vector2 to = local_pos;
            if (progress + 1.0 <= path_length) {
                to = curve->sample_baked(progress + 1.0);
            } else {
                from = curve->sample_baked(Math::max(0.0, progress - 1.0));
            }
            Vector2 direction_2d = path_xform.basis_xform(to - from);
            if (heading < 0.0) direction_2d = -direction_2d;

            if (!direction_2d.is_zero_approx()) {
                apply_orientation_2d(owner, direction_2d, c.orient_axis, c.orient_speed, delta);
            }
        }

        // Tilt: a fixed turn on top
        if (Math::abs(c.tilt_deg) > 0.001) {
            const double bank = c.tilt_deg * (Math::PI / 180.0);
            owner->set_global_rotation(owner->get_global_rotation() + bank);
            owner->set_meta(PATH_TILT_META, bank);
        }
    }
};

// Path-driven platform velocity on one node: cleared when the path stops.
template <typename T> static void clear_platform_velocity_node(Node *node) {
    typename T::Owner *owner = Object::cast_to<typename T::Owner>(node);
    if (!owner) return;
    if (typename T::StaticBody *sb = Object::cast_to<typename T::StaticBody>(owner)) {
        sb->set_constant_linear_velocity(typename T::Vec());
    } else if (typename T::AnimatableBody *ab = Object::cast_to<typename T::AnimatableBody>(owner)) {
        ab->set_constant_linear_velocity(typename T::Vec());
    }
    if (owner->has_meta(PATH_PREV_POS_META)) { owner->remove_meta(PATH_PREV_POS_META); }
    if (owner->has_meta(PATH_LINEAR_VEL_META)) { owner->remove_meta(PATH_LINEAR_VEL_META); }
}

static void clear_platform_velocity_recursive(Node *node) {
    clear_platform_velocity_node<Path3DTraits>(node);
    clear_platform_velocity_node<Path2DTraits>(node);

    int count = node->get_child_count();
    for (int i = 0; i < count; i++) { clear_platform_velocity_recursive(node->get_child(i)); }
}

static void zero_platform_velocity(Node *target) { clear_platform_velocity_recursive(target); }

// Accept THIS frame's velocity directly instead of computing from
// stale metadata.  The caller computes velocity = (post_move_pos - pre_move_pos) / delta
// using positions captured BEFORE and AFTER movement in the same frame, eliminating
// the one-frame lag that caused jitter on CharacterBody riders.
template <typename T> static void apply_platform_velocity(Node *node, const typename T::Vec &velocity) {
    typename T::Owner *owner = Object::cast_to<typename T::Owner>(node);
    if (owner) {
        owner->set_meta(PATH_LINEAR_VEL_META, velocity);

        // The physics server tracks AnimatableBody position
        // deltas and reports them as collider velocity.  Setting CLV on top
        // DOUBLES the reported velocity (V_tracked + V_CLV = 2V).  Clear CLV
        // on AnimatableBody; only set it on pure StaticBody.
        if (typename T::AnimatableBody *ab = Object::cast_to<typename T::AnimatableBody>(owner)) {
            // Clear CLV — physics server's internal tracking is the sole source.
            if (ab->get_constant_linear_velocity().length_squared() > 0.0001) {
                ab->set_constant_linear_velocity(typename T::Vec());
            }
        } else if (typename T::StaticBody *sb = Object::cast_to<typename T::StaticBody>(owner)) {
            // StaticBody has no position tracking — needs explicit CLV.
            sb->set_constant_linear_velocity(velocity);
        }
    }

    int count = node->get_child_count();
    for (int i = 0; i < count; i++) { apply_platform_velocity<T>(node->get_child(i), velocity); }
}

// --- Disable sync_to_physics on AnimatableBody children ---
// With sync_to_physics disabled, the AnimatableBody's collision shape still
// follows the node's global transform automatically.  The physics server tracks
// the position delta internally and reports it as collider velocity — this is
// the sole velocity source for CharacterBody riders.  We do NOT set CLV
// (which would double the reported velocity).
template <typename T> static void disable_sync_to_physics(Node *node) {
    if (!node) return;
    if (typename T::AnimatableBody *body = Object::cast_to<typename T::AnimatableBody>(node)) {
        if (body->is_sync_to_physics_enabled()) { body->set_sync_to_physics(false); }
    }
    int count = node->get_child_count();
    for (int i = 0; i < count; i++) { disable_sync_to_physics<T>(node->get_child(i)); }
}

// --- Path execution (2D and 3D) ---
template <typename T>
static void execute_path(typename T::Owner *owner, typename T::PathNode *path_node, const gdlink::PathConfig &c,
        double delta, const String &label) {
    using Vec = typename T::Vec;
    Ref<typename T::Curve> curve = path_node->get_curve();
    if (curve.is_null()) return;
    double path_length = curve->get_baked_length();
    if (path_length <= 0.0) return;

    // Disable sync_to_physics on AnimatableBody children — the physics
    // server still tracks position deltas internally for velocity reporting
    disable_sync_to_physics<T>(owner);

    const double speed = c.speed;

    // Read persistent state
    double progress = owner->has_meta("gdlink_path_progress") ? (double)owner->get_meta("gdlink_path_progress") : 0.0;
    double dir = owner->has_meta("gdlink_path_dir") ? (double)owner->get_meta("gdlink_path_dir") : 1.0;
    Vec prev_pos = owner->get_global_position();

    if (c.snap_to_points) {
        int point_count = curve->get_point_count();
        if (point_count == 0) return;

        int target_point = c.target_point;
        if (target_point < 0) target_point = 0;
        if (target_point >= point_count) target_point = point_count - 1;

        // Get snap interpolation state
        double snap_progress = owner->has_meta("gdlink_path_snap_progress")
                ? (double)owner->get_meta("gdlink_path_snap_progress")
                : 0.0;
        int current_target = owner->has_meta("gdlink_path_current_target")
                ? (int)(double)owner->get_meta("gdlink_path_current_target")
                : -1;

        // Detect target change
        if (target_point != current_target) {
            snap_progress = 0.0;
            owner->set_meta("gdlink_path_snap_start_pos", owner->get_global_position());
            owner->set_meta("gdlink_path_current_target", target_point);
        }

        if (snap_progress < 1.0) {
            // Moving to a point has no direction: Speed's size sets how fast (a negative Speed used to move away).
            snap_progress += delta * (Math::abs(speed) / 5.0);
            if (snap_progress > 1.0) snap_progress = 1.0;
            double eased_t = apply_ease(snap_progress, c.snap_ease);

            Vec start_pos = owner->has_meta("gdlink_path_snap_start_pos")
                    ? owner->get_meta("gdlink_path_snap_start_pos").operator Vec()
                    : owner->get_global_position();

            // Get target point global position
            Vec point_local = curve->get_point_position(target_point);
            Vec target_global = path_node->get_global_transform().xform(point_local);

            Vec new_pos = start_pos.lerp(target_global, eased_t);
            owner->set_global_position(new_pos);
        }

        owner->set_meta("gdlink_path_snap_progress", snap_progress);
    } else {
        // Smooth/Continuous mode
        if (c.position_absolute) {
            progress = c.progress * path_length;
        } else {
            progress += speed * delta * dir;
        }

        wrap_progress(c.loop, path_length, progress, dir);
        const double heading = (!c.position_absolute && speed * dir < 0.0) ? -1.0 : 1.0;
        T::place(owner, path_node, curve, progress, heading, path_length, c, delta);

        // Save state
        owner->set_meta("gdlink_path_progress", progress);
        owner->set_meta("gdlink_path_dir", dir);
    }

    // Verbose logging (throttled — once per second via metadata timestamp)
    if (c.verbose) {
        double now = Engine::get_singleton()->get_physics_frames();
        double last_log = owner->has_meta("_gdlink_path_last_verbose")
                ? (double)owner->get_meta("_gdlink_path_last_verbose")
                : -999.0;
        if (now - last_log >= 60.0) {  // ~1 sec at 60 physics fps
            Vec pos = owner->get_global_position();
            double dir_val = owner->has_meta("gdlink_path_dir") ? (double)owner->get_meta("gdlink_path_dir") : 1.0;
            double prog =
                    owner->has_meta("gdlink_path_progress") ? (double)owner->get_meta("gdlink_path_progress") : 0.0;
            UtilityFunctions::print(vformat("[%s] %s | %s %s | spd=%.1f dir=%.0f prog=%.2f/%.2f pos=%s", T::LOG_TAG,
                    label, c.follow_name, c.loop_name, speed, dir_val, prog, path_length, T::format_position(pos)));
            owner->set_meta("_gdlink_path_last_verbose", now);
        }
    }

    // Platform velocity:
    // Compute velocity from THIS frame's actual displacement — no metadata lag.
    // prev_pos was captured at the top of this function BEFORE any movement.
    Vec new_pos = owner->get_global_position();
    Vec frame_velocity = (delta > 0.0) ? (new_pos - prev_pos) / delta : Vec();
    apply_platform_velocity<T>(owner, frame_velocity);
}

void PathExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *target = runtime_node->get_parent();
    if (!target) return;

    const gdlink::PathConfig &c = config_cache.get(this);
    const String &path_name = c.path_node;
    if (path_name.is_empty()) return;

    // Handle trigger actions
    if (c.trigger == gdlink::PathConfig::START) {
        target->set_meta("gdlink_path_running", true);
        return;
    } else if (c.trigger == gdlink::PathConfig::STOP) {
        target->set_meta("gdlink_path_running", false);
        zero_platform_velocity(target);
        return;
    } else if (c.trigger == gdlink::PathConfig::TOGGLE_DIRECTION) {
        double dir = target->has_meta("gdlink_path_dir") ? (double)target->get_meta("gdlink_path_dir") : 1.0;
        target->set_meta("gdlink_path_dir", -dir);
        return;
    }

    // Always Run follows the path until a Stop brick pauses it; a Start brick resumes it. A host that no Stop brick has
    // run on has no flag and follows the path, as it always has.
    if (target->has_meta("gdlink_path_running") && !target->get_meta("gdlink_path_running").operator bool()) { return; }

    // Find path node
    Node *path_node = NodeLookup::find_scene_first(path_name, target);
    if (!path_node) return;

    double delta = 0.0;
    Node *delta_source = runtime_node ? runtime_node : target;
    if (delta_source) { delta = delta_source->get_physics_process_delta_time(); }
    if (delta <= 0.0) {
        Engine *engine = Engine::get_singleton();
        if (engine) {
            double ticks = engine->get_physics_ticks_per_second();
            if (ticks > 0.0) {
                delta = 1.0 / ticks;
            } else {
                delta = 1.0 / 60.0;
            }
        } else {
            delta = 1.0 / 60.0;
        }
    }

    // Verbose logging support
    String label = c.verbose ? String(get_name()) : String();

    // Dispatch to 3D or 2D implementation
    Node3D *owner3d = Object::cast_to<Node3D>(target);
    Path3D *path3d = Object::cast_to<Path3D>(path_node);
    if (owner3d && path3d) {
        execute_path<Path3DTraits>(owner3d, path3d, c, delta, label);
        return;
    }

    Node2D *owner2d = Object::cast_to<Node2D>(target);
    Path2D *path2d = Object::cast_to<Path2D>(path_node);
    if (owner2d && path2d) { execute_path<Path2DTraits>(owner2d, path2d, c, delta, label); }
}

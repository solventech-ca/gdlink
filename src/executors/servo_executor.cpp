/**
 * ServoExecutor
 *
 * Steering behaviors for autonomous agent movement.
 * Behaviors: Seek, Flee, Pursue, Evade, Arrive, Wander
 *
 * Direct Steering works in 2D/3D. NavMesh 2D is an explicit 2D-only mode.
 */

#include "servo_executor.h"
#include "../core/brick_schema.h"
#include "../core/node_lookup.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/classes/character_body2d.hpp>
#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/navigation_agent2d.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/rigid_body2d.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(ServoExecutor) {
    s.id("servo").name("Servo").category(LogicBrick::TYPE_EXECUTOR).menu("Movement").menu_slot(108).icon("PinJoint3D");
    s.dimension("Shared")
            .host_labelled()
            .menu_icons("PinJoint3D", "PinJoint3D")
            .menu_tooltip(
                    "Steers a 2D or 3D object to seek, flee, arrive, or wander. Use NavMesh 2D mode to follow a 2D navigation path.");
    s.prop_option("behavior_type", "Seek", { "Seek", "Flee", "Pursue", "Evade", "Arrive", "Wander" })
            .label("Behavior")
            .tooltip("Direct Steering works in 2D and 3D; NavMesh 2D is for 2D only.");
    s.prop_option("movement_mode", "Direct Steering", { "Direct Steering", "NavMesh 2D" })
            .label("Move Mode")
            .tooltip("Direct Steering works in 2D and 3D. NavMesh 2D uses NavigationAgent2D on 2D hosts.");
    s.prop_string("target_object", "")
            .label("Target")
            .tooltip(
                    "Node name/path or variable containing a live node reference, path, or Vector2/Vector3 position to seek/flee/pursue/evade/arrive toward")
            .visible_if("behavior_type", gdl_array({ "Seek", "Flee", "Pursue", "Evade", "Arrive" }));
    s.prop_string("navigation_agent", "")
            .label("Nav Agent")
            .tooltip("[NavMesh 2D] Optional NavigationAgent2D node path/name. Leave empty to auto-find a child agent.")
            .visible_if("movement_mode", "NavMesh 2D");
    s.prop_float("path_desired_distance", 8.0)
            .label("Path Dist")
            .tooltip("[NavMesh 2D] Distance from the path point before advancing to the next point")
            .min(0.1)
            .max(200.0)
            .visible_if("movement_mode", "NavMesh 2D")
            .pack_group("navmesh");
    s.prop_float("target_desired_distance", 12.0)
            .label("Goal Dist")
            .tooltip("[NavMesh 2D] Distance from the goal before navigation is considered complete")
            .min(0.1)
            .max(200.0)
            .visible_if("movement_mode", "NavMesh 2D")
            .pack_group("navmesh");
    s.prop_float("max_speed", 5.0)
            .label("Max Spd")
            .tooltip("Maximum steering speed in world units per second. For a 2D pixel-based game, try 100 to 300.")
            .min(0.1)
            .max(500.0)
            .pack_group("max");
    s.prop_float("max_force", 2.0)
            .label("Max Frc")
            .tooltip("Max steering force clamp")
            .min(0.1)
            .max(500.0)
            .pack_group("max");
    s.prop_float("arrival_radius", 2.0)
            .label("Arr. Rad")
            .tooltip(
                    "In Arrive mode, stop when the target is within this distance. Units are pixels in 2D or world units in 3D.")
            .min(0.1)
            .max(500.0)
            .visible_if("behavior_type", "Arrive")
            .pack_group("arr");
    s.prop_float("slow_radius", 5.0)
            .label("Slow Rad")
            .tooltip(
                    "In Arrive mode, begin slowing down within this distance. Set it larger than Arrival Radius for a gradual stop.")
            .min(0.1)
            .max(500.0)
            .visible_if("behavior_type", "Arrive")
            .pack_group("arr");
    s.prop_float("wander_radius", 3.0)
            .label("Wnd Rad")
            .tooltip("[Wander] Radius of wander circle")
            .min(0.1)
            .max(200.0)
            .visible_if("behavior_type", "Wander")
            .pack_group("wnd1");
    s.prop_float("wander_distance", 5.0)
            .label("Wnd Dist")
            .tooltip("[Wander] Distance ahead to project wander circle")
            .min(0.1)
            .max(200.0)
            .visible_if("behavior_type", "Wander")
            .pack_group("wnd1");
    s.prop_float("wander_jitter", 1.0)
            .label("Wnd Jit")
            .tooltip("[Wander] Random angle displacement per tick")
            .min(0.0)
            .max(10.0)
            .visible_if("behavior_type", "Wander")
            .pack_group("wnd2");
    s.prop_float("prediction_time", 1.0)
            .label("Pred Time")
            .tooltip("[Pursue/Evade] Seconds ahead to predict target position")
            .min(0.1)
            .max(5.0)
            .visible_if("behavior_type", gdl_array({ "Pursue", "Evade" }))
            .pack_group("wnd2");
    s.prop_option("physics_mode", "Force", { "Force", "Velocity" })
            .label("Physics Mode")
            .tooltip("Force=apply_central_force (RigidBody only); Velocity=set velocity (RigidBody or CharacterBody)");
    s.prop_bool("rotate_to_movement", true)
            .label("Rotate")
            .tooltip(
                    "Rotate the 2D host to face its movement direction. Turn off for location-only movement that preserves the sprite/object orientation.");
    s.prop_option("forward_axis", "+X", { "+X", "-X", "+Y", "-Y" })
            .label("Forward")
            .tooltip("Which local axis points 'forward'. Default +X. Top-down games typically want -Y.")
            .visible_if("rotate_to_movement", true);
    s.prop_bool("face_movement_3d", false)
            .label("Face Move 3D")
            .tooltip(
                    "3D hosts: turn (yaw about the up axis) to face the movement direction. Pitch and roll from other bricks are kept. Off by default.");
    s.prop_option("forward_axis_3d", "-Z", { "-Z", "+Z", "+X", "-X" })
            .label("Forward 3D")
            .tooltip(
                    "3D: which local axis is the front. -Z = Godot forward, +Z = models that face +Z (same meaning as Track To).")
            .visible_if("face_movement_3d", true)
            .pack_group("servo_face3d");
    s.prop_float("turn_rate", 360.0)
            .label("Turn Rate")
            .tooltip("3D: maximum turn speed in degrees per second. 0 = turn instantly.")
            .min(0.0)
            .max(3600.0)
            .step(1.0)
            .visible_if("face_movement_3d", true)
            .pack_group("servo_face3d");
    s.prop_bool("expose_facing", false)
            .label("Expose Facing")
            .tooltip(
                    "Write 4-way and 8-way cardinal direction (N/NE/E/SE/S/SW/W/NW) plus facing_vector to a variable namespace, for sprite animation swap. In 3D the compass uses world X/Z (-Z = N) and facing_vector is the flat Vector3 heading.");
    s.prop_string("facing_prefix", "servo")
            .label("Facing Prefix")
            .tooltip(
                    "Variable namespace for exposed facing. Writes {prefix}_direction_4way, {prefix}_direction_8way, {prefix}_facing_vector.")
            .visible_if("expose_facing", true);
    s.prop_option("facing_scope", "Local", { "Local", "Global" })
            .label("Facing Scope")
            .tooltip("Where to write the exposed facing variables.")
            .visible_if("expose_facing", true);
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log steering behavior, target, and velocity each tick (controlled by ladybug button)")
            .hidden();
}

namespace {

struct ServoTargetSample2D {
    bool valid = false;
    Vector2 position = Vector2();
    Vector2 velocity = Vector2();
    String label;
};

struct ServoTargetSample3D {
    bool valid = false;
    Vector3 position = Vector3();
    Vector3 velocity = Vector3();
    String label;
};

Vector3 get_velocity_3d(Node *node);
Vector2 get_velocity_2d(Node *node);

Variant get_local_variable(Node *context, const String &name, bool &found) {
    found = false;
    if (!context || name.is_empty()) { return Variant(); }
    Dictionary local_vars = context->get_meta("local_variables", Dictionary()).operator Dictionary();
    if (!local_vars.has(name)) { return Variant(); }
    found = true;
    return local_vars[name];
}

Variant get_global_variable(Node *runtime_node, const String &name, bool &found) {
    found = false;
    if (!runtime_node || name.is_empty()) { return Variant(); }
    Node *globals = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
    if (!globals || !globals->has_method("get_variable")) { return Variant(); }
    Variant value = globals->call("get_variable", name);
    if (value.get_type() == Variant::NIL) { return Variant(); }
    found = true;
    return value;
}

Node *resolve_node_variant(const Variant &value, Node *context) {
    if (!context) { return nullptr; }

    if (value.get_type() == Variant::OBJECT) {
        Object *obj = value;
        return Object::cast_to<Node>(obj);
    }
    if (value.get_type() == Variant::STRING) {
        return NodeLookup::find_scene_first(value.operator String(), context, true);
    }
    if (value.get_type() == Variant::NODE_PATH) {
        return NodeLookup::find_scene_first(String(value.operator NodePath()), context, true);
    }
    return nullptr;
}

Variant resolve_servo_target_variant(const String &identifier, Node *runtime_node, Node *context) {
    Node *direct = NodeLookup::find_scene_first(identifier, context, true);
    if (direct) { return Variant(direct); }

    bool found_local = false;
    Variant local_value = get_local_variable(context, identifier, found_local);
    if (found_local) { return local_value; }

    bool found_global = false;
    Variant global_value = get_global_variable(runtime_node, identifier, found_global);
    if (found_global) { return global_value; }

    return Variant();
}

bool try_read_vector2_from_dictionary(
        const Dictionary &dict, Node *context, Vector2 &out_position, Vector2 &out_velocity) {
    if (dict.has("position")) {
        Variant position_value = dict["position"];
        if (position_value.get_type() == Variant::VECTOR2) {
            out_position = position_value;
            if (dict.has("velocity") && dict["velocity"].get_type() == Variant::VECTOR2) {
                out_velocity = dict["velocity"];
            }
            return true;
        }
        if (position_value.get_type() == Variant::VECTOR3) {
            Vector3 v3 = position_value;
            out_position = Vector2(v3.x, v3.y);
            if (dict.has("velocity")) {
                Variant velocity_value = dict["velocity"];
                if (velocity_value.get_type() == Variant::VECTOR2) {
                    out_velocity = velocity_value;
                } else if (velocity_value.get_type() == Variant::VECTOR3) {
                    Vector3 vel3 = velocity_value;
                    out_velocity = Vector2(vel3.x, vel3.y);
                }
            }
            return true;
        }
    }
    if (dict.has("x") && dict.has("y")) {
        out_position = Vector2((double)dict["x"], (double)dict["y"]);
        if (dict.has("vx") && dict.has("vy")) { out_velocity = Vector2((double)dict["vx"], (double)dict["vy"]); }
        return true;
    }
    if (dict.has("target")) {
        Node *resolved = resolve_node_variant(dict["target"], context);
        Node2D *resolved_2d = Object::cast_to<Node2D>(resolved);
        if (resolved_2d) {
            out_position = resolved_2d->get_global_position();
            out_velocity = get_velocity_2d(resolved_2d);
            return true;
        }
    }
    return false;
}

bool try_read_vector3_from_dictionary(
        const Dictionary &dict, Node *context, Vector3 &out_position, Vector3 &out_velocity) {
    if (dict.has("position")) {
        Variant position_value = dict["position"];
        if (position_value.get_type() == Variant::VECTOR3) {
            out_position = position_value;
            if (dict.has("velocity") && dict["velocity"].get_type() == Variant::VECTOR3) {
                out_velocity = dict["velocity"];
            }
            return true;
        }
        if (position_value.get_type() == Variant::VECTOR2) {
            Vector2 v2 = position_value;
            out_position = Vector3(v2.x, v2.y, 0.0);
            if (dict.has("velocity")) {
                Variant velocity_value = dict["velocity"];
                if (velocity_value.get_type() == Variant::VECTOR3) {
                    out_velocity = velocity_value;
                } else if (velocity_value.get_type() == Variant::VECTOR2) {
                    Vector2 vel2 = velocity_value;
                    out_velocity = Vector3(vel2.x, vel2.y, 0.0);
                }
            }
            return true;
        }
    }
    if (dict.has("x") && dict.has("y")) {
        out_position = Vector3((double)dict["x"], (double)dict["y"], dict.has("z") ? (double)dict["z"] : 0.0);
        if (dict.has("vx") && dict.has("vy")) {
            out_velocity = Vector3((double)dict["vx"], (double)dict["vy"], dict.has("vz") ? (double)dict["vz"] : 0.0);
        }
        return true;
    }
    if (dict.has("target")) {
        Node *resolved = resolve_node_variant(dict["target"], context);
        Node3D *resolved_3d = Object::cast_to<Node3D>(resolved);
        if (resolved_3d) {
            out_position = resolved_3d->get_global_position();
            out_velocity = get_velocity_3d(resolved_3d);
            return true;
        }
    }
    return false;
}

bool sample_servo_target_2d(
        const String &identifier, Node *runtime_node, Node *context, ServoTargetSample2D &out_sample) {
    Variant target_value = resolve_servo_target_variant(identifier, runtime_node, context);
    if (target_value.get_type() == Variant::NIL) { return false; }

    out_sample.label = identifier;
    switch (target_value.get_type()) {
        case Variant::OBJECT: {
            Node *resolved = resolve_node_variant(target_value, context);
            Node2D *resolved_2d = Object::cast_to<Node2D>(resolved);
            if (!resolved_2d) { return false; }
            out_sample.position = resolved_2d->get_global_position();
            out_sample.velocity = get_velocity_2d(resolved_2d);
            out_sample.valid = true;
            return true;
        }
        case Variant::STRING:
        case Variant::NODE_PATH: {
            Node *resolved = resolve_node_variant(target_value, context);
            Node2D *resolved_2d = Object::cast_to<Node2D>(resolved);
            if (!resolved_2d) { return false; }
            out_sample.position = resolved_2d->get_global_position();
            out_sample.velocity = get_velocity_2d(resolved_2d);
            out_sample.valid = true;
            return true;
        }
        case Variant::VECTOR2: {
            out_sample.position = target_value;
            out_sample.valid = true;
            return true;
        }
        case Variant::VECTOR3: {
            Vector3 v3 = target_value;
            out_sample.position = Vector2(v3.x, v3.y);
            out_sample.valid = true;
            return true;
        }
        case Variant::DICTIONARY: {
            Dictionary dict = target_value;
            if (!try_read_vector2_from_dictionary(dict, context, out_sample.position, out_sample.velocity)) {
                return false;
            }
            out_sample.valid = true;
            return true;
        }
        default: return false;
    }
}

bool sample_servo_target_3d(
        const String &identifier, Node *runtime_node, Node *context, ServoTargetSample3D &out_sample) {
    Variant target_value = resolve_servo_target_variant(identifier, runtime_node, context);
    if (target_value.get_type() == Variant::NIL) { return false; }

    out_sample.label = identifier;
    switch (target_value.get_type()) {
        case Variant::OBJECT: {
            Node *resolved = resolve_node_variant(target_value, context);
            Node3D *resolved_3d = Object::cast_to<Node3D>(resolved);
            if (!resolved_3d) { return false; }
            out_sample.position = resolved_3d->get_global_position();
            out_sample.velocity = get_velocity_3d(resolved_3d);
            out_sample.valid = true;
            return true;
        }
        case Variant::STRING:
        case Variant::NODE_PATH: {
            Node *resolved = resolve_node_variant(target_value, context);
            Node3D *resolved_3d = Object::cast_to<Node3D>(resolved);
            if (!resolved_3d) { return false; }
            out_sample.position = resolved_3d->get_global_position();
            out_sample.velocity = get_velocity_3d(resolved_3d);
            out_sample.valid = true;
            return true;
        }
        case Variant::VECTOR3: {
            out_sample.position = target_value;
            out_sample.valid = true;
            return true;
        }
        case Variant::VECTOR2: {
            Vector2 v2 = target_value;
            out_sample.position = Vector3(v2.x, v2.y, 0.0);
            out_sample.valid = true;
            return true;
        }
        case Variant::DICTIONARY: {
            Dictionary dict = target_value;
            if (!try_read_vector3_from_dictionary(dict, context, out_sample.position, out_sample.velocity)) {
                return false;
            }
            out_sample.valid = true;
            return true;
        }
        default: return false;
    }
}

double compute_force_step_2d(const Vector2 &current_velocity, const Vector2 &desired_velocity, const String &behavior,
        double max_force, double max_speed, double delta) {
    double step = Math::max(max_force * delta, 0.0);
    if ((behavior == "Flee" || behavior == "Evade") && current_velocity.length() > 0.01 &&
            desired_velocity.length() > 0.01 &&
            current_velocity.normalized().dot(desired_velocity.normalized()) < -0.25) {
        step = Math::max(step, max_speed * 0.35);
    }
    return step;
}

Vector3 get_velocity_3d(Node *node) {
    CharacterBody3D *cb = Object::cast_to<CharacterBody3D>(node);
    if (cb) { return cb->get_velocity(); }
    RigidBody3D *rb = Object::cast_to<RigidBody3D>(node);
    if (rb) { return rb->get_linear_velocity(); }
    return Vector3();
}

Vector2 get_velocity_2d(Node *node) {
    CharacterBody2D *cb = Object::cast_to<CharacterBody2D>(node);
    if (cb) { return cb->get_velocity(); }
    RigidBody2D *rb = Object::cast_to<RigidBody2D>(node);
    if (rb) { return rb->get_linear_velocity(); }
    return Vector2();
}

Vector3 clamp_speed_3d(const Vector3 &velocity, double max_speed) {
    if (max_speed > 0.0 && velocity.length() > max_speed) { return velocity.normalized() * max_speed; }
    return velocity;
}

Vector2 clamp_speed_2d(const Vector2 &velocity, double max_speed) {
    if (max_speed > 0.0 && velocity.length() > max_speed) { return velocity.normalized() * max_speed; }
    return velocity;
}

Vector3 desired_seek_velocity_3d(
        const Vector3 &from, const Vector3 &to, double max_speed, const Vector3 &fallback = Vector3(0, 0, -1)) {
    Vector3 delta = to - from;
    if (delta.length_squared() <= 0.000001) { return fallback.normalized() * max_speed; }
    return delta.normalized() * max_speed;
}

Vector2 desired_seek_velocity_2d(
        const Vector2 &from, const Vector2 &to, double max_speed, const Vector2 &fallback = Vector2(1, 0)) {
    Vector2 delta = to - from;
    if (delta.length_squared() <= 0.000001) { return fallback.normalized() * max_speed; }
    return delta.normalized() * max_speed;
}

Vector3 desired_arrive_velocity_3d(
        const Vector3 &from, const Vector3 &to, double max_speed, double slow_radius, double arrival_radius) {
    Vector3 delta = to - from;
    double distance = delta.length();
    if (distance <= arrival_radius) { return Vector3(); }
    double speed = max_speed;
    if (slow_radius > 0.0001 && distance < slow_radius) { speed *= distance / slow_radius; }
    return delta.normalized() * speed;
}

Vector2 desired_arrive_velocity_2d(
        const Vector2 &from, const Vector2 &to, double max_speed, double slow_radius, double arrival_radius) {
    Vector2 delta = to - from;
    double distance = delta.length();
    if (distance <= arrival_radius) { return Vector2(); }
    double speed = max_speed;
    if (slow_radius > 0.0001 && distance < slow_radius) { speed *= distance / slow_radius; }
    return delta.normalized() * speed;
}

NavigationAgent2D *find_navigation_agent_recursive(Node *node) {
    if (!node) { return nullptr; }
    Array children = node->get_children();
    for (int i = 0; i < children.size(); i++) {
        Node *child = Object::cast_to<Node>(children[i]);
        if (!child) { continue; }
        if (NavigationAgent2D *agent = Object::cast_to<NavigationAgent2D>(child)) { return agent; }
        if (NavigationAgent2D *nested = find_navigation_agent_recursive(child)) { return nested; }
    }
    return nullptr;
}

NavigationAgent2D *resolve_navigation_agent_2d(Node *context, const String &identifier) {
    if (!context) { return nullptr; }
    if (!identifier.is_empty()) {
        if (Node *direct = context->get_node_or_null(NodePath(identifier))) {
            return Object::cast_to<NavigationAgent2D>(direct);
        }
        if (Node *found = NodeLookup::find_scene_first(identifier, context, true)) {
            return Object::cast_to<NavigationAgent2D>(found);
        }
    }
    return find_navigation_agent_recursive(context);
}

Vector2 compute_nav_goal_2d(const String &behavior, const Vector2 &self_position, const Vector2 &target_position,
        const Vector2 &target_velocity, double prediction_time, double fallback_distance) {
    Vector2 goal = target_position;
    if (behavior == "Pursue" || behavior == "Evade") { goal += target_velocity * prediction_time; }
    if (behavior == "Flee" || behavior == "Evade") {
        Vector2 away = self_position - goal;
        if (away.length_squared() <= 0.000001) { away = Vector2(1, 0); }
        goal = self_position + away.normalized() * Math::max(fallback_distance, 1.0);
    }
    return goal;
}

void write_servo_facing(Node *runtime_node, Node *target, const Dictionary &props, const String &d8, const String &d4,
        const Variant &facing_vector) {
    String facing_prefix = props.get("facing_prefix", "servo").operator String();
    String facing_scope = props.get("facing_scope", "Local").operator String();
    String k_8way = facing_prefix + String("_direction_8way");
    String k_4way = facing_prefix + String("_direction_4way");
    String k_vec = facing_prefix + String("_facing_vector");
    if (facing_scope == "Global") {
        Node *globals = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
        if (globals && globals->has_method("set_variable")) {
            globals->call("set_variable", k_8way, d8);
            globals->call("set_variable", k_4way, d4);
            globals->call("set_variable", k_vec, facing_vector);
        }
    } else if (target) {
        Dictionary locals = target->get_meta("local_variables", Dictionary()).operator Dictionary();
        locals[k_8way] = d8;
        locals[k_4way] = d4;
        locals[k_vec] = facing_vector;
        target->set_meta("local_variables", locals);
    }
}

// Compass from a heading angle in degrees (0 = East, increasing toward South).
void compass_from_degrees(double deg, String &d8, String &d4) {
    while (deg < 0) deg += 360.0;
    while (deg >= 360) deg -= 360.0;
    const char *dirs8[] = { "E", "SE", "S", "SW", "W", "NW", "N", "NE" };
    const char *dirs4[] = { "E", "S", "W", "N" };
    d8 = String(dirs8[int((deg + 22.5) / 45.0) % 8]);
    d4 = String(dirs4[int((deg + 45.0) / 90.0) % 4]);
}

Vector3 forward_axis_vector_3d(const String &axis) {
    if (axis == "+Z") return Vector3(0, 0, 1);
    if (axis == "+X") return Vector3(1, 0, 0);
    if (axis == "-X") return Vector3(-1, 0, 0);
    return Vector3(0, 0, -1);
}

// Yaw a 3D host about its up axis toward its planar movement. Pitch/roll set by other bricks are kept.
// Returns the planar facing vector (zero when the host is too slow to have a heading).
Vector3 face_movement_3d(Node3D *target3d, CharacterBody3D *cb3d, const Vector3 &movement, const String &forward_axis,
        double turn_rate_deg, double delta) {
    Vector3 up = cb3d ? cb3d->get_up_direction() : Vector3(0, 1, 0);
    if (up.length_squared() < 0.000001) { up = Vector3(0, 1, 0); }
    up = up.normalized();
    Vector3 heading = movement - up * movement.dot(up);
    if (heading.length() < 0.05) { return Vector3(); }
    heading = heading.normalized();
    Transform3D xform = target3d->get_global_transform();
    Vector3 current = xform.basis.xform(forward_axis_vector_3d(forward_axis));
    current -= up * current.dot(up);
    if (current.length_squared() < 0.000001) { return heading; }
    current = current.normalized();
    double angle = Math::atan2(up.dot(current.cross(heading)), current.dot(heading));
    if (turn_rate_deg > 0.0) {
        double max_step = Math::deg_to_rad(turn_rate_deg) * delta;
        angle = Math::clamp(angle, -max_step, max_step);
    }
    if (Math::abs(angle) > 0.00001) {
        xform.basis = Basis(up, angle) * xform.basis;
        target3d->set_global_transform(xform);
    }
    return heading;
}

bool should_log_servo(Node *target, const StringName &key, int interval) {
    if (!target) { return false; }
    int count = int(target->get_meta(key, 0));
    count += 1;
    if (count >= interval) {
        target->set_meta(key, 0);
        return true;
    }
    target->set_meta(key, count);
    return false;
}

void log_servo(Node *runtime_node, const String &label, const String &payload) {
    String msg = vformat("[Servo] %s | %s", label, payload);
    LogicBrick::verbose_log(runtime_node, label, msg);
}

} // namespace

void ServoExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &ServoExecutor::execute);
}

ServoExecutor::ServoExecutor() { set_brick_type(TYPE_EXECUTOR); }

void ServoExecutor::execute(Node *runtime_node) {
    if (!runtime_node) { return; }

    Node *target = runtime_node->get_parent();
    if (!target) { return; }

    Dictionary props = get_properties();
    String behavior = props.get("behavior_type", "Seek").operator String();
    String physics_mode = props.get("physics_mode", "Force").operator String();
    double max_speed = (double)props.get("max_speed", 5.0);
    double max_force = (double)props.get("max_force", 2.0);
    String movement_mode = props.get("movement_mode", "Direct Steering").operator String();
    String navigation_agent_path = props.get("navigation_agent", "").operator String();
    double path_desired_distance = Math::max((double)props.get("path_desired_distance", 4.0), 0.1);
    double target_desired_distance = Math::max((double)props.get("target_desired_distance", 8.0), 0.1);
    bool verbose = props.get("verbose", false).operator bool();
    double delta = Math::max(LogicBrick::logic_tick_delta(runtime_node), 0.0001);  // Servo runs once per logic tick

    Node3D *target3d = Object::cast_to<Node3D>(target);
    Node2D *target2d = Object::cast_to<Node2D>(target);

    if (target3d) {
        Vector3 position = target3d->get_global_position();
        Vector3 current_velocity = get_velocity_3d(target);
        Vector3 desired_velocity = current_velocity;
        Vector3 steering = Vector3();
        String target_name = props.get("target_object", "").operator String();
        String target_label = target_name.is_empty() ? String("self") : target_name;

        if (behavior == "Seek" || behavior == "Flee" || behavior == "Pursue" || behavior == "Evade" ||
                behavior == "Arrive") {
            if (target_name.is_empty()) { return; }
            ServoTargetSample3D target_sample;
            if (!sample_servo_target_3d(target_name, runtime_node, target, target_sample)) { return; }
            target_label = target_sample.label;

            Vector3 target_position = target_sample.position;
            if (behavior == "Pursue" || behavior == "Evade") {
                double prediction_time = (double)props.get("prediction_time", 1.0);
                target_position += target_sample.velocity * prediction_time;
            }

            if (behavior == "Seek" || behavior == "Pursue") {
                desired_velocity = desired_seek_velocity_3d(position, target_position, max_speed);
            } else if (behavior == "Flee" || behavior == "Evade") {
                desired_velocity = desired_seek_velocity_3d(target_position, position, max_speed);
            } else {
                double arrival_radius = (double)props.get("arrival_radius", 2.0);
                double slow_radius = (double)props.get("slow_radius", 5.0);
                desired_velocity =
                        desired_arrive_velocity_3d(position, target_position, max_speed, slow_radius, arrival_radius);
            }
        } else if (behavior == "Wander") {
            double wander_radius = (double)props.get("wander_radius", 3.0);
            double wander_distance = (double)props.get("wander_distance", 5.0);
            double wander_jitter = (double)props.get("wander_jitter", 1.0);

            double wander_angle = (double)target->get_meta("_servo_wander_angle", 0.0);
            wander_angle += (UtilityFunctions::randf() - 0.5) * wander_jitter;
            target->set_meta("_servo_wander_angle", wander_angle);

            Vector3 forward = current_velocity.length() > 0.01
                    ? current_velocity.normalized()
                    : -target3d->get_global_transform().basis.get_column(2).normalized();
            if (forward.length_squared() <= 0.000001) { forward = Vector3(0, 0, -1); }
            Vector3 circle_center = position + forward * wander_distance;
            Vector3 offset = Vector3(Math::cos(wander_angle), 0.0, Math::sin(wander_angle)) * wander_radius;
            desired_velocity = desired_seek_velocity_3d(position, circle_center + offset, max_speed, forward);
            target_label = "wander";
        }

        steering = desired_velocity - current_velocity;
        if (max_force > 0.0 && steering.length() > max_force) { steering = steering.normalized() * max_force; }

        CharacterBody3D *cb3d = Object::cast_to<CharacterBody3D>(target);
        RigidBody3D *rb3d = Object::cast_to<RigidBody3D>(target);
        Vector3 final_velocity = current_velocity;

        if (physics_mode == "Force") {
            if (rb3d) {
                rb3d->apply_central_force(steering);
                final_velocity = clamp_speed_3d(rb3d->get_linear_velocity(), max_speed);
            } else {
                final_velocity = clamp_speed_3d(current_velocity + steering * delta, max_speed);
                if (cb3d) { cb3d->set_velocity(final_velocity); }
            }
        } else {
            final_velocity = clamp_speed_3d(desired_velocity, max_speed);
            if (rb3d) {
                rb3d->set_linear_velocity(final_velocity);
            } else if (cb3d) {
                // A grounded character steers in its walking plane and keeps its own velocity along up (gravity,
                // jumps): a pet bug following a jumping player flew up after it.
                if (cb3d->get_motion_mode() == CharacterBody3D::MOTION_MODE_GROUNDED) {
                    Vector3 up = cb3d->get_up_direction().normalized();
                    Vector3 planar = final_velocity - up * final_velocity.dot(up);
                    // ...at the speed it wants: a target above or below (up a wall, on a branch) left only a sliver of
                    // the velocity in the plane, and a crawler crept into the wall too slowly to climb after it
                    // (the enemy bug stopped at the foot of the wall the spider sat on).
                    double want = final_velocity.length();
                    if (planar.length() > want * 0.005 && planar.length() < want) planar = planar.normalized() * want;
                    // Straight above or below, but against a wall: press into it - a crawler then climbs it.
                    else if (want > 1e-3 && cb3d->is_on_wall())
                        planar = -cb3d->get_wall_normal().normalized() * want;
                    final_velocity = planar + up * current_velocity.dot(up);
                }
                cb3d->set_velocity(final_velocity);
            }
        }

        String forward_axis_3d = props.get("forward_axis_3d", "-Z").operator String();
        Vector3 facing_3d;
        if (props.get("face_movement_3d", false).operator bool()) {
            Vector3 movement = desired_velocity.length() > 0.01 ? desired_velocity : final_velocity;
            facing_3d = face_movement_3d(
                    target3d, cb3d, movement, forward_axis_3d, (double)props.get("turn_rate", 360.0), delta);
        }
        if (props.get("expose_facing", false).operator bool()) {
            if (facing_3d == Vector3()) {
                Vector3 movement = desired_velocity.length() > 0.01 ? desired_velocity : final_velocity;
                facing_3d = Vector3(movement.x, 0.0, movement.z);
                facing_3d = facing_3d.length() >= 0.05 ? facing_3d.normalized() : Vector3();
            }
            if (facing_3d != Vector3()) {
                // World compass on X/Z: +X = E, +Z = S, -Z = N (top-down view, same angles as 2D's X/Y).
                String d8, d4;
                compass_from_degrees(Math::rad_to_deg(Math::atan2(facing_3d.z, facing_3d.x)), d8, d4);
                write_servo_facing(runtime_node, target, props, d8, d4, facing_3d);
            }
        }

        if (verbose && should_log_servo(target, StringName("_servo_verbose_tick"), 15)) {
            log_servo(runtime_node, String(get_name()),
                    vformat("3D %s mode=%s target=%s vel=(%.2f,%.2f,%.2f) desired=(%.2f,%.2f,%.2f) navmesh=off",
                            behavior, physics_mode, target_label, final_velocity.x, final_velocity.y, final_velocity.z,
                            desired_velocity.x, desired_velocity.y, desired_velocity.z));
        }
        return;
    }

    if (!target2d) { return; }

    Vector2 position = target2d->get_global_position();
    Vector2 current_velocity = get_velocity_2d(target);
    Vector2 desired_velocity = current_velocity;
    Vector2 steering = Vector2();
    String target_name = props.get("target_object", "").operator String();
    String target_label = target_name.is_empty() ? String("self") : target_name;
    bool navmesh_active = false;
    String navmesh_state = "off";
    Vector2 forward_fallback = current_velocity.length() > 0.01 ? current_velocity.normalized()
                                                                : Vector2::from_angle(target2d->get_global_rotation());
    if (forward_fallback.length_squared() <= 0.000001) { forward_fallback = Vector2(1, 0); }

    if (behavior == "Seek" || behavior == "Flee" || behavior == "Pursue" || behavior == "Evade" ||
            behavior == "Arrive") {
        if (target_name.is_empty()) { return; }
        ServoTargetSample2D target_sample;
        if (!sample_servo_target_2d(target_name, runtime_node, target, target_sample)) { return; }
        target_label = target_sample.label;

        Vector2 target_position = target_sample.position;
        if (behavior == "Pursue" || behavior == "Evade") {
            double prediction_time = (double)props.get("prediction_time", 1.0);
            target_position += target_sample.velocity * prediction_time;
        }

        if (movement_mode == "NavMesh 2D") {
            NavigationAgent2D *agent = resolve_navigation_agent_2d(target, navigation_agent_path);
            if (agent) {
                double prediction_time = (double)props.get("prediction_time", 1.0);
                Vector2 nav_goal =
                        compute_nav_goal_2d(behavior, position, target_sample.position, target_sample.velocity,
                                prediction_time, Math::max((double)props.get("slow_radius", 5.0), max_speed));
                agent->set_path_desired_distance((float)path_desired_distance);
                agent->set_target_desired_distance((float)target_desired_distance);
                agent->set_max_speed((float)max_speed);
                agent->set_target_position(nav_goal);

                Vector2 next_position = agent->get_next_path_position();
                if (behavior == "Arrive") {
                    double arrival_radius = (double)props.get("arrival_radius", 2.0);
                    double slow_radius = (double)props.get("slow_radius", 5.0);
                    desired_velocity = desired_arrive_velocity_2d(position, next_position, max_speed, slow_radius,
                            Math::max(arrival_radius, target_desired_distance));
                } else if (behavior == "Flee" || behavior == "Evade") {
                    desired_velocity = desired_seek_velocity_2d(position, next_position, max_speed, -forward_fallback);
                } else {
                    desired_velocity = desired_seek_velocity_2d(position, next_position, max_speed, forward_fallback);
                }
                if (agent->is_navigation_finished() && behavior == "Arrive") { desired_velocity = Vector2(); }
                navmesh_active = true;
                navmesh_state = "on";
                target_label = target_label + " via nav";
            } else {
                navmesh_state = "missing-agent";
            }
        }

        if (!navmesh_active) {
            if (behavior == "Seek" || behavior == "Pursue") {
                desired_velocity = desired_seek_velocity_2d(position, target_position, max_speed, forward_fallback);
            } else if (behavior == "Flee" || behavior == "Evade") {
                desired_velocity = desired_seek_velocity_2d(target_position, position, max_speed, -forward_fallback);
            } else {
                double arrival_radius = (double)props.get("arrival_radius", 2.0);
                double slow_radius = (double)props.get("slow_radius", 5.0);
                desired_velocity =
                        desired_arrive_velocity_2d(position, target_position, max_speed, slow_radius, arrival_radius);
            }
            if (movement_mode == "NavMesh 2D" && navmesh_state == "off") { navmesh_state = "fallback-direct"; }
        }
    } else if (behavior == "Wander") {
        double wander_radius = (double)props.get("wander_radius", 3.0);
        double wander_distance = (double)props.get("wander_distance", 5.0);
        double wander_jitter = (double)props.get("wander_jitter", 1.0);

        double wander_angle = (double)target->get_meta("_servo_wander_angle", 0.0);
        wander_angle += (UtilityFunctions::randf() - 0.5) * wander_jitter;
        target->set_meta("_servo_wander_angle", wander_angle);

        Vector2 forward = current_velocity.length() > 0.01 ? current_velocity.normalized()
                                                           : Vector2::from_angle(target2d->get_global_rotation());
        if (forward.length_squared() <= 0.000001) { forward = Vector2(1, 0); }

        Vector2 circle_center = position + forward * wander_distance;
        Vector2 offset = Vector2::from_angle(wander_angle) * wander_radius;
        Vector2 wander_goal = circle_center + offset;
        if (movement_mode == "NavMesh 2D") {
            NavigationAgent2D *agent = resolve_navigation_agent_2d(target, navigation_agent_path);
            if (agent) {
                agent->set_path_desired_distance((float)path_desired_distance);
                agent->set_target_desired_distance((float)target_desired_distance);
                agent->set_max_speed((float)max_speed);
                agent->set_target_position(wander_goal);
                desired_velocity =
                        desired_seek_velocity_2d(position, agent->get_next_path_position(), max_speed, forward);
                navmesh_active = true;
                navmesh_state = "on";
            } else {
                navmesh_state = "missing-agent";
                desired_velocity = desired_seek_velocity_2d(position, wander_goal, max_speed, forward);
            }
        } else {
            desired_velocity = desired_seek_velocity_2d(position, wander_goal, max_speed, forward);
        }
        if (!navmesh_active && movement_mode == "NavMesh 2D" && navmesh_state == "off") {
            navmesh_state = "fallback-direct";
        }
        target_label = "wander";
    }

    steering = desired_velocity - current_velocity;
    if (max_force > 0.0 && steering.length() > max_force) { steering = steering.normalized() * max_force; }

    CharacterBody2D *cb2d = Object::cast_to<CharacterBody2D>(target);
    RigidBody2D *rb2d = Object::cast_to<RigidBody2D>(target);
    Vector2 final_velocity = current_velocity;

    if (physics_mode == "Force") {
        if (rb2d) {
            rb2d->apply_central_force(steering);
            final_velocity = clamp_speed_2d(rb2d->get_linear_velocity(), max_speed);
        } else {
            final_velocity = clamp_speed_2d(current_velocity.move_toward(desired_velocity,
                                                    compute_force_step_2d(current_velocity, desired_velocity, behavior,
                                                            max_force, max_speed, delta)),
                    max_speed);
            if (cb2d) { cb2d->set_velocity(final_velocity); }
        }
    } else {
        final_velocity = clamp_speed_2d(desired_velocity, max_speed);
        if (rb2d) {
            rb2d->set_linear_velocity(final_velocity);
        } else if (cb2d) {
            cb2d->set_velocity(final_velocity);
        }
    }

    Vector2 facing_vector = desired_velocity.length() > 0.01 ? desired_velocity : final_velocity;
    if (facing_vector.length() > 0.01) {
        bool rotate_to_movement = props.get("rotate_to_movement", true).operator bool();
        if (rotate_to_movement) {
            // forward_axis lets designers pick which local axis is "forward".
            // Top-down games typically want "-Y".
            String forward_axis = props.get("forward_axis", "+X").operator String();
            double angle_offset = 0.0;
            if (forward_axis == "-X")
                angle_offset = Math::PI;
            else if (forward_axis == "+Y")
                angle_offset = Math::PI * 0.5;
            else if (forward_axis == "-Y")
                angle_offset = -Math::PI * 0.5;
            target2d->set_global_rotation(facing_vector.angle() - angle_offset);
        }

        // Optionally expose 4-way / 8-way cardinal facing for sprite animation.
        bool expose_facing = props.get("expose_facing", false).operator bool();
        if (expose_facing) {
            // Compass direction. World Y-down, +X=right, +Y=down; 0 deg = East, then SE, S, ...
            String d8, d4;
            compass_from_degrees(facing_vector.angle() * (180.0 / Math::PI), d8, d4);
            write_servo_facing(runtime_node, target, props, d8, d4, facing_vector);
        }
    }

    if (cb2d) {
        Variant state_var = runtime_node->get("_motion_state_2d");
        if (state_var.get_type() == Variant::OBJECT) {
            Object *state = state_var;
            if (state) {
                state->set("horizontal_movement_this_frame", true);
                state->set("physics_pending", true);
            }
        }
    }

    if (verbose && should_log_servo(target, StringName("_servo_verbose_tick"), 15)) {
        log_servo(runtime_node, String(get_name()),
                vformat("2D %s mode=%s target=%s vel=(%.2f,%.2f) desired=(%.2f,%.2f) navmesh=%s", behavior,
                        physics_mode, target_label, final_velocity.x, final_velocity.y, desired_velocity.x,
                        desired_velocity.y, navmesh_state));
    }
}

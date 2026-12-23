/**
 * Motion3DExecutor
 *
 * Paths:
 *   - Rotation (Simple + Character): direct rotate_x/y/z
 *   - Force: apply_central_force / apply_torque on RigidBody3D
 *   - Velocity: linear_velocity / angular_velocity on RigidBody3D
 *   - Simple Move: accumulator write to the runtime's GDLinkMotionState
 *   - Character Move: native accumulator write + jump logic
 *
 * Physics resolution (gravity, friction, move_and_slide) runs once per logic tick in the
 * post-tick apply at the end of this file; the executor itself only accumulates.
 */

#include "motion3d_executor.h"
#include "../core/brick_schema.h"
#include "motion_core.h"

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/animatable_body3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/kinematic_collision3d.hpp>
#include <godot_cpp/classes/physics_material.hpp>
#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters3d.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters3d.hpp>
#include <godot_cpp/classes/sphere_shape3d.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/quaternion.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(Motion3DExecutor) {
    s.id("motion_3d")
            .name("Motion3D")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Movement")
            .menu_slot(102)
            .icon("CharacterBody3D");
    s.menu_tooltip(
            "Moves or rotates a 3D object, with physics modes for force, velocity, or character movement and jumps.");
    s.dimension("3D");
    s.prop_option("physics_mode", "Simple", { "Simple", "Force", "Velocity", "Character" })
            .label("Physics Mode")
            .tooltip("Simple: Direct movement. Force/Velocity: RigidBody3D. Character: CharacterBody3D")
            .hint("option_aliases", gdl_dict({ { "Simple Move", "Simple" } }));
    s.prop_option("motion_type", "move", { "move", "rotate" })
            .label("Type")
            .tooltip("Move: Translate position. Rotate: Spin around axis")
            .pack_group("group1");
    s.prop_bool("use_local_space", true)
            .label("Local")
            .tooltip("True: Move relative to object's rotation. False: Move in world space")
            .pack_group("group1");
    s.prop("vector", "vector3", Variant(Vector3(0.0, 0.0, 0.0))).label("Axis").tooltip("X=right, Y=up, Z=forward/back");
    s.prop_float("speed", 1.0)
            .label("Speed")
            .tooltip("Movement speed (units/sec) or rotation speed (deg/sec)")
            .min(-10000.0)
            .max(10000.0);
    s.prop_bool("clamp_input", true)
            .label("Clamp")
            .tooltip("Clamp vector X/Y/Z to -1 to 1 range (direction only, speed controls magnitude)")
            .visible_if("motion_type", "move")
            .visible_if("physics_mode", gdl_array({ "Simple", "Velocity", "Character" }))
            .pack_group("motion_clamp");
    s.prop_bool("character_add", false)
            .label("Add Movement")
            .tooltip("Add to existing velocity instead of replacing (CharacterBody3D)")
            .visible_if("motion_type", "move")
            .visible_if("physics_mode", "Character")
            .pack_group("motion_clamp");
    s.prop_bool("normalize_diagonal_speed", true)
            .label("Normalize Diagonals")
            .tooltip("Keeps diagonal movement at the same speed as movement along one axis in Simple mode.")
            .visible_if("motion_type", "move")
            .visible_if("physics_mode", "Simple");
    s.prop_float("diagonal_speed_factor", 1.0)
            .label("Diagonal Factor")
            .tooltip("Scale diagonal speed (1.0 = same as single direction, 0.7 = slower)")
            .min(0.1)
            .max(1.0)
            .step(0.05)
            .visible_if("motion_type", "move")
            .visible_if("physics_mode", "Simple");
    s.prop("force", "vector3", Variant(Vector3(0.0, 0.0, 0.0)))
            .label("Force")
            .tooltip("Force to apply (RigidBody3D only)")
            .visible_if("motion_type", "move")
            .visible_if("physics_mode", "Force");
    s.prop("torque", "vector3", Variant(Vector3(0.0, 0.0, 0.0)))
            .label("Torque")
            .tooltip("Torque to apply (RigidBody3D only)")
            .visible_if("motion_type", "rotate")
            .visible_if("physics_mode", "Force");
    s.prop_float("jump_force", 6.0)
            .label("Jump Frc")
            .tooltip("Jump velocity (units/sec) for Character mode")
            .min(0.0)
            .max(100.0)
            .visible_if("character_jump", true)
            .visible_if("motion_type", "move")
            .visible_if("physics_mode", "Character")
            .pack_group("jump");
    s.prop_int("max_jumps", 1)
            .label("Max Jumps")
            .tooltip("Maximum jump count (1=single, 2=double...)")
            .min(1)
            .max(10000)
            .visible_if("character_jump", true)
            .visible_if("motion_type", "move")
            .visible_if("physics_mode", "Character")
            .pack_group("jump");
    s.prop_float("jump_cooldown", 0.05)
            .label("Cooldown")
            .tooltip("Time (seconds) before jumping again")
            .min(0.0)
            .max(5.0)
            .visible_if("character_jump", true)
            .visible_if("motion_type", "move")
            .visible_if("physics_mode", "Character")
            .pack_group("jump2");
    s.prop_option("surface_mode", "World", { "World", "Gravity Relative" })
            .label("Surface")
            .tooltip(
                    "World: up is world +Y, moves stay level. Gravity Relative: up follows the Gravity brick every tick (walls, ceilings, planets), moves run along the surface and jumps push away from it.")
            .visible_if("motion_type", "move")
            .visible_if("physics_mode", "Character");
    s.prop_bool("align_to_surface", true)
            .label("Align")
            .tooltip(
                    "Gravity Relative: turn this body so its +Y matches the surface up. Off when another brick orients the body.")
            .visible_if("motion_type", "move")
            .visible_if("physics_mode", "Character")
            .visible_if("surface_mode", "Gravity Relative")
            .pack_group("surface_align");
    s.prop_float("align_time", 0.15)
            .label("Align Time")
            .tooltip("Seconds to turn onto a new surface. 0 = instant.")
            .min(0.0)
            .max(5.0)
            .step(0.01)
            .visible_if("motion_type", "move")
            .visible_if("physics_mode", "Character")
            .visible_if("surface_mode", "Gravity Relative")
            .pack_group("surface_align");
    s.prop_bool("character_jump", false)
            .label("Jump Input")
            .tooltip("Make character jump (CharacterBody3D)")
            .visible_if("motion_type", "move")
            .visible_if("physics_mode", "Character")
            .pack_group("jump2");
}

void Motion3DExecutor::_bind_methods() {
    ClassDB::bind_static_method("Motion3DExecutor", D_METHOD("resolve_character_physics", "runtime_node", "delta"),
            &Motion3DExecutor::resolve_character_physics);
    ClassDB::bind_static_method("Motion3DExecutor", D_METHOD("resolve_simple_moves", "runtime_node", "delta"),
            &Motion3DExecutor::resolve_simple_moves);
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &Motion3DExecutor::execute);
}

Motion3DExecutor::Motion3DExecutor() { set_brick_type(TYPE_EXECUTOR); }

// Native: Rotation (Simple + Character modes)

void Motion3DExecutor::execute_rotate_3d(
        Node3D *target, const Vector3 &vector, double speed, bool use_local, double delta) {
    double rotation_amount = Math::deg_to_rad(speed) * delta;
    if (use_local) {
        // The node's OWN axes (so turning works on a wall). Node3D::rotate_x/y/z turn around
        // the parent's axes - world up for a top-level body - which is the same as local only while the body is
        // upright; on a wall or ceiling "turn" would become a roll. Force and Velocity modes use local axes too.
        if (vector.x != 0) target->rotate_object_local(Vector3(1, 0, 0), rotation_amount * vector.x);
        if (vector.y != 0) target->rotate_object_local(Vector3(0, 1, 0), rotation_amount * vector.y);
        if (vector.z != 0) target->rotate_object_local(Vector3(0, 0, 1), rotation_amount * vector.z);
    } else {
        Vector3 axis = vector.normalized();
        if (axis.length_squared() > 0.0001) { target->rotate(axis, rotation_amount); }
    }
}

// Native: Force-Based Motion (RigidBody3D)

void Motion3DExecutor::execute_force_3d(Node *target, const gdlink::MotionConfig &c, double delta) {
    RigidBody3D *rigid_body = Object::cast_to<RigidBody3D>(target);
    if (!rigid_body) return;
    const int motion_type = c.kind;
    const Vector3 &vector = c.vector;
    const double speed = c.speed;
    const bool use_local = c.use_local;

    if (motion_type == ROTATE) {
        Vector3 torque = c.torque;
        if (torque.length_squared() < 0.0001) { torque = vector * speed * rigid_body->get_mass(); }
        if (use_local) { torque = rigid_body->get_global_transform().basis.xform(torque); }
        // A force lasts one physics step; scale it to the steps this logic tick covers.
        rigid_body->apply_torque(torque * gdlink::physics_steps_in_tick(rigid_body, delta));
    } else if (motion_type == MOVE) {
        Vector3 force = c.force;
        if (force.length_squared() < 0.0001) { force = vector * speed * rigid_body->get_mass(); }
        if (use_local) { force = rigid_body->get_global_transform().basis.xform(force); }
        rigid_body->apply_central_force(force * gdlink::physics_steps_in_tick(rigid_body, delta));
    }
}

// Native: Velocity-Based Motion (RigidBody3D)

void Motion3DExecutor::execute_velocity_3d(Node *target, const gdlink::MotionConfig &c) {
    RigidBody3D *rigid_body = Object::cast_to<RigidBody3D>(target);
    if (!rigid_body) return;
    const int motion_type = c.kind;
    const Vector3 &vector = c.vector;
    const double speed = c.speed;
    const bool use_local = c.use_local;

    if (motion_type == ROTATE) {
        Vector3 angular_velocity = vector * speed;
        if (use_local) { angular_velocity = rigid_body->get_global_transform().basis.xform(angular_velocity); }
        rigid_body->set_angular_velocity(angular_velocity);
    } else if (motion_type == MOVE) {
        const bool clamp_input = c.clamp_input;
        Vector3 clamped = vector;
        if (clamp_input) {
            clamped.x = CLAMP(vector.x, -1.0, 1.0);
            clamped.y = CLAMP(vector.y, -1.0, 1.0);
            clamped.z = CLAMP(vector.z, -1.0, 1.0);
        }

        Vector3 velocity = clamped;
        if (velocity.length() > 0) { velocity = velocity.normalized(); }
        velocity = velocity * speed;

        if (use_local) { velocity = rigid_body->get_global_transform().basis.xform(velocity); }
        rigid_body->set_linear_velocity(velocity);
    }
}

// Native: Character Move 3D (jump state + accumulator)
//
// Manages jump state (jumps_remaining, was_on_floor, jump_triggered, cooldown)
// and writes horizontal movement to MotionState.character_move_accumulator.
// Physics resolution (gravity, friction, move_and_slide) runs in the post-tick apply.

void Motion3DExecutor::execute_character_move_3d(
        Node *runtime_node, Node3D *target, const gdlink::MotionConfig &c, double delta) {
    CharacterBody3D *character = Object::cast_to<CharacterBody3D>(target);
    if (!character) return;
    const Vector3 &vector = c.vector;
    const double speed = c.speed;
    const bool use_local = c.use_local;

    // Get MotionState from runtime
    Variant state_var = runtime_node->get("_motion_state_3d");
    if (state_var.get_type() != Variant::OBJECT) return;
    Object *state = state_var;
    if (!state) return;

    // Jump state management
    bool is_on_floor = character->is_on_floor();
    const int max_jumps = c.max_jumps;
    int64_t max_jumps_capacity = gdlink::update_jump_state(state, is_on_floor, max_jumps);

    // Surface mode
    // Gravity Relative: "up" follows gravity (the post-tick step sets up_direction from the
    // Gravity brick every tick, grounded or not), moves run in the plane of the surface and jumps push along up.
    // Once any Character Motion3D on the host runs with it, the host stays in this mode.
    const bool surface_relative = c.surface_relative;
    Vector3 up = character->get_up_direction();
    up = up.length_squared() > 0.000001 ? up.normalized() : Vector3(0, 1, 0);
    if (surface_relative) {
        state->set("surface_relative", true);
        state->set("align_to_surface", c.align_to_surface);
        state->set("align_time", c.align_time);
    }

    // Read motion properties
    Vector3 velocity = character->get_velocity();
    const double jump_force = c.jump_force;
    const bool character_add = c.character_add;
    const bool is_jump_executor = c.character_jump;

    // Jump execution
    if (is_jump_executor && gdlink::consume_jump(state, max_jumps_capacity, max_jumps, c.jump_cooldown)) {
        if (surface_relative) {
            velocity = velocity - up * velocity.dot(up) + up * jump_force;
        } else {
            velocity.y = jump_force;
        }
        character->set_velocity(velocity);
    }

    // Clamp input vector
    Vector3 clamped = vector;
    if (c.clamp_input) {
        clamped.x = CLAMP(vector.x, -1.0, 1.0);
        clamped.y = CLAMP(vector.y, -1.0, 1.0);
        clamped.z = CLAMP(vector.z, -1.0, 1.0);
    }

    // Calculate horizontal movement (strip Y)
    Vector3 horizontal_movement = Vector3(clamped.x, 0, clamped.z);
    if (horizontal_movement.length() > 0) { horizontal_movement = horizontal_movement.normalized() * speed; }

    if (surface_relative) {
        // Move in the surface plane: on a wall "forward" can point up the wall.
        if (use_local) { horizontal_movement = character->get_global_transform().basis.xform(horizontal_movement); }
        horizontal_movement -= up * horizontal_movement.dot(up);
        if (horizontal_movement.length() > 0.000001) { horizontal_movement = horizontal_movement.normalized() * speed; }
    } else if (use_local) {
        horizontal_movement = character->get_global_transform().basis.xform(horizontal_movement);
        horizontal_movement.y = 0;
    }

    // Write to character move accumulator
    Dictionary accumulator = state->get("character_move_accumulator").operator Dictionary();

    Dictionary default_entry;
    default_entry["direction"] = Vector3();
    default_entry["max_speed"] = 0.0;
    default_entry["character_add"] = false;

    Variant char_key = Variant(static_cast<Object *>(character));
    Dictionary entry = accumulator.get(char_key, default_entry).operator Dictionary();

    Vector3 new_norm = horizontal_movement.normalized();
    Vector3 current_dir = entry.get("direction", Vector3()).operator Vector3();
    entry["direction"] = current_dir + new_norm;
    entry["last_dir"] = new_norm;  // Track last executor's direction for A+D conflict resolution
    double max_speed = (double)entry.get("max_speed", 0.0);
    entry["max_speed"] = MAX(max_speed, speed);
    bool existing_add = (bool)entry.get("character_add", false);
    entry["character_add"] = existing_add || character_add;

    accumulator[char_key] = entry;
    state->set("character_move_accumulator", accumulator);

    state->set("physics_pending", true);
}

// Main Entry Point

void Motion3DExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *parent = runtime_node->get_parent();
    if (!parent) return;

    Node3D *target_3d = Object::cast_to<Node3D>(parent);
    if (!target_3d) return;

    const gdlink::MotionConfig *config = &config_cache.get(this);
    gdlink::MotionConfig bound;
    if (has_variable_bindings()) {
        // Values bound to variables are resolved here too, so a direct execute() call (no manager tick) sees them.
        bound = *config;
        bound.parse_values(LogicBrick::resolve_variable_bindings(runtime_node, get_properties(), this),
                gdlink::MOTION_3D_DEFAULTS);
        config = &bound;
    }
    const gdlink::MotionConfig &c = *config;
    const int physics_mode = c.physics;
    const int motion_type = c.kind;
    const Vector3 &vector = c.vector;
    const double speed = c.speed;
    const bool use_local = c.use_local;

    // One shared logic tick (GDLinkScheduler): the runtime holds this tick's delta.
    const Variant tick_delta = runtime_node->get("_tick_delta");
    const double delta =
            tick_delta.get_type() == Variant::FLOAT && (double)tick_delta > 0.0 ? (double)tick_delta : 1.0 / 60.0;

    // Verbose logging (verbose=true in brick properties)
    if (c.verbose) {
        String brick_label = String(get_name());
        String space_str = use_local ? "Local" : "World";
        String vec_str = vformat("(%.2f,%.2f,%.2f)", vector.x, vector.y, vector.z);
        bool is_jump = (physics_mode == CHARACTER) && c.character_jump;
        String msg;

        if (is_jump) {
            double jf = c.jump_force;
            int64_t mj = c.max_jumps_saved;
            msg = vformat("[Motion3D] %s | Character jump | force=%.1f max_jumps=%d", brick_label, jf, (int)mj);
        } else if (motion_type == ROTATE) {
            String mode_label = (physics_mode == SIMPLE) ? "Simple"
                    : (physics_mode == FORCE)            ? "Force"
                    : (physics_mode == VELOCITY)         ? "Velocity"
                                                         : "Character";
            msg = vformat("[Motion3D] %s | %s rotate | axis=%s speed=%.1f space=%s", brick_label, mode_label, vec_str,
                    speed, space_str);
        } else {
            String mode_label = (physics_mode == SIMPLE) ? "Simple"
                    : (physics_mode == FORCE)            ? "Force"
                    : (physics_mode == VELOCITY)         ? "Velocity"
                                                         : "Character";
            bool normalize = c.normalize_diagonal;
            msg = vformat("[Motion3D] %s | %s move | dir=%s speed=%.1f space=%s normalize=%s", brick_label, mode_label,
                    vec_str, speed, space_str, normalize ? "true" : "false");
        }

        // also to stdout, for headless runs
        LogicBrick::verbose_log(runtime_node, brick_label, msg);
    }

    // Dispatch
    switch (physics_mode) {
        case SIMPLE:
            if (motion_type == ROTATE) {
                execute_rotate_3d(target_3d, vector, speed, use_local, delta);
            } else {
                gdlink::simple_move<gdlink::Motion3DTraits>(runtime_node, target_3d, c, delta);
            }
            break;

        case FORCE: execute_force_3d(parent, c, delta); break;

        case VELOCITY: execute_velocity_3d(parent, c); break;

        case CHARACTER:
            if (motion_type == ROTATE) {
                execute_rotate_3d(target_3d, vector, speed, use_local, delta);
            } else {
                execute_character_move_3d(runtime_node, target_3d, c, delta);
            }
            break;
        default: break;  // an unknown mode does nothing
    }
}

// Post-tick Character physics (3D)
// surface_mode "Gravity Relative": up follows gravity every tick, moves and friction run in the surface
// plane, gravity pulls along its own direction, and the host's +Y turns to up over align_time.

static const char *PATH_VELOCITY_META = "gdlink_path_linear_velocity";

void Motion3DExecutor::set_planar_velocity_3d(CharacterBody3D *body, bool surface_relative, const Vector3 &movement) {
    Vector3 velocity = body->get_velocity();
    if (surface_relative) {
        Vector3 up = body->get_up_direction();
        Vector3 planar = movement - up * movement.dot(up);
        velocity = planar + up * velocity.dot(up);
    } else {
        velocity.x = movement.x;
        velocity.z = movement.z;
    }
    body->set_velocity(velocity);
}

namespace {

const char *SURFACE_CRAWL_META = "_gdlink_surface_crawl";

bool crawl_ray(CharacterBody3D *body, const Vector3 &from, const Vector3 &to, uint32_t mask, Vector3 *r_normal,
        Vector3 *r_pos = nullptr) {
    Ref<World3D> world = body->get_world_3d();
    if (world.is_null() || !world->get_direct_space_state()) return false;
    TypedArray<RID> exclude;
    exclude.append(body->get_rid());
    Ref<PhysicsRayQueryParameters3D> q = PhysicsRayQueryParameters3D::create(from, to, mask, exclude);
    Dictionary hit = world->get_direct_space_state()->intersect_ray(q);
    if (hit.is_empty()) return false;
    // Crawl on the world, not on other creatures (a pet walking alongside is not a wall).
    Object *collider = hit.get("collider", Variant());
    if (Object::cast_to<CharacterBody3D>(collider) || Object::cast_to<RigidBody3D>(collider)) return false;
    *r_normal = hit["normal"];
    if (r_pos) *r_pos = hit["position"];
    return true;
}

// The nearest surface around the body (a sphere query - rays miss thin things like a pole by a few cm): its normal,
// and the direction from the body to the touching point.
bool side_grip(CharacterBody3D *body, const Vector3 &c, const Vector3 &up, const Vector3 &side, double probe,
        uint32_t mask, Vector3 *r_normal, Vector3 *r_pull) {
    Ref<World3D> world = body->get_world_3d();
    if (world.is_null() || !world->get_direct_space_state()) return false;
    Ref<SphereShape3D> ball;
    ball.instantiate();
    ball->set_radius(probe * 0.75);
    Ref<PhysicsShapeQueryParameters3D> q;
    q.instantiate();
    q->set_shape(ball);
    q->set_transform(Transform3D(Basis(), c));
    q->set_collision_mask(mask);
    TypedArray<RID> exclude;
    exclude.append(body->get_rid());
    q->set_exclude(exclude);
    Dictionary info = world->get_direct_space_state()->get_rest_info(q);
    if (info.is_empty()) return false;
    Object *collider = ObjectDB::get_instance(ObjectID((uint64_t)(int64_t)info.get("collider_id", 0)));
    if (Object::cast_to<CharacterBody3D>(collider) || Object::cast_to<RigidBody3D>(collider)) return false;
    Vector3 point = info["point"];
    Vector3 to = point - c;
    if (to.length() < 1e-4) return false;
    *r_normal = info["normal"];
    *r_pull = to.normalized();
    return true;
}

// A wall the body is pushing against this tick (from move_and_slide's collisions): steep against its up, and the body
// moving into it. Other creatures do not count.
bool pressing_wall(CharacterBody3D *body, const Vector3 &fwd, const Vector3 &up, double wall_angle, Vector3 *r_normal) {
    for (int i = 0; i < body->get_slide_collision_count(); i++) {
        Ref<KinematicCollision3D> col = body->get_slide_collision(i);
        if (col.is_null()) continue;
        Object *collider = col->get_collider();
        if (Object::cast_to<CharacterBody3D>(collider) || Object::cast_to<RigidBody3D>(collider)) continue;
        Vector3 n = col->get_normal();
        if (n.dot(up) < Math::cos(wall_angle) && n.dot(up) > -0.5 && fwd.dot(n) < -0.2) {
            *r_normal = n;
            return true;
        }
    }
    return false;
}

// Gravity mode "Surface" (crawl over any surface and across to another object; gravity
// acts only in a jump). While on a surface, gravity pulls into it; each tick three
// rays find the surface to follow - a wall ahead (turn up onto it), the surface below, and, when nothing is below, the
// face just past an edge (wrap over it) - and the up direction turns toward it at Turn Rate. Jumping away from the
// surface, or nothing near, gives the Gravity brick's vector (world down by default) until the creature touches any
// surface again, which then becomes its floor. The live direction is written back to _gravity_state.vector so
// DynaBones, Spring Bones and ProcMo see it.
Vector3 surface_crawl_gravity(CharacterBody3D *body, Dictionary &gs, double delta) {
    double strength = gs.get("strength", 20.0);
    Vector3 fall = gs.get("fall_vector", gs.get("vector", Vector3(0, -1, 0)));
    fall = fall.length() > 1e-6 ? fall.normalized() : Vector3(0, -1, 0);
    double probe = MAX((double)gs.get("probe", 0.4), 0.02);
    double turn_rate = MAX((double)gs.get("turn_rate", 10.0), 0.0);
    double wall_angle = Math::deg_to_rad((double)gs.get("wall_angle", 35.0));
    uint32_t mask = (uint32_t)(int64_t)gs.get("collision_mask", 1);
    // delta = this logic tick's length (the move covers the whole tick, so the up direction turns for all of it).

    Dictionary cs = body->get_meta(SURFACE_CRAWL_META, Dictionary());
    Vector3 up = cs.get("up", body->get_up_direction());
    up = up.length() > 1e-6 ? up.normalized() : -fall;
    bool air = cs.get("air", false);

    Vector3 vel = body->get_velocity();
    // Something else holds the body off any surface this tick (ProcMo: on a web line, or just let go of it).
    if (body->has_meta("_gdlink_force_air")) {
        if ((bool)body->get_meta("_gdlink_force_air")) air = true;
        body->remove_meta("_gdlink_force_air");
    }
    // Jumped: a strong jump off the surface (over Jump Off speed, 4 m/s) leaves it at once and falls with the brick's
    // vector. A smaller one is a hop: gravity keeps pulling toward the surface, so a creature moving while it hops
    // lands further along the wall or ceiling (hop along a surface, or jump off it); if a hop carries it
    // out of Probe reach, nothing is found below and it falls just the same.
    double jump_off = MAX((double)gs.get("jump_off_speed", 4.0), 0.0);
    if (!air && !body->is_on_floor() && vel.dot(up) > jump_off) air = true;
    Vector3 target = up;
    Vector3 pull;  // set when the surface was found beside the body: gravity points at it rather than straight down
    bool found = false;
    if (air) {
        // Any touch ends the flight: that surface becomes the floor (a wall, a ceiling, the top of a block).
        if (body->get_slide_collision_count() > 0) {
            Ref<KinematicCollision3D> col = body->get_slide_collision(0);
            Object *collider = col.is_valid() ? col->get_collider() : nullptr;
            if (col.is_valid() && !Object::cast_to<CharacterBody3D>(collider) &&
                    !Object::cast_to<RigidBody3D>(collider)) {
                up = col->get_normal().normalized();
                target = up;
                air = false;
                found = true;
            }
        }
    } else {
        Basis b = body->get_global_basis();
        Vector3 fwd = vel - up * vel.dot(up);
        if (fwd.length() < 0.05) {
            fwd = b.get_column(2);
            fwd -= up * fwd.dot(up);
        }
        fwd = fwd.length() > 1e-6 ? fwd.normalized() : Vector3();
        Vector3 c = body->get_global_position() + up * probe * 0.5;
        Vector3 n;
        Vector3 turn_to = cs.get("turn_to", Vector3());
        Vector3 grip_n;
        if (turn_to != Vector3() && up.dot(turn_to) < 0.995 &&
                (crawl_ray(body, c, c - turn_to * probe * 1.5, mask, &n) ||
                        crawl_ray(body, c, c - up * probe * 1.5, mask, &n) ||
                        (fwd != Vector3() &&
                                side_grip(body, c, up, fwd.cross(up).normalized(), probe, mask, &grip_n, &pull)))) {
            // A turn onto a wall or over an edge, once started, finishes (no flicker back) - while that surface, or the
            // one underneath, is still there: past the edge of a ceiling it would pull the creature up into the air.
            target = turn_to;
            found = true;
        } else if (fwd != Vector3() &&
                (crawl_ray(body, c, c + fwd * probe * 0.6, mask, &n) || pressing_wall(body, fwd, up, wall_angle, &n) ||
                        crawl_ray(body, c + fwd.cross(up) * probe * 0.3,
                                c + fwd.cross(up) * probe * 0.3 + fwd * probe * 0.6, mask, &n) ||
                        crawl_ray(body, c - fwd.cross(up) * probe * 0.3,
                                c - fwd.cross(up) * probe * 0.3 + fwd * probe * 0.6, mask, &n)) &&
                n.dot(up) < Math::cos(wall_angle)) {
            // A wall (or a step up) ahead: turn up onto it. Thin things (a pole) can slip between the centre ray and
            // the body, so two side rays and the walls the body is already pressing against count too (else
            // climbing a pole is very hard).
            target = n;
            cs["turn_to"] = n;
            found = true;
        } else if (crawl_ray(body, c, c - up * probe * 1.5, mask, &n)) {
            target = n;  // the surface underneath (slopes, the floor, a wall already climbed)
            cs["turn_to"] = Vector3();
            found = true;
        } else if (fwd != Vector3() && side_grip(body, c, up, fwd.cross(up).normalized(), probe, mask, &n, &pull)) {
            // Nothing straight below but something beside (a thin pole, a beam, the body hanging off a side): keep
            // that surface and pull toward it, so the creature hugs the pole instead of letting go.
            target = n;
            cs["turn_to"] = Vector3();
            found = true;
        } else if (fwd != Vector3() &&
                crawl_ray(body, c + fwd * probe * 0.6 - up * probe, c - fwd * probe * 0.4 - up * probe, mask, &n)) {
            target = n;  // nothing below: the face past the edge - wrap over it
            cs["turn_to"] = n;
            found = true;
        }
        if (!found) air = true;  // walked off into nothing: fall
    }
    if (found && turn_rate > 0.0) {
        double k = MIN(1.0, turn_rate * delta);
        // Normalised lerp: Vector3::slerp asserts on axes that are off unit length by float error.
        Vector3 blended = up * (1.0 - k) + target.normalized() * k;
        up = blended.length() > 1e-3 ? blended.normalized() : target.normalized();
    }
    cs["up"] = air ? -fall : up;
    cs["air"] = air;
    if (air) cs["turn_to"] = Vector3();
    body->set_meta(SURFACE_CRAWL_META, cs);
    Vector3 g = air ? fall * strength : (pull != Vector3() ? pull * strength : -up * strength);
    gs["vector"] = g.normalized();
    gs["fall_vector"] = fall;
    body->set_meta("_gravity_state", gs);
    return g;
}

}  // namespace

Vector3 Motion3DExecutor::surface_gravity_3d(CharacterBody3D *body, Object *state, double delta) {
    Dictionary gravity_state = body->get_meta("_gravity_state", Dictionary());
    if (gravity_state.is_empty() || !(bool)gravity_state.get("active", false)) {
        return Vector3(0, -1, 0) * (double)state->get("gravity");
    }
    String mode = gravity_state.get("mode", "Directional");
    double strength = gravity_state.get("strength", 20.0);
    if (mode == "Surface") return surface_crawl_gravity(body, gravity_state, delta);
    if (mode == "Directional") {
        Vector3 g_vec = gravity_state.get("vector", Vector3(0, -1, 0));
        return g_vec != Vector3() ? g_vec.normalized() * strength : Vector3();
    }
    if (mode == "Point") {
        Node3D *t_node = nullptr;
        if (gravity_state.has("target_node")) {
            t_node = Object::cast_to<Node3D>(gravity_state["target_node"].operator Object *());
        } else if (gravity_state.has("target_path")) {
            t_node = Object::cast_to<Node3D>(body->get_node_or_null(gravity_state["target_path"]));
        }
        if (t_node) {
            Vector3 to_target = t_node->get_global_position() - body->get_global_position();
            double dist = to_target.length();
            if (dist > 0.1 && dist <= (double)gravity_state.get("falloff", 100.0)) {
                return to_target.normalized() * strength;
            }
        }
    }
    return Vector3();  // Zero mode, or a Point target missing / out of range
}

Vector3 Motion3DExecutor::sample_floor_velocity_3d(CharacterBody3D *body) {
    if (!body->is_on_floor()) return Vector3();
    Vector3 up_dir = body->get_up_direction().normalized();
    for (int i = 0; i < body->get_slide_collision_count(); i++) {
        Ref<KinematicCollision3D> collision = body->get_slide_collision(i);
        if (collision.is_null()) continue;
        if (collision->get_normal().dot(up_dir) < 0.1) continue;
        Vector3 vel = collision->get_collider_velocity();
        if (vel.length_squared() > 0.0001) return vel;
        Object *collider = collision->get_collider();
        if (collider && collider->has_meta(PATH_VELOCITY_META)) {
            Variant meta_val = collider->get_meta(PATH_VELOCITY_META);
            if (meta_val.get_type() == Variant::VECTOR3) return meta_val;
            if (meta_val.get_type() == Variant::VECTOR2) {
                Vector2 v2 = meta_val;
                return Vector3(v2.x, 0.0, v2.y);
            }
        }
        break;
    }
    return Vector3();
}

void Motion3DExecutor::resolve_character_physics(Node *runtime_node, double delta) {
    if (!runtime_node) return;
    CharacterBody3D *body = Object::cast_to<CharacterBody3D>(runtime_node->get_parent());
    if (!body) return;
    Object *state = runtime_node->get("_motion_state_3d");
    if (!state) return;

    int64_t current_frame = (int64_t)Engine::get_singleton()->get_process_frames();
    bool already_processed_this_frame = (int64_t)state->get("last_move_frame") == current_frame;
    state->set("jump_cooldown", MAX(0.0, (double)state->get("jump_cooldown") - delta));
    bool surface_relative = (bool)state->get("surface_relative");

    // --- Apply accumulated Character movement ---
    Dictionary accumulator = state->get("character_move_accumulator");
    Variant key = Variant(static_cast<Object *>(body));
    if (accumulator.has(key)) {
        Dictionary entry = accumulator[key];
        Vector3 accumulated_dir = entry.get("direction", Vector3());
        double max_speed = entry.get("max_speed", 0.0);
        if (accumulated_dir.length() > 0.001 && max_speed > 0) {
            set_planar_velocity_3d(body, surface_relative, accumulated_dir.normalized() * max_speed);
            state->set("horizontal_movement_this_frame", true);
        } else {
            // Opposing inputs cancelled (A+D held): the most recently active key wins.
            Vector3 last_dir = entry.get("last_dir", Vector3());
            if (last_dir.length() > 0.01 && max_speed > 0) {
                set_planar_velocity_3d(body, surface_relative, last_dir * max_speed);
                state->set("horizontal_movement_this_frame", true);
            }
        }
    }
    state->set("character_move_accumulator", Dictionary());

    // --- Floating hosts stop when nothing moves them ---
    bool horizontal_move = (bool)state->get("horizontal_movement_this_frame");
    bool is_floating = body->get_motion_mode() == CharacterBody3D::MOTION_MODE_FLOATING;
    if (!already_processed_this_frame && !horizontal_move && is_floating) {
        if (body->get_velocity().length_squared() > 0.01) body->set_velocity(Vector3());
    }
    state->set("horizontal_movement_this_frame", false);

    // --- Gravity ---
    if (surface_relative && !is_floating) {
        Vector3 g = surface_gravity_3d(body, state, delta);
        if (g != Vector3()) {
            // Up switches on the tick the Gravity brick changes, even while standing at the base of a wall, so
            // move_and_slide() evaluates the floor against the new surface.
            body->set_up_direction(-g.normalized());
            if (!body->is_on_floor()) {
                Vector3 cur_g = g * delta;
                Dictionary gravity_state = body->get_meta("_gravity_state", Dictionary());
                if (body->get_velocity().dot(g) > 0) cur_g *= (double)gravity_state.get("fall_multiplier", 1.0);
                body->set_velocity(body->get_velocity() + cur_g);
            }
        }
    } else if (!body->is_on_floor() && !is_floating) {
        bool applied_gravity = false;
        Dictionary gravity_state = body->get_meta("_gravity_state", Dictionary());
        if (!gravity_state.is_empty() && (bool)gravity_state.get("active", false)) {
            applied_gravity = true;
            String mode = gravity_state.get("mode", "Directional");
            double strength = gravity_state.get("strength", 20.0);
            double falloff = gravity_state.get("falloff", 100.0);
            if (mode == "Directional") {
                Vector3 g_vec = gravity_state.get("vector", Vector3(0, -1, 0));
                double fall_mult = gravity_state.get("fall_multiplier", 1.0);
                Vector3 cur_g = g_vec.normalized() * strength * delta;
                if (body->get_velocity().dot(g_vec) > 0) cur_g *= fall_mult;
                body->set_velocity(body->get_velocity() + cur_g);
                if (g_vec != Vector3()) body->set_up_direction(-g_vec.normalized());
            } else if (mode == "Point") {
                Node3D *t_node = nullptr;
                if (gravity_state.has("target_node")) {
                    t_node = Object::cast_to<Node3D>(gravity_state["target_node"].operator Object *());
                } else if (gravity_state.has("target_path")) {
                    t_node = Object::cast_to<Node3D>(body->get_node_or_null(gravity_state["target_path"]));
                }
                if (t_node) {
                    Vector3 to_target = t_node->get_global_position() - body->get_global_position();
                    double dist = to_target.length();
                    if (dist > 0.1) {
                        Vector3 g_dir = to_target.normalized();
                        if (dist <= falloff) {
                            body->set_velocity(body->get_velocity() + g_dir * strength * delta);
                            body->set_up_direction(-g_dir);
                        }
                    }
                }
            }
            // "Zero": no gravity
        }
        if (!applied_gravity) {
            Vector3 velocity = body->get_velocity();
            velocity.y -= (double)state->get("gravity") * delta;  // fall multiplier 1.0 without a Gravity brick
            body->set_velocity(velocity);
            body->set_up_direction(Vector3(0, 1, 0));
        }
    }

    if (body->has_method("set_floor_velocity")) body->call("set_floor_velocity", state->get("floor_velocity_3d"));

    // Always run physics (required for moving platforms)
    gdlink::move_and_slide_for_tick(body, delta);

    if (surface_relative && !is_floating && (bool)state->get("align_to_surface")) {
        Transform3D xform = body->get_global_transform();
        Vector3 current_up = xform.basis.get_column(1).normalized();
        Vector3 up = body->get_up_direction();
        if (current_up.dot(up) < 0.99999) {
            double align_time = state->get("align_time");
            double weight = align_time <= 0.0 ? 1.0 : CLAMP(delta / align_time, 0.0, 1.0);
            Quaternion arc(current_up, up);  // shortest arc keeps the heading as close as possible
            xform.basis = Basis(Quaternion().slerp(arc, weight)) * xform.basis;
            body->set_global_transform(xform);
        }
    }

    Vector3 floor_velocity = sample_floor_velocity_3d(body);
    state->set("floor_velocity_3d", floor_velocity);
    if (body->has_method("set_floor_velocity")) body->call("set_floor_velocity", floor_velocity);

    // --- Friction after the move ---
    if (body->is_on_floor() && !horizontal_move) {
        double friction = 1.0;
        for (int i = 0; i < body->get_slide_collision_count(); i++) {
            Ref<KinematicCollision3D> collision = body->get_slide_collision(i);
            if (collision.is_null()) continue;
            Object *collider = collision->get_collider();
            if (!collider) continue;
            Variant mat_v = collider->get("physics_material_override");  // nil when the collider has no such property
            PhysicsMaterial *mat = Object::cast_to<PhysicsMaterial>(mat_v.operator Object *());
            if (mat) {
                friction = mat->get_friction();
                break;
            }
        }
        double deceleration = friction * 50.0;  // 3D unit scale (50 units/sec^2)
        Vector3 velocity = body->get_velocity();
        if (surface_relative) {
            Vector3 up = body->get_up_direction();
            double along = velocity.dot(up);
            Vector3 planar = (velocity - up * along).move_toward(Vector3(), deceleration * delta);
            velocity = planar + up * along;
        } else {
            velocity.x = Math::move_toward((double)velocity.x, 0.0, deceleration * delta);
            velocity.z = Math::move_toward((double)velocity.z, 0.0, deceleration * delta);
        }
        body->set_velocity(velocity);
    }

    state->set("physics_pending", false);
    state->set("last_move_frame", current_frame);
    if (body->is_on_floor()) {
        state->set("jumps_remaining", state->get("max_jumps_capacity"));
        state->set("jump_count", (int64_t)0);
    }
    if ((bool)state->get("jump_triggered")) state->set("jump_triggered", false);
}

// Post-tick Simple Move apply (3D).
void Motion3DExecutor::resolve_simple_moves(Node *runtime_node, double delta) {
    gdlink::resolve_simple_moves<gdlink::Motion3DTraits>(runtime_node, delta);
}

/**
 * Motion2DExecutor
 *
 * Paths:
 *   - Rotation (Simple + Character): direct rotation property
 *   - Force: apply_central_force / apply_torque on RigidBody2D
 *   - Velocity: linear_velocity / angular_velocity on RigidBody2D
 *   - Simple Move: accumulator write to the runtime's GDLinkMotionState
 *   - Character Move: native accumulator write + jump logic + top-down
 *
 * Physics resolution (gravity, friction, move_and_slide) runs once per logic tick in the
 * post-tick apply at the end of this file; the executor itself only accumulates.
 */

#include "motion2d_executor.h"
#include "../core/brick_schema.h"
#include "motion_core.h"

#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/rigid_body2d.hpp>
#include <godot_cpp/classes/character_body2d.hpp>
#include <godot_cpp/classes/animatable_body2d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/kinematic_collision2d.hpp>
#include <godot_cpp/classes/physics_material.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(Motion2DExecutor) {
    s.id("motion_2d")
            .name("Motion2D")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Movement")
            .menu_slot(101)
            .icon("CharacterBody2D");
    s.menu_tooltip(
            "Moves or rotates a 2D object. Use Simple for direct motion or choose a physics mode for force, velocity, or character movement.");
    s.dimension("2D");
    s.prop_option("physics_mode", "Simple", { "Simple", "Force", "Velocity", "Character" })
            .label("Physics Mode")
            .tooltip(
                    "Simple: direct/non-physics movement. Force/Velocity: RigidBody2D. Character: CharacterBody2D. Use Top-Down here for floating 2D movement with collisions.")
            .hint("option_aliases", gdl_dict({ { "Simple Move", "Simple" } }));
    s.prop_option("motion_type", "move", { "move", "Top-Down", "rotate" })
            .label("Mode")
            .tooltip(
                    "move: translate in X/Y. Top-Down: top-down move surface (best with Character mode; behaves like move in Simple/Velocity). Top-Down switches a CharacterBody2D to floating motion mode and only a move-type Motion2D switches it back - run one (speed 0, vector 0 is fine) when leaving a Top-Down state or the body keeps floating. rotate: 2D rotation uses Z only.")
            .pack_group("group1");
    s.prop_bool("use_local_space", true)
            .label("Local")
            .tooltip("True: Move relative to object's rotation. False: Move in world space.")
            .pack_group("group1");
    s.prop("vector", "vector3", Variant(Vector3(0.0, 0.0, 0.0)))
            .label("Axis")
            .tooltip("move/Top-Down use X and Y. rotate uses Z only for 2D rotation speed (deg/sec).");
    s.prop_float("speed", 100.0)
            .label("Speed")
            .tooltip("Movement speed (pixels/sec) or rotation speed (deg/sec).")
            .min(-10000.0)
            .max(10000.0);
    s.prop_bool("clamp_input", true)
            .label("Clamp")
            .tooltip("Clamp vector X/Y to -1..1 (direction only, speed controls magnitude).")
            .visible_if("motion_type", gdl_array({ "move", "Top-Down" }))
            .visible_if("physics_mode", gdl_array({ "Simple", "Velocity", "Character" }))
            .pack_group("motion_clamp_2d");
    s.prop_bool("normalize_diagonal_speed", true)
            .label("Normalize Diagonals")
            .tooltip("Keeps diagonal movement at the same speed as movement along one axis in Simple mode.")
            .visible_if("motion_type", gdl_array({ "move", "Top-Down" }))
            .visible_if("physics_mode", "Simple");
    s.prop_float("diagonal_speed_factor", 1.0)
            .label("Diagonal Factor")
            .tooltip("Scale diagonal speed (1.0 = same as single direction, 0.7 = slower).")
            .min(0.1)
            .max(1.0)
            .step(0.05)
            .visible_if("motion_type", gdl_array({ "move", "Top-Down" }))
            .visible_if("physics_mode", "Simple");
    s.prop_bool("character_add", false)
            .label("Add Movement")
            .tooltip("Add to existing velocity instead of replacing (CharacterBody2D).")
            .visible_if("motion_type", gdl_array({ "move", "Top-Down" }))
            .visible_if("physics_mode", "Character")
            .pack_group("motion_clamp_2d");
    s.prop_bool("character_jump", false)
            .label("Jump Input")
            .tooltip("Make character jump (CharacterBody2D).")
            .visible_if("motion_type", "move")
            .visible_if("physics_mode", "Character")
            .pack_group("jump2");
    s.prop_float("jump_force", 400.0)
            .label("Jump Frc")
            .tooltip("Jump velocity (pixels/sec) for Character mode.")
            .min(0.0)
            .max(2000.0)
            .visible_if("character_jump", true)
            .visible_if("motion_type", "move")
            .visible_if("physics_mode", "Character")
            .pack_group("jump");
    s.prop_int("max_jumps", 1)
            .label("Max Jumps")
            .tooltip("Maximum jump count (1=single, 2=double, 3=triple... 9999=infinite).")
            .min(1)
            .max(10000)
            .visible_if("character_jump", true)
            .visible_if("motion_type", "move")
            .visible_if("physics_mode", "Character")
            .pack_group("jump");
    s.prop_float("jump_cooldown", 0.05)
            .label("Cooldown")
            .tooltip("Time (seconds) before jumping again (0.0 = instant).")
            .min(0.0)
            .max(5.0)
            .visible_if("character_jump", true)
            .visible_if("motion_type", "move")
            .visible_if("physics_mode", "Character")
            .pack_group("jump2");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log motion mode, vector, and speed each tick (controlled by ladybug button)")
            .hidden();
}

void Motion2DExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &Motion2DExecutor::execute);
    ClassDB::bind_static_method("Motion2DExecutor", D_METHOD("resolve_character_physics", "runtime_node", "delta"),
            &Motion2DExecutor::resolve_character_physics);
    ClassDB::bind_static_method("Motion2DExecutor", D_METHOD("resolve_simple_moves", "runtime_node", "delta"),
            &Motion2DExecutor::resolve_simple_moves);
}

Motion2DExecutor::Motion2DExecutor() { set_brick_type(TYPE_EXECUTOR); }

// Native: Rotation (2D — uses vector.z axis)

void Motion2DExecutor::execute_rotate_2d(Node *target, double speed, double vector_z, double delta) {
    double rotation_amount = Math::deg_to_rad(speed) * delta * vector_z;
    // Node2D and Control both have "rotation" property
    double current = (double)target->get("rotation");
    target->set("rotation", current + rotation_amount);
}

// Native: Force-Based Motion (RigidBody2D)

void Motion2DExecutor::execute_force_2d(Node *target, const gdlink::MotionConfig &c, double delta) {
    RigidBody2D *rigid_body = Object::cast_to<RigidBody2D>(target);
    if (!rigid_body) return;
    const int motion_type = c.kind;
    const Vector3 &vector = c.vector;
    const double speed = c.speed;

    if (motion_type == ROTATE) {
        double torque = c.torque.z;
        if (torque == 0.0) { torque = vector.z * speed * rigid_body->get_mass(); }
        // A force lasts one physics step; scale it to the steps this logic tick covers.
        rigid_body->apply_torque(torque * gdlink::physics_steps_in_tick(rigid_body, delta));
    } else if (motion_type == MOVE) {
        Vector2 force = Vector2(c.force.x, c.force.y);
        if (force.length_squared() < 0.0001) { force = Vector2(vector.x, vector.y) * speed * rigid_body->get_mass(); }
        if (c.use_local) {
            Transform2D t = rigid_body->get_global_transform();
            force = t.columns[0] * force.x + t.columns[1] * force.y;
        }
        rigid_body->apply_central_force(force * gdlink::physics_steps_in_tick(rigid_body, delta));
    }
}

// Native: Velocity-Based Motion (RigidBody2D)

void Motion2DExecutor::execute_velocity_2d(Node *target, const gdlink::MotionConfig &c) {
    RigidBody2D *rigid_body = Object::cast_to<RigidBody2D>(target);
    if (!rigid_body) return;
    const int motion_type = c.kind;
    const Vector3 &vector = c.vector;
    const double speed = c.speed;
    const bool use_local = c.use_local;

    if (motion_type == ROTATE) {
        rigid_body->set_angular_velocity(vector.z * speed);
    } else if (motion_type == MOVE) {
        Vector2 velocity = Vector2(vector.x, vector.y) * speed;
        if (use_local) {
            Transform2D t = rigid_body->get_global_transform();
            velocity = t.columns[0] * velocity.x + t.columns[1] * velocity.y;
        }
        rigid_body->set_linear_velocity(velocity);
    }
}

// Native: Character Move 2D (jump state + accumulator + top-down)
//
// Handles both grounded (platformer) and top-down motion modes.
// Top-Down mode: disables gravity, uses floating motion_mode.

void Motion2DExecutor::execute_character_move_2d(
        Node *runtime_node, Node *target, const gdlink::MotionConfig &c, double delta) {
    CharacterBody2D *character = Object::cast_to<CharacterBody2D>(target);
    if (!character) return;
    const int motion_type = c.kind;
    const Vector3 &vector = c.vector;
    const double speed = c.speed;
    const bool use_local = c.use_local;

    // Get MotionState from runtime
    Variant state_var = runtime_node->get("_motion_state_2d");
    if (state_var.get_type() != Variant::OBJECT) return;
    Object *state = state_var;
    if (!state) return;

    // Jump state management
    bool is_on_floor = character->is_on_floor();
    const int max_jumps = c.max_jumps;
    int64_t max_jumps_capacity = gdlink::update_jump_state(state, is_on_floor, max_jumps);

    // Read motion properties
    Vector2 velocity = character->get_velocity();
    const double jump_force = c.jump_force;
    const bool character_add = c.character_add;
    const bool is_jump_executor = c.character_jump;

    // Jump execution
    if (is_jump_executor && gdlink::consume_jump(state, max_jumps_capacity, max_jumps, c.jump_cooldown)) {
        velocity.y = -Math::abs(jump_force);  // 2D: negative Y is up
        character->set_velocity(velocity);
    }

    // Calculate movement
    Vector2 movement = Vector2(vector.x, vector.y) * speed;

    if (use_local) {
        if (motion_type == TOP_DOWN) {
            // Top-down: full transform rotation
            Transform2D t = character->get_global_transform();
            movement = t.columns[0] * movement.x + t.columns[1] * movement.y;
        } else {
            // Platformer: only horizontal facing direction
            Vector2 local_x_dir = character->get_transform().columns[0].normalized();
            Vector2 local_movement_x = local_x_dir * movement.x;
            movement = Vector2(local_movement_x.x, movement.y);
        }
    }

    // Write to character move accumulator
    Dictionary accumulator = state->get("character_move_accumulator").operator Dictionary();

    Dictionary default_entry;
    default_entry["direction"] = Vector2();
    default_entry["max_speed"] = 0.0;
    default_entry["motion_type"] = motion_type;
    default_entry["character_add"] = false;

    Variant char_key = Variant(static_cast<Object *>(character));
    Dictionary entry = accumulator.get(char_key, default_entry).operator Dictionary();

    Vector2 movement_norm = movement.normalized();
    Vector2 current_dir = entry.get("direction", Vector2()).operator Vector2();
    entry["direction"] = current_dir + movement_norm;
    entry["max_speed"] = MAX((double)entry.get("max_speed", 0.0), speed);
    entry["motion_type"] = motion_type;
    bool existing_add = (bool)entry.get("character_add", false);
    entry["character_add"] = existing_add || character_add;

    accumulator[char_key] = entry;
    state->set("character_move_accumulator", accumulator);

    state->set("physics_pending", true);
}

// Main Entry Point

void Motion2DExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *parent = runtime_node->get_parent();
    if (!parent) return;

    // 2D requires Node2D or Control parent
    if (!Object::cast_to<Node2D>(parent) && !Object::cast_to<Control>(parent)) return;

    const gdlink::MotionConfig *config = &config_cache.get(this);
    gdlink::MotionConfig bound;
    if (has_variable_bindings()) {
        // Values bound to variables are resolved here too, so a direct execute() call (no manager tick) sees them.
        bound = *config;
        bound.parse_values(LogicBrick::resolve_variable_bindings(runtime_node, get_properties(), this),
                gdlink::MOTION_2D_DEFAULTS);
        config = &bound;
    }
    const gdlink::MotionConfig &c = *config;
    const int physics_mode = c.physics;
    const int motion_type = c.kind;

    // One shared logic tick (GDLinkScheduler): the runtime holds this tick's delta.
    const Variant tick_delta = runtime_node->get("_tick_delta");
    const double delta =
            tick_delta.get_type() == Variant::FLOAT && (double)tick_delta > 0.0 ? (double)tick_delta : 1.0 / 60.0;

    // Dispatch
    switch (physics_mode) {
        case SIMPLE:
            if (motion_type == ROTATE) {
                execute_rotate_2d(parent, c.speed, c.vector.z, delta);
            } else {
                gdlink::simple_move<gdlink::Motion2DTraits>(runtime_node, parent, c, delta);
            }
            break;

        case FORCE: execute_force_2d(parent, c, delta); break;

        case VELOCITY: execute_velocity_2d(parent, c); break;

        case CHARACTER: {
            // Top-Down mode: floating physics, no jumping
            gdlink::MotionConfig dispatch = c;
            if (motion_type == TOP_DOWN) {
                dispatch.character_jump = false;

                // Set floating motion mode if not already
                CharacterBody2D *character = Object::cast_to<CharacterBody2D>(parent);
                if (character && character->get_motion_mode() != CharacterBody2D::MOTION_MODE_FLOATING) {
                    character->set_motion_mode(CharacterBody2D::MOTION_MODE_FLOATING);
                }
            } else {
                // Ensure grounded motion mode for non-top-down
                CharacterBody2D *character = Object::cast_to<CharacterBody2D>(parent);
                if (character && character->get_motion_mode() != CharacterBody2D::MOTION_MODE_GROUNDED) {
                    character->set_motion_mode(CharacterBody2D::MOTION_MODE_GROUNDED);
                }
            }

            if (motion_type == ROTATE) {
                execute_rotate_2d(parent, c.speed, c.vector.z, delta);
            } else {
                execute_character_move_2d(runtime_node, parent, dispatch, delta);
            }
            break;
        }
        default: break;  // an unknown mode does nothing
    }
}

// Post-tick apply (2D): Character physics and accumulated Simple Moves, once per logic tick.

namespace {
const char *PATH_VELOCITY_META_2D = "gdlink_path_linear_velocity";
}

Vector2 Motion2DExecutor::sample_floor_velocity_2d(CharacterBody2D *body) {
    if (!body->is_on_floor()) return Vector2();
    Vector2 up_dir = body->get_up_direction().normalized();
    for (int i = 0; i < body->get_slide_collision_count(); i++) {
        Ref<KinematicCollision2D> collision = body->get_slide_collision(i);
        if (collision.is_null()) continue;
        if (collision->get_normal().dot(up_dir) < 0.1) continue;
        Vector2 vel = collision->get_collider_velocity();
        if (vel.length_squared() > 0.0001) return vel;
        Object *collider = collision->get_collider();
        if (collider && collider->has_meta(PATH_VELOCITY_META_2D)) {
            Variant meta_val = collider->get_meta(PATH_VELOCITY_META_2D);
            if (meta_val.get_type() == Variant::VECTOR2) return meta_val;
            if (meta_val.get_type() == Variant::VECTOR3) {
                Vector3 v3 = meta_val;
                return Vector2(v3.x, v3.y);
            }
        }
        break;
    }
    return Vector2();
}

void Motion2DExecutor::resolve_character_physics(Node *runtime_node, double delta) {
    if (!runtime_node) return;
    CharacterBody2D *body = Object::cast_to<CharacterBody2D>(runtime_node->get_parent());
    if (!body) return;
    Object *state = runtime_node->get("_motion_state_2d");
    if (!state) return;

    const int64_t current_frame = (int64_t)Engine::get_singleton()->get_process_frames();
    const bool already_processed_this_frame = (int64_t)state->get("last_move_frame") == current_frame;
    state->set("jump_cooldown", MAX(0.0, (double)state->get("jump_cooldown") - delta));

    // --- Apply accumulated Character movement ---
    Dictionary accumulator = state->get("character_move_accumulator");
    Variant key = Variant(static_cast<Object *>(body));
    if (accumulator.has(key)) {
        Dictionary entry = accumulator[key];
        Vector2 accumulated_dir = entry.get("direction", Vector2());
        double max_speed = entry.get("max_speed", 0.0);
        int64_t motion_type = entry.get("motion_type", (int64_t)MOVE);
        bool character_add = entry.get("character_add", false);
        if (accumulated_dir.length() > 0.001 && max_speed > 0) {
            Vector2 final_movement = accumulated_dir.normalized() * max_speed;
            Vector2 velocity = body->get_velocity();
            if (character_add) {
                velocity.x = final_movement.x;
                if (motion_type == TOP_DOWN) velocity.y = final_movement.y;
            } else if (motion_type == TOP_DOWN) {
                velocity = final_movement;
            } else {
                velocity.x = final_movement.x;
                if (Math::abs(final_movement.y) > 0.0001) velocity.y = final_movement.y;
            }
            body->set_velocity(velocity);
            state->set("horizontal_movement_this_frame", true);
        }
    }
    state->set("character_move_accumulator", Dictionary());

    // --- Floating hosts stop when nothing moves them ---
    const bool horizontal_move = (bool)state->get("horizontal_movement_this_frame");
    const bool is_floating = body->get_motion_mode() == CharacterBody2D::MOTION_MODE_FLOATING;
    if (!already_processed_this_frame && !horizontal_move && is_floating) {
        if (body->get_velocity().length_squared() > 0.01) body->set_velocity(Vector2());
    }
    state->set("horizontal_movement_this_frame", false);

    // --- Gravity ---
    if (!body->is_on_floor() && !is_floating) {
        bool applied_gravity = false;
        Dictionary gravity_state = body->get_meta("_gravity_state", Dictionary());
        if (!gravity_state.is_empty() && (bool)gravity_state.get("active", false)) {
            applied_gravity = true;
            String mode = gravity_state.get("mode", "Directional");
            double strength = gravity_state.get("strength", 980.0);
            double falloff = gravity_state.get("falloff", 100.0);
            if (mode == "Directional") {
                Vector3 g_vec_3d = gravity_state.get("vector", Vector3(0, 1, 0));
                Vector2 g_vec(g_vec_3d.x, g_vec_3d.y);
                double fall_mult = gravity_state.get("fall_multiplier", 1.0);
                Vector2 cur_g = g_vec.normalized() * strength * delta;
                if (body->get_velocity().dot(g_vec) > 0) cur_g *= fall_mult;
                body->set_velocity(body->get_velocity() + cur_g);
                if (g_vec != Vector2()) body->set_up_direction(-g_vec.normalized());
            } else if (mode == "Point") {
                Node2D *t_node = nullptr;
                if (gravity_state.has("target_node")) {
                    t_node = Object::cast_to<Node2D>(gravity_state["target_node"].operator Object *());
                } else if (gravity_state.has("target_path")) {
                    t_node = Object::cast_to<Node2D>(body->get_node_or_null(gravity_state["target_path"]));
                }
                if (t_node) {
                    Vector2 to_target = t_node->get_global_position() - body->get_global_position();
                    double dist = to_target.length();
                    if (dist > 0.1) {
                        Vector2 g_dir = to_target.normalized();
                        if (dist <= falloff) {
                            body->set_velocity(body->get_velocity() + g_dir * strength * delta);
                            body->set_up_direction(-g_dir);
                        }
                    }
                }
            }
            // "Zero" (and unknown modes): no gravity.
        }
        if (!applied_gravity) {
            Vector2 velocity = body->get_velocity();
            velocity.y += (double)state->get("gravity") * delta;
            body->set_velocity(velocity);
            body->set_up_direction(Vector2(0, -1));
        }
    }

    // --- Move (always, for moving platforms) ---
    if (body->has_method("set_floor_velocity")) body->call("set_floor_velocity", state->get("floor_velocity_2d"));
    gdlink::move_and_slide_for_tick(body, delta);
    Vector2 floor_velocity = sample_floor_velocity_2d(body);
    state->set("floor_velocity_2d", floor_velocity);
    if (body->has_method("set_floor_velocity")) body->call("set_floor_velocity", floor_velocity);

    // --- Floor friction after the move ---
    if (body->is_on_floor() && !horizontal_move) {
        double friction = 1.0;
        for (int i = 0; i < body->get_slide_collision_count(); i++) {
            Ref<KinematicCollision2D> collision = body->get_slide_collision(i);
            if (collision.is_null()) continue;
            Object *collider = collision->get_collider();
            if (!collider) continue;
            Ref<PhysicsMaterial> mat = collider->get("physics_material_override");
            if (mat.is_valid()) {
                friction = mat->get_friction();
                break;
            }
        }
        double deceleration = friction * 500.0;  // 2D pixel scale (500 pixels/s^2)
        Vector2 velocity = body->get_velocity();
        velocity.x = (real_t)Math::move_toward((double)velocity.x, 0.0, deceleration * delta);
        body->set_velocity(velocity);
    }

    state->set("physics_pending", false);
    state->set("last_move_frame", current_frame);
    const bool jump_triggered = (bool)state->get("jump_triggered");
    if (body->is_on_floor() && !jump_triggered) {
        state->set("jumps_remaining", state->get("max_jumps_capacity"));
        state->set("jump_count", 0);
    }
    if (jump_triggered) state->set("jump_triggered", false);
}

void Motion2DExecutor::resolve_simple_moves(Node *runtime_node, double delta) {
    gdlink::resolve_simple_moves<gdlink::Motion2DTraits>(runtime_node, delta);
}

// What Motion2D and Motion3D share: Simple Move (direct, or accumulated and resolved once per tick) and the jump
// bookkeeping of Character mode. A traits type names a dimension's types and its one real difference here, how a
// move in the target's own axes is turned into a parent/world move. Rotation, Force, Velocity and Character physics
// differ between the dimensions and stay in each executor.

#ifndef GDLINK_MOTION_CORE_H
#define GDLINK_MOTION_CORE_H

#include "motion_config.h"

#include <godot_cpp/classes/animatable_body2d.hpp>
#include <godot_cpp/classes/animatable_body3d.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

namespace godot {
namespace gdlink {

struct Motion2DTraits {
    using Vec = Vector2;
    using Body = Node2D;
    using AnimatableBody = AnimatableBody2D;
    static constexpr const char *STATE = "_motion_state_2d";  // the runtime's GDLinkMotionState for 2D

    static Vec from_vector(const Vector3 &p_v) { return Vec(p_v.x, p_v.y); }
    static Vec clamp_unit(Vec p_v) {
        p_v.x = CLAMP(p_v.x, -1.0, 1.0);
        p_v.y = CLAMP(p_v.y, -1.0, 1.0);
        return p_v;
    }
    // 2D Local: the node's own (parent-relative) transform.
    static Vec local_move(Body *p_node, const Vec &p_move) {
        const Transform2D t = p_node->get_transform();
        return t.columns[0] * p_move.x + t.columns[1] * p_move.y;
    }
};

struct Motion3DTraits {
    using Vec = Vector3;
    using Body = Node3D;
    using AnimatableBody = AnimatableBody3D;
    static constexpr const char *STATE = "_motion_state_3d";

    static Vec from_vector(const Vector3 &p_v) { return p_v; }
    static Vec clamp_unit(Vec p_v) {
        p_v.x = CLAMP(p_v.x, -1.0, 1.0);
        p_v.y = CLAMP(p_v.y, -1.0, 1.0);
        p_v.z = CLAMP(p_v.z, -1.0, 1.0);
        return p_v;
    }
    // 3D Local: the node's global basis.
    static Vec local_move(Body *p_node, const Vec &p_move) {
        return p_node->get_global_transform().basis.xform(p_move);
    }
};

// Moves p_node by p_move this tick. An AnimatableBody (and its AnimatableBody children) also reports the move as its
// constant linear velocity, so a body standing on it rides along.
template <typename T>
inline void move_simple_target(typename T::Body *p_node, const typename T::Vec &p_move, double p_delta) {
    p_node->set_global_position(p_node->get_global_position() + p_move);
    if (typename T::AnimatableBody *body = Object::cast_to<typename T::AnimatableBody>(p_node)) {
        body->set_constant_linear_velocity(p_move / p_delta);
        for (int c = 0; c < body->get_child_count(); c++) {
            if (typename T::AnimatableBody *child = Object::cast_to<typename T::AnimatableBody>(body->get_child(c))) {
                child->set_constant_linear_velocity(p_move / p_delta);
            }
        }
    }
}

// Simple Move. Normalize Diagonals off: the target moves at once. On: the move is added to the runtime's accumulator
// (one entry per target, global and local apart) and resolve_simple_moves applies the sum once per tick, so two bricks
// pressing diagonally move at one speed (times Diagonal Factor), not at their sum.
template <typename T>
inline void simple_move(Node *p_runtime, Node *p_target, const MotionConfig &p_c, double p_delta) {
    using Vec = typename T::Vec;
    Vec clamped = T::from_vector(p_c.vector);
    if (p_c.clamp_input) clamped = T::clamp_unit(clamped);
    if (clamped.length() == 0) return;

    if (!p_c.normalize_diagonal) {
        typename T::Body *node = Object::cast_to<typename T::Body>(p_target);
        if (!node) return;
        Vec move = clamped.normalized() * p_c.speed * p_delta;
        if (p_c.use_local) move = T::local_move(node, move);
        move_simple_target<T>(node, move, p_delta);
        return;
    }

    Variant state_var = p_runtime->get(T::STATE);
    if (state_var.get_type() != Variant::OBJECT) return;
    Object *state = state_var;
    if (!state) return;

    Dictionary accumulator = state->get("simple_move_accumulator").operator Dictionary();
    const Vec movement_dir = clamped.normalized();

    Dictionary default_entry;
    default_entry["global"] = Vec();
    default_entry["local"] = Vec();
    default_entry["max_speed_global"] = 0.0;
    default_entry["max_speed_local"] = 0.0;
    default_entry["diag_factor_global"] = 1.0;
    default_entry["diag_factor_local"] = 1.0;

    // One entry per target node.
    const Variant target_key = Variant(static_cast<Object *>(p_target));
    Dictionary entry = accumulator.get(target_key, default_entry).operator Dictionary();

    const char *vec_key = p_c.use_local ? "local" : "global";
    const char *speed_key = p_c.use_local ? "max_speed_local" : "max_speed_global";
    const char *factor_key = p_c.use_local ? "diag_factor_local" : "diag_factor_global";
    const Vec sum = entry.get(vec_key, Vec()).operator Vec();
    entry[vec_key] = sum + movement_dir * p_c.speed;
    entry[speed_key] = MAX((double)entry.get(speed_key, 0.0), p_c.speed);
    entry[factor_key] = MIN((double)entry.get(factor_key, 1.0), p_c.diagonal_factor);

    accumulator[target_key] = entry;
    state->set("simple_move_accumulator", accumulator);
}

// Post-tick: applies and clears the accumulated Simple Moves of every target of this dimension.
template <typename T> inline void resolve_simple_moves(Node *p_runtime, double p_delta) {
    using Vec = typename T::Vec;
    if (!p_runtime) return;
    Object *state = p_runtime->get(T::STATE);
    if (!state) return;
    Dictionary accumulator = state->get("simple_move_accumulator");
    if (p_delta > 0.0) {
        Array keys = accumulator.keys();
        for (int k = 0; k < keys.size(); k++) {
            typename T::Body *target = Object::cast_to<typename T::Body>(keys[k].operator Object *());
            if (!target) continue;
            Dictionary entry = accumulator[keys[k]];
            for (int pass = 0; pass < 2; pass++) {
                const bool local = pass == 1;
                Vec vec = entry.get(local ? "local" : "global", Vec());
                double max_speed = entry.get(local ? "max_speed_local" : "max_speed_global", 0.0);
                if (!(vec.length() > 0.0001 && max_speed > 0.0)) continue;
                double applied_speed = max_speed;
                if (vec.length() > max_speed + 0.0001)
                    applied_speed *= (double)entry.get(local ? "diag_factor_local" : "diag_factor_global", 1.0);
                Vec move = vec.normalized() * applied_speed * p_delta;
                if (local) move = T::local_move(target, move);
                move_simple_target<T>(target, move, p_delta);
            }
        }
    }
    accumulator.clear();  // the same Dictionary the runtime holds
}

// Character mode, every tick: the jump count the host's Character bricks allow (the largest Max Jumps among them),
// refilled on landing. Returns that capacity.
inline int64_t update_jump_state(Object *p_state, bool p_on_floor, int p_max_jumps) {
    int64_t capacity = (int64_t)p_state->get("max_jumps_capacity");
    int64_t jumps_remaining = (int64_t)p_state->get("jumps_remaining");
    const bool was_on_floor = (bool)p_state->get("was_on_floor");
    const int64_t previous_capacity = capacity;

    // Several Character bricks may set different Max Jumps: the largest counts.
    capacity = MAX(capacity, (int64_t)p_max_jumps);
    p_state->set("max_jumps_capacity", capacity);

    if (capacity != previous_capacity) {
        if (p_on_floor) {
            jumps_remaining = capacity;
            p_state->set("jump_count", (int64_t)0);
        } else {
            jumps_remaining = MAX(jumps_remaining, capacity);
        }
        p_state->set("jumps_remaining", jumps_remaining);
    }

    // Landing: touching the floor after being airborne refills the jumps.
    if (p_on_floor && !was_on_floor) {
        p_state->set("jumps_remaining", capacity);
        p_state->set("jump_count", (int64_t)0);
        p_state->set("jump_triggered", false);
    }
    p_state->set("was_on_floor", p_on_floor);
    return capacity;
}

// A Jump Input brick: whether a jump starts now (a jump left and the cooldown over). If so, the jump is counted and the
// cooldown starts; the caller sets the jump velocity.
inline bool consume_jump(Object *p_state, int64_t p_capacity, int p_max_jumps, double p_cooldown) {
    const int64_t capacity = MAX(p_capacity, (int64_t)p_max_jumps);
    p_state->set("max_jumps_capacity", capacity);
    const double cooldown_left = (double)p_state->get("jump_cooldown");
    const int64_t jumps_remaining = (int64_t)p_state->get("jumps_remaining");
    if (!(jumps_remaining > 0 && cooldown_left <= 0.0)) return false;
    p_state->set("jumps_remaining", jumps_remaining - 1);
    p_state->set("jump_count", capacity - (jumps_remaining - 1));
    p_state->set("jump_triggered", true);
    p_state->set("jump_cooldown", p_cooldown);
    return true;
}

}  // namespace gdlink
}  // namespace godot

#endif  // GDLINK_MOTION_CORE_H

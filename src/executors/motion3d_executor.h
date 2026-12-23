/**
 * Motion3DExecutor
 *
 * 3D physics motion executor. Modes:
 *   - Rotation (Simple + Character): direct rotate_x/y/z
 *   - Force: apply_central_force / apply_torque on RigidBody3D
 *   - Velocity: linear_velocity / angular_velocity on RigidBody3D
 *   - Simple Move: accumulator write to the runtime's GDLinkMotionState
 *   - Character Move: native accumulator write + jump logic
 *
 * Physics resolution (gravity, friction, move_and_slide) runs once per logic tick in the
 * post-tick apply below; the executor itself only accumulates.
 */

#ifndef MOTION3D_EXECUTOR_H
#define MOTION3D_EXECUTOR_H

#include "../core/brick_config.h"
#include "../core/logic_brick.h"
#include "motion_config.h"

namespace godot {

class Node3D;
class CharacterBody3D;
class AnimatableBody3D;

class Motion3DExecutor : public LogicBrick {
    GDCLASS(Motion3DExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    enum PhysicsMode { SIMPLE = 0, FORCE = 1, VELOCITY = 2, CHARACTER = 3 };
    enum MotionType { MOVE = 0, ROTATE = 1, TOP_DOWN = 2 };

    gdlink::BrickConfigCache<gdlink::Motion3DConfig> config_cache;

    static void execute_rotate_3d(Node3D *target, const Vector3 &vector, double speed, bool use_local, double delta);
    static void execute_force_3d(Node *target, const gdlink::MotionConfig &c, double delta);
    static void execute_velocity_3d(Node *target, const gdlink::MotionConfig &c);
    static void execute_character_move_3d(
            Node *runtime_node, Node3D *target, const gdlink::MotionConfig &c, double delta);
    static Vector3 surface_gravity_3d(CharacterBody3D *body, Object *state, double delta);
    static void set_planar_velocity_3d(CharacterBody3D *body, bool surface_relative, const Vector3 &movement);
    static Vector3 sample_floor_velocity_3d(CharacterBody3D *body);

public:
    // Post-tick Character physics for a CharacterBody3D host. Called once per tick after the brick pipeline.
    static void resolve_character_physics(Node *runtime_node, double delta);
    // Simple Move accumulators (global and local) for every 3D target, AnimatableBody3D velocity.
    static void resolve_simple_moves(Node *runtime_node, double delta);

    Motion3DExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // MOTION3D_EXECUTOR_H

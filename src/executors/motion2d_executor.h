/**
 * Motion2DExecutor
 *
 * 2D physics motion executor. Modes:
 *   - Rotation (Simple + Character): direct rotation property
 *   - Force: apply_central_force / apply_torque on RigidBody2D
 *   - Velocity: linear_velocity / angular_velocity on RigidBody2D
 *   - Simple Move: accumulator write to the runtime's GDLinkMotionState
 *   - Character Move: native accumulator write + jump logic + top-down
 *
 * Physics resolution (gravity, friction, move_and_slide) runs once per logic tick in the
 * post-tick apply below; the executor itself only accumulates.
 */

#ifndef MOTION2D_EXECUTOR_H
#define MOTION2D_EXECUTOR_H

#include "../core/brick_config.h"
#include "../core/logic_brick.h"
#include "motion_config.h"

namespace godot {

class Node2D;
class CharacterBody2D;

class Motion2DExecutor : public LogicBrick {
    GDCLASS(Motion2DExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    enum PhysicsMode { SIMPLE = 0, FORCE = 1, VELOCITY = 2, CHARACTER = 3 };
    enum MotionType { MOVE = 0, ROTATE = 1, TOP_DOWN = 2 };

    gdlink::BrickConfigCache<gdlink::Motion2DConfig> config_cache;

    static void execute_rotate_2d(Node *target, double speed, double vector_z, double delta);
    static void execute_force_2d(Node *target, const gdlink::MotionConfig &c, double delta);
    static void execute_velocity_2d(Node *target, const gdlink::MotionConfig &c);
    static void execute_character_move_2d(
            Node *runtime_node, Node *target, const gdlink::MotionConfig &c, double delta);

public:
    Motion2DExecutor();

    void execute(Node *runtime_node);

    // Post-tick apply. Run once per logic tick after the brick pipeline.
    // resolve_character_physics: accumulated Character movement, floating stop, gravity
    // (Directional/Point/Zero/default),
    //   floor velocity, move_and_slide, floor friction, jump reset, for a CharacterBody2D host.
    // resolve_simple_moves: Simple Move accumulators (global and local) for every 2D target, AnimatableBody2D velocity.
    static void resolve_character_physics(Node *runtime_node, double delta);
    static void resolve_simple_moves(Node *runtime_node, double delta);
    static Vector2 sample_floor_velocity_2d(CharacterBody2D *body);
    void execute_action(Node *context) override { execute(context); }
};

}  // namespace godot

#endif  // MOTION2D_EXECUTOR_H

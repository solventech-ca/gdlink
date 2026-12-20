/**
 * GravityExecutor
 *
 * Sets a persistent _gravity_state metadata dict on the owner node.
 * The physics pipeline (Motion post-tick / CharacterBody3D) reads this
 * each tick to override direction, strength, and falloff.
 *
 * Modes: Directional, Point, Surface, Zero, Restore
 */

#ifndef GRAVITY_EXECUTOR_H
#define GRAVITY_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class GravityExecutor : public LogicBrick {
    GDCLASS(GravityExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    GravityExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // GRAVITY_EXECUTOR_H

/**
 * VisibilityExecutor
 *
 * Sets visibility on Node3D, Node2D, or Control nodes.
 */

#ifndef VISIBILITY_EXECUTOR_H
#define VISIBILITY_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class VisibilityExecutor : public LogicBrick {
    GDCLASS(VisibilityExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    VisibilityExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // VISIBILITY_EXECUTOR_H

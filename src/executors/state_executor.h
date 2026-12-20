/**
 * StateExecutor
 *
 * Manages state transitions using the 30-bit state mask system.
 * Modes: Set State, Add State, Remove State, Change State
 *
 */

#ifndef STATE_EXECUTOR_H
#define STATE_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class StateExecutor : public LogicBrick {
    GDCLASS(StateExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    StateExecutor();

    void execute(Node *runtime_node);
    void _on_tick() override;
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // STATE_EXECUTOR_H

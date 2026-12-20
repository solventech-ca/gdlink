/**
 * TimerExecutor - controls a typed Timer variable.
 * Operations: Start, Stop, Pause, Resume, Reset, Capture
 */

#ifndef TIMER_EXECUTOR_H
#define TIMER_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class TimerExecutor : public LogicBrick {
    GDCLASS(TimerExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    TimerExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
    void _on_tick() override {}
};

} // namespace godot

#endif // TIMER_EXECUTOR_H

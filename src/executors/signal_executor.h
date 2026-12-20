#ifndef SIGNAL_EXECUTOR_H
#define SIGNAL_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class SignalExecutor : public LogicBrick {
    GDCLASS(SignalExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    SignalExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // SIGNAL_EXECUTOR_H

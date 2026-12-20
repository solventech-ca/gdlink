#ifndef WINDOW_EXECUTOR_H
#define WINDOW_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class WindowExecutor : public LogicBrick {
    GDCLASS(WindowExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    WindowExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // WINDOW_EXECUTOR_H

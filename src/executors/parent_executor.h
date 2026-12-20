#ifndef PARENT_EXECUTOR_H
#define PARENT_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class ParentExecutor : public LogicBrick {
    GDCLASS(ParentExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    ParentExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // PARENT_EXECUTOR_H

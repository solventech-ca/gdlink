#ifndef GROUP_EXECUTOR_H
#define GROUP_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class GroupExecutor : public LogicBrick {
    GDCLASS(GroupExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    GroupExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // GROUP_EXECUTOR_H

#ifndef MESSAGE_EXECUTOR_H
#define MESSAGE_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class MessageExecutor : public LogicBrick {
    GDCLASS(MessageExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    MessageExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // MESSAGE_EXECUTOR_H

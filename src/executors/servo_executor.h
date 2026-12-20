#ifndef SERVO_EXECUTOR_H
#define SERVO_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class ServoExecutor : public LogicBrick {
    GDCLASS(ServoExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    ServoExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // SERVO_EXECUTOR_H

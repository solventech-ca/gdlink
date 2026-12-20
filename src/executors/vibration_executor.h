#ifndef VIBRATION_EXECUTOR_H
#define VIBRATION_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class VibrationExecutor : public LogicBrick {
    GDCLASS(VibrationExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    VibrationExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // VIBRATION_EXECUTOR_H

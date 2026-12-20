#ifndef SPRINGARM3D_EXECUTOR_H
#define SPRINGARM3D_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class SpringArm3DExecutor : public LogicBrick {
    GDCLASS(SpringArm3DExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    SpringArm3DExecutor();

    void execute(Node *runtime_node);
    void _on_tick() override;
    void _notification(int p_what) override;
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // SPRINGARM3D_EXECUTOR_H

#ifndef UI_VISIBILITY_EXECUTOR_H
#define UI_VISIBILITY_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class UIVisibilityExecutor : public LogicBrick {
    GDCLASS(UIVisibilityExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    UIVisibilityExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // UI_VISIBILITY_EXECUTOR_H

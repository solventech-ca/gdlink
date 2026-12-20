#ifndef EDIT_OBJECT_EXECUTOR_H
#define EDIT_OBJECT_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class EditObjectExecutor : public LogicBrick {
    GDCLASS(EditObjectExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    EditObjectExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // EDIT_OBJECT_EXECUTOR_H

#ifndef RANDOM_EXECUTOR_H
#define RANDOM_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class RandomExecutor : public LogicBrick {
    GDCLASS(RandomExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    RandomExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // RANDOM_EXECUTOR_H

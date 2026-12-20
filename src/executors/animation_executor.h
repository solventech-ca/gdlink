#ifndef ANIMATION_EXECUTOR_H
#define ANIMATION_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class AnimationExecutor : public LogicBrick {
    GDCLASS(AnimationExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    AnimationExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // ANIMATION_EXECUTOR_H

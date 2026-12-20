#ifndef GAME_EXECUTOR_H
#define GAME_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class GameExecutor : public LogicBrick {
    GDCLASS(GameExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    GameExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // GAME_EXECUTOR_H

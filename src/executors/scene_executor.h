/**
 * SceneExecutor
 *
 * Manages scene loading and transitions.
 * Modes: Load Scene, Reload Current, Quit Game
 *
 */

#ifndef SCENE_EXECUTOR_H
#define SCENE_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class SceneExecutor : public LogicBrick {
    GDCLASS(SceneExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    SceneExecutor();

    void execute(Node *context_node);
    void _on_tick() override;
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // SCENE_EXECUTOR_H

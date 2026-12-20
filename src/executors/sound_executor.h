#ifndef SOUND_EXECUTOR_H
#define SOUND_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class SoundExecutor : public LogicBrick {
    GDCLASS(SoundExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    SoundExecutor();

    void execute(Node *runtime_node);
    void _on_tick() override;
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // SOUND_EXECUTOR_H

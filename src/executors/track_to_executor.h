#ifndef TRACK_TO_EXECUTOR_H
#define TRACK_TO_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class TrackToExecutor : public LogicBrick {
    GDCLASS(TrackToExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    String warned_missing_target; // warn once per missing target name, not every tick

public:
    TrackToExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // TRACK_TO_EXECUTOR_H

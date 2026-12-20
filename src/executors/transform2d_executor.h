/**
 * Transform2DExecutor
 *
 * 2D transform operations: Set, Animate, Ping-Pong
 * Location/Rotation/Scale channels with axis filtering.
 * Supports Node2D and Control targets.
 */

#ifndef TRANSFORM_2D_EXECUTOR_H
#define TRANSFORM_2D_EXECUTOR_H

#include "../core/brick_config.h"
#include "../core/logic_brick.h"
#include "transform_config.h"

namespace godot {

class Transform2DExecutor : public LogicBrick {
    GDCLASS(Transform2DExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    String warned_missing_target; // warn once per missing target_node, not every tick
    gdlink::BrickConfigCache<gdlink::Transform2DConfig> config_cache;

public:
    Transform2DExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // TRANSFORM_2D_EXECUTOR_H

/**
 * Transform3DExecutor
 *
 * 3D transform operations: Set, Animate, Ping-Pong
 * Location/Rotation/Scale channels with axis filtering.
 */

#ifndef TRANSFORM3D_EXECUTOR_H
#define TRANSFORM3D_EXECUTOR_H

#include "../core/brick_config.h"
#include "../core/logic_brick.h"
#include "transform_config.h"

namespace godot {

class Transform3DExecutor : public LogicBrick {
    GDCLASS(Transform3DExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    String warned_missing_target; // warn once per missing target_node, not every tick
    gdlink::BrickConfigCache<gdlink::Transform3DConfig> config_cache;

public:
    Transform3DExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // TRANSFORM3D_EXECUTOR_H

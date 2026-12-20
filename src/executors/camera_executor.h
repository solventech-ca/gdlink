/**
 * CameraExecutor
 *
 * Camera operations:
 *   Set Active, Set FOV (3D), Set Zoom (2D), Set Offset (2D)
 *   With optional tween transitions.
 */

#ifndef CAMERA_EXECUTOR_H
#define CAMERA_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class CameraExecutor : public LogicBrick {
    GDCLASS(CameraExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
public:
    CameraExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // CAMERA_EXECUTOR_H

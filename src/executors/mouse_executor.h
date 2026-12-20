/**
 * MouseExecutor - cursor visibility and mouse look.
 *
 * Modes: Cursor Visibility, Mouse Look ("FPS Look" is accepted as another name for Mouse Look).
 */

#ifndef MOUSE_EXECUTOR_H
#define MOUSE_EXECUTOR_H

#include "../core/brick_config.h"
#include "../core/logic_brick.h"
#include "mouse_config.h"

namespace godot {

class MouseExecutor : public LogicBrick {
    GDCLASS(MouseExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    gdlink::BrickConfigCache<gdlink::MouseConfig> config_cache;

public:
    MouseExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // MOUSE_EXECUTOR_H

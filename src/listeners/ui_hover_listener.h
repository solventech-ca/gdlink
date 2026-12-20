/**
 * UIHoverListener
 *
 * Detects mouse hover over a target Control node.
 * Reads the runtime's ui_state dictionary (filled from the Control's signals).
 */

#ifndef UI_HOVER_LISTENER_H
#define UI_HOVER_LISTENER_H

#include "../core/logic_brick.h"

namespace godot {

class UIHoverListener : public LogicBrick {
    GDCLASS(UIHoverListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    Node *_cached_runtime_node;

public:
    UIHoverListener();
    ~UIHoverListener() override;

    bool evaluate();

    void _on_tick() override;
};

} // namespace godot

#endif // UI_HOVER_LISTENER_H

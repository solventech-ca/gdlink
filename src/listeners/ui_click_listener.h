/**
 * UIClickListener
 *
 * Detects mouse button clicks on a target Control node.
 * Reads the runtime's ui_state dictionary (filled from the Control's signals).
 */

#ifndef UI_CLICK_LISTENER_H
#define UI_CLICK_LISTENER_H

#include "../core/logic_brick.h"

namespace godot {

class UIClickListener : public LogicBrick {
    GDCLASS(UIClickListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    Node *_cached_runtime_node;

public:
    UIClickListener();
    ~UIClickListener() override;

    bool evaluate();

    void _on_tick() override;
};

} // namespace godot

#endif // UI_CLICK_LISTENER_H

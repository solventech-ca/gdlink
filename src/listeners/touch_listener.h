/**
 * TouchListener
 *
 * Evaluates touch/screen input: Tap, Press, Release, Swipe, Pinch.
 * Reads the runtime's touch_state dictionary (filled by GDLinkRuntimeInput::capture_input).
 */

#ifndef TOUCH_LISTENER_H
#define TOUCH_LISTENER_H

#include "../core/logic_brick.h"

namespace godot {

class TouchListener : public LogicBrick {
    GDCLASS(TouchListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    Node *_cached_runtime_node;

    // State tracking for "While Active" persistence (Swipe/Pinch hold suppression)
    bool _was_active;

public:
    TouchListener();
    ~TouchListener() override;

    bool evaluate();
    void reset_state();

    void _on_tick() override;
};

} // namespace godot

#endif // TOUCH_LISTENER_H

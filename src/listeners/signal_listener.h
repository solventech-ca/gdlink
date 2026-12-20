/**
 * SignalListener
 *
 * Monitors Godot signal triggers via the runtime's signal_triggers dictionary.
 * The runtime connects the signals (GDLinkRuntimeInput::setup_signal_listeners); this listener
 * reads and clears the one-shot latch each tick.
 */

#ifndef SIGNAL_LISTENER_H
#define SIGNAL_LISTENER_H

#include "../core/logic_brick.h"

namespace godot {

class SignalListener : public LogicBrick {
    GDCLASS(SignalListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    Node *_cached_runtime_node;

public:
    SignalListener();
    ~SignalListener() override;

    bool evaluate();
    void _on_tick() override;
};

} // namespace godot

#endif // SIGNAL_LISTENER_H

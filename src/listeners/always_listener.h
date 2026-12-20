/**
 * AlwaysListener
 *
 * Always listener that provides constant activation.
 * - First evaluation always triggers
 * - Continuous mode (use_pulse_mode=false): triggers every frame
 * - Pulse mode (use_pulse_mode=true): triggers based on frequency (skipped ticks)
 */

#ifndef ALWAYS_LISTENER_H
#define ALWAYS_LISTENER_H

#include "../core/logic_brick.h"

namespace godot {

class AlwaysListener : public LogicBrick {
    GDCLASS(AlwaysListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    bool first_eval;
    int pos_ticks;

public:
    AlwaysListener();

    bool evaluate();
    void reset_state();

    void _on_tick() override;
};

} // namespace godot

#endif // ALWAYS_LISTENER_H

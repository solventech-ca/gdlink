/**
 * DelayListener
 *
 * Delay listener with delay/duration/repeat cycle.
 * - Waits 'delay' ticks before triggering
 * - Stays active for 'duration' ticks (0 = single tick pulse)
 * - Optional repeat mode restarts the cycle
 */

#ifndef DELAY_LISTENER_H
#define DELAY_LISTENER_H

#include "../core/logic_brick.h"

namespace godot {

class DelayListener : public LogicBrick {
    GDCLASS(DelayListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    int delay_ticks;
    bool was_on;

public:
    DelayListener();

    bool evaluate();
    void reset_state();

    void _on_tick() override;
};

} // namespace godot

#endif // DELAY_LISTENER_H

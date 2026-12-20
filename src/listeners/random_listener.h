/**
 * RandomListener
 *
 * Triggers randomly based on a probability percentage.
 * - chance: 0-100% probability of triggering each tick
 * - invert: Inverts the result
 */

#ifndef RANDOM_LISTENER_H
#define RANDOM_LISTENER_H

#include "../core/logic_brick.h"

namespace godot {

class RandomListener : public LogicBrick {
    GDCLASS(RandomListener, LogicBrick)

protected:
    static void _bind_methods();

public:
    RandomListener();

    bool evaluate();

    void _on_tick() override;
};

} // namespace godot

#endif // RANDOM_LISTENER_H

/**
 * GravityListener
 *
 * Reads the _gravity_state metadata written by GravityExecutor and detects
 * gravity mode/value conditions.
 */

#ifndef GRAVITY_LISTENER_H
#define GRAVITY_LISTENER_H

#include "../core/logic_brick.h"

namespace godot {

class GravityListener : public LogicBrick {
    GDCLASS(GravityListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    Node *_cached_runtime_node;
    Node *_cached_game_object;

public:
    GravityListener();
    ~GravityListener() override;

    bool evaluate();
    void _on_tick() override;
};

} // namespace godot

#endif // GRAVITY_LISTENER_H

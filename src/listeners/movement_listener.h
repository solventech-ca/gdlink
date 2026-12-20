/**
 * MovementListener
 *
 * Detects velocity, acceleration, stopped state, and direction changes from
 * physics-body velocity or transform deltas.
 */

#ifndef MOVEMENT_LISTENER_H
#define MOVEMENT_LISTENER_H

#include "../core/logic_brick.h"

namespace godot {

class MovementListener : public LogicBrick {
    GDCLASS(MovementListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    Node *_cached_runtime_node;
    Node *_cached_game_object;
    bool _has_last_sample;
    Vector3 _last_position;
    Vector3 _last_velocity;

public:
    MovementListener();
    ~MovementListener() override;

    bool evaluate();
    void reset_state();
    void _on_tick() override;
};

} // namespace godot

#endif // MOVEMENT_LISTENER_H

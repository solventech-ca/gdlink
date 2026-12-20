/**
 * TransformListener
 *
 * Monitors spatial changes on Node3D/Node2D targets.
 * Supports modes: Any Change, Threshold, Axis Specific.
 * Tracks the last transform internally.
 */

#ifndef TRANSFORM_LISTENER_H
#define TRANSFORM_LISTENER_H

#include "../core/logic_brick.h"

namespace godot {

class TransformListener : public LogicBrick {
    GDCLASS(TransformListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    Node *_cached_runtime_node;
    Node *_cached_game_object;

    // Internal state for transform tracking
    bool _has_last_transform;
    Vector3 _last_origin;
    Vector3 _last_rotation;
    Vector3 _last_scale;

public:
    TransformListener();
    ~TransformListener() override;

    bool evaluate();
    void _on_tick() override;
};

} // namespace godot

#endif // TRANSFORM_LISTENER_H

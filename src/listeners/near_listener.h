/**
 * NearListener
 *
 * Proximity detection using physics shape queries.
 * Supports hysteresis (detection vs reset distance) and expose_data.
 */

#ifndef NEAR_LISTENER_H
#define NEAR_LISTENER_H

#include "../core/logic_brick.h"
#include <godot_cpp/templates/hash_map.hpp>

namespace godot {

class NearListener : public LogicBrick {
    GDCLASS(NearListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    Node *_cached_runtime_node;
    Node *_cached_game_object;

    // Per-instance hysteresis state: {instance_id: true} for detected objects
    HashMap<uint64_t, bool> detected_objects;
    int verbose_tick = 0;  // throttle for verbose logging
    int last_logged_query_results = -1;  // change-detection for verbose logging

public:
    NearListener();
    ~NearListener() override;

    bool evaluate();
    void reset_state();
    void _on_tick() override;
};

} // namespace godot

#endif // NEAR_LISTENER_H

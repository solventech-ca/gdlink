/**
 * RadarListener
 *
 * Cone-shaped FOV detection using a sphere query + angle filter + optional LOS raycast.
 * Supports target filtering (Any / Object Name / Group / Property) and expose_data.
 */

#ifndef RADAR_LISTENER_H
#define RADAR_LISTENER_H

#include "../core/logic_brick.h"

namespace godot {

class RadarListener : public LogicBrick {
    GDCLASS(RadarListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    Node *_cached_runtime_node;
    Node *_cached_game_object;

public:
    RadarListener();
    ~RadarListener() override;

    bool evaluate();
    void _on_tick() override;
    void _resolve_host();
};

} // namespace godot

#endif // RADAR_LISTENER_H

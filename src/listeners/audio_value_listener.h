/** Audio bus peak -> normalized Local/Global variable listener. */
#ifndef AUDIO_VALUE_LISTENER_H
#define AUDIO_VALUE_LISTENER_H

#include "../core/logic_brick.h"

namespace godot {

class AudioValueListener : public LogicBrick {
    GDCLASS(AudioValueListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    Node *_runtime_node = nullptr;
    Node *_game_object = nullptr;
    double _smoothed_value = 0.0;
    bool _missing_bus_warned = false;

    void _cache_context();

public:
    AudioValueListener();
    bool evaluate();
    double get_smoothed_value() const;
    void _on_tick() override;
};

} // namespace godot

#endif // AUDIO_VALUE_LISTENER_H

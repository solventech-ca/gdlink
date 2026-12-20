/**
 * CursorExecutor
 *
 * First-class runtime cursor control separate from Mouse Look.
 */

#ifndef CURSOR_EXECUTOR_H
#define CURSOR_EXECUTOR_H

#include "../core/logic_brick.h"

#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/vector2.hpp>

namespace godot {

class CursorExecutor : public LogicBrick {
    GDCLASS(CursorExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    bool _animation_active = false;
    bool _animation_loop = true;
    bool _animation_verbose = false;
    int32_t _animation_frame_index = 0;
    int32_t _animation_frame_ticks = 1;
    int32_t _animation_tick_counter = 0;
    int32_t _animation_rotation_steps = 0;
    float _animation_scale = 1.0f;
    bool _animation_flip_h = false;
    bool _animation_flip_v = false;
    PackedStringArray _animation_frames;
    Vector2 _animation_hotspot = Vector2();
    Vector2 _animation_offset = Vector2();
    String _animation_label;
    Node *_animation_runtime_node = nullptr;
    Node *_animation_host = nullptr;

public:
    CursorExecutor();
    ~CursorExecutor() override;

    void execute(Node *runtime_node);
    void _on_tick() override;
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // CURSOR_EXECUTOR_H

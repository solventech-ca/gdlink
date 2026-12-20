#ifndef LABEL_EXECUTOR_H
#define LABEL_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class LabelExecutor : public LogicBrick {
    GDCLASS(LabelExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    // Typewrite runtime state
    bool _is_playing = false;
    bool _waiting_auto_advance = false;
    bool _has_started = false;
    int _narration_index = 0;
    float _elapsed_chars = 0.0f;
    int _full_text_length = 0;
    String _full_text;
    uint64_t _last_tick_msec = 0;
    float _auto_advance_remaining = 0.0f;
    Node *_cached_target = nullptr;
    Node *_cached_runtime_node = nullptr;
    Array _cached_group_lines;
    bool _group_cached = false;
    bool _expose_dirty = false;        // state changed since the last exposed-state write
    bool _narration_finished = false;  // latched when the last entry completes (loop=false)

    void execute_set(Node *runtime_node);
    void handle_typewrite_trigger(Node *runtime_node);
    bool start_narration_entry(Node *runtime_node, int idx);
    void finish_current_entry(bool arm_auto_advance);
    void tick_typewrite();
    bool is_final_entry() const;
    void write_exposed_state();
    String resolve_narration_text(Node *runtime_node, const String &var_name, const String &scope, bool *out_found);
    bool is_group_source() const;
    Array fetch_group_lines(Node *runtime_node);
    String interpolate_tokens(Node *runtime_node, const String &src);
    Node *resolve_target_label(Node *runtime_node);
    int count_narration_entries() const;

public:
    LabelExecutor();

    void execute(Node *runtime_node);
    void _on_tick() override;
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // LABEL_EXECUTOR_H

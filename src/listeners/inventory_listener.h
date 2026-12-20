#ifndef INVENTORY_LISTENER_H
#define INVENTORY_LISTENER_H

#include <cstdint>
#include "../core/logic_brick.h"
#include "../core/logic_brick_manager.h"

#include <vector>

namespace godot {

class Button;
class Control;
class InputEvent;

class InventoryListener : public LogicBrick {
    GDCLASS(InventoryListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    Node *_cached_runtime_node;
    String _connected_grid_path;
    std::vector<int> _last_counts;
    bool _snapshot_ready;
    bool _was_full;
    bool _slot_pressed_pending;
    int _pending_slot_index;
    bool _drop_attempted_pending;
    bool _drop_validated_pending;
    bool _pending_drop_valid;
    bool _drag_started_pending;
    bool _drag_ended_pending;
    bool _drag_active;
    bool _simulated_drop_fired;
    uint64_t _last_inventory_event_serial;
    int _simulate_tick_count;
    int _pending_drop_slot_index;
    int _pending_drop_source_index;
    int _pending_drop_from_slot_index;
    InventorySlot _pending_drop_item;
    InventorySlot _pending_drop_target_item;
    String _pending_drop_reason;

    void connect_slot_buttons();
    void connect_drag_sources();
    void write_slot_selected_outputs(int p_slot_index);
    void write_stack_changed_outputs(int p_slot_index, int p_old_count, int p_new_count);
    void write_drop_attempted_outputs();
    void write_drop_validated_outputs();
    void write_drag_state_outputs(bool p_active);
    void write_completion_outputs(LogicBrickManager *p_manager);
    void begin_drag_from_source(int p_source_index, Control *p_source);
    void begin_drag_from_slot(int p_slot_index);
    void finish_drag_if_released();
    void reset_pending_drop();
    int find_drop_slot_under_mouse() const;
    void validate_pending_drop(int p_slot_index);
    Control *find_pattern_control(const String &p_container_path, const String &p_pattern, int p_index) const;
    void simulate_drop_if_requested();

public:
    InventoryListener();
    ~InventoryListener() override;

    void _on_slot_pressed(int p_slot_index);
    void _on_source_gui_input(const Ref<InputEvent> &p_event, int p_source_index);
    void _on_slot_gui_input(const Ref<InputEvent> &p_event, int p_slot_index);
    bool evaluate();

    void _on_tick() override;
};

} // namespace godot

#endif // INVENTORY_LISTENER_H

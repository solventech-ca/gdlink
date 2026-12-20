#ifndef LOGIC_BRICK_MANAGER_H
#define LOGIC_BRICK_MANAGER_H

#include <cstdint>
#include <unordered_set>
#include <vector>

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include "logic_brick.h"

namespace godot {

struct InventorySlot {
    String item_id;
    String item_name;
    int count = 0;
    int max_stack = 1;
    String icon_path;

    bool is_empty() const { return item_id.is_empty(); }
};

class LogicBrickManager : public Node {
    GDCLASS(LogicBrickManager, Node)

protected:
    static void _bind_methods();

private:
    Array all_bricks;
    Array listener_bricks;
    Array gate_bricks;
    Array executor_bricks;

    bool is_running;
    double tick_rate;
    double time_since_last_tick;

    // Performance tracking
    int max_bricks_per_tick;
    int current_tick_brick_count;

    // Fast native caches (parallel to Array getters for GDScript)
    std::vector<LogicBrick *> listener_cache;
    std::vector<LogicBrick *> gate_cache;
    std::vector<LogicBrick *> executor_cache;
    // Gates that already passed during this tick's propagation phase. A gate fed by
    // several pulsing listeners must run its executors once per tick, not once per listener.
    std::unordered_set<LogicBrick *> gates_passed_this_tick;
    uint32_t global_state_mask;
    HashMap<StringName, std::vector<InventorySlot>> inventory_map;
    uint64_t inventory_event_serial;
    StringName inventory_event_name;
    String inventory_event_type;
    int inventory_event_from_slot;
    int inventory_event_to_slot;
    InventorySlot inventory_event_item;
    bool visual_debug_enabled;
    uint64_t visual_debug_tick;
    uint64_t visual_debug_event_serial;
    Array visual_debug_events;
    static const int VISUAL_DEBUG_EVENT_LIMIT = 1000;

    // LGE propagation helpers
    void propagate_from(LogicBrick *source, bool triggered, int depth = 0);
    bool evaluate_gate_inputs(LogicBrick *gate);
    bool check_state_mask(LogicBrick *brick) const;
    void record_inventory_event(
            const StringName &p_name, const String &p_type, int p_from, int p_to, const InventorySlot &p_item);
    void emit_visual_debug_event(LogicBrick *brick, const String &p_category, const String &p_event,
            const String &p_severity, const String &p_message, LogicBrick *p_source = nullptr,
            LogicBrick *p_target = nullptr, const Dictionary &p_details = Dictionary());

public:
    LogicBrickManager();

    // Core functionality
    void _ready() override;
    void _physics_process(double delta) override;

    // Brick management
    void register_brick(LogicBrick *p_brick);
    void unregister_brick(LogicBrick *p_brick);
    Array get_all_bricks() const;
    Array get_listeners() const;
    Array get_gates() const;
    Array get_executors() const;

    // Execution control
    void start_execution();
    void stop_execution();
    void pause_execution();
    void resume_execution();
    bool is_execution_running() const;

    // Tick management
    void set_tick_rate(double p_rate);
    double get_tick_rate() const;
    void process_all_bricks();

    // Performance management
    void set_max_bricks_per_tick(int p_max);
    int get_max_bricks_per_tick() const;

    // Message bus access

    // State management
    void set_global_state(uint32_t p_state_mask);
    uint32_t get_global_state() const;

    // Inventory storage (session-local, per manager)
    void init_inventory(const StringName &p_name, int p_slot_count);
    InventorySlot get_slot(const StringName &p_name, int p_index) const;
    void set_slot(const StringName &p_name, int p_index, const InventorySlot &p_slot);
    void clear_slot(const StringName &p_name, int p_index);
    int add_item(const StringName &p_name, const InventorySlot &p_item_template);
    int place_item_at(const StringName &p_name, int p_index, const InventorySlot &p_item_template);
    bool remove_item_by_id(const StringName &p_name, const String &p_item_id);
    void remove_item_at(const StringName &p_name, int p_index);
    bool move_slot(const StringName &p_name, int p_from, int p_to);
    bool swap_slots(const StringName &p_name, int p_a, int p_b);
    bool is_inventory_full(const StringName &p_name) const;
    int find_slot_by_id(const StringName &p_name, const String &p_item_id) const;
    int inventory_size(const StringName &p_name) const;
    uint64_t get_inventory_event_serial() const;
    StringName get_inventory_event_name() const;
    String get_inventory_event_type() const;
    int get_inventory_event_from_slot() const;
    int get_inventory_event_to_slot() const;
    InventorySlot get_inventory_event_item() const;

    // Full tick orchestration (meta-sync → LGE → state transitions)
    Dictionary execute_full_tick();
    // The same tick for the native runtime tick: no Dictionary, no call by name.
    struct TickOutcome {
        bool ran = false;            // false: no runtime parent, nothing ran
        bool state_changed = false;
        int64_t old_mask = 0;
        int64_t new_mask = 0;
    };
    TickOutcome run_full_tick();

    // Debugging
    void set_visual_debug_enabled(bool p_enabled);
    bool is_visual_debug_enabled() const;
    Array get_visual_debug_events() const;
    void clear_visual_debug_events();
    Dictionary get_performance_stats() const;
    void reset_performance_stats();
};

} // namespace godot

#endif // LOGIC_BRICK_MANAGER_H

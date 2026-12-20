#include "logic_brick_manager.h"
#include "runtime_node.h"
#include "runtime_tick.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>

using namespace godot;

void LogicBrickManager::_bind_methods() {
    // Brick Management (read-only arrays)
    ClassDB::bind_method(D_METHOD("register_brick", "brick"), &LogicBrickManager::register_brick);
    ClassDB::bind_method(D_METHOD("unregister_brick", "brick"), &LogicBrickManager::unregister_brick);
    ClassDB::bind_method(D_METHOD("get_all_bricks"), &LogicBrickManager::get_all_bricks);
    ClassDB::bind_method(D_METHOD("get_listeners"), &LogicBrickManager::get_listeners);
    ClassDB::bind_method(D_METHOD("get_gates"), &LogicBrickManager::get_gates);
    ClassDB::bind_method(D_METHOD("get_executors"), &LogicBrickManager::get_executors);

    // Execution Control
    ClassDB::bind_method(D_METHOD("start_execution"), &LogicBrickManager::start_execution);
    ClassDB::bind_method(D_METHOD("stop_execution"), &LogicBrickManager::stop_execution);
    ClassDB::bind_method(D_METHOD("pause_execution"), &LogicBrickManager::pause_execution);
    ClassDB::bind_method(D_METHOD("resume_execution"), &LogicBrickManager::resume_execution);
    ClassDB::bind_method(D_METHOD("is_execution_running"), &LogicBrickManager::is_execution_running);
    ClassDB::bind_method(D_METHOD("process_all_bricks"), &LogicBrickManager::process_all_bricks);

    // Tick Rate (exposed as Godot property)
    ClassDB::bind_method(D_METHOD("set_tick_rate", "rate"), &LogicBrickManager::set_tick_rate);
    ClassDB::bind_method(D_METHOD("get_tick_rate"), &LogicBrickManager::get_tick_rate);
    ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "tick_rate"), "set_tick_rate", "get_tick_rate");

    // Performance Management
    ClassDB::bind_method(D_METHOD("set_max_bricks_per_tick", "max"), &LogicBrickManager::set_max_bricks_per_tick);
    ClassDB::bind_method(D_METHOD("get_max_bricks_per_tick"), &LogicBrickManager::get_max_bricks_per_tick);
    ClassDB::bind_method(D_METHOD("get_performance_stats"), &LogicBrickManager::get_performance_stats);
    ClassDB::bind_method(D_METHOD("reset_performance_stats"), &LogicBrickManager::reset_performance_stats);

    // State Management (30-bit bitmask)
    ClassDB::bind_method(D_METHOD("set_global_state", "state_mask"), &LogicBrickManager::set_global_state);
    ClassDB::bind_method(D_METHOD("get_global_state"), &LogicBrickManager::get_global_state);
    ClassDB::bind_method(D_METHOD("execute_full_tick"), &LogicBrickManager::execute_full_tick);

    ClassDB::bind_method(D_METHOD("set_visual_debug_enabled", "enabled"), &LogicBrickManager::set_visual_debug_enabled);
    ClassDB::bind_method(D_METHOD("is_visual_debug_enabled"), &LogicBrickManager::is_visual_debug_enabled);
    ClassDB::bind_method(D_METHOD("get_visual_debug_events"), &LogicBrickManager::get_visual_debug_events);
    ClassDB::bind_method(D_METHOD("clear_visual_debug_events"), &LogicBrickManager::clear_visual_debug_events);
}

LogicBrickManager::LogicBrickManager() {
    is_running = false;
    tick_rate = 60.0;
    time_since_last_tick = 0.0;
    max_bricks_per_tick = 100000; // effectively unlimited by default
    current_tick_brick_count = 0;
    global_state_mask = 1; // State 0 active by default (bit 0)
    inventory_event_serial = 0;
    inventory_event_from_slot = -1;
    inventory_event_to_slot = -1;
    visual_debug_enabled = false;
    visual_debug_tick = 0;
    visual_debug_event_serial = 0;
}

void LogicBrickManager::_ready() {
    // Hook for future initialization
}

void LogicBrickManager::_physics_process(double p_delta) {
    if (!is_running) { return; }
    time_since_last_tick += p_delta;
    const double tick_interval = 1.0 / (tick_rate > 0.0 ? tick_rate : 60.0);
    while (time_since_last_tick + 1e-9 >= tick_interval) {
        time_since_last_tick -= tick_interval;
        process_all_bricks();
    }
}

void LogicBrickManager::emit_visual_debug_event(LogicBrick *brick, const String &p_category, const String &p_event,
        const String &p_severity, const String &p_message, LogicBrick *p_source, LogicBrick *p_target,
        const Dictionary &p_details) {
    if (!visual_debug_enabled) { return; }

    Dictionary event;
    LogicBrick *primary = brick ? brick : (p_target ? p_target : p_source);
    event["version"] = 1;
    event["tick"] = (int64_t)visual_debug_tick;
    event["event_id"] = (int64_t)++visual_debug_event_serial;
    event["category"] = p_category;
    event["event"] = p_event;
    event["severity"] = p_severity;
    event["brick_id"] = primary ? String(primary->get_name()) : String();
    event["brick_name"] = primary ? String(primary->get_name()) : String();
    event["brick_type"] = primary ? String(primary->get_class()) : String();
    event["source_brick_id"] = p_source ? String(p_source->get_name()) : String();
    event["target_brick_id"] = p_target ? String(p_target->get_name()) : String();
    event["message"] = p_message;
    event["details"] = p_details;
    event["state_mask"] = (int64_t)global_state_mask;  // the editor shows a Global brick's pulse on this State's copy

    visual_debug_events.push_back(event);
    while (visual_debug_events.size() > VISUAL_DEBUG_EVENT_LIMIT) { visual_debug_events.remove_at(0); }
}

void LogicBrickManager::register_brick(LogicBrick *p_brick) {
    if (!p_brick) { return; }
    all_bricks.push_back(Variant(p_brick));
    switch (p_brick->get_brick_type()) {
        case LogicBrick::TYPE_LISTENER:
            listener_bricks.push_back(Variant(p_brick));
            listener_cache.push_back(p_brick);
            break;
        case LogicBrick::TYPE_GATE:
            gate_bricks.push_back(Variant(p_brick));
            gate_cache.push_back(p_brick);
            break;
        case LogicBrick::TYPE_EXECUTOR:
            executor_bricks.push_back(Variant(p_brick));
            executor_cache.push_back(p_brick);
            break;
    }
}

void LogicBrickManager::unregister_brick(LogicBrick *p_brick) {
    auto remove_from_array = [](Array &arr, LogicBrick *b) {
        for (int i = 0; i < arr.size(); i++) {
            if (Object::cast_to<LogicBrick>(arr[i]) == b) {
                arr.remove_at(i);
                return;
            }
        }
    };
    auto remove_from_vec = [](std::vector<LogicBrick *> &vec, LogicBrick *b) {
        for (auto it = vec.begin(); it != vec.end(); ++it) {
            if (*it == b) {
                vec.erase(it);
                return;
            }
        }
    };
    remove_from_array(all_bricks, p_brick);
    remove_from_array(listener_bricks, p_brick);
    remove_from_array(gate_bricks, p_brick);
    remove_from_array(executor_bricks, p_brick);
    remove_from_vec(listener_cache, p_brick);
    remove_from_vec(gate_cache, p_brick);
    remove_from_vec(executor_cache, p_brick);
}

Array LogicBrickManager::get_all_bricks() const { return all_bricks; }
Array LogicBrickManager::get_listeners() const { return listener_bricks; }
Array LogicBrickManager::get_gates() const { return gate_bricks; }
Array LogicBrickManager::get_executors() const { return executor_bricks; }

void LogicBrickManager::start_execution() { is_running = true; }

void LogicBrickManager::stop_execution() {
    is_running = false;
    time_since_last_tick = 0.0;
}

void LogicBrickManager::pause_execution() { is_running = false; }
void LogicBrickManager::resume_execution() { is_running = true; }
bool LogicBrickManager::is_execution_running() const { return is_running; }

void LogicBrickManager::set_tick_rate(double p_rate) { tick_rate = p_rate; }
double LogicBrickManager::get_tick_rate() const { return tick_rate; }

void LogicBrickManager::process_all_bricks() {
    current_tick_brick_count = 0;

    // Phase 1: Evaluate ALL listeners (they self-evaluate via _on_tick)
    for (LogicBrick *listener : listener_cache) {
        if (!check_state_mask(listener)) continue;
        listener->process_tick();  // Calls _on_tick() → sets state + pulses
        if (visual_debug_enabled) {
            Dictionary details;
            details["positive_pulse"] = listener->has_positive_pulse();
            details["negative_pulse"] = listener->has_negative_pulse();
            details["state"] = (int64_t)listener->get_state();
            emit_visual_debug_event(
                    listener, "listener", "evaluated", "info", "Listener evaluated.", listener, nullptr, details);
            if (listener->has_positive_pulse() || listener->has_negative_pulse()) {
                emit_visual_debug_event(
                        listener, "listener", "fired", "info", "Listener fired.", listener, nullptr, details);
            }
        }
        current_tick_brick_count++;
    }

    // Phase 2: Propagate from listeners that have pulses (connection-based LGE)
    // Reset all executor states before propagation, so an executor's state shows whether it fired this tick
    // (rising and falling edges are visible across ticks). States set here in Phase 2 persist into Phase 1 of
    // the NEXT tick, where listeners can read them.
    for (LogicBrick *executor : executor_cache) { executor->set_state(LogicBrick::STATE_INACTIVE); }
    gates_passed_this_tick.clear();
    for (LogicBrick *listener : listener_cache) {
        if (!check_state_mask(listener)) continue;
        if (listener->has_positive_pulse() || listener->has_negative_pulse()) {
            propagate_from(listener, listener->has_positive_pulse());
        }
    }

    // Phase 3: Let executors run maintenance ticks with live variable bindings.
    // Sound uses this to refresh volume/pitch/spatial falloff each tick without
    // requiring a replay trigger to fire every frame.
    for (LogicBrick *executor : executor_cache) {
        if (!check_state_mask(executor)) continue;
        executor->process_tick();
        current_tick_brick_count++;
    }
}

// LGE Propagation

void LogicBrickManager::propagate_from(LogicBrick *source, bool triggered, int depth) {
    if (depth > 50) return;  // Depth guard: a cycle cannot hang the game

    Array outputs = source->get_output_connections();
    for (int i = 0; i < outputs.size(); i++) {
        Array conn = outputs[i];
        if (conn.size() < 1) continue;
        LogicBrick *target = Object::cast_to<LogicBrick>(conn[0]);
        if (!target || !check_state_mask(target)) continue;

        if (visual_debug_enabled) {
            Dictionary details;
            details["triggered"] = triggered;
            details["depth"] = depth;
            emit_visual_debug_event(
                    target, "connection", "flow", "info", "Signal flowed across connection.", source, target, details);
        }

        if (target->get_brick_type() == LogicBrick::TYPE_GATE) {
            // A gate evaluates its inputs as a whole, so once it has passed this tick
            // another pulsing input must not run its executors again. A blocked gate stays
            // re-evaluable: an upstream gate feeding it may pass later in the same phase.
            if (gates_passed_this_tick.count(target)) continue;
            bool gate_result = evaluate_gate_inputs(target);
            if (gate_result) {
                gates_passed_this_tick.insert(target);
                target->set_state(LogicBrick::STATE_ACTIVE);
                emit_visual_debug_event(target, "gate", "passed", "info", "Gate passed.", source, target);
                propagate_from(target, true, depth + 1);
            } else {
                target->set_state(LogicBrick::STATE_INACTIVE);
                emit_visual_debug_event(target, "gate", "blocked", "warn", "Gate blocked.", source, target);
            }
            current_tick_brick_count++;
        } else if (target->get_brick_type() == LogicBrick::TYPE_EXECUTOR) {
            if (!triggered) {
                emit_visual_debug_event(target, "executor", "skipped", "info",
                        "Executor skipped because trigger was negative.", source, target);
                continue;
            }
            target->set_state(LogicBrick::STATE_ACTIVE);  // Mark fired; readable by listeners next tick
            target->push_execution_properties(get_parent());
            target->execute_action(get_parent());
            target->pop_execution_properties();
            emit_visual_debug_event(target, "executor", "ran", "info", "Executor ran.", source, target);
            current_tick_brick_count++;
        }
    }
}

bool LogicBrickManager::evaluate_gate_inputs(LogicBrick *gate) {
    Array inputs = gate->get_input_connections();
    Array input_states;
    for (int i = 0; i < inputs.size(); i++) {
        Array conn = inputs[i];
        if (conn.size() < 1) continue;
        LogicBrick *source = Object::cast_to<LogicBrick>(conn[0]);
        if (!source) continue;
        if (!check_state_mask(source)) continue;
        bool is_active = (source->get_state() == LogicBrick::STATE_ACTIVE ||
                source->get_state() == LogicBrick::STATE_PULSE_POSITIVE);
        input_states.push_back(is_active);
    }
    if (input_states.is_empty()) return false;
    return gate->evaluate(input_states);
}

bool LogicBrickManager::check_state_mask(LogicBrick *brick) const {
    uint32_t brick_mask = brick->get_state_mask();
    if (brick_mask == 0) return true;  // mask 0 = always active
    return (brick_mask & global_state_mask) != 0;
}

void LogicBrickManager::set_max_bricks_per_tick(int p_max) { max_bricks_per_tick = p_max; }
int LogicBrickManager::get_max_bricks_per_tick() const { return max_bricks_per_tick; }

void LogicBrickManager::set_global_state(uint32_t p_state_mask) { global_state_mask = p_state_mask; }

uint32_t LogicBrickManager::get_global_state() const { return global_state_mask; }

namespace {

InventorySlot normalize_inventory_slot(const InventorySlot &p_slot) {
    InventorySlot slot = p_slot;
    slot.max_stack = Math::max(slot.max_stack, 1);
    if (slot.item_id.is_empty()) {
        slot.item_name = "";
        slot.count = 0;
        slot.max_stack = 1;
        slot.icon_path = "";
        return slot;
    }
    slot.count = Math::clamp(slot.count, 1, slot.max_stack);
    return slot;
}

bool can_merge_inventory_slots(const InventorySlot &p_target, const InventorySlot &p_source) {
    return !p_target.is_empty() && !p_source.is_empty() && p_target.item_id == p_source.item_id &&
            p_target.count < p_target.max_stack;
}

}  // namespace

void LogicBrickManager::record_inventory_event(
        const StringName &p_name, const String &p_type, int p_from, int p_to, const InventorySlot &p_item) {
    inventory_event_serial++;
    inventory_event_name = p_name;
    inventory_event_type = p_type;
    inventory_event_from_slot = p_from;
    inventory_event_to_slot = p_to;
    inventory_event_item = normalize_inventory_slot(p_item);
}

void LogicBrickManager::init_inventory(const StringName &p_name, int p_slot_count) {
    const int slot_count = Math::clamp(p_slot_count, 1, 256);
    inventory_map[p_name] = std::vector<InventorySlot>(slot_count);
}

InventorySlot LogicBrickManager::get_slot(const StringName &p_name, int p_index) const {
    const std::vector<InventorySlot> *slots = inventory_map.getptr(p_name);
    if (!slots || p_index < 0 || p_index >= static_cast<int>(slots->size())) { return InventorySlot(); }
    return (*slots)[p_index];
}

void LogicBrickManager::set_slot(const StringName &p_name, int p_index, const InventorySlot &p_slot) {
    std::vector<InventorySlot> *slots = inventory_map.getptr(p_name);
    if (!slots || p_index < 0 || p_index >= static_cast<int>(slots->size())) { return; }
    (*slots)[p_index] = normalize_inventory_slot(p_slot);
}

void LogicBrickManager::clear_slot(const StringName &p_name, int p_index) {
    set_slot(p_name, p_index, InventorySlot());
}

int LogicBrickManager::add_item(const StringName &p_name, const InventorySlot &p_item_template) {
    std::vector<InventorySlot> *slots = inventory_map.getptr(p_name);
    if (!slots) { return -1; }
    InventorySlot item = normalize_inventory_slot(p_item_template);
    if (item.is_empty()) { return -1; }

    int first_merged_slot = -1;
    for (int i = 0; i < static_cast<int>(slots->size()); i++) {
        InventorySlot &slot = (*slots)[i];
        if (!can_merge_inventory_slots(slot, item)) { continue; }

        const int available = Math::max(slot.max_stack - slot.count, 0);
        const int moved = Math::min(item.count, available);
        if (moved <= 0) { continue; }

        slot.count += moved;
        item.count -= moved;
        if (first_merged_slot < 0) { first_merged_slot = i; }
        if (item.count <= 0) { return i; }
    }

    for (int i = 0; i < static_cast<int>(slots->size()); i++) {
        if ((*slots)[i].is_empty()) {
            (*slots)[i] = item;
            return i;
        }
    }
    if (first_merged_slot >= 0) { return first_merged_slot; }
    return -1;
}

int LogicBrickManager::place_item_at(const StringName &p_name, int p_index, const InventorySlot &p_item_template) {
    std::vector<InventorySlot> *slots = inventory_map.getptr(p_name);
    if (!slots || p_index < 0 || p_index >= static_cast<int>(slots->size())) { return -1; }
    InventorySlot item = normalize_inventory_slot(p_item_template);
    if (item.is_empty()) { return -1; }

    InventorySlot &target = (*slots)[p_index];
    if (target.is_empty()) {
        target = item;
        return p_index;
    }

    if (can_merge_inventory_slots(target, item)) {
        const int available = Math::max(target.max_stack - target.count, 0);
        const int moved = Math::min(item.count, available);
        if (moved <= 0) { return -1; }

        target.count += moved;
        item.count -= moved;
        target = normalize_inventory_slot(target);
        if (item.count > 0) { add_item(p_name, item); }
        return p_index;
    }

    target = item;
    return p_index;
}

bool LogicBrickManager::remove_item_by_id(const StringName &p_name, const String &p_item_id) {
    if (p_item_id.is_empty()) { return false; }
    int index = find_slot_by_id(p_name, p_item_id);
    if (index < 0) { return false; }
    clear_slot(p_name, index);
    return true;
}

void LogicBrickManager::remove_item_at(const StringName &p_name, int p_index) { clear_slot(p_name, p_index); }

bool LogicBrickManager::move_slot(const StringName &p_name, int p_from, int p_to) {
    std::vector<InventorySlot> *slots = inventory_map.getptr(p_name);
    if (!slots || p_from < 0 || p_to < 0 || p_from >= static_cast<int>(slots->size()) ||
            p_to >= static_cast<int>(slots->size())) {
        return false;
    }
    if (p_from == p_to) { return true; }
    InventorySlot source = (*slots)[p_from];
    InventorySlot dest = (*slots)[p_to];
    if (source.is_empty()) { return false; }
    if (dest.is_empty()) {
        (*slots)[p_to] = source;
        (*slots)[p_from] = InventorySlot();
        record_inventory_event(p_name, "Move Completed", p_from, p_to, source);
        return true;
    }
    if (!can_merge_inventory_slots(dest, source)) { return false; }

    const int available = Math::max(dest.max_stack - dest.count, 0);
    const int moved = Math::min(source.count, available);
    if (moved <= 0) { return false; }

    dest.count += moved;
    source.count -= moved;
    (*slots)[p_to] = normalize_inventory_slot(dest);
    (*slots)[p_from] = source.count > 0 ? normalize_inventory_slot(source) : InventorySlot();
    InventorySlot moved_item = dest;
    moved_item.count = moved;
    record_inventory_event(p_name, "Move Completed", p_from, p_to, moved_item);
    return true;
}

bool LogicBrickManager::swap_slots(const StringName &p_name, int p_a, int p_b) {
    std::vector<InventorySlot> *slots = inventory_map.getptr(p_name);
    if (!slots || p_a < 0 || p_b < 0 || p_a >= static_cast<int>(slots->size()) ||
            p_b >= static_cast<int>(slots->size())) {
        return false;
    }
    if (p_a == p_b) { return false; }

    InventorySlot source = (*slots)[p_a];
    InventorySlot dest = (*slots)[p_b];
    if (source.is_empty() && dest.is_empty()) { return false; }

    if (can_merge_inventory_slots(dest, source)) {
        const int available = Math::max(dest.max_stack - dest.count, 0);
        const int moved = Math::min(source.count, available);
        if (moved <= 0) { return false; }
        dest.count += moved;
        source.count -= moved;
        (*slots)[p_b] = normalize_inventory_slot(dest);
        (*slots)[p_a] = source.count > 0 ? normalize_inventory_slot(source) : InventorySlot();
        InventorySlot moved_item = dest;
        moved_item.count = moved;
        record_inventory_event(p_name, "Move Completed", p_a, p_b, moved_item);
        return true;
    }

    InventorySlot temp = source;
    (*slots)[p_a] = dest;
    (*slots)[p_b] = temp;
    record_inventory_event(p_name, "Swap Completed", p_a, p_b, temp);
    return true;
}

bool LogicBrickManager::is_inventory_full(const StringName &p_name) const {
    const std::vector<InventorySlot> *slots = inventory_map.getptr(p_name);
    if (!slots || slots->empty()) { return false; }
    for (const InventorySlot &slot : *slots) {
        if (slot.is_empty()) { return false; }
    }
    return true;
}

int LogicBrickManager::find_slot_by_id(const StringName &p_name, const String &p_item_id) const {
    const std::vector<InventorySlot> *slots = inventory_map.getptr(p_name);
    if (!slots || p_item_id.is_empty()) { return -1; }
    for (int i = 0; i < static_cast<int>(slots->size()); i++) {
        if ((*slots)[i].item_id == p_item_id) { return i; }
    }
    return -1;
}

int LogicBrickManager::inventory_size(const StringName &p_name) const {
    const std::vector<InventorySlot> *slots = inventory_map.getptr(p_name);
    return slots ? static_cast<int>(slots->size()) : 0;
}

uint64_t LogicBrickManager::get_inventory_event_serial() const { return inventory_event_serial; }

StringName LogicBrickManager::get_inventory_event_name() const { return inventory_event_name; }

String LogicBrickManager::get_inventory_event_type() const { return inventory_event_type; }

int LogicBrickManager::get_inventory_event_from_slot() const { return inventory_event_from_slot; }

int LogicBrickManager::get_inventory_event_to_slot() const { return inventory_event_to_slot; }

InventorySlot LogicBrickManager::get_inventory_event_item() const { return inventory_event_item; }

// Full Tick Orchestration
// Consolidates: meta-sync → pending state → LGE → state transitions

Dictionary LogicBrickManager::execute_full_tick() {
    // By-name entry (GDScript and the frozen parity runtimes): the same tick, reported as a Dictionary.
    const TickOutcome outcome = run_full_tick();
    Dictionary result;
    result["state_changed"] = outcome.state_changed;
    if (visual_debug_enabled) {
        result["visual_debug_enabled"] = true;
        result["listener_count"] = (int64_t)listener_cache.size();
        result["gate_count"] = (int64_t)gate_cache.size();
        result["executor_count"] = (int64_t)executor_cache.size();
        if (outcome.ran) result["current_tick_brick_count"] = current_tick_brick_count;
    }
    if (outcome.state_changed) {
        result["old_mask"] = outcome.old_mask;
        result["new_mask"] = outcome.new_mask;
    }
    if (visual_debug_enabled && outcome.ran) {
        result["debug_events"] = visual_debug_events.duplicate(true);
        result["debug_event_count"] = visual_debug_events.size();
    }
    return result;
}

LogicBrickManager::TickOutcome LogicBrickManager::run_full_tick() {
    TickOutcome outcome;
    if (visual_debug_enabled) visual_debug_tick++;

    Node *runtime_node = get_parent();
    if (!runtime_node) return outcome;
    outcome.ran = true;
    GDLinkRuntime *runtime = Object::cast_to<GDLinkRuntime>(runtime_node);
    const GDLinkTickKeys &k = GDLinkRuntimeTick::keys();

    Node *game_object = runtime_node->get_parent();

    // Phase 1: Sync with Shared Logic State (Unit-level state sharing)
    if (game_object) {
        if (game_object->has_meta(k.logic_state_mask)) {
            uint32_t shared_mask = (uint32_t)game_object->get_meta(k.logic_state_mask, 1).operator int64_t();
            if (shared_mask != global_state_mask) { global_state_mask = shared_mask; }
        } else {
            game_object->set_meta(k.logic_state_mask, (int64_t)global_state_mask);
        }
    }

    // Phase 2: Initialize pending state for this tick
    if (runtime)
        runtime->_rt_set__pending_state_mask((int64_t)global_state_mask);
    else
        runtime_node->set(k.pending_state_mask, (int64_t)global_state_mask);

    // Phase 3: Run LGE pipeline (Listener → Gate → Executor)
    process_all_bricks();

    // Phase 4: Apply deferred state transitions
    uint32_t pending = runtime ? (uint32_t)runtime->_rt_get__pending_state_mask()
                               : (uint32_t)runtime_node->get(k.pending_state_mask).operator int64_t();
    if (pending != global_state_mask) {
        uint32_t old_mask = global_state_mask;
        global_state_mask = pending;

        // Sync state back to runtime node and game object metadata
        if (runtime)
            runtime->_rt_set_state_mask((int64_t)global_state_mask);
        else
            runtime_node->set(k.state_mask, (int64_t)global_state_mask);
        if (game_object) { game_object->set_meta(k.logic_state_mask, (int64_t)global_state_mask); }

        // Reset listener states for newly-activated states
        // 1. Reset native C++ listener state (first_eval, was_pressed, etc.)
        uint32_t newly_active = global_state_mask & ~old_mask;
        for (LogicBrick *listener : listener_cache) {
            uint32_t listener_mask = listener->get_state_mask();
            // state_mask=0 means "always active" — skip; only reset newly-activated
            bool was_active = listener_mask == 0 || (listener_mask & old_mask) != 0;
            bool is_newly_active = listener_mask != 0 && (listener_mask & newly_active) != 0;
            if (!was_active && is_newly_active) {
                if (listener->has_method("reset_state")) { listener->call("reset_state"); }
            }
        }
        // 2. Reset per-listener state objects
        runtime_node->call("_reset_listeners_for_new_states", (int64_t)old_mask, (int64_t)global_state_mask);

        outcome.state_changed = true;
        outcome.old_mask = (int64_t)old_mask;
        outcome.new_mask = (int64_t)global_state_mask;
        Dictionary details;
        details["old_mask"] = (int64_t)old_mask;
        details["new_mask"] = (int64_t)global_state_mask;
        emit_visual_debug_event(nullptr, "state", "changed", "info", "State mask changed.", nullptr, nullptr, details);
    }

    return outcome;
}

void LogicBrickManager::set_visual_debug_enabled(bool p_enabled) {
    visual_debug_enabled = p_enabled;
    if (!visual_debug_enabled) { clear_visual_debug_events(); }
}

bool LogicBrickManager::is_visual_debug_enabled() const { return visual_debug_enabled; }

Array LogicBrickManager::get_visual_debug_events() const { return visual_debug_events.duplicate(true); }

void LogicBrickManager::clear_visual_debug_events() { visual_debug_events.clear(); }

Dictionary LogicBrickManager::get_performance_stats() const {
    Dictionary d;
    d["current_tick_brick_count"] = current_tick_brick_count;
    d["max_bricks_per_tick"] = max_bricks_per_tick;
    d["tick_rate"] = tick_rate;
    return d;
}

void LogicBrickManager::reset_performance_stats() { current_tick_brick_count = 0; }

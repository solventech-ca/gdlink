/**
 * InventoryListener
 *
 * Events: Slot Selected, Stack Changed, Inventory Full, Drop Attempted, Drop Validated,
 * Drag Started, Drag Ended, Move Completed, Swap Completed.
 */

#include "inventory_listener.h"
#include "../core/brick_schema.h"

#include "../core/logic_brick_manager.h"

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(InventoryListener) {
    s.id("inventory_listener")
            .name("Inventory")
            .category(LogicBrick::TYPE_LISTENER)
            .menu("Logic")
            .menu_slot(404)
            .icon("GridContainer");
    s.menu_tooltip("Reacts to inventory events such as a slot selection, stack change, drag, drop, or completed move.");
    s.prop_string("inventory_name", "inventory").label("Inventory").tooltip("Inventory key to monitor");
    s.prop_option("event_type", "Slot Selected",
             { "Slot Selected", "Stack Changed", "Inventory Full", "Drop Attempted", "Drop Validated", "Drag Started",
                     "Drag Ended", "Move Completed", "Swap Completed" })
            .label("Event")
            .tooltip(
                    "Which inventory event triggers this listener, such as selecting a slot, changing a stack, or completing a drag or move.");
    s.prop_string("grid_node", "")
            .label("Grid")
            .tooltip(
                    "[Slot Selected / drag events] Container path holding Slot{N} children, relative to the GDLinkRuntime host")
            .visible_if("event_type",
                    gdl_array({ "Slot Selected", "Drop Attempted", "Drop Validated", "Drag Started", "Drag Ended" }));
    s.prop_string("slot_name_pattern", "Slot{N}")
            .label("Slot Pattern")
            .tooltip("[Slot Selected / drag events] Slot child naming pattern. {N} is 1-based.")
            .visible_if("event_type",
                    gdl_array({ "Slot Selected", "Drop Attempted", "Drop Validated", "Drag Started", "Drag Ended" }));
    s.prop_option("drop_target_mode", "Slot", { "Slot", "Outside Grid", "Any" })
            .label("Drop Target")
            .tooltip(
                    "[Drop Attempted / Drop Validated] Slot fires over inventory slots; Outside Grid fires when a dragged slot is released outside the grid for discard flows; Any supports both")
            .visible_if("event_type", gdl_array({ "Drop Attempted", "Drop Validated" }));
    s.prop_bool("allow_slot_sources", true)
            .label("Slot Sources")
            .tooltip("[Drag events] Allow occupied inventory slots to start drags for move/swap/discard workflows")
            .visible_if("event_type", gdl_array({ "Drop Attempted", "Drop Validated", "Drag Started", "Drag Ended" }));
    s.prop_string("source_node", "")
            .label("Source")
            .tooltip(
                    "[Drag events] Optional container path holding draggable PaletteItem{N} controls; filled inventory slots can also be dragged")
            .visible_if("event_type", gdl_array({ "Drop Attempted", "Drop Validated", "Drag Started", "Drag Ended" }));
    s.prop_string("source_name_pattern", "PaletteItem{N}")
            .label("Source Pattern")
            .tooltip("[Drag events] Source child naming pattern. {N} is 1-based.")
            .visible_if("event_type", gdl_array({ "Drop Attempted", "Drop Validated", "Drag Started", "Drag Ended" }));
    s.prop_string("output_prefix", "slot")
            .label("Output Prefix")
            .tooltip("Local variable prefix for event payloads, e.g. slot_index or slot_item_name");
    s.prop_bool("invert", false).label("Invert").tooltip("Trigger when the selected inventory event is not active");
    s.prop_bool("simulate_drop", false).label("Sim Drop").tooltip("Headless automation helper").hidden();
    s.prop_bool("simulate_slot_source", false)
            .label("Sim Slot Source")
            .tooltip("Headless automation helper for slot-to-slot drops")
            .hidden();
    s.prop_int("simulate_from_slot_index", 0)
            .label("Sim From Slot")
            .tooltip("Headless automation source slot index")
            .min(0)
            .max(999)
            .hidden();
    s.prop_int("simulate_source_index", 0)
            .label("Sim Source")
            .tooltip("Headless automation source index")
            .min(0)
            .max(999)
            .hidden();
    s.prop_int("simulate_slot_index", 1)
            .label("Sim Slot")
            .tooltip("Headless automation destination slot index")
            .min(0)
            .max(999)
            .hidden();
    s.prop_int("simulate_after_ticks", 100)
            .label("Sim Ticks")
            .tooltip("Headless automation delay before simulated drop")
            .min(0)
            .max(9999)
            .hidden();
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log inventory listener events (controlled by ladybug button)")
            .hidden();
}

namespace {

LogicBrickManager *get_inventory_manager(InventoryListener *listener) {
    return listener ? Object::cast_to<LogicBrickManager>(listener->get_parent()) : nullptr;
}

Node *runtime_target(Node *runtime_node) { return runtime_node ? runtime_node->get_parent() : nullptr; }

String prop_string(const Dictionary &props, const String &key, const String &fallback = "") {
    return props.get(key, fallback).operator String();
}

int prop_int(const Dictionary &props, const String &key, int fallback = 0) {
    return (int)props.get(key, fallback).operator int64_t();
}

bool prop_bool(const Dictionary &props, const String &key, bool fallback = false) {
    return props.get(key, fallback).operator bool();
}

void write_local(Node *runtime_node, const String &key, const Variant &value) {
    Node *target = runtime_target(runtime_node);
    if (!target || key.is_empty()) { return; }
    Dictionary local_vars = target->get_meta("local_variables", Dictionary()).operator Dictionary();
    local_vars[key] = value;
    target->set_meta("local_variables", local_vars);
}

void verbose_print(const Dictionary &props, Node *runtime_node, const String &label, const String &message) {
    if (props.get("verbose", false).operator bool()) { LogicBrick::verbose_log(runtime_node, label, message); }
}

} // namespace

void InventoryListener::_bind_methods() {
    ClassDB::bind_method(D_METHOD("evaluate"), &InventoryListener::evaluate);
    ClassDB::bind_method(D_METHOD("_on_slot_pressed", "slot_index"), &InventoryListener::_on_slot_pressed);
    ClassDB::bind_method(
            D_METHOD("_on_source_gui_input", "event", "source_index"), &InventoryListener::_on_source_gui_input);
    ClassDB::bind_method(D_METHOD("_on_slot_gui_input", "event", "slot_index"), &InventoryListener::_on_slot_gui_input);
}

InventoryListener::InventoryListener() {
    _cached_runtime_node = nullptr;
    _snapshot_ready = false;
    _was_full = false;
    _slot_pressed_pending = false;
    _pending_slot_index = -1;
    _drop_attempted_pending = false;
    _drop_validated_pending = false;
    _pending_drop_valid = false;
    _drag_started_pending = false;
    _drag_ended_pending = false;
    _drag_active = false;
    _simulated_drop_fired = false;
    _last_inventory_event_serial = 0;
    _simulate_tick_count = 0;
    _pending_drop_slot_index = -1;
    _pending_drop_source_index = -1;
    _pending_drop_from_slot_index = -1;
    _pending_drop_reason = "";
    set_brick_type(TYPE_LISTENER);
}

InventoryListener::~InventoryListener() { _cached_runtime_node = nullptr; }

Control *InventoryListener::find_pattern_control(
        const String &p_container_path, const String &p_pattern, int p_index) const {
    if (!_cached_runtime_node || p_container_path.is_empty()) { return nullptr; }
    Node *host = runtime_target(_cached_runtime_node);
    Node *container = host ? host->get_node_or_null(NodePath(p_container_path)) : nullptr;
    if (!container) { return nullptr; }
    String child_name = p_pattern.replace("{N}", String::num_int64(p_index + 1));
    return Object::cast_to<Control>(container->find_child(child_name, false, false));
}

void InventoryListener::connect_slot_buttons() {
    if (!_cached_runtime_node) { return; }
    Dictionary props = get_properties();
    String grid_path = prop_string(props, "grid_node");
    if (grid_path.is_empty() || grid_path == _connected_grid_path) { return; }
    Node *host = runtime_target(_cached_runtime_node);
    Node *grid = host ? host->get_node_or_null(NodePath(grid_path)) : nullptr;
    if (!grid) { return; }
    _connected_grid_path = grid_path;
    String slot_pattern = prop_string(props, "slot_name_pattern", "Slot{N}");
    for (int i = 0; i < grid->get_child_count(); i++) {
        String slot_name = slot_pattern.replace("{N}", String::num_int64(i + 1));
        Button *button = Object::cast_to<Button>(grid->find_child(slot_name, false, false));
        if (!button) { continue; }
        Callable callback = Callable(this, "_on_slot_pressed").bind(i);
        if (!button->is_connected("pressed", callback)) { button->connect("pressed", callback); }
    }
}

void InventoryListener::connect_drag_sources() {
    if (!_cached_runtime_node) { return; }
    Dictionary props = get_properties();
    String event_type = prop_string(props, "event_type", "Slot Selected");
    if (event_type != "Drop Attempted" && event_type != "Drop Validated" && event_type != "Drag Started" &&
            event_type != "Drag Ended") {
        return;
    }
    Node *host = runtime_target(_cached_runtime_node);

    String grid_path = prop_string(props, "grid_node");
    Node *grid = host && !grid_path.is_empty() ? host->get_node_or_null(NodePath(grid_path)) : nullptr;
    String slot_pattern = prop_string(props, "slot_name_pattern", "Slot{N}");
    if (grid && prop_bool(props, "allow_slot_sources", true)) {
        for (int i = 0; i < grid->get_child_count(); i++) {
            Control *slot = Object::cast_to<Control>(
                    grid->find_child(slot_pattern.replace("{N}", String::num_int64(i + 1)), false, false));
            if (!slot) { continue; }
            Callable callback = Callable(this, "_on_slot_gui_input").bind(i);
            if (!slot->is_connected("gui_input", callback)) { slot->connect("gui_input", callback); }
        }
    }

    String source_path = prop_string(props, "source_node");
    Node *source_container = host && !source_path.is_empty() ? host->get_node_or_null(NodePath(source_path)) : nullptr;
    if (!source_container) { return; }
    String source_pattern = prop_string(props, "source_name_pattern", "PaletteItem{N}");
    for (int i = 0; i < source_container->get_child_count(); i++) {
        Control *source = Object::cast_to<Control>(
                source_container->find_child(source_pattern.replace("{N}", String::num_int64(i + 1)), false, false));
        if (!source) { continue; }
        Callable callback = Callable(this, "_on_source_gui_input").bind(i);
        if (!source->is_connected("gui_input", callback)) { source->connect("gui_input", callback); }
    }
}

void InventoryListener::write_slot_selected_outputs(int p_slot_index) {
    LogicBrickManager *manager = get_inventory_manager(this);
    if (!_cached_runtime_node || !manager) { return; }
    Dictionary props = get_properties();
    String inventory_name = prop_string(props, "inventory_name", "inventory");
    String prefix = prop_string(props, "output_prefix", "slot");
    InventorySlot slot = manager->get_slot(StringName(inventory_name), p_slot_index);
    write_local(_cached_runtime_node, prefix + String("_index"), p_slot_index + 1);
    write_local(_cached_runtime_node, prefix + String("_item_id"), slot.item_id);
    write_local(_cached_runtime_node, prefix + String("_item_name"), slot.item_name);
    write_local(_cached_runtime_node, prefix + String("_count"), slot.count);
    write_local(_cached_runtime_node, prefix + String("_empty"), slot.is_empty());
}

void InventoryListener::write_drop_attempted_outputs() {
    if (!_cached_runtime_node) { return; }
    Dictionary props = get_properties();
    String prefix = prop_string(props, "output_prefix", "drop");
    write_local(_cached_runtime_node, prefix + String("_slot_index"), _pending_drop_slot_index);
    write_local(_cached_runtime_node, prefix + String("_slot_number"), _pending_drop_slot_index + 1);
    write_local(_cached_runtime_node, prefix + String("_source_index"), _pending_drop_source_index);
    write_local(_cached_runtime_node, prefix + String("_from_slot_index"), _pending_drop_from_slot_index);
    write_local(_cached_runtime_node, prefix + String("_from_slot_number"), _pending_drop_from_slot_index + 1);
    write_local(_cached_runtime_node, prefix + String("_is_slot_source"), _pending_drop_from_slot_index >= 0);
    write_local(_cached_runtime_node, prefix + String("_item_id"), _pending_drop_item.item_id);
    write_local(_cached_runtime_node, prefix + String("_item_name"), _pending_drop_item.item_name);
    write_local(_cached_runtime_node, prefix + String("_count"), _pending_drop_item.count);
    write_local(_cached_runtime_node, prefix + String("_max_stack"), _pending_drop_item.max_stack);
    write_local(_cached_runtime_node, prefix + String("_icon_path"), _pending_drop_item.icon_path);
    write_local(_cached_runtime_node, prefix + String("_valid"), true);
    write_local(_cached_runtime_node, prefix + String("_reason"),
            _pending_drop_reason.is_empty() ? String("valid") : _pending_drop_reason);
}

void InventoryListener::write_drop_validated_outputs() {
    if (!_cached_runtime_node) { return; }
    Dictionary props = get_properties();
    String prefix = prop_string(props, "output_prefix", "drop");
    write_local(_cached_runtime_node, prefix + String("_valid"), _pending_drop_valid);
    write_local(_cached_runtime_node, prefix + String("_reason"), _pending_drop_reason);
    write_local(_cached_runtime_node, prefix + String("_slot_index"), _pending_drop_slot_index);
    write_local(_cached_runtime_node, prefix + String("_slot_number"), _pending_drop_slot_index + 1);
    write_local(_cached_runtime_node, prefix + String("_source_index"), _pending_drop_source_index);
    write_local(_cached_runtime_node, prefix + String("_from_slot_index"), _pending_drop_from_slot_index);
    write_local(_cached_runtime_node, prefix + String("_from_slot_number"), _pending_drop_from_slot_index + 1);
    write_local(_cached_runtime_node, prefix + String("_is_slot_source"), _pending_drop_from_slot_index >= 0);
    write_local(_cached_runtime_node, prefix + String("_item_id"), _pending_drop_item.item_id);
    write_local(_cached_runtime_node, prefix + String("_item_name"), _pending_drop_item.item_name);
    write_local(_cached_runtime_node, prefix + String("_count"), _pending_drop_item.count);
    write_local(_cached_runtime_node, prefix + String("_max_stack"), _pending_drop_item.max_stack);
    write_local(_cached_runtime_node, prefix + String("_icon_path"), _pending_drop_item.icon_path);
    write_local(_cached_runtime_node, prefix + String("_target_item_id"), _pending_drop_target_item.item_id);
    write_local(_cached_runtime_node, prefix + String("_target_item_name"), _pending_drop_target_item.item_name);
    write_local(_cached_runtime_node, prefix + String("_target_count"), _pending_drop_target_item.count);
    write_local(_cached_runtime_node, prefix + String("_target_max_stack"), _pending_drop_target_item.max_stack);
    write_local(_cached_runtime_node, prefix + String("_target_empty"), _pending_drop_target_item.is_empty());
}

void InventoryListener::write_drag_state_outputs(bool p_active) {
    if (!_cached_runtime_node) { return; }
    Dictionary props = get_properties();
    String prefix = prop_string(props, "output_prefix", "drop");
    write_local(_cached_runtime_node, prefix + String("_drag_active"), p_active);
    if (!p_active) { return; }
    write_local(_cached_runtime_node, prefix + String("_source_index"), _pending_drop_source_index);
    write_local(_cached_runtime_node, prefix + String("_from_slot_index"), _pending_drop_from_slot_index);
    write_local(_cached_runtime_node, prefix + String("_from_slot_number"), _pending_drop_from_slot_index + 1);
    write_local(_cached_runtime_node, prefix + String("_is_slot_source"), _pending_drop_from_slot_index >= 0);
    write_local(_cached_runtime_node, prefix + String("_item_id"), _pending_drop_item.item_id);
    write_local(_cached_runtime_node, prefix + String("_item_name"), _pending_drop_item.item_name);
    write_local(_cached_runtime_node, prefix + String("_count"), _pending_drop_item.count);
    write_local(_cached_runtime_node, prefix + String("_max_stack"), _pending_drop_item.max_stack);
    write_local(_cached_runtime_node, prefix + String("_icon_path"), _pending_drop_item.icon_path);
}

void InventoryListener::write_stack_changed_outputs(int p_slot_index, int p_old_count, int p_new_count) {
    if (!_cached_runtime_node) { return; }
    Dictionary props = get_properties();
    String prefix = prop_string(props, "output_prefix", "slot");
    write_local(_cached_runtime_node, prefix + String("_index"), p_slot_index);
    write_local(_cached_runtime_node, prefix + String("_old_count"), p_old_count);
    write_local(_cached_runtime_node, prefix + String("_new_count"), p_new_count);
}

void InventoryListener::write_completion_outputs(LogicBrickManager *p_manager) {
    if (!_cached_runtime_node || !p_manager) { return; }
    Dictionary props = get_properties();
    String prefix = prop_string(props, "output_prefix", "slot");
    InventorySlot item = p_manager->get_inventory_event_item();
    const int from_slot = p_manager->get_inventory_event_from_slot();
    const int to_slot = p_manager->get_inventory_event_to_slot();
    write_local(_cached_runtime_node, prefix + String("_from_slot_index"), from_slot);
    write_local(_cached_runtime_node, prefix + String("_from_slot_number"), from_slot + 1);
    write_local(_cached_runtime_node, prefix + String("_to_slot_index"), to_slot);
    write_local(_cached_runtime_node, prefix + String("_to_slot_number"), to_slot + 1);
    write_local(_cached_runtime_node, prefix + String("_item_id"), item.item_id);
    write_local(_cached_runtime_node, prefix + String("_item_name"), item.item_name);
    write_local(_cached_runtime_node, prefix + String("_count"), item.count);
    write_local(_cached_runtime_node, prefix + String("_max_stack"), item.max_stack);
    write_local(_cached_runtime_node, prefix + String("_icon_path"), item.icon_path);
}

void InventoryListener::_on_slot_pressed(int p_slot_index) {
    _slot_pressed_pending = true;
    _pending_slot_index = p_slot_index;
}

void InventoryListener::begin_drag_from_source(int p_source_index, Control *p_source) {
    if (!p_source) { return; }
    InventorySlot item;
    item.item_id = p_source->get_meta("gdlink_item_id", String()).operator String();
    if (item.item_id.is_empty()) {
        reset_pending_drop();
        return;
    }
    item.item_name = p_source->get_meta("gdlink_item_name", item.item_id).operator String();
    item.count = (int)p_source->get_meta("gdlink_count", 1).operator int64_t();
    item.max_stack = (int)p_source->get_meta("gdlink_max_stack", 1).operator int64_t();
    item.icon_path = p_source->get_meta("gdlink_icon_path", String()).operator String();

    _drag_active = true;
    _pending_drop_source_index = p_source_index;
    _pending_drop_from_slot_index = -1;
    _pending_drop_slot_index = -1;
    _pending_drop_item = item;
    _drag_started_pending = true;
    write_drag_state_outputs(true);
}

void InventoryListener::begin_drag_from_slot(int p_slot_index) {
    LogicBrickManager *manager = get_inventory_manager(this);
    if (!manager) { return; }
    Dictionary props = get_properties();
    String inventory_name = prop_string(props, "inventory_name", "inventory");
    InventorySlot slot = manager->get_slot(StringName(inventory_name), p_slot_index);
    if (slot.is_empty()) { return; }
    _drag_active = true;
    _pending_drop_source_index = -1;
    _pending_drop_from_slot_index = p_slot_index;
    _pending_drop_slot_index = -1;
    _pending_drop_item = slot;
    _drag_started_pending = true;
    write_drag_state_outputs(true);
}

void InventoryListener::_on_source_gui_input(const Ref<InputEvent> &p_event, int p_source_index) {
    Ref<InputEventMouseButton> mouse_button = p_event;
    if (!mouse_button.is_valid() || mouse_button->get_button_index() != MouseButton::MOUSE_BUTTON_LEFT ||
            !mouse_button->is_pressed()) {
        return;
    }
    Dictionary props = get_properties();
    Control *source = find_pattern_control(prop_string(props, "source_node"),
            prop_string(props, "source_name_pattern", "PaletteItem{N}"), p_source_index);
    begin_drag_from_source(p_source_index, source);
}

void InventoryListener::_on_slot_gui_input(const Ref<InputEvent> &p_event, int p_slot_index) {
    Ref<InputEventMouseButton> mouse_button = p_event;
    if (!mouse_button.is_valid() || mouse_button->get_button_index() != MouseButton::MOUSE_BUTTON_LEFT ||
            !mouse_button->is_pressed()) {
        return;
    }
    if (!prop_bool(get_properties(), "allow_slot_sources", true)) { return; }
    begin_drag_from_slot(p_slot_index);
}

int InventoryListener::find_drop_slot_under_mouse() const {
    if (!_cached_runtime_node) { return -1; }
    Dictionary props = get_properties();
    String grid_path = prop_string(props, "grid_node");
    if (grid_path.is_empty()) { return -1; }
    Node *host = runtime_target(_cached_runtime_node);
    Node *grid = host ? host->get_node_or_null(NodePath(grid_path)) : nullptr;
    if (!grid || !_cached_runtime_node->get_viewport()) { return -1; }
    Vector2 mouse_pos = _cached_runtime_node->get_viewport()->get_mouse_position();
    String slot_pattern = prop_string(props, "slot_name_pattern", "Slot{N}");
    for (int i = 0; i < grid->get_child_count(); i++) {
        Control *slot = Object::cast_to<Control>(
                grid->find_child(slot_pattern.replace("{N}", String::num_int64(i + 1)), false, false));
        if (slot && slot->get_global_rect().has_point(mouse_pos)) { return i; }
    }
    return -1;
}

void InventoryListener::validate_pending_drop(int p_slot_index) {
    LogicBrickManager *manager = get_inventory_manager(this);
    Dictionary props = get_properties();
    String inventory_name = prop_string(props, "inventory_name", "inventory");
    String drop_target_mode = prop_string(props, "drop_target_mode", "Slot");
    const bool has_palette_origin = _pending_drop_source_index >= 0;
    const bool has_slot_origin = _pending_drop_from_slot_index >= 0;

    _pending_drop_slot_index = p_slot_index;
    _pending_drop_target_item = InventorySlot();
    _pending_drop_valid = false;
    _pending_drop_reason = "invalid";

    if (!manager) {
        _pending_drop_reason = "no_manager";
        return;
    }
    if (!has_palette_origin && !has_slot_origin) {
        _pending_drop_reason = "no_source";
        return;
    }
    if (_pending_drop_item.item_id.is_empty()) {
        _pending_drop_reason = "empty_source";
        return;
    }
    if (has_slot_origin && !prop_bool(props, "allow_slot_sources", true)) {
        _pending_drop_reason = "slot_sources_disabled";
        return;
    }

    if (p_slot_index < 0) {
        if (has_slot_origin && drop_target_mode != "Slot") {
            _pending_drop_valid = true;
            _pending_drop_reason = "discard";
        } else {
            _pending_drop_reason = "outside_grid";
        }
        return;
    }

    if (drop_target_mode == "Outside Grid") {
        _pending_drop_reason = "slot_target_not_allowed";
        return;
    }
    if (has_slot_origin && p_slot_index == _pending_drop_from_slot_index) {
        _pending_drop_reason = "same_slot";
        return;
    }

    const int size = manager->inventory_size(StringName(inventory_name));
    if (p_slot_index >= size) {
        _pending_drop_reason = "slot_out_of_range";
        return;
    }

    _pending_drop_target_item = manager->get_slot(StringName(inventory_name), p_slot_index);
    if (_pending_drop_target_item.is_empty()) {
        _pending_drop_valid = true;
        _pending_drop_reason = "target_empty";
        return;
    }
    if (_pending_drop_target_item.item_id == _pending_drop_item.item_id) {
        if (_pending_drop_target_item.count < _pending_drop_target_item.max_stack) {
            _pending_drop_valid = true;
            _pending_drop_reason = "same_item_stack";
        } else {
            _pending_drop_reason = "stack_full";
        }
        return;
    }

    _pending_drop_valid = true;
    _pending_drop_reason = has_slot_origin ? String("swap") : String("target_replace");
}

void InventoryListener::finish_drag_if_released() {
    if (!_drag_active) { return; }
    Input *input = Input::get_singleton();
    if (input && input->is_mouse_button_pressed(MouseButton::MOUSE_BUTTON_LEFT)) { return; }
    Dictionary props = get_properties();
    const bool has_palette_origin = _pending_drop_source_index >= 0;
    const bool has_slot_origin = _pending_drop_from_slot_index >= 0;
    if (!has_palette_origin && !has_slot_origin) {
        reset_pending_drop();
        return;
    }
    if (has_slot_origin && !prop_bool(props, "allow_slot_sources", true)) {
        reset_pending_drop();
        return;
    }

    int slot_index = find_drop_slot_under_mouse();
    validate_pending_drop(slot_index);
    _drop_validated_pending = true;
    String event_type = prop_string(props, "event_type", "Slot Selected");
    if (_pending_drop_valid) {
        _drop_attempted_pending = true;
    } else if (event_type != "Drop Validated") {
        reset_pending_drop();
    }
    _drag_active = false;
}

void InventoryListener::reset_pending_drop() {
    bool had_drag = _drag_active || !_pending_drop_item.item_id.is_empty();
    write_drag_state_outputs(false);
    _drop_attempted_pending = false;
    _drop_validated_pending = false;
    _pending_drop_valid = false;
    _drag_active = false;
    _drag_ended_pending = had_drag;
    _pending_drop_slot_index = -1;
    _pending_drop_source_index = -1;
    _pending_drop_from_slot_index = -1;
    _pending_drop_item = InventorySlot();
    _pending_drop_target_item = InventorySlot();
    _pending_drop_reason = "";
}

void InventoryListener::simulate_drop_if_requested() {
    Dictionary props = get_properties();
    if (!prop_bool(props, "simulate_drop", false) || _simulated_drop_fired) { return; }
    _simulate_tick_count++;
    int after_ticks = prop_int(props, "simulate_after_ticks", 100);
    if (_simulate_tick_count < after_ticks) { return; }
    if (prop_bool(props, "simulate_slot_source", false)) {
        begin_drag_from_slot(prop_int(props, "simulate_from_slot_index", 0));
    } else {
        int source_index = prop_int(props, "simulate_source_index", 0);
        Control *source = find_pattern_control(prop_string(props, "source_node"),
                prop_string(props, "source_name_pattern", "PaletteItem{N}"), source_index);
        begin_drag_from_source(source_index, source);
    }
    _pending_drop_slot_index = prop_int(props, "simulate_slot_index", 1);
    validate_pending_drop(_pending_drop_slot_index);
    _drop_validated_pending = !_pending_drop_item.item_id.is_empty() &&
            (_pending_drop_source_index >= 0 || _pending_drop_from_slot_index >= 0);
    if (_drop_validated_pending && _pending_drop_valid) { _drop_attempted_pending = true; }
    _drag_active = false;
    _simulated_drop_fired = true;
}

bool InventoryListener::evaluate() {
    LogicBrickManager *manager = get_inventory_manager(this);
    if (!_cached_runtime_node || !manager) { return false; }

    Dictionary props = get_properties();
    String inventory_name = prop_string(props, "inventory_name", "inventory");
    String event_type = prop_string(props, "event_type", "Slot Selected");
    bool invert = props.get("invert", false).operator bool();
    bool raw_result = false;

    if (event_type == "Slot Selected") {
        connect_slot_buttons();
        raw_result = _slot_pressed_pending;
        if (raw_result) {
            write_slot_selected_outputs(_pending_slot_index);
            InventorySlot slot = manager->get_slot(StringName(inventory_name), _pending_slot_index);
            verbose_print(props, _cached_runtime_node, String(get_name()),
                    vformat("[InventoryListener] %s | Slot Selected | slot=%d id=%s name=%s", inventory_name,
                            _pending_slot_index + 1, slot.item_id, slot.item_name));
        }
        _slot_pressed_pending = false;
        _pending_slot_index = -1;
    } else if (event_type == "Stack Changed") {
        int size = manager->inventory_size(StringName(inventory_name));
        if (size <= 0) {
            _last_counts.clear();
            _snapshot_ready = false;
        } else {
            if (static_cast<int>(_last_counts.size()) != size) {
                _last_counts.assign(size, 0);
                _snapshot_ready = false;
            }
            int changed_index = -1;
            int old_count = 0;
            int new_count = 0;
            for (int i = 0; i < size; i++) {
                int count = manager->get_slot(StringName(inventory_name), i).count;
                if (_snapshot_ready && count != _last_counts[i] && changed_index < 0) {
                    changed_index = i;
                    old_count = _last_counts[i];
                    new_count = count;
                }
                _last_counts[i] = count;
            }
            _snapshot_ready = true;
            raw_result = changed_index >= 0;
            if (raw_result) {
                write_stack_changed_outputs(changed_index, old_count, new_count);
                verbose_print(props, _cached_runtime_node, String(get_name()),
                        vformat("[InventoryListener] %s | Stack Changed | slot=%d old=%d new=%d", inventory_name,
                                changed_index, old_count, new_count));
            }
        }
    } else if (event_type == "Inventory Full") {
        bool is_full = manager->is_inventory_full(StringName(inventory_name));
        raw_result = is_full && !_was_full;
        _was_full = is_full;
        if (raw_result) {
            verbose_print(props, _cached_runtime_node, String(get_name()),
                    vformat("[InventoryListener] %s | Inventory Full | slots=%d", inventory_name,
                            manager->inventory_size(StringName(inventory_name))));
        }
    } else if (event_type == "Drop Attempted") {
        connect_drag_sources();
        finish_drag_if_released();
        simulate_drop_if_requested();
        raw_result = _drop_attempted_pending;
        if (raw_result) {
            write_drop_attempted_outputs();
            String drop_message = _pending_drop_from_slot_index >= 0
                    ? vformat("[InventoryListener] %s | Drop Attempted | from=%d slot=%d id=%s name=%s", inventory_name,
                              _pending_drop_from_slot_index, _pending_drop_slot_index, _pending_drop_item.item_id,
                              _pending_drop_item.item_name)
                    : vformat("[InventoryListener] %s | Drop Attempted | source=%d slot=%d id=%s name=%s",
                              inventory_name, _pending_drop_source_index, _pending_drop_slot_index,
                              _pending_drop_item.item_id, _pending_drop_item.item_name);
            verbose_print(props, _cached_runtime_node, String(get_name()), drop_message);
        }
        if (raw_result || _drop_validated_pending) { reset_pending_drop(); }
    } else if (event_type == "Drop Validated") {
        connect_drag_sources();
        finish_drag_if_released();
        simulate_drop_if_requested();
        raw_result = _drop_validated_pending;
        if (raw_result) {
            write_drop_validated_outputs();
            verbose_print(props, _cached_runtime_node, String(get_name()),
                    vformat("[InventoryListener] %s | Drop Validated | valid=%s reason=%s from=%d source=%d slot=%d id=%s name=%s",
                            inventory_name, _pending_drop_valid, _pending_drop_reason, _pending_drop_from_slot_index,
                            _pending_drop_source_index, _pending_drop_slot_index, _pending_drop_item.item_id,
                            _pending_drop_item.item_name));
            reset_pending_drop();
        }
    } else if (event_type == "Drag Started") {
        connect_drag_sources();
        finish_drag_if_released();
        simulate_drop_if_requested();
        raw_result = _drag_started_pending;
        if (raw_result) {
            write_drag_state_outputs(true);
            verbose_print(props, _cached_runtime_node, String(get_name()),
                    vformat("[InventoryListener] %s | Drag Started | source=%d from=%d id=%s name=%s", inventory_name,
                            _pending_drop_source_index, _pending_drop_from_slot_index, _pending_drop_item.item_id,
                            _pending_drop_item.item_name));
        }
        _drag_started_pending = false;
    } else if (event_type == "Drag Ended") {
        connect_drag_sources();
        finish_drag_if_released();
        raw_result = _drag_ended_pending;
        if (raw_result) {
            verbose_print(props, _cached_runtime_node, String(get_name()),
                    vformat("[InventoryListener] %s | Drag Ended", inventory_name));
        }
        _drag_ended_pending = false;
    } else if (event_type == "Move Completed" || event_type == "Swap Completed") {
        const uint64_t event_serial = manager->get_inventory_event_serial();
        const bool matches_event = event_serial > 0 && event_serial != _last_inventory_event_serial &&
                manager->get_inventory_event_name() == StringName(inventory_name) &&
                manager->get_inventory_event_type() == event_type;
        raw_result = matches_event;
        _last_inventory_event_serial = event_serial;
        if (raw_result) {
            write_completion_outputs(manager);
            verbose_print(props, _cached_runtime_node, String(get_name()),
                    vformat("[InventoryListener] %s | %s | from=%d to=%d id=%s name=%s", inventory_name, event_type,
                            manager->get_inventory_event_from_slot(), manager->get_inventory_event_to_slot(),
                            manager->get_inventory_event_item().item_id,
                            manager->get_inventory_event_item().item_name));
        }
    }

    return invert ? !raw_result : raw_result;
}

void InventoryListener::_on_tick() {
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) { _cached_runtime_node = Object::cast_to<Node>(cpp_mgr->get_parent()); }
    }

    set_state(evaluate() ? STATE_ACTIVE : STATE_INACTIVE);
}

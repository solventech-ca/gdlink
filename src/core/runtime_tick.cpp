#include "runtime_tick.h"
#include "runtime_debug.h"
#include "runtime_input.h"
#include "runtime_look.h"
#include "runtime_node.h"
#include "logic_brick_manager.h"

#include "../executors/motion2d_executor.h"
#include "../executors/motion3d_executor.h"

#include <godot_cpp/classes/character_body2d.hpp>
#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

// GDLinkMotionState

void GDLinkMotionState::_bind_methods() {
#define GDLINK_BIND_FIELD(T, N, D, V) \
    ClassDB::bind_method(D_METHOD("get_" #N), &GDLinkMotionState::get_##N); \
    ClassDB::bind_method(D_METHOD("set_" #N, "value"), &GDLinkMotionState::set_##N); \
    ADD_PROPERTY(PropertyInfo(Variant::V, #N), "set_" #N, "get_" #N);
    GDLINK_MOTION_FIELDS(GDLINK_BIND_FIELD)
#undef GDLINK_BIND_FIELD
    ClassDB::bind_method(D_METHOD("reset_jump_state"), &GDLinkMotionState::reset_jump_state);
}

void GDLinkMotionState::reset_jump_state() {
    max_jumps_capacity = 1;
    jumps_remaining = 1;
    jump_count = 0;
    jump_triggered = false;
    was_on_floor = false;
    last_move_frame = -1;
    jump_cooldown = 0.0;
    horizontal_movement_this_frame = false;
    simple_move_accumulator.clear();
}

// GDLinkRuntimeTick

GDLinkTickKeys *GDLinkRuntimeTick::tick_keys = nullptr;

const GDLinkTickKeys &GDLinkRuntimeTick::keys() {
    if (!tick_keys) tick_keys = memnew(GDLinkTickKeys);
    return *tick_keys;
}

void GDLinkRuntimeTick::release_statics() {
    if (tick_keys) {
        memdelete(tick_keys);
        tick_keys = nullptr;
    }
}

namespace {
GDLinkMotionState *motion_state(Node *p_runtime, const StringName &p_name) {
    return Object::cast_to<GDLinkMotionState>(p_runtime->get(p_name).operator Object *());
}

// The runtime's motion state of one dimension: direct on a GDLinkRuntime, by name on any other runtime node.
GDLinkMotionState *motion_state(Node *p_runtime, GDLinkRuntime *p_rt, bool p_3d) {
    if (p_rt) return p_3d ? p_rt->get__motion_state_3d().ptr() : p_rt->get__motion_state_2d().ptr();
    const GDLinkTickKeys &k = GDLinkRuntimeTick::keys();
    return motion_state(p_runtime, p_3d ? k.motion_state_3d : k.motion_state_2d);
}
} // namespace

void GDLinkRuntimeTick::execute(Node *p_runtime) {
    if (!p_runtime) return;
    const GDLinkTickKeys &k = keys();
    // The shipping runtime is a GDLinkRuntime: its variables are read and written directly. Any other runtime node
    // (the frozen GDScript runtimes of the parity tests) is read by name. Same steps, same order.
    GDLinkRuntime *rt = Object::cast_to<GDLinkRuntime>(p_runtime);
    if (!(rt ? rt->_rt_get_is_running() : (bool)p_runtime->get(k.is_running))) return;
    if ((rt ? rt->_rt_get_brick_data() : Dictionary(p_runtime->get(k.brick_data))).is_empty()) return;

    // Keep cursor outputs current when Camera2D or viewport transforms change without a new mouse motion event.
    GDLinkRuntimeInput::refresh_mouse_position(p_runtime, Variant());

    const double delta = rt ? rt->_rt_get__tick_delta() : (double)p_runtime->get(k.tick_delta);
    for (bool dim_3d : { false, true }) {
        if (GDLinkMotionState *state = motion_state(p_runtime, rt, dim_3d)) {
            if (state->get_jump_cooldown() > 0) state->set_jump_cooldown(state->get_jump_cooldown() - delta);
        }
    }

    update_local_timers(p_runtime, delta);

    // Inbox: listeners this tick see the messages delivered since the last tick; executors write the next batch.
    if (rt) {
        Array incoming = rt->_rt_get__incoming_messages();
        // Nothing delivered and nothing left from the last tick: the inbox is already as it would be after the swap.
        if (!incoming.is_empty() || !rt->_rt_get_received_messages().is_empty()) {
            rt->_rt_set_received_messages(incoming.duplicate());
            incoming.clear();
        }
    } else {
        Array incoming = p_runtime->get(k.incoming_messages);
        p_runtime->set(k.received_messages, incoming.duplicate());
        incoming.clear();
    }

    // Native pipeline: meta-sync -> listeners/gates/executors -> state transitions -> listener reset.
    Object *manager = rt ? Object::cast_to<Object>(rt->get_cpp_manager().operator Object *())
                         : p_runtime->get(k.cpp_manager).operator Object *();
    if (!manager) return;
    LogicBrickManager *native_manager = Object::cast_to<LogicBrickManager>(manager);
    bool state_changed = false;
    int64_t old_mask = 0, new_mask = 0;
    if (native_manager) {
        const LogicBrickManager::TickOutcome outcome = native_manager->run_full_tick();
        state_changed = outcome.state_changed;
        old_mask = outcome.old_mask;
        new_mask = outcome.new_mask;
    } else {
        const Dictionary tick_result = manager->call(k.execute_full_tick);
        state_changed = tick_result.get("state_changed", false);
        old_mask = tick_result.get("old_mask", 0);
        new_mask = tick_result.get("new_mask", 0);
    }
    // Visual debug: both steps do nothing while it is off.
    if (!rt || rt->_rt_get_visual_debug_enabled()) {
        GDLinkRuntimeDebug::drain_native(p_runtime);
        GDLinkRuntimeDebug::forward(p_runtime);
    }

    // The manager's committed mask is authoritative.
    const int64_t mask =
            native_manager ? (int64_t)native_manager->get_global_state() : (int64_t)manager->call(k.get_global_state);
    if (rt) {
        rt->_rt_set_state_mask(mask);
        rt->_rt_set__pending_state_mask(mask);
    } else {
        p_runtime->set(k.state_mask, mask);
        p_runtime->set(k.pending_state_mask, mask);
    }

    if (state_changed && (rt ? rt->_rt_get_debug_mode() : (bool)p_runtime->get(k.debug_mode))) {
        PackedStringArray old_states, new_states;
        for (int i = 0; i < 30; i++) {
            if (old_mask & (int64_t(1) << i)) old_states.push_back(String::num_int64(i));
            if (new_mask & (int64_t(1) << i)) new_states.push_back(String::num_int64(i));
        }
        Node *parent = p_runtime->get_parent();
        UtilityFunctions::print(
                vformat("State changed: [%s] %s -> %s", parent ? String(parent->get_name()) : String("->"),
                        old_states.is_empty() ? String("none") : String(", ").join(old_states),
                        new_states.is_empty() ? String("none") : String(", ").join(new_states)));
    }

    // FPS Look pre-init every tick, whatever way the active state was reached (O(1) once active).
    GDLinkRuntimeLook::pre_init_for_state(p_runtime, mask);

    apply_simple_moves(p_runtime);
    apply_character_physics(p_runtime);

    // Release mouse capture if the fps-look activation button was released.
    GDLinkRuntimeLook::check_release(p_runtime);

    reset_transient_input(p_runtime);
}

void GDLinkRuntimeTick::store_message(Node *p_runtime, const String &p_subject, const String &p_body, Node *p_sender) {
    if (!p_runtime) return;
    Array incoming = p_runtime->get("_incoming_messages");
    Dictionary message;
    message["subject"] = p_subject;
    message["body"] = p_body;
    message["sender"] = p_sender ? Variant(p_sender->get_name()) : Variant(String(""));
    incoming.append(message);
}

void GDLinkRuntimeTick::update_local_timers(Node *p_runtime, double p_delta) {
    // Typed Local Timer variables. Global Timers are advanced once per tick by the scheduler.
    Node *parent = p_runtime ? p_runtime->get_parent() : nullptr;
    const GDLinkTickKeys &k = keys();
    if (!parent || !parent->has_meta(k.local_variables)) return;
    Dictionary local_vars = parent->get_meta(k.local_variables);
    const Dictionary type_map = parent->get_meta(k.local_var_types, Dictionary());
    if (local_vars.is_empty() || type_map.is_empty()) return;  // no variable is a Timer
    bool did_change = false;
    const Array names = local_vars.keys();
    for (int i = 0; i < names.size(); i++) {
        const Variant &name = names[i];
        if (type_map.get(name, Variant()) != k.timer_type) continue;
        const Variant value = local_vars[name];
        if (value.get_type() != Variant::DICTIONARY) continue;
        Dictionary timer = value;
        if (!(bool)timer.get(k.running, false) || (bool)timer.get(k.paused, false)) continue;
        timer[k.elapsed_seconds] = MAX((double)timer.get(k.elapsed_seconds, 0.0) + p_delta, 0.0);
        if (String(timer.get(k.mode, "Count Up")) == "Count Down") {
            const double duration = MAX((double)timer.get(k.duration_seconds, 0.0), 0.0);
            if ((double)timer.get(k.elapsed_seconds, 0.0) >= duration) {
                timer[k.elapsed_seconds] = duration;
                timer[k.running] = false;
                timer[k.paused] = false;
            }
        }
        local_vars[name] = timer;
        did_change = true;
    }
    if (did_change) parent->set_meta(k.local_variables, local_vars);
}

void GDLinkRuntimeTick::reset_transient_input(Node *p_runtime) {
    // After every listener of this runtime has seen this tick's edges; held state persists.
    const GDLinkTickKeys &k = keys();
    GDLinkRuntime *rt = Object::cast_to<GDLinkRuntime>(p_runtime);
    Dictionary mouse = rt ? rt->_rt_get_mouse_state() : Dictionary(p_runtime->get(k.mouse_state));
    if (!mouse.is_empty()) {
        mouse[k.mouse_delta] = Vector2();
        mouse[k.wheel_delta] = 0.0;
        Dictionary(mouse.get(k.buttons_just_pressed, Dictionary())).clear();
        // Global "On Press" tracking for the next tick: only after all listeners evaluated (no double fire).
        const Dictionary pressed = mouse.get(k.buttons_pressed, Dictionary());
        const Variant last = mouse.get(k.buttons_pressed_last_frame, Variant());
        // Nothing held now or last tick: last-frame is already the empty copy it would be replaced with.
        if (!pressed.is_empty() || last.get_type() != Variant::DICTIONARY || !Dictionary(last).is_empty()) {
            mouse[k.buttons_pressed_last_frame] = pressed.duplicate();
        }
    }
    Dictionary touch = rt ? rt->_rt_get_touch_state() : Dictionary(p_runtime->get(k.touch_state));
    if (!touch.is_empty()) {
        for (const Variant *key : { &k.just_pressed, &k.just_released, &k.just_tapped, &k.just_swiped }) {
            Dictionary(touch.get(*key, Dictionary())).clear();
        }
        touch[k.pinch_delta] = 0.0;
    }
    const Dictionary ui = rt ? rt->_rt_get_ui_state() : Dictionary(p_runtime->get(k.ui_state));
    if (ui.is_empty()) return;
    const Array keys_ = ui.keys();
    for (int i = 0; i < keys_.size(); i++) {
        const Variant &entry_var = ui[keys_[i]];
        if (entry_var.get_type() != Variant::DICTIONARY) continue;
        Dictionary entry = entry_var;
        for (const Variant *key : { &k.enter_triggered, &k.exit_triggered, &k.click_triggered }) {
            if (entry.has(*key)) entry[*key] = false;
        }
    }
}

void GDLinkRuntimeTick::reset_runtime_state(Node *p_runtime) {
    // stop_runtime(): empty inboxes, state 0, jump state as at start.
    if (!p_runtime) return;
    Array(p_runtime->get("received_messages")).clear();
    Array(p_runtime->get("_incoming_messages")).clear();
    p_runtime->set("state_mask", 1);
    p_runtime->set("_pending_state_mask", 1);
    for (bool dim_3d : { false, true }) {
        if (GDLinkMotionState *state = motion_state(p_runtime, Object::cast_to<GDLinkRuntime>(p_runtime), dim_3d))
            state->reset_jump_state();
    }
}

void GDLinkRuntimeTick::apply_simple_moves(Node *p_runtime) {
    if (!p_runtime) return;
    GDLinkRuntime *rt = Object::cast_to<GDLinkRuntime>(p_runtime);
    const double delta = rt ? rt->_rt_get__tick_delta() : (double)p_runtime->get(keys().tick_delta);
    // A dimension with nothing accumulated has nothing to apply or clear.
    for (bool dim_3d : { false, true }) {
        GDLinkMotionState *state = motion_state(p_runtime, rt, dim_3d);
        if (rt && (!state || state->get_simple_move_accumulator().is_empty())) continue;
        if (dim_3d)
            Motion3DExecutor::resolve_simple_moves(p_runtime, delta);
        else
            Motion2DExecutor::resolve_simple_moves(p_runtime, delta);
    }
}

void GDLinkRuntimeTick::apply_character_physics(Node *p_runtime) {
    if (!p_runtime) return;
    Node *parent = p_runtime->get_parent();
    if (!Object::cast_to<CharacterBody2D>(parent) && !Object::cast_to<CharacterBody3D>(parent)) return;
    GDLinkRuntime *rt = Object::cast_to<GDLinkRuntime>(p_runtime);
    const double delta = rt ? rt->_rt_get__tick_delta() : (double)p_runtime->get(keys().tick_delta);
    if (Object::cast_to<CharacterBody2D>(parent)) {
        Motion2DExecutor::resolve_character_physics(p_runtime, delta);
    } else if (Object::cast_to<CharacterBody3D>(parent)) {
        Motion3DExecutor::resolve_character_physics(p_runtime, delta);
    }
}

void GDLinkRuntimeTick::_bind_methods() {
    ClassDB::bind_static_method("GDLinkRuntimeTick", D_METHOD("execute", "runtime"), &GDLinkRuntimeTick::execute);
    ClassDB::bind_static_method("GDLinkRuntimeTick", D_METHOD("store_message", "runtime", "subject", "body", "sender"),
            &GDLinkRuntimeTick::store_message);
    ClassDB::bind_static_method("GDLinkRuntimeTick", D_METHOD("update_local_timers", "runtime", "delta"),
            &GDLinkRuntimeTick::update_local_timers);
    ClassDB::bind_static_method("GDLinkRuntimeTick", D_METHOD("reset_transient_input", "runtime"),
            &GDLinkRuntimeTick::reset_transient_input);
    ClassDB::bind_static_method(
            "GDLinkRuntimeTick", D_METHOD("reset_runtime_state", "runtime"), &GDLinkRuntimeTick::reset_runtime_state);
    ClassDB::bind_static_method(
            "GDLinkRuntimeTick", D_METHOD("apply_simple_moves", "runtime"), &GDLinkRuntimeTick::apply_simple_moves);
    ClassDB::bind_static_method("GDLinkRuntimeTick", D_METHOD("apply_character_physics", "runtime"),
            &GDLinkRuntimeTick::apply_character_physics);
}

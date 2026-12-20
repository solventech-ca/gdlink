#include "runtime_input.h"
#include "input_latch.h"
#include "runtime_node.h"
#include "runtime_tick.h"

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/input_event_screen_drag.hpp>
#include <godot_cpp/classes/input_event_screen_touch.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

int64_t GDLinkRuntimeInput::clock_override_msec = -1;

int64_t GDLinkRuntimeInput::now_msec() {
    if (clock_override_msec >= 0) return clock_override_msec;
    return (int64_t)Time::get_singleton()->get_ticks_msec();
}

namespace {
Dictionary sub(const Dictionary &p_parent, const char *p_key) {
    return p_parent.get(p_key, Dictionary());  // shares the nested Dictionary
}
double finger_distance(const Dictionary &p_active) {
    const Array keys = p_active.keys();
    const Vector2 a = Dictionary(p_active[keys[0]]).get("position", Vector2());
    const Vector2 b = Dictionary(p_active[keys[1]]).get("position", Vector2());
    return a.distance_to(b);
}
} // namespace

void GDLinkRuntimeInput::refresh_mouse_position(Node *p_runtime, const Variant &p_screen_position) {
    if (!p_runtime) return;
    Viewport *viewport = p_runtime->get_viewport();
    if (!viewport) return;
    const Vector2 position = p_screen_position.get_type() == Variant::VECTOR2 ? (Vector2)p_screen_position
                                                                              : viewport->get_mouse_position();
    const GDLinkTickKeys &k = GDLinkRuntimeTick::keys();
    GDLinkRuntime *rt = Object::cast_to<GDLinkRuntime>(p_runtime);
    Dictionary mouse = rt ? rt->_rt_get_mouse_state() : Dictionary(p_runtime->get(k.mouse_state));
    mouse[k.mouse_position] = position;
    mouse[k.mouse_position_world_2d] = viewport->get_canvas_transform().affine_inverse().xform(position);
}

void GDLinkRuntimeInput::capture_input(Node *p_runtime, const Ref<InputEvent> &p_event) {
    if (!p_runtime || p_event.is_null()) return;
    GDLinkInputLatch::record(p_event);  // key and button taps shorter than a tick
    if (Ref<InputEventMouseButton> mb = p_event; mb.is_valid()) {
        Dictionary mouse = p_runtime->get("mouse_state");
        const int64_t index = (int64_t)mb->get_button_index();
        const bool pressed = mb->is_pressed();
        sub(mouse, "buttons_pressed")[index] = pressed;
        refresh_mouse_position(p_runtime, mb->get_position());
        Dictionary just = sub(mouse, "buttons_just_pressed");
        if (pressed && !(bool)just.get(index, false)) {
            just[index] = true;
        } else if (!pressed) {
            just[index] = false;
        }
        // Both the press and the release of a wheel "button" count.
        if (index == MOUSE_BUTTON_WHEEL_UP) {
            mouse["wheel_delta"] = (double)mouse.get("wheel_delta", 0.0) + 1.0;
        } else if (index == MOUSE_BUTTON_WHEEL_DOWN) {
            mouse["wheel_delta"] = (double)mouse.get("wheel_delta", 0.0) - 1.0;
        }
    } else if (Ref<InputEventMouseMotion> mm = p_event; mm.is_valid()) {
        Dictionary mouse = p_runtime->get("mouse_state");
        mouse["mouse_delta"] = (Vector2)mouse.get("mouse_delta", Vector2()) + mm->get_relative();
        refresh_mouse_position(p_runtime, mm->get_position());
    } else if (Ref<InputEventScreenTouch> st = p_event; st.is_valid()) {
        Dictionary touch = p_runtime->get("touch_state");
        Dictionary active = sub(touch, "active_touches");
        const int64_t index = st->get_index();
        const Vector2 position = st->get_position();
        if (st->is_pressed()) {
            Dictionary data;
            data["position"] = position;
            data["start_position"] = position;
            data["start_time_ms"] = now_msec();
            active[index] = data;
            sub(touch, "just_pressed")[index] = true;
        } else {
            // Lifted: a quick, short touch is a Tap; a long travel is a Swipe.
            if (active.has(index)) {
                const Dictionary data = active[index];
                const int64_t elapsed_ms = now_msec() - (int64_t)data.get("start_time_ms", 0);
                const double travel = (position - (Vector2)data.get("start_position", position)).length();
                if (elapsed_ms < 300 && travel < 50.0) {
                    sub(touch, "just_tapped")[index] = true;
                } else if (travel >= 50.0) {
                    sub(touch, "just_swiped")[index] = true;
                }
                active.erase(index);
            }
            sub(touch, "just_released")[index] = true;
        }
        touch["touch_count"] = (int64_t)active.size();
        if (active.size() >= 2) {
            // Adds the current finger distance (cleared each tick).
            touch["pinch_delta"] = (double)touch.get("pinch_delta", 0.0) + finger_distance(active);
        }
    } else if (Ref<InputEventScreenDrag> sd = p_event; sd.is_valid()) {
        Dictionary touch = p_runtime->get("touch_state");
        Dictionary active = sub(touch, "active_touches");
        const int64_t index = sd->get_index();
        if (active.has(index)) {
            Dictionary finger = active[index];
            finger["position"] = sd->get_position();
        }
        if (active.size() >= 2) { touch["pinch_delta"] = finger_distance(active); }
    }
}

void GDLinkRuntimeInput::setup_ui_listeners(Node *p_runtime) {
    if (!p_runtime) return;
    const Dictionary brick_data = p_runtime->get("brick_data");
    Dictionary ui_state = p_runtime->get("ui_state");
    Array connected = p_runtime->get("_connected_signals");
    // Target instance id -> listener keys, rebuilt on every setup so disabled / removed listeners drop out.
    Dictionary keys_by_target = p_runtime->get("_ui_listener_keys");
    keys_by_target.clear();
    Node *parent = p_runtime->get_parent();
    const Array ids = brick_data.keys();
    for (int i = 0; i < ids.size(); i++) {
        const Dictionary brick = brick_data[ids[i]];
        if (!(bool)brick.get("enabled", true)) continue;
        if (String(brick.get("category", "")) != "Listener") continue;
        const String type = brick.get("brick_type", "");
        if (type != "UI Hover" && type != "UI Click") continue;
        const Dictionary props = brick.get("properties", Dictionary());
        const String target_path = props.get("target_ui", "");

        Node *target = nullptr;
        if (target_path.is_empty()) {
            target = parent;
        } else {
            target = p_runtime->get_node_or_null(NodePath(target_path));
        }
        if (!target && parent) {
            target = parent->get_node_or_null(NodePath(target_path));
            if (!target) target = parent->find_child(target_path, true, false);
        }
        if (!target && p_runtime->get_tree() && p_runtime->get_tree()->get_root()) {
            Window *root = p_runtime->get_tree()->get_root();
            target = root->get_node_or_null(NodePath(target_path));
            if (!target) target = root->find_child(target_path, true, false);
        }
        if (!target || !Object::cast_to<Control>(target)) continue;

        const String state_key = String(ids[i]);
        const int64_t target_id = (int64_t)target->get_instance_id();
        Array target_keys = keys_by_target.get(target_id, Array());
        if (!target_keys.has(state_key)) target_keys.append(state_key);
        keys_by_target[target_id] = target_keys;
        // One connection per control / signal / runtime, bound to the control's id; the handler fans out to every
        // listener key registered for that control. (Binding the listener key instead wired only the first listener:
        // is_connected() matches the same method bound to another key.)
        auto hook = [&](const char *p_signal, const char *p_method) {
            const Callable callback = Callable(p_runtime, p_method).bind(target_id);
            if (!target->is_connected(p_signal, callback)) {
                target->connect(p_signal, callback);
                Dictionary record;
                record["target"] = target;
                record["signal_name"] = p_signal;
                record["callable"] = callback;
                connected.append(record);
            }
        };
        if (type == "UI Hover") {
            Dictionary entry;
            entry["is_hovering"] = false;
            entry["enter_triggered"] = false;
            entry["exit_triggered"] = false;
            ui_state[state_key] = entry;
            hook("mouse_entered", "_on_ui_hover_entered");
            hook("mouse_exited", "_on_ui_hover_exited");
        } else {
            const String button_type = props.get("button", "Left");
            const String click_mode = props.get("mode", "Pressed");
            const bool is_button = Object::cast_to<Button>(target) != nullptr;
            Dictionary entry;
            entry["click_triggered"] = false;
            entry["button_type"] = button_type;
            entry["mode"] = click_mode;
            entry["is_button"] = is_button;
            ui_state[state_key] = entry;
            // Button.pressed for a left press on a Button; gui_input for every other combination (no double trigger).
            if (is_button && button_type == "Left" && click_mode == "Pressed") hook("pressed", "_on_ui_button_pressed");
            hook("gui_input", "_on_ui_gui_input");
        }
    }
}

void GDLinkRuntimeInput::setup_signal_listeners(Node *p_runtime) {
    Node *parent = p_runtime ? p_runtime->get_parent() : nullptr;
    if (!parent) return;
    const Dictionary brick_data = p_runtime->get("brick_data");
    Array connected = p_runtime->get("_connected_signals");
    // "<target id>:<signal>" -> listener ids, rebuilt on every setup so removed listeners drop out.
    Dictionary keys_by_signal = p_runtime->get("_signal_listener_keys");
    keys_by_signal.clear();
    const Array ids = brick_data.keys();
    for (int i = 0; i < ids.size(); i++) {
        const Variant &brick_id = ids[i];
        const Dictionary brick = brick_data[brick_id];
        const String category = brick.get("category", brick.get("type", ""));
        const String type = brick.get("brick_type", brick.get("type", ""));
        if (category != "Listener" || type != "Signal") continue;
        const Dictionary props = brick.get("properties", Dictionary());
        const String signal_name = props.get("signal_name", "");
        if (signal_name.is_empty() || signal_name.begins_with("(")) continue;
        const String target_path = props.get("target_node", "");
        Node *target = parent;
        if (!target_path.is_empty()) {
            Node *found = parent->get_node_or_null(NodePath(target_path));
            if (!found) {
                UtilityFunctions::push_warning(
                        String("Signal Listener: Target node not found for '") + String(brick_id) + "'");
                continue;
            }
            target = found;
        }
        if (!target->has_signal(signal_name)) {
            UtilityFunctions::push_warning(
                    String("Signal Listener: Signal '") + signal_name + "' not found on " + String(target->get_name()));
            continue;
        }
        int64_t arg_count = 0;
        const TypedArray<Dictionary> signals = target->get_signal_list();
        for (int s = 0; s < signals.size(); s++) {
            const Dictionary sig = signals[s];
            if (String(sig.get("name", "")) == signal_name) {
                arg_count = Array(sig.get("args", Array())).size();
                break;
            }
        }
        // One connection per target / signal / runtime, bound to "<target id>:<signal>"; the handler fans out to every
        // listener registered for it. (Binding the listener id instead wired only the first listener: is_connected()
        // matches the same method bound to another id.) The signal's own arguments are dropped.
        const String signal_key = String::num_int64((int64_t)target->get_instance_id()) + ":" + signal_name;
        Array listener_ids = keys_by_signal.get(signal_key, Array());
        if (!listener_ids.has(brick_id)) listener_ids.append(brick_id);
        keys_by_signal[signal_key] = listener_ids;
        Callable callback = Callable(p_runtime, "_on_signal_triggered").bind(signal_key);
        if (arg_count > 0) callback = callback.unbind(arg_count);
        if (!target->is_connected(signal_name, callback)) {
            target->connect(signal_name, callback);
            Dictionary record;
            record["target"] = target;
            record["signal_name"] = signal_name;
            record["callable"] = callback;
            connected.append(record);
        }
    }
}

// Listener entries registered for a control, restricted to the wanted kind ("is_hovering" for UI Hover,
// "button_type" for UI Click).
static Array ui_entries_for(Node *p_runtime, const Variant &p_target_id, const char *p_kind_field) {
    Array out;
    const Dictionary keys_by_target = p_runtime->get("_ui_listener_keys");
    const Array keys = keys_by_target.get(p_target_id, Array());
    if (keys.is_empty()) return out;
    const Dictionary ui_state = p_runtime->get("ui_state");
    for (int i = 0; i < keys.size(); i++) {
        if (!ui_state.has(keys[i])) continue;
        const Dictionary entry = ui_state[keys[i]];
        if (entry.has(p_kind_field)) out.append(entry);
    }
    return out;
}

void GDLinkRuntimeInput::on_ui_hover(Node *p_runtime, const Variant &p_target_id, bool p_entered) {
    const Array entries = ui_entries_for(p_runtime, p_target_id, "is_hovering");
    for (int i = 0; i < entries.size(); i++) {
        Dictionary entry = entries[i];
        entry["is_hovering"] = p_entered;
        entry[p_entered ? "enter_triggered" : "exit_triggered"] = true;
    }
}

void GDLinkRuntimeInput::on_ui_button_pressed(Node *p_runtime, const Variant &p_target_id) {
    // Button.pressed fires for left presses only, so it counts only for a Left / Pressed listener.
    const Array entries = ui_entries_for(p_runtime, p_target_id, "button_type");
    for (int i = 0; i < entries.size(); i++) {
        Dictionary entry = entries[i];
        if (String(entry.get("button_type", "")) == "Left" && String(entry.get("mode", "")) == "Pressed") {
            entry["click_triggered"] = true;
        }
    }
}

void GDLinkRuntimeInput::on_ui_gui_input(Node *p_runtime, const Ref<InputEvent> &p_event, const Variant &p_target_id) {
    Ref<InputEventMouseButton> mb = p_event;
    if (mb.is_null()) return;
    const MouseButton button = mb->get_button_index();
    const Array entries = ui_entries_for(p_runtime, p_target_id, "button_type");
    for (int i = 0; i < entries.size(); i++) {
        Dictionary entry = entries[i];
        const String button_type = entry.get("button_type", "");
        const String mode = entry.get("mode", "");
        // A Left / Pressed listener on a Button uses the pressed signal instead (no double trigger).
        if ((bool)entry.get("is_button", false) && button_type == "Left" && mode == "Pressed") continue;
        bool matches = false;
        if (button_type == "Left")
            matches = button == MOUSE_BUTTON_LEFT;
        else if (button_type == "Right")
            matches = button == MOUSE_BUTTON_RIGHT;
        else if (button_type == "Middle")
            matches = button == MOUSE_BUTTON_MIDDLE;
        else if (button_type == "Any")
            matches = true;
        if (!matches) continue;
        if ((mode == "Pressed" && mb->is_pressed()) || (mode == "Released" && !mb->is_pressed())) {
            entry["click_triggered"] = true;
        }
    }
}

void GDLinkRuntimeInput::on_signal_triggered(Node *p_runtime, const Variant &p_signal_key) {
    // The native Signal listener reads and clears this latch, one entry per listener on that target / signal.
    const Dictionary keys_by_signal = p_runtime->get("_signal_listener_keys");
    const Array listener_ids = keys_by_signal.get(p_signal_key, Array());
    Dictionary triggers = p_runtime->get("signal_triggers");
    for (int i = 0; i < listener_ids.size(); i++) { triggers[listener_ids[i]] = true; }
}

void GDLinkRuntimeInput::_bind_methods() {
    ClassDB::bind_static_method(
            "GDLinkRuntimeInput", D_METHOD("capture_input", "runtime", "event"), &GDLinkRuntimeInput::capture_input);
    ClassDB::bind_static_method("GDLinkRuntimeInput", D_METHOD("refresh_mouse_position", "runtime", "screen_position"),
            &GDLinkRuntimeInput::refresh_mouse_position, DEFVAL(Variant()));
    ClassDB::bind_static_method(
            "GDLinkRuntimeInput", D_METHOD("setup_ui_listeners", "runtime"), &GDLinkRuntimeInput::setup_ui_listeners);
    ClassDB::bind_static_method("GDLinkRuntimeInput", D_METHOD("setup_signal_listeners", "runtime"),
            &GDLinkRuntimeInput::setup_signal_listeners);
    ClassDB::bind_static_method("GDLinkRuntimeInput", D_METHOD("on_ui_hover", "runtime", "target_id", "entered"),
            &GDLinkRuntimeInput::on_ui_hover);
    ClassDB::bind_static_method("GDLinkRuntimeInput", D_METHOD("on_ui_button_pressed", "runtime", "target_id"),
            &GDLinkRuntimeInput::on_ui_button_pressed);
    ClassDB::bind_static_method("GDLinkRuntimeInput", D_METHOD("on_ui_gui_input", "runtime", "event", "target_id"),
            &GDLinkRuntimeInput::on_ui_gui_input);
    ClassDB::bind_static_method("GDLinkRuntimeInput", D_METHOD("on_signal_triggered", "runtime", "signal_key"),
            &GDLinkRuntimeInput::on_signal_triggered);
    ClassDB::bind_static_method("GDLinkRuntimeInput", D_METHOD("now_msec"), &GDLinkRuntimeInput::now_msec);
    // The tap latch alone (capture_input already feeds it): for test runtimes that capture input another way.
    ClassDB::bind_static_method("GDLinkRuntimeInput", D_METHOD("latch_input", "event"), &GDLinkInputLatch::record);
    ClassDB::bind_static_method("GDLinkRuntimeInput", D_METHOD("set_clock_override_msec", "msec"),
            &GDLinkRuntimeInput::set_clock_override_msec);
}

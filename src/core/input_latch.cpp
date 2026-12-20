/**
 * GDLinkInputLatch: see input_latch.h.
 */

#include "input_latch.h"

#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/input_map.hpp>

#include <string>
#include <unordered_map>

using namespace godot;

namespace {

struct LatchState {
    std::unordered_map<int64_t, GDLinkInputLatch::Counts> by_code[3];
    GDLinkInputLatch::Counts any[3];
    std::unordered_map<std::string, GDLinkInputLatch::Counts>
            by_action[2];  // InputMap action name (UTF-8); [1] = exact
    uint64_t last_event = 0;
};

LatchState &state() {
    static LatchState s;
    return s;
}

void count(GDLinkInputLatch::Source p_source, int64_t p_code, bool p_pressed) {
    if (p_code == 0) return;  // no key / button
    LatchState &s = state();
    for (GDLinkInputLatch::Counts *c : { &s.by_code[p_source][p_code], &s.any[p_source] }) {
        if (p_pressed) {
            c->presses++;
            c->last_pressed = p_code;
        } else {
            c->releases++;
        }
    }
}

// Every InputMap action the event presses or releases (echoes and mouse motion never do).
void record_actions(const Ref<InputEvent> &p_event) {
    if (Object::cast_to<InputEventMouseMotion>(p_event.ptr())) return;
    if (const InputEventKey *key = Object::cast_to<InputEventKey>(p_event.ptr())) {
        if (key->is_echo()) return;
    }
    InputMap *map = InputMap::get_singleton();
    if (!map) return;
    LatchState &s = state();
    const TypedArray<StringName> actions = map->get_actions();
    for (int64_t i = 0; i < actions.size(); i++) {
        const StringName action = actions[i];
        for (int exact = 0; exact < 2; exact++) {
            const bool pressed = p_event->is_action_pressed(action, false, exact == 1);
            const bool released = !pressed && p_event->is_action_released(action, exact == 1);
            if (!pressed && !released) continue;
            GDLinkInputLatch::Counts &c = s.by_action[exact][String(action).utf8().get_data()];
            if (pressed)
                c.presses++;
            else
                c.releases++;
        }
    }
}

} // namespace

void GDLinkInputLatch::record(const Ref<InputEvent> &p_event) {
    if (p_event.is_null()) return;
    LatchState &s = state();
    const uint64_t id = p_event->get_instance_id();
    if (id == s.last_event) return;  // the same event delivered to another runtime
    s.last_event = id;
    record_actions(p_event);
    if (const InputEventKey *key = Object::cast_to<InputEventKey>(p_event.ptr())) {
        if (key->is_echo()) return;  // auto-repeat is not a new press
        count(KEY, (int64_t)key->get_keycode(), key->is_pressed());
        count(PHYSICAL_KEY, (int64_t)key->get_physical_keycode(), key->is_pressed());
    } else if (const InputEventMouseButton *mb = Object::cast_to<InputEventMouseButton>(p_event.ptr())) {
        const MouseButton b = mb->get_button_index();
        if (b == MOUSE_BUTTON_WHEEL_UP || b == MOUSE_BUTTON_WHEEL_DOWN || b == MOUSE_BUTTON_WHEEL_LEFT ||
                b == MOUSE_BUTTON_WHEEL_RIGHT) {
            return;  // the wheel is not a button here
        }
        count(MOUSE_BUTTON, (int64_t)b, mb->is_pressed());
    }
}

GDLinkInputLatch::Counts GDLinkInputLatch::of(Source p_source, int64_t p_code) {
    LatchState &s = state();
    if (p_code == ANY) return s.any[p_source];
    auto it = s.by_code[p_source].find(p_code);
    return it == s.by_code[p_source].end() ? Counts() : it->second;
}

GDLinkInputLatch::Counts GDLinkInputLatch::of_action(const StringName &p_action, bool p_exact) {
    LatchState &s = state();
    const auto &map = s.by_action[p_exact ? 1 : 0];
    auto it = map.find(String(p_action).utf8().get_data());
    return it == map.end() ? Counts() : it->second;
}

/**
 * Input latch: counts key and mouse-button presses and releases as the input events arrive.
 *
 * Listeners look at the keyboard, mouse and InputMap actions once per tick. A tap that goes down and up between two
 * ticks is gone by the time they look, so polling alone misses it. Every runtime forwards its input events here (an
 * event reaching several runtimes is counted once); a listener keeps a GDLinkLatchCursor and asks it, each tick,
 * whether a press or a release happened since its previous tick.
 */

#ifndef GDLINK_INPUT_LATCH_H
#define GDLINK_INPUT_LATCH_H

#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include <cstdint>

namespace godot {

class GDLinkInputLatch {
public:
    enum Source { KEY = 0, PHYSICAL_KEY = 1, MOUSE_BUTTON = 2 };
    static constexpr int64_t ANY = -1;

    struct Counts {
        uint64_t presses = 0;
        uint64_t releases = 0;
        int64_t last_pressed = 0;  // for ANY: the code of the latest press
    };

    static void record(const Ref<InputEvent> &p_event);
    static Counts of(Source p_source, int64_t p_code);  // p_code = ANY: every code of that source
    // Presses / releases of one InputMap action (any event bound to it: key, mouse button, joypad button or axis).
    // p_exact counts only events that match the action exactly (no extra modifier keys).
    static Counts of_action(const StringName &p_action, bool p_exact = false);
};

// One listener's view of one input (a key, a mouse button, or ANY of a source).
struct GDLinkLatchCursor {
    bool pressed = false;   // a press arrived since the previous step
    bool released = false;  // a release arrived since the previous step
    int64_t last_pressed = 0;

    void step(GDLinkInputLatch::Source p_source, int64_t p_code) {
        step_counts(GDLinkInputLatch::of(p_source, p_code), (int64_t(p_source) << 56) ^ p_code);
    }
    void step_action(const StringName &p_action, bool p_exact) {
        step_counts(GDLinkInputLatch::of_action(p_action, p_exact),
                int64_t(String(p_action).hash()) | (int64_t(1) << 62) | (p_exact ? (int64_t(1) << 61) : 0));
    }
    void reset() {
        _synced = false;
        pressed = released = false;
    }

private:
    void step_counts(const GDLinkInputLatch::Counts &p_now, int64_t p_identity) {
        const bool fresh = !_synced || p_identity != _identity;  // first look, or the watched input changed
        pressed = !fresh && p_now.presses != _presses;
        released = !fresh && p_now.releases != _releases;
        last_pressed = p_now.last_pressed;
        _presses = p_now.presses;
        _releases = p_now.releases;
        _identity = p_identity;
        _synced = true;
    }

    bool _synced = false;
    int64_t _identity = 0;
    uint64_t _presses = 0;
    uint64_t _releases = 0;
};

} // namespace godot

#endif // GDLINK_INPUT_LATCH_H

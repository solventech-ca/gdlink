/**
 * KeyboardListener
 *
 * Detects keyboard input with support for:
 * - Key detection (any key by name)
 * - Trigger modes: While Held, On Press, On Release
 * - Modifier keys: Shift, Ctrl, Alt
 * - Physical vs logical key detection
 * - Invert option
 *
 */

#ifndef KEYBOARD_LISTENER_H
#define KEYBOARD_LISTENER_H

#include "../core/logic_brick.h"
#include "../core/input_latch.h"
#include "../core/brick_config.h"

#include <vector>

namespace godot {

// The Keyboard listener's properties parsed once (core/brick_config.h): it runs on every tick, often many per runtime.
struct KeyboardConfig {
    enum Trigger { WHILE_HELD, ON_PRESS, ON_RELEASE, OTHER };
    String key;            // as saved; "W" when empty
    String trigger_mode;   // as saved; "While Held" when empty
    Trigger trigger = WHILE_HELD;
    Key key_code = KEY_NONE;  // OS::find_keycode_from_string(key) unless Any Key
    bool pulse = false;
    bool invert = false;
    bool require_shift = false;
    bool require_ctrl = false;
    bool require_alt = false;
    bool any_key = false;
    bool verbose = false;
    bool expose_keyboard_data = false;
    bool expose_global = false;

    void parse(const Dictionary &p_props);
};

class KeyboardListener : public LogicBrick {
    GDCLASS(KeyboardListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    // State tracking
    bool was_pressed;
    bool verbose_hold_active = false;
    // Any Key: keys held on the previous tick, so each key has its own press/release edge.
    std::vector<int64_t> _any_prev_held;
    GDLinkLatchCursor _latch;  // presses / releases between ticks
    gdlink::BrickConfigCache<KeyboardConfig> _config;
    Node *_cached_runtime_node = nullptr;
    Node *_cached_game_object = nullptr;

public:
    KeyboardListener();

    // Core evaluation
    bool evaluate();
    void reset_state();

    // Override from LogicBrick
    void _on_tick() override;
};

} // namespace godot

#endif // KEYBOARD_LISTENER_H

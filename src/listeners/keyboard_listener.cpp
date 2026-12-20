/**
 * KeyboardListener
 */

#include "keyboard_listener.h"
#include "../core/brick_schema.h"
#include "listener_output_utils.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(KeyboardListener) {
    s.id("keyboard").name("Keyboard").category(LogicBrick::TYPE_LISTENER).menu("Input").menu_slot(201).icon("Keyboard");
    s.menu_tooltip("Reacts when a key is pressed, held, or released. Choose a specific key or listen for any key.");
    s.prop_bool("any_key", false)
            .label("Any Key")
            .tooltip(
                    "Trigger on any keyboard key (e.g. \"press any key\"). The exposed Key Var receives the key that was pressed");
    s.prop("key", "key_capture", "W")
            .label("Key")
            .tooltip(
                    "Which key activates this listener. Use Press to capture a key. Enable Any Key to accept every key.")
            .visible_if("any_key", false);
    s.prop_option("trigger_mode", "While Held", { "While Held", "On Press", "On Release" })
            .label("Trigger")
            .tooltip(
                    "While Held stays active while the key is down. On Press or On Release reacts once to that transition.");
    s.prop_bool("pulse", false)
            .label("Pulse")
            .tooltip(
                    "On matches the key in the current keyboard layout. Off matches the physical key position. Trigger controls when the listener reacts.");
    s.prop_bool("invert", false).label("Invert").tooltip("Trigger when key is NOT pressed");
    s.prop_bool("require_shift", false).label("Shift").tooltip("Require Shift key held");
    s.prop_bool("require_ctrl", false).label("Ctrl").tooltip("Require Ctrl key held");
    s.prop_bool("require_alt", false).label("Alt").tooltip("Require Alt key held");
    s.prop_bool("expose_keyboard_data", false)
            .label("Expose Data")
            .tooltip("Write key name, pressed state, and modifier info into variables when the listener fires");
    s.prop_option("expose_scope", "Local", { "Local", "Global" })
            .label("Expose Scope")
            .tooltip("Where exposed keyboard variables are written")
            .visible_if("expose_keyboard_data", true);
    s.prop_variable("expose_key_var", "")
            .label("Key Var")
            .tooltip("Variable that receives the configured key name")
            .visible_if("expose_keyboard_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_pressed_var", "")
            .label("Pressed Var")
            .tooltip("Variable that receives whether the key is currently pressed")
            .visible_if("expose_keyboard_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_modifiers_var", "")
            .label("Mods Var")
            .tooltip("Variable that receives held modifier names")
            .visible_if("expose_keyboard_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_shift_var", "")
            .label("Shift Var")
            .tooltip("Variable that receives Shift state")
            .visible_if("expose_keyboard_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_ctrl_var", "")
            .label("Ctrl Var")
            .tooltip("Variable that receives Ctrl state")
            .visible_if("expose_keyboard_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_alt_var", "")
            .label("Alt Var")
            .tooltip("Variable that receives Alt state")
            .visible_if("expose_keyboard_data", true)
            .variable_scope_property("expose_scope");
    s.prop_string("expose_prefix", "keyboard")
            .label("Expose Prefix")
            .tooltip("Compatibility fallback when explicit output variables are empty")
            .hidden();
}

namespace {

void expose_keyboard_payload(Node *runtime_node, Node *target, bool use_global_scope, const Dictionary &props,
        const String &key_name, bool pressed, bool shift, bool ctrl, bool alt) {
    String modifier_text = "";
    if (shift) modifier_text += "Shift ";
    if (ctrl) modifier_text += "Ctrl ";
    if (alt) modifier_text += "Alt ";
    modifier_text = modifier_text.strip_edges();

    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_key_var", "expose_prefix", "key", "keyboard"), key_name);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_pressed_var", "expose_prefix", "pressed", "keyboard"), pressed);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_modifiers_var", "expose_prefix", "modifiers", "keyboard"),
            modifier_text);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_shift_var", "expose_prefix", "shift", "keyboard"), shift);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_ctrl_var", "expose_prefix", "ctrl", "keyboard"), ctrl);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_alt_var", "expose_prefix", "alt", "keyboard"), alt);
}

// As LogicBrick::get_property: a missing key reads as null (so the conversions below match the per-tick reads they
// replace).
Variant prop(const Dictionary &p_props, const char *p_key) { return p_props.has(p_key) ? p_props[p_key] : Variant(); }

} // namespace

void KeyboardConfig::parse(const Dictionary &p_props) {
    key = prop(p_props, "key").operator String();
    if (key.is_empty()) key = "W";
    pulse = prop(p_props, "pulse").operator bool();
    trigger_mode = prop(p_props, "trigger_mode").operator String();
    if (trigger_mode.is_empty()) trigger_mode = "While Held";
    trigger = trigger_mode == "While Held" ? WHILE_HELD
            : trigger_mode == "On Press"   ? ON_PRESS
            : trigger_mode == "On Release" ? ON_RELEASE
                                           : OTHER;
    invert = prop(p_props, "invert").operator bool();
    require_shift = prop(p_props, "require_shift").operator bool();
    require_ctrl = prop(p_props, "require_ctrl").operator bool();
    require_alt = prop(p_props, "require_alt").operator bool();
    any_key = prop(p_props, "any_key").operator bool();
    OS *os = OS::get_singleton();
    key_code = (os && !any_key) ? os->find_keycode_from_string(key) : KEY_NONE;
    verbose = prop(p_props, "verbose").operator bool();
    expose_keyboard_data = prop(p_props, "expose_keyboard_data").operator bool();
    expose_global = prop(p_props, "expose_scope").operator String() == "Global";
}

void KeyboardListener::_bind_methods() {
    ClassDB::bind_method(D_METHOD("evaluate"), &KeyboardListener::evaluate);
    ClassDB::bind_method(D_METHOD("reset_state"), &KeyboardListener::reset_state);
}

KeyboardListener::KeyboardListener() {
    was_pressed = false;
    verbose_hold_active = false;
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
    set_brick_type(TYPE_LISTENER);
}

bool KeyboardListener::evaluate() {
    // Configuration from brick properties, parsed when they change.
    const KeyboardConfig &c = _config.get(this);
    String key = c.key;
    const bool pulse = c.pulse;
    const String &trigger_mode = c.trigger_mode;
    const bool invert = c.invert;
    const bool require_shift = c.require_shift;
    const bool require_ctrl = c.require_ctrl;
    const bool require_alt = c.require_alt;

    Input *input = Input::get_singleton();
    if (!input) return false;

    OS *os = OS::get_singleton();
    const bool any_key = c.any_key;
    const Key key_code = c.key_code;
    // A tap that went down and up between two ticks: the latch counted it (read every tick, also when modifiers fail).
    _latch.step(pulse ? GDLinkInputLatch::KEY : GDLinkInputLatch::PHYSICAL_KEY,
            any_key ? GDLinkInputLatch::ANY : (int64_t)key_code);

    // Check modifiers first
    if (require_shift && !input->is_key_pressed(KEY_SHIFT)) { return invert ? true : false; }
    if (require_ctrl && !input->is_key_pressed(KEY_CTRL)) { return invert ? true : false; }
    if (require_alt && !input->is_key_pressed(KEY_ALT)) { return invert ? true : false; }

    // Determine current physical state
    bool currently_pressed = false;
    // Any Key: every key is edge-tracked on its own, like Mouse "Any Button": On Press fires when
    // any key goes down (also a second key while another is held), On Release when any key goes
    // up (also while another is still held), While Held while any key is down.
    bool any_override = false;
    bool any_result = false;
    if (any_key) {
        std::vector<int64_t> held_now;
        auto check = [&](int64_t code) {
            Key k = static_cast<Key>(code);
            if (pulse ? input->is_key_pressed(k) : input->is_physical_key_pressed(k)) held_now.push_back(code);
        };
        for (int64_t code = 0x20; code <= 0xFF; code++) check(code);
        for (int64_t code = 0x01; code <= 0xFF; code++) check(int64_t(KEY_SPECIAL) | code);
        auto contains = [](const std::vector<int64_t> &v, int64_t c) {
            for (int64_t x : v)
                if (x == c) return true;
            return false;
        };
        int64_t pressed_code = -1, released_code = -1;
        for (int64_t c : held_now)
            if (!contains(_any_prev_held, c)) {
                pressed_code = c;
                break;
            }
        for (int64_t c : _any_prev_held)
            if (!contains(held_now, c)) {
                released_code = c;
                break;
            }
        currently_pressed = !held_now.empty();
        int64_t shown = -1;
        if (pressed_code < 0 && _latch.pressed) pressed_code = _latch.last_pressed;
        if (c.trigger == KeyboardConfig::ON_PRESS) {
            any_result = pressed_code >= 0;
            shown = pressed_code;
        } else if (c.trigger == KeyboardConfig::ON_RELEASE) {
            any_result = released_code >= 0 || _latch.released;
            shown = released_code;
        } else {
            any_result = currently_pressed || _latch.pressed;
            shown = currently_pressed ? held_now[0] : pressed_code;
        }
        any_override = true;
        key = (shown >= 0 && os) ? os->get_keycode_string(static_cast<Key>(shown)) : String("Any");
        _any_prev_held = held_now;
    } else if (pulse) {
        currently_pressed = input->is_key_pressed(key_code);
    } else {
        currently_pressed = input->is_physical_key_pressed(key_code);
    }

    bool is_triggered = false;

    if (any_override) {
        is_triggered = any_result;
    } else if (c.trigger == KeyboardConfig::WHILE_HELD) {
        is_triggered = currently_pressed || _latch.pressed;
    } else if (c.trigger == KeyboardConfig::ON_PRESS) {
        is_triggered = (currently_pressed && !was_pressed) || _latch.pressed;
    } else if (c.trigger == KeyboardConfig::ON_RELEASE) {
        is_triggered = (!currently_pressed && was_pressed) || _latch.released;
    }

    // Update state
    was_pressed = currently_pressed;

    if (c.verbose) {
        bool treat_as_hold = (c.trigger == KeyboardConfig::WHILE_HELD);
        bool should_log = false;
        if (is_triggered) {
            if (!treat_as_hold || !verbose_hold_active) {
                should_log = true;
                verbose_hold_active = treat_as_hold;
            }
        } else if (treat_as_hold && !currently_pressed) {
            verbose_hold_active = false;
        }

        if (should_log) {
            String label = String(get_name());
            String modifier_text = "";
            if (require_shift) { modifier_text += "Shift "; }
            if (require_ctrl) { modifier_text += "Ctrl "; }
            if (require_alt) { modifier_text += "Alt "; }
            if (modifier_text.is_empty()) {
                modifier_text = "none";
            } else {
                modifier_text = modifier_text.strip_edges();
            }
            String msg =
                    vformat("[Keyboard] %s | key=%s mode=%s modifiers=%s", label, key, trigger_mode, modifier_text);
            LogicBrick::verbose_log(Object::cast_to<Node>(get_parent()), label, msg);
        }
    }

    bool final_result = invert ? !is_triggered : is_triggered;

    // Variable exposure
    if (final_result && c.expose_keyboard_data) {
        expose_keyboard_payload(_cached_runtime_node, _cached_game_object, c.expose_global, get_properties(), key,
                currently_pressed, input->is_key_pressed(KEY_SHIFT), input->is_key_pressed(KEY_CTRL),
                input->is_key_pressed(KEY_ALT));
    }

    return final_result;
}

void KeyboardListener::reset_state() {
    was_pressed = false;
    _any_prev_held.clear();
    _latch.reset();
}

void KeyboardListener::_on_tick() {
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) {
            _cached_runtime_node = cpp_mgr->get_parent();
            if (_cached_runtime_node) { _cached_game_object = _cached_runtime_node->get_parent(); }
        }
    }
    if (evaluate()) {
        set_state(STATE_ACTIVE);
    } else {
        set_state(STATE_INACTIVE);
    }
}

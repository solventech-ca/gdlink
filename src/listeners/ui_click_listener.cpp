/**
 * UIClickListener
 * Reads ui_state, filled by the runtime (GDLinkRuntimeInput::setup_ui_listeners and the Control signals).
 *
 * ui_state[brick_name] structure for click bricks:
 *   "click_triggered" : bool   -- true on the tick a qualifying click occurred (edge, reset per tick)
 *   "button_type"     : String -- "Left", "Right", "Middle", "Any" (set at setup time)
 *   "mode"            : String -- "Pressed" or "Released" (set at setup time)
 *   "is_button"       : bool   -- true if target is a Button node
 *
 * button options: "Left", "Right", "Middle", "Any"
 * mode options:   "Pressed", "Released"
 */

#include "ui_click_listener.h"
#include "../core/brick_schema.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(UIClickListener) {
    s.id("ui_click").name("UI Click").category(LogicBrick::TYPE_LISTENER).menu("Input").menu_slot(208).icon("Button");
    s.menu_tooltip("Reacts when the chosen mouse button is pressed or released on a Godot Control.");
    s.prop_string("target_ui", "").label("Target UI").tooltip("Path to Control node. Empty = this Control.");
    s.prop_option("button", "Left", { "Left", "Right", "Middle", "Any" })
            .label("Button")
            .tooltip("Mouse button to detect")
            .pack_group("btn_mode");
    s.prop_option("mode", "Pressed", { "Pressed", "Released" })
            .label("Mode")
            .tooltip("Trigger on press or release")
            .pack_group("btn_mode");
    s.prop_bool("invert", false).label("Invert").tooltip("Trigger when button is NOT clicked");
    s.prop_bool("verbose", false).label("Verbose").tooltip("Log click events to console").hidden();
}

void UIClickListener::_bind_methods() { ClassDB::bind_method(D_METHOD("evaluate"), &UIClickListener::evaluate); }

UIClickListener::UIClickListener() {
    _cached_runtime_node = nullptr;
    set_brick_type(TYPE_LISTENER);
}

UIClickListener::~UIClickListener() { _cached_runtime_node = nullptr; }

bool UIClickListener::evaluate() {
    if (!_cached_runtime_node) return false;

    Variant us_variant = _cached_runtime_node->get("ui_state");
    if (us_variant.get_type() != Variant::DICTIONARY) return false;
    Dictionary ui_state = us_variant.operator Dictionary();

    String state_key = String(get_name());
    if (!ui_state.has(state_key)) {
        // Target not found or not set up — ui_state entry missing
        return false;
    }

    Dictionary click_state = ui_state[state_key].operator Dictionary();

    bool invert = get_property("invert").operator bool();
    bool verbose = get_property("verbose").operator bool();

    bool result = click_state.get("click_triggered", false).operator bool();
    bool final_result = invert ? !result : result;

    if (verbose && final_result) {
        String label = String(get_name());
        String button = get_property("button").operator String();
        String mode = get_property("mode").operator String();
        String msg = vformat(
                "[UIClick] %s | button=%s mode=%s triggered=%s", label, button, mode, result ? "true" : "false");
        UtilityFunctions::print(msg);
    }

    return final_result;
}

void UIClickListener::_on_tick() {
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) { _cached_runtime_node = Object::cast_to<Node>(cpp_mgr->get_parent()); }
    }

    set_state(evaluate() ? STATE_ACTIVE : STATE_INACTIVE);
}

/**
 * UIHoverListener
 * Reads ui_state, filled by the runtime (GDLinkRuntimeInput::setup_ui_listeners and the Control signals).
 *
 * ui_state[brick_name] structure for hover bricks:
 *   "is_hovering"     : bool   -- true while mouse is over the target Control
 *   "enter_triggered" : bool   -- true on the tick mouse first enters (edge, reset per tick)
 *   "exit_triggered"  : bool   -- true on the tick mouse exits (edge, reset per tick)
 *
 * mode options: "Enter", "Exit", "Over"
 */

#include "ui_hover_listener.h"
#include "../core/brick_schema.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(UIHoverListener) {
    s.id("ui_hover")
            .name("UI Hover")
            .category(LogicBrick::TYPE_LISTENER)
            .menu("Input")
            .menu_slot(207)
            .menu_separator()
            .icon("Control");
    s.menu_tooltip("Reacts when the cursor enters, leaves, or stays over a Godot Control.");
    s.prop_string("target_ui", "").label("Target UI").tooltip("Path to Control node. Empty = this Control.");
    s.prop_option("mode", "Enter", { "Enter", "Exit", "Over" })
            .label("Mode")
            .tooltip("Enter: Mouse enters (edge) | Exit: Mouse exits (edge) | Over: While hovering");
    s.prop_bool("pulse", true)
            .label("Pulse")
            .tooltip("Pulse positive every frame while hovering (Over mode only)")
            .visible_if("mode", "Over");
    s.prop_bool("invert", false).label("Invert").tooltip("Trigger when condition is NOT met");
    s.prop_bool("verbose", false).label("Verbose").tooltip("Log hover events to console").hidden();
}

void UIHoverListener::_bind_methods() { ClassDB::bind_method(D_METHOD("evaluate"), &UIHoverListener::evaluate); }

UIHoverListener::UIHoverListener() {
    _cached_runtime_node = nullptr;
    set_brick_type(TYPE_LISTENER);
}

UIHoverListener::~UIHoverListener() { _cached_runtime_node = nullptr; }

bool UIHoverListener::evaluate() {
    if (!_cached_runtime_node) return false;

    Variant us_variant = _cached_runtime_node->get("ui_state");
    if (us_variant.get_type() != Variant::DICTIONARY) return false;
    Dictionary ui_state = us_variant.operator Dictionary();

    String state_key = String(get_name());
    if (!ui_state.has(state_key)) {
        // Target not found or not set up — ui_state entry missing
        return false;
    }

    Dictionary hover_state = ui_state[state_key].operator Dictionary();

    String mode = get_property("mode").operator String();
    if (mode.is_empty()) mode = "Enter";
    bool invert = get_property("invert").operator bool();
    bool verbose = get_property("verbose").operator bool();
    bool result = false;

    if (mode == "Enter") {
        result = hover_state.get("enter_triggered", false).operator bool();
    } else if (mode == "Exit") {
        result = hover_state.get("exit_triggered", false).operator bool();
    } else { // "Over"
        result = hover_state.get("is_hovering", false).operator bool();
    }

    bool final_result = invert ? !result : result;

    if (verbose && final_result) {
        String label = String(get_name());
        String msg = vformat("[UIHover] %s | mode=%s hovering=%s", label, mode,
                hover_state.get("is_hovering", false).operator bool() ? "true" : "false");
        UtilityFunctions::print(msg);
    }

    return final_result;
}

void UIHoverListener::_on_tick() {
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) { _cached_runtime_node = Object::cast_to<Node>(cpp_mgr->get_parent()); }
    }

    set_state(evaluate() ? STATE_ACTIVE : STATE_INACTIVE);
}

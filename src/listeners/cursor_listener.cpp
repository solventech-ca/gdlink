/**
 * CursorListener
 */

#include "cursor_listener.h"
#include "../core/brick_schema.h"
#include "listener_output_utils.h"

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/transform2d.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(CursorListener) {
    s.id("cursor_listener")
            .name("Cursor")
            .category(LogicBrick::TYPE_LISTENER)
            .menu("Input")
            .menu_slot(203)
            .icon("ToolSelect");
    s.dimension("Shared")
            .hosts({ "Node2D", "Node3D", "Control" })
            .menu_tooltip(
                    "Triggers from cursor presence or movement and can write the cursor's screen coordinates into variables.");
    s.prop_option("mode", "Always", { "Always", "Moved", "Inside Window" })
            .label("Mode")
            .tooltip("When cursor position should trigger the listener.");
    s.prop_option("scope", "Local", { "Local", "Global" })
            .label("Scope")
            .tooltip("Where cursor variables are written.");
    s.prop_variable("variable_name", "cursor_position")
            .label("Variable")
            .tooltip("Vector2 variable that receives current screen/viewport cursor position.")
            .variable_scope_property("scope");
    s.prop_variable("x_var", "")
            .label("X Var")
            .tooltip("Variable that receives cursor screen X when components are enabled")
            .visible_if("write_components", true)
            .variable_scope_property("scope");
    s.prop_variable("y_var", "")
            .label("Y Var")
            .tooltip("Variable that receives cursor screen Y when components are enabled")
            .visible_if("write_components", true)
            .variable_scope_property("scope");
    s.prop_variable("world_2d_var", "")
            .label("World2D Var")
            .tooltip("Variable that receives cursor 2D world position")
            .visible_if("write_world_2d", true)
            .variable_scope_property("scope");
    s.prop_string("prefix", "cursor")
            .label("Prefix")
            .tooltip("Compatibility fallback when explicit output variables are empty")
            .hidden();
    s.prop_float("movement_threshold", 1.0)
            .label("Move Thresh")
            .tooltip("[Moved] Minimum cursor delta before this listener fires.")
            .min(0.0)
            .max(100.0)
            .visible_if("mode", "Moved");
    s.prop_bool("write_components", true).label("Write X/Y").tooltip("Also write {prefix}_x and {prefix}_y.");
    s.prop_bool("write_world_2d", true)
            .label("World 2D")
            .tooltip("Also write {prefix}_world_2d using the viewport canvas transform.");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Native debug output; controlled by the ladybug header button.")
            .hidden();
    s.prop_bool("invert", false)
            .label("Invert")
            .tooltip("Invert the listener output (True becomes False, False becomes True)");
}

namespace {

Dictionary get_runtime_mouse_state(Node *runtime_node) {
    if (!runtime_node) { return Dictionary(); }
    Variant mouse_state = runtime_node->get("mouse_state");
    if (mouse_state.get_type() == Variant::DICTIONARY) { return mouse_state; }
    return Dictionary();
}

Vector2 get_cursor_position(Node *runtime_node, const Dictionary &mouse_state) {
    if (mouse_state.has("mouse_position")) { return mouse_state.get("mouse_position", Vector2()).operator Vector2(); }
    Viewport *viewport = runtime_node ? runtime_node->get_viewport() : nullptr;
    return viewport ? viewport->get_mouse_position() : Vector2();
}

Vector2 get_cursor_world_2d(Node *runtime_node, const Dictionary &mouse_state, const Vector2 &screen_position) {
    if (mouse_state.has("mouse_position_world_2d")) {
        return mouse_state.get("mouse_position_world_2d", screen_position).operator Vector2();
    }
    Viewport *viewport = runtime_node ? runtime_node->get_viewport() : nullptr;
    if (!viewport) { return screen_position; }
    Transform2D canvas_transform = viewport->get_canvas_transform();
    return canvas_transform.affine_inverse().xform(screen_position);
}

bool is_inside_viewport(Node *runtime_node, const Vector2 &screen_position) {
    Viewport *viewport = runtime_node ? runtime_node->get_viewport() : nullptr;
    if (!viewport) { return false; }
    Rect2 rect = viewport->get_visible_rect();
    return rect.has_point(screen_position);
}

} // namespace

void CursorListener::_bind_methods() {
    ClassDB::bind_method(D_METHOD("evaluate"), &CursorListener::evaluate);
    ClassDB::bind_method(D_METHOD("reset_state"), &CursorListener::reset_state);
}

CursorListener::CursorListener() { set_brick_type(TYPE_LISTENER); }

CursorListener::~CursorListener() {
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
}

bool CursorListener::evaluate() {
    Dictionary props = get_properties();
    String mode = props.get("mode", "Always").operator String();
    String scope = props.get("scope", "Local").operator String();
    String variable_name = props.get("variable_name", "cursor_position").operator String().strip_edges();
    bool write_components = props.get("write_components", true).operator bool();
    bool write_world_2d = props.get("write_world_2d", true).operator bool();
    bool verbose = props.get("verbose", false).operator bool();
    double movement_threshold = props.get("movement_threshold", 0.0).operator double();

    Dictionary mouse_state = get_runtime_mouse_state(_cached_runtime_node);
    Vector2 screen_position = get_cursor_position(_cached_runtime_node, mouse_state);
    Vector2 world_2d = get_cursor_world_2d(_cached_runtime_node, mouse_state, screen_position);
    Vector2 delta = mouse_state.get("mouse_delta", Vector2()).operator Vector2();

    if (variable_name.is_empty()) {
        variable_name = gdlink_listener_output_key(props, "variable_name", "prefix", "position", "cursor");
    }
    gdlink_store_listener_value(
            _cached_runtime_node, _cached_game_object, scope == "Global", variable_name, screen_position);
    if (write_components) {
        gdlink_store_listener_value(_cached_runtime_node, _cached_game_object, scope == "Global",
                gdlink_listener_output_key(props, "x_var", "prefix", "x", "cursor"), screen_position.x);
        gdlink_store_listener_value(_cached_runtime_node, _cached_game_object, scope == "Global",
                gdlink_listener_output_key(props, "y_var", "prefix", "y", "cursor"), screen_position.y);
    }
    if (write_world_2d) {
        gdlink_store_listener_value(_cached_runtime_node, _cached_game_object, scope == "Global",
                gdlink_listener_output_key(props, "world_2d_var", "prefix", "world_2d", "cursor"), world_2d);
    }

    bool result = false;
    if (mode == "Moved") {
        result = delta.length() >= movement_threshold;
    } else if (mode == "Inside Window") {
        result = is_inside_viewport(_cached_runtime_node, screen_position);
    } else {
        result = true;
    }

    if (verbose) {
        if (result && !_verbose_hold_active) {
            String label = String(get_name()).is_empty() ? String("cursor_listener") : String(get_name());
            UtilityFunctions::print(vformat("[Cursor] %s | %s | pos=(%.2f,%.2f) world=(%.2f,%.2f) scope=%s var=%s",
                    label, mode, screen_position.x, screen_position.y, world_2d.x, world_2d.y, scope, variable_name));
            _verbose_hold_active = true;
        } else if (!result) {
            _verbose_hold_active = false;
        }
    }

    return result;
}

void CursorListener::reset_state() { _verbose_hold_active = false; }

void CursorListener::_on_tick() {
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) {
            _cached_runtime_node = Object::cast_to<Node>(cpp_mgr->get_parent());
            if (_cached_runtime_node) { _cached_game_object = _cached_runtime_node->get_parent(); }
        }
    }
    set_state(evaluate() ? STATE_ACTIVE : STATE_INACTIVE);
}

/**
 * WindowExecutor
 *
 * Modes: Go Fullscreen, Go Windowed, Set Size, Set Position, Set Title
 */

#include "window_executor.h"
#include "../core/brick_schema.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include "executor_helpers.h"

using namespace godot;

GDLINK_BRICK_SCHEMA(WindowExecutor) {
    s.id("window").name("Window").category(LogicBrick::TYPE_EXECUTOR).menu("System").menu_slot(310).icon("Window");
    s.menu_tooltip("Changes the game window mode, size, or border settings.");
    s.prop_option("mode", "Windowed",
             { "Windowed", "Minimized", "Maximized", "Fullscreen", "Exclusive Fullscreen", "Set Size", "Set Position",
                     "Set Title" })
            .label("Mode")
            .tooltip("Window mode to apply when this brick activates");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log window mode change to console (controlled by ladybug button)")
            .hidden();
    s.prop("size", "vector2", Variant(Vector2(1280.0, 720.0))).label("Size").hidden();
    s.prop("position", "vector2", Variant(Vector2(0.0, 0.0))).label("Position").hidden();
    s.prop_string("title", "").label("Title").hidden();
}

void WindowExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &WindowExecutor::execute);
}

WindowExecutor::WindowExecutor() { set_brick_type(TYPE_EXECUTOR); }

void WindowExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Window *window = runtime_node->get_window();
    if (!window) return;

    Dictionary props = get_properties();
    String mode = props.get("mode", "Windowed").operator String();
    bool verbose = props.get("verbose", false).operator bool();

    if (mode == "Fullscreen") {
        window->set_mode(Window::MODE_FULLSCREEN);
    } else if (mode == "Exclusive Fullscreen") {
        window->set_mode(Window::MODE_EXCLUSIVE_FULLSCREEN);
    } else if (mode == "Windowed") {
        window->set_mode(Window::MODE_WINDOWED);
    } else if (mode == "Minimized") {
        window->set_mode(Window::MODE_MINIMIZED);
    } else if (mode == "Maximized") {
        window->set_mode(Window::MODE_MAXIMIZED);
    } else if (mode == "Set Size") {
        Vector3 v = gdlink::vector3_from_value(props.get("size", Vector2(1280, 720)));
        window->set_size(Vector2i((int)v.x, (int)v.y));
    } else if (mode == "Set Position") {
        Vector3 v = gdlink::vector3_from_value(props.get("position", Vector2(0, 0)));
        window->set_position(Vector2i((int)v.x, (int)v.y));
    } else if (mode == "Set Title") {
        String title = props.get("title", "").operator String();
        window->set_title(title);
    }

    if (verbose) { UtilityFunctions::print("[Window] ", get_name(), " | ", mode); }
}

// Mouse executor typed config: the brick's properties parsed once (see core/brick_config.h).

#ifndef GDLINK_MOUSE_CONFIG_H
#define GDLINK_MOUSE_CONFIG_H

#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

namespace godot {
namespace gdlink {

struct MouseConfig {
    enum Mode { CURSOR_VISIBILITY, MOUSE_LOOK, UNSUPPORTED };
    // When a Mouse Look turns: always, while a mouse button is held, or while it is not held.
    enum Activation { ALWAYS, HELD, NOT_HELD, NEVER };
    enum YawAxis { PARENT_UP, OWN_UP, FOLLOW_NODE_UP };

    Mode mode = CURSOR_VISIBILITY;
    String mode_name;  // as saved, for the verbose log
    bool verbose = false;

    // Cursor Visibility
    bool visible = true;
    String cursor_behavior;
    String cursor_state;
    String cursor_path;  // the cursor_<state> texture, "" = system cursor

    // Mouse Look
    double sensitivity = 0.2;  // as saved (the look turns by sensitivity * 0.01 per pixel)
    String axis_mapping;
    bool yaw = true;    // axis_mapping Both or Horizontal
    bool pitch = true;  // axis_mapping Both or Vertical
    double min_pitch_rad = 0.0;
    double max_pitch_rad = 0.0;
    double smoothing = 0.0;
    bool invert_y = false;
    bool capture_mouse = true;
    String activation_name;
    Activation activation = ALWAYS;
    MouseButton activation_button = MOUSE_BUTTON_NONE;
    bool activation_not = false;  // the saved text starts with "Not " (a held pad button then pauses the look)
    String pivot_node;
    YawAxis yaw_axis = PARENT_UP;
    String up_node;
    double up_follow_speed = 8.0;  // at least 0
    bool gamepad_look = true;
    int gamepad_device = 0;
    double gamepad_dead_zone = 0.15;  // clamped to 0..0.95
    double gamepad_look_speed = 120.0;
    int gamepad_button = -1;  // JoyButton held as the activation's mouse button; -1 = none

    void parse(const Dictionary &p_props) {
        mode_name = p_props.get("mode", "Cursor Visibility").operator String();
        if (mode_name == "Cursor Visibility")
            mode = CURSOR_VISIBILITY;
        else if (mode_name == "Mouse Look" || mode_name == "FPS Look")
            mode = MOUSE_LOOK;
        else
            mode = UNSUPPORTED;
        verbose = p_props.get("verbose", false).operator bool();

        visible = p_props.get("visible", true).operator bool();
        cursor_behavior = p_props.get("cursor_behavior", "Default").operator String();
        cursor_state = p_props.get("cursor_state", "None").operator String();
        String cursor_key;
        if (cursor_state == "None")
            cursor_key = "cursor_none";
        else if (cursor_state == "On Over")
            cursor_key = "cursor_over";
        else if (cursor_state == "On Press")
            cursor_key = "cursor_press";
        else if (cursor_state == "On Release")
            cursor_key = "cursor_release";
        cursor_path = cursor_key.is_empty() ? String() : p_props.get(cursor_key, "").operator String();

        sensitivity = (double)p_props.get("sensitivity", 0.2);
        axis_mapping = p_props.get("axis_mapping", "Both").operator String();
        yaw = axis_mapping == "Both" || axis_mapping == "Horizontal";
        pitch = axis_mapping == "Both" || axis_mapping == "Vertical";
        min_pitch_rad = (double)p_props.get("min_pitch", -90.0) * (Math::PI / 180.0);
        max_pitch_rad = (double)p_props.get("max_pitch", 90.0) * (Math::PI / 180.0);
        smoothing = (double)p_props.get("smoothing", 0.0);
        invert_y = p_props.get("invert_y", false).operator bool();
        capture_mouse = p_props.get("capture_mouse", true).operator bool();
        pivot_node = p_props.get("pivot_node", "").operator String();

        activation_name = p_props.get("activation", "Always").operator String();
        static const struct {
            const char *name;
            Activation activation;
            MouseButton button;
        } activations[] = {
            { "Always", ALWAYS, MOUSE_BUTTON_NONE },
            { "Left Click", HELD, MOUSE_BUTTON_LEFT },
            { "Right Click", HELD, MOUSE_BUTTON_RIGHT },
            { "Middle Click", HELD, MOUSE_BUTTON_MIDDLE },
            { "Not Right Click", NOT_HELD, MOUSE_BUTTON_RIGHT },
            { "Not Left Click", NOT_HELD, MOUSE_BUTTON_LEFT },
            { "Not Middle Click", NOT_HELD, MOUSE_BUTTON_MIDDLE },
        };
        activation_not = activation_name.begins_with("Not ");
        activation = NEVER;  // unknown text: only a held Pad Button turns the look
        activation_button = MOUSE_BUTTON_NONE;
        for (const auto &a : activations) {
            if (activation_name == a.name) {
                activation = a.activation;
                activation_button = a.button;
                break;
            }
        }

        const String yaw_axis_name = p_props.get("yaw_axis", "Parent Up").operator String();
        yaw_axis =
                yaw_axis_name == "Own Up" ? OWN_UP : (yaw_axis_name == "Follow Node Up" ? FOLLOW_NODE_UP : PARENT_UP);
        up_node = p_props.get("up_node", "").operator String();
        up_follow_speed = MAX((double)p_props.get("up_follow_speed", 8.0), 0.0);

        gamepad_look = p_props.get("gamepad_look", true).operator bool();
        gamepad_device = (int)(int64_t)p_props.get("gamepad_device", 0);
        gamepad_dead_zone = CLAMP((double)p_props.get("gamepad_dead_zone", 0.15), 0.0, 0.95);
        gamepad_look_speed = (double)p_props.get("gamepad_look_speed", 120.0);

        gamepad_button = -1;
        const String pad_button = p_props.get("gamepad_button", "None").operator String();
        if (pad_button != "None" && !pad_button.is_empty()) {
            static const char *NAMES[] = { "A", "B", "X", "Y", "LB", "RB", "LS", "RS", "Back", "Start" };
            static const JoyButton BUTTONS[] = { JOY_BUTTON_A, JOY_BUTTON_B, JOY_BUTTON_X, JOY_BUTTON_Y,
                JOY_BUTTON_LEFT_SHOULDER, JOY_BUTTON_RIGHT_SHOULDER, JOY_BUTTON_LEFT_STICK, JOY_BUTTON_RIGHT_STICK,
                JOY_BUTTON_BACK, JOY_BUTTON_START };
            for (int i = 0; i < 10; i++) {
                if (pad_button == NAMES[i]) gamepad_button = BUTTONS[i];
            }
        }
    }
};

} // namespace gdlink
} // namespace godot

#endif // GDLINK_MOUSE_CONFIG_H

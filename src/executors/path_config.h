// Path executor typed config: the brick's properties parsed once (see core/brick_config.h).

#ifndef GDLINK_PATH_CONFIG_H
#define GDLINK_PATH_CONFIG_H

#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

namespace godot {
namespace gdlink {

struct PathConfig {
    enum Trigger { ALWAYS_RUN, START, STOP, TOGGLE_DIRECTION, WHILE_RUNNING };  // WHILE_RUNNING: any other saved text
    enum Loop { LOOP, PING_PONG, CLAMP };  // CLAMP: Once, Manual, anything else
    enum Ease { EASE_LINEAR, EASE_IN, EASE_OUT, EASE_IN_OUT };
    // The Auto Orient forward axis. DEFAULT = not saved: +Z (Forward) on a 3D host, +X (Right) on a 2D host.
    enum OrientAxis { AXIS_DEFAULT, AXIS_POS_X, AXIS_NEG_X, AXIS_POS_Y, AXIS_NEG_Y, AXIS_POS_Z, AXIS_OTHER };

    String path_node;
    Trigger trigger = ALWAYS_RUN;
    bool position_absolute = false;
    double progress = 0.0;
    double speed = 5.0;
    Loop loop = LOOP;
    String loop_name;  // as saved, for the verbose log
    bool snap_to_points = false;
    String follow_name;  // as saved, for the verbose log
    int target_point = 0;
    Ease snap_ease = EASE_LINEAR;
    bool auto_orient = false;
    OrientAxis orient_axis = AXIS_DEFAULT;
    bool orient_global = false;
    double orient_speed = 10.0;
    double tilt_deg = 0.0;
    bool verbose = false;

    void parse(const Dictionary &p_props) {
        path_node = p_props.get("path_node", "").operator String();

        const String t = p_props.get("trigger_action", "Always Run").operator String();
        trigger = t == "Always Run"       ? ALWAYS_RUN
                : t == "Start"            ? START
                : t == "Stop"             ? STOP
                : t == "Toggle Direction" ? TOGGLE_DIRECTION
                                          : WHILE_RUNNING;

        position_absolute = p_props.get("position_mode", "Continuous").operator String() == "Absolute";
        progress = (double)p_props.get("progress", 0.0);
        speed = (double)p_props.get("movement_speed", 5.0);

        loop_name = p_props.get("loop_mode", "Loop").operator String();
        loop = loop_name == "Loop" ? LOOP : (loop_name == "Ping-Pong" ? PING_PONG : CLAMP);

        follow_name = p_props.get("follow_mode", "Smooth").operator String();
        snap_to_points = follow_name == "Snap to Points";
        target_point = (int)(double)p_props.get("target_point", 0.0);

        const String e = p_props.get("snap_ease", "Linear").operator String();
        snap_ease = e == "Ease In"   ? EASE_IN
                : e == "Ease Out"    ? EASE_OUT
                : e == "Ease In-Out" ? EASE_IN_OUT
                                     : EASE_LINEAR;

        auto_orient = p_props.get("auto_orient", false).operator bool();
        orient_axis = AXIS_DEFAULT;
        if (p_props.has("orient_axis")) {
            const String a = p_props.get("orient_axis", "").operator String();
            orient_axis = a.begins_with("+X") ? AXIS_POS_X
                    : a.begins_with("-X")     ? AXIS_NEG_X
                    : a.begins_with("+Y")     ? AXIS_POS_Y
                    : a.begins_with("-Y")     ? AXIS_NEG_Y
                    : a.begins_with("+Z")     ? AXIS_POS_Z
                                              : AXIS_OTHER;
        }
        orient_global = p_props.get("orient_space", "Local").operator String() == "Global";
        orient_speed = (double)p_props.get("orient_speed", 10.0);
        tilt_deg = (double)p_props.get("tilt", 0.0);
        verbose = (bool)p_props.get("verbose", false);
    }
};

}  // namespace gdlink
}  // namespace godot

#endif  // GDLINK_PATH_CONFIG_H

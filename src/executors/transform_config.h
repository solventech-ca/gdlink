// Transform2D / Transform3D typed config: the brick's properties parsed once (see core/brick_config.h).
// Both bricks save the same keys; only the vector types differ (and 3D has rotation axes).

#ifndef GDLINK_TRANSFORM_CONFIG_H
#define GDLINK_TRANSFORM_CONFIG_H

#include "executor_helpers.h"

#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector3.hpp>

namespace godot {
namespace gdlink {

// "Mode". Any other saved text does nothing.
enum TransformOperation { TRANSFORM_SET, TRANSFORM_ANIMATE, TRANSFORM_PING_PONG, TRANSFORM_UNKNOWN };

// Which axes an "Axis" option ("All", "X", "X,Z", ...) changes.
struct AxisMask {
    bool x = true, y = true, z = true;

    static AxisMask from_name(const String &p_axes) {
        AxisMask m;
        m.x = axes_include(p_axes, "X");
        m.y = axes_include(p_axes, "Y");
        m.z = axes_include(p_axes, "Z");
        return m;
    }
};

// Vec: Vector2 or Vector3. Rot: double (2D, degrees) or Vector3 (3D, degrees per axis).
template <typename Vec, typename Rot> struct TransformConfig {
    String target_node;  // "Acts On", stripped
    TransformOperation operation = TRANSFORM_ANIMATE;
    String operation_name;  // as saved, for the verbose log
    String space_name;
    bool global = false;
    double duration = 0.5;
    Tween::TransitionType trans = Tween::TRANS_LINEAR;
    Tween::EaseType ease = Tween::EASE_IN_OUT;

    bool enable_loc = false;
    bool loc_from_node = false;  // Dest = Node: move to a marker (always Absolute)
    String loc_target_node;
    bool loc_relative = true;
    AxisMask loc_axes;
    Vec target_loc;

    bool enable_rot = false;
    bool rot_relative = true;
    AxisMask rot_axes;  // 3D only
    Rot target_rot = Rot();
    bool rot_continuous = false;

    bool enable_scale = false;
    bool scale_relative = true;
    AxisMask scale_axes;
    Vec target_scale;

    bool verbose = false;

    void parse(const Dictionary &p_props) {
        target_node = p_props.get("target_node", "").operator String().strip_edges();
        operation_name = p_props.get("operation", "Animate").operator String();
        if (operation_name == "Set")
            operation = TRANSFORM_SET;
        else if (operation_name == "Animate")
            operation = TRANSFORM_ANIMATE;
        else if (operation_name == "Ping-Pong")
            operation = TRANSFORM_PING_PONG;
        else
            operation = TRANSFORM_UNKNOWN;
        space_name = p_props.get("space", "Local").operator String();
        global = space_name == "Global";
        duration = p_props.get("duration", 0.5).operator double();
        trans = tween_transition_from_name(p_props.get("trans_type", "Linear").operator String());
        ease = tween_ease_from_name(p_props.get("tween_ease", "InOut").operator String());

        enable_loc = p_props.get("enable_loc", false).operator bool();
        loc_relative = p_props.get("loc_mode", "Relative").operator String() == "Relative";
        loc_axes = AxisMask::from_name(p_props.get("loc_axes", "All").operator String());
        target_loc = p_props.get("target_loc", Vec()).operator Vec();
        loc_from_node = p_props.get("loc_target", "Value").operator String() == "Node";
        loc_target_node = p_props.get("loc_target_node", "").operator String();

        enable_rot = p_props.get("enable_rot", false).operator bool();
        rot_relative = p_props.get("rot_mode", "Relative").operator String() == "Relative";
        rot_axes = AxisMask::from_name(p_props.get("rot_axes", "All").operator String());
        target_rot = p_props.get("target_rot", Rot()).operator Rot();
        rot_continuous = p_props.get("rot_continuous", false).operator bool();

        enable_scale = p_props.get("enable_scale", false).operator bool();
        scale_relative = p_props.get("scale_mode", "Relative").operator String() == "Relative";
        scale_axes = AxisMask::from_name(p_props.get("scale_axes", "All").operator String());
        target_scale = p_props.get("target_scale", one()).operator Vec();

        verbose = (bool)p_props.get("verbose", false);
    }

    // Continuous spin: Relative rotation, Animate only.
    bool spins() const { return rot_continuous && rot_relative && operation != TRANSFORM_PING_PONG; }

private:
    static Vec one();
};

template <> inline Vector2 TransformConfig<Vector2, double>::one() { return Vector2(1, 1); }
template <> inline Vector3 TransformConfig<Vector3, Vector3>::one() { return Vector3(1, 1, 1); }

using Transform2DConfig = TransformConfig<Vector2, double>;
using Transform3DConfig = TransformConfig<Vector3, Vector3>;

} // namespace gdlink
} // namespace godot

#endif // GDLINK_TRANSFORM_CONFIG_H

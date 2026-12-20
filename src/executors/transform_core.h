// What Transform2D and Transform3D share besides their config: the per-axis channel math and the Dest = Node marker.
// Set (3D rigid bodies, global scale) and the target lookup (2D Controls) differ and stay in each executor.

#ifndef GDLINK_TRANSFORM_CORE_H
#define GDLINK_TRANSFORM_CORE_H

#include "../core/node_lookup.h"
#include "transform_config.h"

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/variant/string.hpp>

namespace godot {
namespace gdlink {

template <typename Vec> inline constexpr int vector_axis_count() { return (int)(sizeof(Vec) / sizeof(real_t)); }

inline bool axis_in(const AxisMask &p_axes, int p_axis) {
    return p_axis == 0 ? p_axes.x : (p_axis == 1 ? p_axes.y : p_axes.z);
}

// Location (and 3D rotation, in radians): Relative adds p_target on the chosen axes, Absolute sets those axes.
template <typename Vec>
inline Vec offset_or_set(const Vec &p_current, const Vec &p_target, const AxisMask &p_axes, bool p_relative) {
    Vec out = p_current;
    for (int i = 0; i < vector_axis_count<Vec>(); i++) {
        if (p_relative)
            out[i] = p_current[i] + (axis_in(p_axes, i) ? p_target[i] : (real_t)0.0);
        else if (axis_in(p_axes, i))
            out[i] = p_target[i];
    }
    return out;
}

// Scale: Relative multiplies by p_target on the chosen axes, Absolute sets those axes.
template <typename Vec>
inline Vec multiply_or_set(const Vec &p_current, const Vec &p_target, const AxisMask &p_axes, bool p_relative) {
    Vec out = p_current;
    for (int i = 0; i < vector_axis_count<Vec>(); i++) {
        if (p_relative)
            out[i] = p_current[i] * (axis_in(p_axes, i) ? p_target[i] : (real_t)1.0);
        else if (axis_in(p_axes, i))
            out[i] = p_target[i];
    }
    return out;
}

// Dest = Node: the marker's global position in the space the brick applies in (global as-is, local through the
// target's parent). False when no marker of that type is found.
template <typename NodeT, typename Vec>
inline bool marker_position(const String &p_marker, Node *p_host, NodeT *p_target, bool p_global, Vec &r_position) {
    NodeT *marker = Object::cast_to<NodeT>(NodeLookup::find_scene_first(p_marker, p_host));
    if (!marker) return false;
    const Vec marker_global = marker->get_global_position();
    NodeT *target_parent = p_target ? Object::cast_to<NodeT>(p_target->get_parent()) : nullptr;
    r_position = (p_global || !target_parent) ? marker_global : target_parent->to_local(marker_global);
    return true;
}

} // namespace gdlink
} // namespace godot

#endif // GDLINK_TRANSFORM_CORE_H

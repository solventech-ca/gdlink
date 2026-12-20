/**
 * RayListener
 *
 * Physics raycasting with support for:
 *   - Simple narrow ray (intersect_ray)
 *   - Cone ray (sphere + angle filter in 3D, convex polygon in 2D)
 *   - Thick ray (capsule shape)
 *   - expose_hit_data (writes to local_variables)
 *   - Filter matching via FilterUtils
 */

#ifndef RAY_LISTENER_H
#define RAY_LISTENER_H

#include "../core/logic_brick.h"
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/node3d.hpp>

namespace godot {

class RayListener : public LogicBrick {
    GDCLASS(RayListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    Node *_cached_runtime_node;
    Node *_cached_game_object;

    // Axis helpers
    static Vector3 get_axis_vector_3d(const String &axis_str);
    // Rays start at the host plus origin_offset (body centre, an eye, a head) - a host origin sitting
    // on or in a surface (a creature rolling over a corner) otherwise starts its ray inside geometry.
    static Vector3 ray_origin_3d(Node3D *host, const Dictionary &props);
    static Vector2 ray_origin_2d(Node2D *host, const Dictionary &props);
    static Vector2 get_axis_vector_2d(const String &axis_str);

    // Shape ray (cone or thick ray)
    Dictionary evaluate_shape_ray_3d(Node *parent, const Dictionary &props);
    Dictionary evaluate_shape_ray_2d(Node *parent, const Dictionary &props);

public:
    RayListener();
    ~RayListener() override;

    bool evaluate();
    void _on_tick() override;
};

} // namespace godot

#endif // RAY_LISTENER_H

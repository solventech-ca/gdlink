// Private to the ProceduralMotion files: the includes they share and three small helpers.
// Not part of the public API; include only from procedural_motion*.cpp.

#pragma once

#include "procedural_motion_executor.h"

#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/collision_object3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/cylinder_mesh.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters3d.hpp>
#include <godot_cpp/classes/sphere_shape3d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/immediate_mesh.hpp>
#include <godot_cpp/classes/area3d.hpp>
#include <godot_cpp/classes/physics_point_query_parameters3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/joint_limitation_cone3d.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters3d.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/quaternion.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include "executor_helpers.h"

namespace godot {

inline double smoothstep01(double from, double to, double x) {
    if (to == from) return x >= to ? 1.0 : 0.0;
    double t = CLAMP((x - from) / (to - from), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

inline Node *find_ik(Skeleton3D *skeleton) {
    for (int i = 0; i < skeleton->get_child_count(false); i++) {
        Node *c = skeleton->get_child(i, false);
        if (c->has_method("get_setting_count") && c->has_method("set_joint_rotation_axis")) return c;
    }
    return nullptr;
}

inline PackedStringArray split_list(const String &s) { return s.strip_edges().replace(" ", "").split(",", false); }

} // namespace godot

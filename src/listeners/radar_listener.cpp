/**
 * RadarListener
 *
 * Detects physics bodies within a cone-shaped FOV.
 * 3D: sphere query + dot-product cone filter + optional raycast LOS.
 * 2D: circle query + 2D angle filter + optional raycast LOS.
 */

#include "radar_listener.h"
#include "../core/brick_schema.h"
#include "filter_utils.h"
#include "listener_output_utils.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/physics_body2d.hpp>
#include <godot_cpp/classes/physics_body3d.hpp>
#include <godot_cpp/classes/physics_direct_space_state2d.hpp>
#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters2d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters3d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters2d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters3d.hpp>
#include <godot_cpp/classes/circle_shape2d.hpp>
#include <godot_cpp/classes/collision_object2d.hpp>
#include <godot_cpp/classes/collision_object3d.hpp>
#include <godot_cpp/classes/sphere_shape3d.hpp>
#include <godot_cpp/classes/world2d.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(RadarListener) {
    s.id("radar").name("Radar").category(LogicBrick::TYPE_LISTENER).menu("Physics").menu_slot(304).icon("Decal");
    s.menu_tooltip(
            "Detects matching objects in a cone in front of this object. Use it for vision and awareness checks.");
    s.dimension("Shared");
    s.prop_option("target_mode", "Any", { "Any", "Object Name", "Group", "Property" })
            .label("Target")
            .tooltip("Detect any object in the cone, or restrict detection by object name, group, or a property.");
    s.prop_string("target_name", "")
            .label("Obj Name")
            .tooltip("[Object Name] Name of specific object")
            .visible_if("target_mode", "Object Name");
    s.prop_string("group_name", "")
            .label("Group")
            .tooltip("[Group] Group name to detect")
            .visible_if("target_mode", "Group");
    s.prop_string("property_name", "")
            .label("Prop")
            .tooltip("[Property] Metadata property name")
            .visible_if("target_mode", "Property");
    s.prop_string("property_value", "")
            .label("Value")
            .tooltip("[Property] Expected property value")
            .visible_if("target_mode", "Property");
    s.prop_option("axis", "+Z", { "+X", "-X", "+Y", "-Y", "+Z", "-Z" })
            .label("Axis")
            .tooltip("Cone direction (local axis)");
    s.prop_float("cone_angle", 90.0).label("Angle").tooltip("FOV cone angle in degrees").pack_group("cone");
    s.prop_float("distance", 20.0)
            .label("Dist")
            .tooltip("Maximum detection range. With nothing detected, Dist Var reports this range.")
            .pack_group("cone");
    s.prop_int("collision_mask", 0xFFFFFFFF)
            .label("Mask")
            .tooltip("Physics layers the radar can see. The line-of-sight check uses the same layers.");
    s.prop_int("max_results", 64)
            .label("Max")
            .tooltip("Most colliders checked per tick (1-1024). Raise it in scenes with many colliders in range.");
    s.prop_bool("signed_angle", false)
            .label("Signed")
            .tooltip("Angle Var is negative when the closest object is to the right of the axis and positive "
                     "when it is to the left (around the host's up axis). Off: always 0 or more.");
    s.prop_bool("require_line_of_sight", true)
            .label("LOS")
            .tooltip("Require clear raycast (Line of Sight)")
            .pack_group("flags1");
    s.prop_bool("expose_data", true)
            .label("Expose")
            .tooltip("Store radar detection data in variables")
            .pack_group("flags1");
    s.prop_option("expose_scope", "Local", { "Local", "Global" })
            .label("Scope")
            .tooltip("Where exposed radar variables are written")
            .visible_if("expose_data", true);
    s.prop_variable("expose_count_var", "")
            .label("Count Var")
            .tooltip("Variable that receives detected object count")
            .visible_if("expose_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_closest_var", "")
            .label("Closest Var")
            .tooltip("Variable that receives the closest object name")
            .visible_if("expose_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_distance_var", "")
            .label("Dist Var")
            .tooltip("Variable that receives closest object distance")
            .visible_if("expose_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_angle_var", "")
            .label("Angle Var")
            .tooltip("Variable that receives closest object angle")
            .visible_if("expose_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_list_var", "")
            .label("List Var")
            .tooltip("Variable that receives detected object names")
            .visible_if("expose_data", true)
            .variable_scope_property("expose_scope");
    s.prop_string("expose_prefix", "radar")
            .label("Prefix")
            .tooltip("Compatibility fallback when explicit output variables are empty")
            .hidden();
    s.prop_bool("invert", false).label("Invert").tooltip("Trigger when NO objects detected");
    s.prop_bool("verbose", false).label("Verbose").tooltip("Log detection results each tick via ladybug").hidden();
}

namespace {

Vector3 axis_to_vector3(const String &axis) {
    if (axis == "+X") return Vector3(1, 0, 0);
    if (axis == "-X") return Vector3(-1, 0, 0);
    if (axis == "+Y") return Vector3(0, 1, 0);
    if (axis == "-Y") return Vector3(0, -1, 0);
    if (axis == "-Z") return Vector3(0, 0, -1);
    return Vector3(0, 0, 1); // "+Z" default
}

// For 2D: +X=right, -X=left, +Y=down, -Y=up; +Z/-Z treated as +X/-X (no depth)
Vector2 axis_to_vector2(const String &axis) {
    if (axis == "+X" || axis == "+Z") return Vector2(1, 0);
    if (axis == "-X" || axis == "-Z") return Vector2(-1, 0);
    if (axis == "+Y") return Vector2(0, 1);
    if (axis == "-Y") return Vector2(0, -1);
    return Vector2(1, 0);
}

struct RadarHit {
    Node *node;
    float dist;
    float angle_deg;
};

} // namespace

void RadarListener::_bind_methods() { ClassDB::bind_method(D_METHOD("evaluate"), &RadarListener::evaluate); }

RadarListener::RadarListener() {
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
    set_brick_type(TYPE_LISTENER);
}

RadarListener::~RadarListener() {
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
}

void RadarListener::_resolve_host() {
    if (_cached_runtime_node) return;
    Node *cpp_mgr = Object::cast_to<Node>(get_parent());
    if (!cpp_mgr) return;
    _cached_runtime_node = cpp_mgr->get_parent();
    if (_cached_runtime_node) { _cached_game_object = _cached_runtime_node->get_parent(); }
}

bool RadarListener::evaluate() {
    _resolve_host();
    if (!_cached_game_object) return false;

    Dictionary props = get_properties();
    String target_mode = props.get("target_mode", "Any").operator String();
    String axis_str = props.get("axis", "+Z").operator String();
    double cone_angle = (double)props.get("cone_angle", 90.0);
    double distance = (double)props.get("distance", 20.0);
    bool require_los = props.get("require_line_of_sight", true).operator bool();
    bool expose_data = props.get("expose_data", true).operator bool();
    bool expose_global = props.get("expose_scope", "Local").operator String() == "Global";
    bool invert = props.get("invert", false).operator bool();
    bool verbose = props.get("verbose", false).operator bool();
    const uint32_t collision_mask = (uint32_t)(int64_t)props.get("collision_mask", (int64_t)0xFFFFFFFF);
    const int max_results = CLAMP((int)(int64_t)props.get("max_results", 64), 1, 1024);
    const bool signed_angle = props.get("signed_angle", false).operator bool();

    // half-angle cosine threshold (avoids per-hit acos during coarse filter)
    float cos_half = (float)Math::cos(Math::deg_to_rad(cone_angle * 0.5));

    Node *parent = _cached_game_object;
    Node3D *parent3d = Object::cast_to<Node3D>(parent);
    Node2D *parent2d = Object::cast_to<Node2D>(parent);

    Vector<RadarHit> hits;

    // 3D path
    if (parent3d) {
        Ref<World3D> world = parent3d->get_world_3d();
        if (!world.is_valid()) goto expose_and_return;

        PhysicsDirectSpaceState3D *space = world->get_direct_space_state();
        if (!space) goto expose_and_return;

        // Sphere query
        Array results;
        {
            Ref<PhysicsShapeQueryParameters3D> q;
            q.instantiate();
            Ref<SphereShape3D> shape;
            shape.instantiate();
            shape->set_radius((float)distance);
            q->set_shape(shape);
            q->set_transform(parent3d->get_global_transform());
            q->set_collide_with_areas(true);
            q->set_collide_with_bodies(true);
            q->set_collision_mask(collision_mask);
            // The host's own body would only take up a result slot.
            if (CollisionObject3D *self_body = Object::cast_to<CollisionObject3D>(parent3d)) {
                TypedArray<RID> exclude;
                exclude.push_back(self_body->get_rid());
                q->set_exclude(exclude);
            }
            results = space->intersect_shape(q, max_results);
        }

        Vector3 origin = parent3d->get_global_position();
        // Cone axis in world space (rotate local axis by node's basis)
        Vector3 axis_world = parent3d->get_global_transform().basis.xform(axis_to_vector3(axis_str));
        if (axis_world.length_squared() > 0.0001f) { axis_world = axis_world.normalized(); }
        const Vector3 up_world = parent3d->get_global_transform().basis.get_column(1).normalized();

        for (int i = 0; i < results.size(); i++) {
            Dictionary r = results[i].operator Dictionary();
            Object *obj = r.get("collider", Variant()).operator Object *();
            Node *node = Object::cast_to<Node>(obj);
            if (!node || node == parent) continue;

            Node3D *n3d = Object::cast_to<Node3D>(node);
            if (!n3d) continue;

            Vector3 to_node = n3d->get_global_position() - origin;
            float dist = (float)to_node.length();
            if (dist < 0.001f) continue;
            Vector3 to_norm = to_node / dist;

            // Cone check via dot product
            float dot = axis_world.dot(to_norm);
            if (dot < cos_half) continue;

            // Target filter
            if (!FilterUtils::matches_filter_dict(node, target_mode, props)) continue;

            // Line-of-sight raycast
            if (require_los) {
                Ref<PhysicsRayQueryParameters3D> ray;
                ray.instantiate();
                ray->set_from(origin + to_norm * 0.5f);
                ray->set_to(n3d->get_global_position());
                ray->set_collision_mask(collision_mask);
                Dictionary hit = space->intersect_ray(ray);
                if (!hit.is_empty()) {
                    Object *hit_obj = hit.get("collider", Variant()).operator Object *();
                    if (Object::cast_to<Node>(hit_obj) != node) continue;
                }
            }

            RadarHit h;
            h.node = node;
            h.dist = dist;
            h.angle_deg = (float)Math::rad_to_deg(Math::acos(CLAMP(dot, -1.0f, 1.0f)));
            // Counter-clockwise around the host's up axis (to the left) is positive.
            if (signed_angle && up_world.dot(axis_world.cross(to_norm)) < 0.0f) { h.angle_deg = -h.angle_deg; }
            hits.push_back(h);
        }
    }
    // 2D path
    else if (parent2d) {
        Ref<World2D> world = parent2d->get_world_2d();
        if (!world.is_valid()) goto expose_and_return;

        PhysicsDirectSpaceState2D *space = world->get_direct_space_state();
        if (!space) goto expose_and_return;

        Array results;
        {
            Ref<PhysicsShapeQueryParameters2D> q;
            q.instantiate();
            Ref<CircleShape2D> shape;
            shape.instantiate();
            shape->set_radius((float)distance);
            q->set_shape(shape);
            q->set_transform(parent2d->get_global_transform());
            q->set_collide_with_areas(true);
            q->set_collide_with_bodies(true);
            q->set_collision_mask(collision_mask);
            if (CollisionObject2D *self_body = Object::cast_to<CollisionObject2D>(parent2d)) {
                TypedArray<RID> exclude;
                exclude.push_back(self_body->get_rid());
                q->set_exclude(exclude);
            }
            results = space->intersect_shape(q, max_results);
        }

        Vector2 origin2d = parent2d->get_global_position();
        Vector2 local_axis = axis_to_vector2(axis_str);
        Vector2 axis_world2d = local_axis.rotated(parent2d->get_global_rotation()).normalized();

        for (int i = 0; i < results.size(); i++) {
            Dictionary r = results[i].operator Dictionary();
            Object *obj = r.get("collider", Variant()).operator Object *();
            Node *node = Object::cast_to<Node>(obj);
            if (!node || node == parent) continue;

            Node2D *n2d = Object::cast_to<Node2D>(node);
            if (!n2d) continue;

            Vector2 to_node = n2d->get_global_position() - origin2d;
            float dist = (float)to_node.length();
            if (dist < 0.001f) continue;
            Vector2 to_norm = to_node / dist;

            float dot = axis_world2d.dot(to_norm);
            if (dot < cos_half) continue;

            if (!FilterUtils::matches_filter_dict(node, target_mode, props)) continue;

            if (require_los) {
                Ref<PhysicsRayQueryParameters2D> ray;
                ray.instantiate();
                ray->set_from(origin2d + to_norm * 0.5f);
                ray->set_to(n2d->get_global_position());
                ray->set_collision_mask(collision_mask);
                Dictionary hit = space->intersect_ray(ray);
                if (!hit.is_empty()) {
                    Object *hit_obj = hit.get("collider", Variant()).operator Object *();
                    if (Object::cast_to<Node>(hit_obj) != node) continue;
                }
            }

            RadarHit h;
            h.node = node;
            h.dist = dist;
            h.angle_deg = (float)Math::rad_to_deg(Math::acos(CLAMP(dot, -1.0f, 1.0f)));
            // Screen coordinates (y down): a negative cross product is counter-clockwise, to the left.
            if (signed_angle && axis_world2d.cross(to_norm) > 0.0f) { h.angle_deg = -h.angle_deg; }
            hits.push_back(h);
        }
    }

expose_and_return:
    // Find closest hit index
    int closest_idx = 0;
    for (int i = 1; i < hits.size(); i++) {
        if (hits[i].dist < hits[closest_idx].dist) { closest_idx = i; }
    }

    if (expose_data) {
        gdlink_store_listener_value(_cached_runtime_node, parent, expose_global,
                gdlink_listener_output_key(props, "expose_count_var", "expose_prefix", "count", "radar"), hits.size());
        if (hits.size() > 0) {
            Array name_list;
            for (int i = 0; i < hits.size(); i++) { name_list.push_back(hits[i].node->get_name()); }
            gdlink_store_listener_value(_cached_runtime_node, parent, expose_global,
                    gdlink_listener_output_key(props, "expose_closest_var", "expose_prefix", "closest", "radar"),
                    hits[closest_idx].node->get_name());
            gdlink_store_listener_value(_cached_runtime_node, parent, expose_global,
                    gdlink_listener_output_key(props, "expose_distance_var", "expose_prefix", "distance", "radar"),
                    (double)hits[closest_idx].dist);
            gdlink_store_listener_value(_cached_runtime_node, parent, expose_global,
                    gdlink_listener_output_key(props, "expose_angle_var", "expose_prefix", "angle", "radar"),
                    (double)hits[closest_idx].angle_deg);
            gdlink_store_listener_value(_cached_runtime_node, parent, expose_global,
                    gdlink_listener_output_key(props, "expose_list_var", "expose_prefix", "list", "radar"), name_list);
        } else {
            gdlink_store_listener_value(_cached_runtime_node, parent, expose_global,
                    gdlink_listener_output_key(props, "expose_closest_var", "expose_prefix", "closest", "radar"),
                    String(""));
            gdlink_store_listener_value(_cached_runtime_node, parent, expose_global,
                    gdlink_listener_output_key(props, "expose_distance_var", "expose_prefix", "distance", "radar"),
                    distance); // nothing within range: report the range, so "closer than X" stays false
            gdlink_store_listener_value(_cached_runtime_node, parent, expose_global,
                    gdlink_listener_output_key(props, "expose_angle_var", "expose_prefix", "angle", "radar"), 0.0);
            gdlink_store_listener_value(_cached_runtime_node, parent, expose_global,
                    gdlink_listener_output_key(props, "expose_list_var", "expose_prefix", "list", "radar"), Array());
        }
    }

    if (verbose && _cached_runtime_node) {
        if (hits.size() > 0) {
            String msg = vformat("[Radar] detected=%d closest=%s dist=%.2f angle=%.1fdeg", hits.size(),
                    hits[closest_idx].node->get_name(), hits[closest_idx].dist, hits[closest_idx].angle_deg);
            LogicBrick::verbose_log(_cached_runtime_node, String("Radar"), msg);
        } else {
            UtilityFunctions::print(String("[Radar] detected=0"));
        }
    }

    bool result = hits.size() > 0;
    return invert ? !result : result;
}

void RadarListener::_on_tick() {
    _resolve_host();
    set_state(evaluate() ? STATE_ACTIVE : STATE_INACTIVE);
}

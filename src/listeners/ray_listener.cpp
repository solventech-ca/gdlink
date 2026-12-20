/**
 * RayListener
 */

#include "ray_listener.h"
#include "../core/brick_schema.h"
#include "filter_utils.h"
#include "listener_output_utils.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/classes/world2d.hpp>
#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_direct_space_state2d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters3d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters2d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters3d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters2d.hpp>
#include <godot_cpp/classes/sphere_shape3d.hpp>
#include <godot_cpp/classes/capsule_shape3d.hpp>
#include <godot_cpp/classes/capsule_shape2d.hpp>
#include <godot_cpp/classes/convex_polygon_shape2d.hpp>
#include <godot_cpp/classes/collision_object3d.hpp>
#include <godot_cpp/classes/collision_object2d.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(RayListener) {
    s.id("ray").name("Ray").category(LogicBrick::TYPE_LISTENER).menu("Physics").menu_slot(302).icon("RayCast3D");
    s.menu_tooltip(
            "Casts a ray from this object and activates when it hits a matching target along the chosen direction.");
    s.dimension("Shared");
    // 2D offers X and Y only. A 2D graph that says +Z or -Z (+Z is the default) has always cast up the screen (-Y), so
    // it keeps doing that and the 2D editor shows it as -Y.
    s.prop_option("axis", "+Z", { "+X", "-X", "+Y", "-Y", "+Z", "-Z" })
            .label("Axis")
            .tooltip("Ray direction (local or world space). In 2D, -Y is up the screen")
            .hint("options_2d", gdl_array({ "+X", "-X", "+Y", "-Y" }))
            .hint("option_aliases_2d", gdl_dict({ { "+Z", "-Y" }, { "-Z", "-Y" } }));
    s.prop("origin_offset", "vector3", Variant(Vector3(0.0, 0.0, 0.0)))
            .label("Origin")
            .tooltip(
                    "Start the ray this far from the node (in its own space when Local is on): cast from a body's centre, an eye or a head instead of the node's origin. 2D uses X/Y.");
    s.prop_float("range", 10.0).label("Range").tooltip("Maximum raycast distance").min(0.1).max(1000.0);
    s.prop_float("cone_angle", 0.0)
            .label("Cone Angle")
            .tooltip("If > 0, performs a cone/triangular scan instead of a narrow ray")
            .min(0.0)
            .max(180.0);
    s.prop_float("ray_width", 0.0)
            .label("Width")
            .tooltip("Breadth of the ray (using shape casting)")
            .min(0.0)
            .max(50.0);
    s.prop_bool("use_local_space", true)
            .label("Local")
            .tooltip("Cast ray relative to object rotation (true) or world axes (false)");
    s.prop_option("target_type", "Any", { "Any", "Object Name", "Group", "Property" })
            .label("Filter")
            .tooltip("Filter type for raycast hits");
    s.prop_string("target_name", "").label("Target").tooltip("Name/Group/Property to match");
    s.prop_string("property_value", "").label("Value").tooltip("Expected property value");
    s.prop_bool("invert", false)
            .label("Invert")
            .tooltip(
                    "Fire while the ray hits nothing (or nothing that matches the filter) - e.g. the ground or wall under a creature has ended");
    s.prop_bool("expose_hit_data", false)
            .label("Hit Data")
            .tooltip("Store hit point/normal/distance in Local Variables");
    s.prop_option("expose_scope", "Local", { "Local", "Global" })
            .label("Expose Scope")
            .tooltip("Where exposed ray variables are written")
            .visible_if("expose_hit_data", true);
    s.prop_variable("expose_hit_var", "")
            .label("Hit Var")
            .tooltip("Variable that receives whether the ray hit")
            .visible_if("expose_hit_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_distance_var", "")
            .label("Dist Var")
            .tooltip("Variable that receives hit distance")
            .visible_if("expose_hit_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_target_distance_var", "")
            .label("Target Dist Var")
            .tooltip("Variable that receives target distance")
            .visible_if("expose_hit_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_target_half_distance_var", "")
            .label("Half Dist Var")
            .tooltip("Variable that receives half target distance")
            .visible_if("expose_hit_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_hit_point_var", "")
            .label("Hit Point Var")
            .tooltip("Variable that receives hit point")
            .visible_if("expose_hit_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_end_point_var", "")
            .label("End Point Var")
            .tooltip("Variable that receives ray end point")
            .visible_if("expose_hit_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_target_point_var", "")
            .label("Target Point Var")
            .tooltip("Variable that receives hit point or ray end point")
            .visible_if("expose_hit_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_hit_normal_var", "")
            .label("Normal Var")
            .tooltip("Variable that receives hit normal")
            .visible_if("expose_hit_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_hit_object_var", "")
            .label("Object Var")
            .tooltip("Variable that receives hit object name")
            .visible_if("expose_hit_data", true)
            .variable_scope_property("expose_scope");
    s.prop_string("expose_prefix", "ray")
            .label("Expose Prefix")
            .tooltip("Compatibility fallback when explicit output variables are empty")
            .hidden();
    s.prop_bool("visual_debug", false).label("Visual Debug").tooltip("Draw the ray in the editor/game for debugging");
}

namespace {

void expose_ray_data(Node *runtime_node, Node *parent, bool use_global_scope, const Dictionary &props, bool hit,
        double hit_distance, double target_distance, const Variant &hit_point, const Variant &end_point,
        const Variant &target_point, const Variant &hit_normal, const String &hit_object_name) {
    gdlink_store_listener_value(runtime_node, parent, use_global_scope,
            gdlink_listener_output_key(props, "expose_hit_var", "expose_prefix", "hit", "ray"), hit);
    gdlink_store_listener_value(runtime_node, parent, use_global_scope,
            gdlink_listener_output_key(props, "expose_distance_var", "expose_prefix", "distance", "ray"), hit_distance);
    gdlink_store_listener_value(runtime_node, parent, use_global_scope,
            gdlink_listener_output_key(props, "expose_target_distance_var", "expose_prefix", "target_distance", "ray"),
            target_distance);
    gdlink_store_listener_value(runtime_node, parent, use_global_scope,
            gdlink_listener_output_key(
                    props, "expose_target_half_distance_var", "expose_prefix", "target_half_distance", "ray"),
            target_distance * 0.5);
    gdlink_store_listener_value(runtime_node, parent, use_global_scope,
            gdlink_listener_output_key(props, "expose_hit_point_var", "expose_prefix", "hit_point", "ray"), hit_point);
    gdlink_store_listener_value(runtime_node, parent, use_global_scope,
            gdlink_listener_output_key(props, "expose_end_point_var", "expose_prefix", "end_point", "ray"), end_point);
    gdlink_store_listener_value(runtime_node, parent, use_global_scope,
            gdlink_listener_output_key(props, "expose_target_point_var", "expose_prefix", "target_point", "ray"),
            target_point);
    gdlink_store_listener_value(runtime_node, parent, use_global_scope,
            gdlink_listener_output_key(props, "expose_hit_normal_var", "expose_prefix", "hit_normal", "ray"),
            hit_normal);
    gdlink_store_listener_value(runtime_node, parent, use_global_scope,
            gdlink_listener_output_key(props, "expose_hit_object_var", "expose_prefix", "hit_object", "ray"),
            hit_object_name);
}

}  // namespace

void RayListener::_bind_methods() { ClassDB::bind_method(D_METHOD("evaluate"), &RayListener::evaluate); }

RayListener::RayListener() {
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
    set_brick_type(TYPE_LISTENER);
}

RayListener::~RayListener() {
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
}

// Axis Helpers

Vector3 RayListener::ray_origin_3d(Node3D *host, const Dictionary &props) {
    Vector3 offset = props.get("origin_offset", Vector3());
    if (offset == Vector3()) return host->get_global_position();
    bool local = props.get("use_local_space", true).operator bool();
    return host->get_global_position() + (local ? host->get_global_transform().basis.xform(offset) : offset);
}

Vector2 RayListener::ray_origin_2d(Node2D *host, const Dictionary &props) {
    Variant v = props.get("origin_offset", Vector3());
    Vector2 offset = v.get_type() == Variant::VECTOR2 ? (Vector2)v : Vector2(((Vector3)v).x, ((Vector3)v).y);
    if (offset == Vector2()) return host->get_global_position();
    bool local = props.get("use_local_space", true).operator bool();
    return host->get_global_position() + (local ? offset.rotated(host->get_global_rotation()) : offset);
}

Vector3 RayListener::get_axis_vector_3d(const String &axis_str) {
    if (axis_str == "+X") return Vector3(1, 0, 0);
    if (axis_str == "-X") return Vector3(-1, 0, 0);
    if (axis_str == "+Y") return Vector3(0, 1, 0);
    if (axis_str == "-Y") return Vector3(0, -1, 0);
    if (axis_str == "+Z" || axis_str == "+Z (Forward)") return Vector3(0, 0, 1);
    if (axis_str == "-Z") return Vector3(0, 0, -1);
    return Vector3(0, 0, 1);
}

Vector2 RayListener::get_axis_vector_2d(const String &axis_str) {
    if (axis_str == "+X") return Vector2(1, 0);
    if (axis_str == "-X") return Vector2(-1, 0);
    if (axis_str == "+Y") return Vector2(0, 1);
    if (axis_str == "-Y") return Vector2(0, -1);
    return Vector2(0, -1);  // +Z / -Z from a shared graph: up the screen, as the 2D editor shows it
}

// Core Evaluation

bool RayListener::evaluate() {
    if (!_cached_game_object) return false;

    Dictionary props = get_properties();
    String axis = props.get("axis", "+Z").operator String();
    double range_distance = props.get("range", 10.0).operator double();
    double cone_angle = props.get("cone_angle", 0.0).operator double();
    double ray_width = props.get("ray_width", 0.0).operator double();
    bool use_local_space = props.get("use_local_space", true).operator bool();
    String target_type = props.get("target_type", "Any").operator String();
    String target_name = props.get("target_name", "").operator String();
    String property_value = props.get("property_value", "").operator String();
    bool expose_hit_data = props.get("expose_hit_data", false).operator bool();
    String expose_scope = props.get("expose_scope", "Local").operator String();
    bool invert = props.get("invert", false).operator bool();
    bool expose_global = (expose_scope == "Global");

    Node *parent = _cached_game_object;
    Dictionary hit_result;

    Node3D *parent_3d = Object::cast_to<Node3D>(parent);
    Node2D *parent_2d = Object::cast_to<Node2D>(parent);

    Variant default_hit_point = parent_3d ? Variant(Vector3()) : Variant(Vector2());
    Variant default_hit_normal = parent_3d ? Variant(Vector3()) : Variant(Vector2());
    Variant ray_end_point = parent_3d ? Variant(Vector3()) : Variant(Vector2());

    // Determine simple ray vs shape ray
    if (cone_angle <= 0.01 && ray_width <= 0.01) {
        // Simple narrow ray
        if (parent_3d) {
            Vector3 ray_origin = ray_origin_3d(parent_3d, props);
            Vector3 ray_direction = get_axis_vector_3d(axis);
            if (use_local_space) { ray_direction = parent_3d->get_global_transform().basis.xform(ray_direction); }
            Vector3 ray_end = ray_origin + ray_direction * range_distance;
            ray_end_point = ray_end;

            Ref<World3D> world = parent_3d->get_world_3d();
            if (world.is_valid()) {
                PhysicsDirectSpaceState3D *space_state = world->get_direct_space_state();
                if (space_state) {
                    Ref<PhysicsRayQueryParameters3D> query = PhysicsRayQueryParameters3D::create(ray_origin, ray_end);
                    query->set_collide_with_areas(true);
                    query->set_collide_with_bodies(true);
                    CollisionObject3D *co3d = Object::cast_to<CollisionObject3D>(parent_3d);
                    if (co3d) {
                        TypedArray<RID> exclude;
                        exclude.push_back(co3d->get_rid());
                        query->set_exclude(exclude);
                    }
                    hit_result = space_state->intersect_ray(query);
                }
            }
        } else if (parent_2d) {
            Vector2 ray_origin_2d = RayListener::ray_origin_2d(parent_2d, props);
            Vector2 ray_direction_2d = get_axis_vector_2d(axis);
            if (use_local_space) { ray_direction_2d = ray_direction_2d.rotated(parent_2d->get_global_rotation()); }
            Vector2 ray_end_2d = ray_origin_2d + ray_direction_2d * range_distance;
            ray_end_point = ray_end_2d;

            Ref<World2D> world = parent_2d->get_world_2d();
            if (world.is_valid()) {
                PhysicsDirectSpaceState2D *space_state = world->get_direct_space_state();
                if (space_state) {
                    Ref<PhysicsRayQueryParameters2D> query =
                            PhysicsRayQueryParameters2D::create(ray_origin_2d, ray_end_2d);
                    CollisionObject2D *co2d = Object::cast_to<CollisionObject2D>(parent_2d);
                    if (co2d) {
                        TypedArray<RID> exclude;
                        exclude.push_back(co2d->get_rid());
                        query->set_exclude(exclude);
                    }
                    hit_result = space_state->intersect_ray(query);
                }
            }
        }
    } else {
        // Shape ray (cone or thick)
        if (parent_3d) {
            Vector3 axis_vector = get_axis_vector_3d(axis);
            Vector3 forward_dir = use_local_space
                    ? parent_3d->get_global_transform().basis.xform(axis_vector).normalized()
                    : axis_vector.normalized();
            ray_end_point = ray_origin_3d(parent_3d, props) + forward_dir * range_distance;
            hit_result = evaluate_shape_ray_3d(parent, props);
        } else if (parent_2d) {
            Vector2 axis_vector = get_axis_vector_2d(axis);
            Vector2 forward_dir = use_local_space ? axis_vector.rotated(parent_2d->get_global_rotation()).normalized()
                                                  : axis_vector.normalized();
            ray_end_point = ray_origin_2d(parent_2d, props) + forward_dir * range_distance;
            hit_result = evaluate_shape_ray_2d(parent, props);
        }
    }

    // Process Hit
    if (!hit_result.is_empty()) {
        Object *hit_obj = hit_result.get("collider", Variant()).operator Object *();
        Node *hit_node = Object::cast_to<Node>(hit_obj);

        if (expose_hit_data) {
            Variant hit_pos_var = hit_result.get("position", Variant());
            if (parent_3d) {
                Vector3 hit_pos = hit_pos_var.operator Vector3();
                double hit_dist = ray_origin_3d(parent_3d, props).distance_to(hit_pos);
                Vector3 hit_norm = hit_result.get("normal", Vector3(0, 1, 0)).operator Vector3();
                expose_ray_data(_cached_runtime_node, parent, expose_global, props, true, hit_dist, hit_dist, hit_pos,
                        ray_end_point, hit_pos, hit_norm, hit_node ? String(hit_node->get_name()) : String(""));
            } else {
                Vector2 hit_pos = hit_pos_var.operator Vector2();
                double hit_dist = ray_origin_2d(parent_2d, props).distance_to(hit_pos);
                Vector2 hit_norm = hit_result.get("normal", Vector2(0, 1)).operator Vector2();
                expose_ray_data(_cached_runtime_node, parent, expose_global, props, true, hit_dist, hit_dist, hit_pos,
                        ray_end_point, hit_pos, hit_norm, hit_node ? String(hit_node->get_name()) : String(""));
            }
        }

        bool match_found = false;
        if (target_type == "Any") {
            match_found = true;
        } else if (hit_node) {
            match_found = FilterUtils::matches_filter(hit_node, target_type, target_name, property_value);
        }

        return match_found != invert;
    } else {
        // No hit
        if (expose_hit_data) {
            expose_ray_data(_cached_runtime_node, parent, expose_global, props, false, 0.0, range_distance,
                    default_hit_point, ray_end_point, ray_end_point, default_hit_normal, String(""));
        }
        return invert;
    }
}

// Shape Ray — 3D (cone or thick ray)

Dictionary RayListener::evaluate_shape_ray_3d(Node *parent, const Dictionary &props) {
    Node3D *parent_3d = Object::cast_to<Node3D>(parent);
    if (!parent_3d) return Dictionary();

    String axis = props.get("axis", "+Z").operator String();
    double range_distance = props.get("range", 10.0).operator double();
    double cone_angle = props.get("cone_angle", 0.0).operator double();
    double ray_width = props.get("ray_width", 0.0).operator double();
    bool use_local_space = props.get("use_local_space", true).operator bool();
    String target_type = props.get("target_type", "Any").operator String();
    String target_name = props.get("target_name", "").operator String();
    String property_value = props.get("property_value", "").operator String();

    Ref<World3D> world = parent_3d->get_world_3d();
    if (world.is_null()) return Dictionary();
    PhysicsDirectSpaceState3D *space_state = world->get_direct_space_state();
    if (!space_state) return Dictionary();

    Vector3 axis_vector = get_axis_vector_3d(axis);
    Vector3 forward_dir = use_local_space ? parent_3d->get_global_transform().basis.xform(axis_vector).normalized()
                                          : axis_vector.normalized();

    Ref<PhysicsShapeQueryParameters3D> query;
    query.instantiate();

    if (cone_angle > 0.1) {
        // Cone: use sphere for initial detection, then filter by angle
        Ref<SphereShape3D> shape;
        shape.instantiate();
        shape->set_radius(range_distance);
        query->set_shape(shape);
        query->set_transform(parent_3d->get_global_transform());
    } else {
        // Thick ray: capsule aligned to the axis
        Ref<CapsuleShape3D> shape;
        shape.instantiate();
        shape->set_radius(Math::max(0.01, ray_width / 2.0));
        shape->set_height(range_distance);
        query->set_shape(shape);

        // Align capsule (default Y-axis) with forward_dir
        Vector3 center = ray_origin_3d(parent_3d, props) + forward_dir * (range_distance / 2.0);
        Transform3D xform;
        xform.basis.set_column(1, forward_dir);  // Y = forward
        if (Math::abs(forward_dir.dot(Vector3(0, 1, 0))) < 0.99) {
            xform.basis.set_column(0, forward_dir.cross(Vector3(0, 1, 0)).normalized());
        } else {
            xform.basis.set_column(0, forward_dir.cross(Vector3(1, 0, 0)).normalized());
        }
        xform.basis.set_column(2, xform.basis.get_column(0).cross(forward_dir).normalized());
        xform.origin = center;
        query->set_transform(xform);
    }

    query->set_collide_with_areas(true);
    query->set_collide_with_bodies(true);
    CollisionObject3D *co3d = Object::cast_to<CollisionObject3D>(parent_3d);
    if (co3d) {
        TypedArray<RID> exclude;
        exclude.push_back(co3d->get_rid());
        query->set_exclude(exclude);
    }

    Array results = space_state->intersect_shape(query, 32);

    Dictionary closest_hit;
    double min_dist = 1e18;

    for (int i = 0; i < results.size(); i++) {
        Dictionary res = results[i].operator Dictionary();
        Object *collider_obj = res.get("collider", Variant()).operator Object *();
        Node3D *collider = Object::cast_to<Node3D>(collider_obj);
        if (!collider || collider == parent_3d) continue;

        Vector3 collider_pos = collider->get_global_position();
        Vector3 to_obj = collider_pos - ray_origin_3d(parent_3d, props);
        double dist = to_obj.length();

        if (dist > range_distance + 1.0) continue;  // Broad phase

        if (cone_angle > 0.1) {
            double angle = Math::rad_to_deg(forward_dir.angle_to(to_obj));
            if (angle > cone_angle / 2.0) continue;
        }

        Node *collider_node = Object::cast_to<Node>(collider_obj);
        if (FilterUtils::matches_filter(collider_node, target_type, target_name, property_value)) {
            if (dist < min_dist) {
                min_dist = dist;
                closest_hit["collider"] = Variant(collider_obj);
                closest_hit["position"] = collider_pos;
                closest_hit["normal"] = -to_obj.normalized();
            }
        }
    }

    return closest_hit;
}

// Shape Ray — 2D (cone or thick ray)

Dictionary RayListener::evaluate_shape_ray_2d(Node *parent, const Dictionary &props) {
    Node2D *parent_2d = Object::cast_to<Node2D>(parent);
    if (!parent_2d) return Dictionary();

    String axis = props.get("axis", "+Z").operator String();
    double range_distance = props.get("range", 10.0).operator double();
    double cone_angle = props.get("cone_angle", 0.0).operator double();
    double ray_width = props.get("ray_width", 0.0).operator double();
    bool use_local_space = props.get("use_local_space", true).operator bool();
    String target_type = props.get("target_type", "Any").operator String();
    String target_name = props.get("target_name", "").operator String();
    String property_value = props.get("property_value", "").operator String();

    Ref<World2D> world = parent_2d->get_world_2d();
    if (world.is_null()) return Dictionary();
    PhysicsDirectSpaceState2D *space_state = world->get_direct_space_state();
    if (!space_state) return Dictionary();

    Vector2 axis_vector = get_axis_vector_2d(axis);
    Vector2 forward_dir = use_local_space ? axis_vector.rotated(parent_2d->get_global_rotation()) : axis_vector;
    forward_dir = forward_dir.normalized();

    Ref<PhysicsShapeQueryParameters2D> query;
    query.instantiate();

    if (cone_angle > 0.1) {
        // 2D cone: precise triangle via ConvexPolygonShape2D
        Ref<ConvexPolygonShape2D> shape;
        shape.instantiate();
        Vector2 p1 = Vector2(0, 0);
        Vector2 p2 = forward_dir.rotated(Math::deg_to_rad(cone_angle / 2.0)) * range_distance;
        Vector2 p3 = forward_dir.rotated(Math::deg_to_rad(-cone_angle / 2.0)) * range_distance;
        PackedVector2Array points;
        points.push_back(p1);
        points.push_back(p2);
        points.push_back(p3);
        shape->set_point_cloud(points);
        query->set_shape(shape);
        query->set_transform(parent_2d->get_global_transform());
    } else {
        // Thick ray: capsule
        Ref<CapsuleShape2D> shape;
        shape.instantiate();
        shape->set_radius(Math::max((real_t)0.01, (real_t)(ray_width / 2.0)));
        shape->set_height(range_distance);
        query->set_shape(shape);

        Vector2 center = ray_origin_2d(parent_2d, props) + forward_dir * (range_distance / 2.0);
        Transform2D xform(forward_dir.angle() + Math::PI / 2.0, center);
        query->set_transform(xform);
    }

    query->set_collide_with_areas(true);
    query->set_collide_with_bodies(true);
    CollisionObject2D *co2d = Object::cast_to<CollisionObject2D>(parent_2d);
    if (co2d) {
        TypedArray<RID> exclude;
        exclude.push_back(co2d->get_rid());
        query->set_exclude(exclude);
    }

    Array results = space_state->intersect_shape(query, 32);

    Dictionary closest_hit;
    double min_dist = 1e18;

    for (int i = 0; i < results.size(); i++) {
        Dictionary res = results[i].operator Dictionary();
        Object *collider_obj = res.get("collider", Variant()).operator Object *();
        Node2D *collider = Object::cast_to<Node2D>(collider_obj);
        if (!collider || collider == parent_2d) continue;

        Vector2 collider_pos = collider->get_global_position();
        Vector2 to_obj = collider_pos - ray_origin_2d(parent_2d, props);
        double dist = to_obj.length();

        Node *collider_node = Object::cast_to<Node>(collider_obj);
        if (FilterUtils::matches_filter(collider_node, target_type, target_name, property_value)) {
            if (dist < min_dist) {
                min_dist = dist;
                closest_hit["collider"] = Variant(collider_obj);
                closest_hit["position"] = collider_pos;
                closest_hit["normal"] = -to_obj.normalized();
            }
        }
    }

    return closest_hit;
}

// Tick

void RayListener::_on_tick() {
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) {
            _cached_runtime_node = cpp_mgr->get_parent();
            if (_cached_runtime_node) { _cached_game_object = _cached_runtime_node->get_parent(); }
        }
    }

    set_state(evaluate() ? STATE_ACTIVE : STATE_INACTIVE);
}

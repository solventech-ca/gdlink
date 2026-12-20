/**
 * NearListener
 */

#include "near_listener.h"
#include "../core/brick_schema.h"
#include "filter_utils.h"
#include "listener_output_utils.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_direct_space_state2d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters3d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters2d.hpp>
#include <godot_cpp/classes/sphere_shape3d.hpp>
#include <godot_cpp/classes/circle_shape2d.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/classes/world2d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/collision_object3d.hpp>
#include <godot_cpp/classes/collision_object2d.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(NearListener) {
    s.id("near").name("Near").category(LogicBrick::TYPE_LISTENER).menu("Physics").menu_slot(303).icon("Area3D");
    s.menu_tooltip(
            "Detects matching objects within a configurable radius around this object. Use it for proximity triggers.");
    s.dimension("Shared");
    s.prop_option("target_mode", "Any", { "Any", "Object Name", "Group", "Variable" })
            .label("Target")
            .tooltip("What to detect");
    s.prop_string("target_name", "")
            .label("Obj Name")
            .tooltip("[Object Name] Name of specific object to detect")
            .visible_if("target_mode", "Object Name");
    s.prop_string("group_name", "")
            .label("Group")
            .tooltip("[Group] Godot group name to detect")
            .visible_if("target_mode", "Group");
    s.prop_string("property_name", "")
            .label("Variable")
            .tooltip("[Variable] Local or Global variable name")
            .visible_if("target_mode", "Variable");
    s.prop_string("property_value", "")
            .label("Value")
            .tooltip("[Variable] Expected variable value")
            .visible_if("target_mode", "Variable");
    s.prop_float("distance", 10.0)
            .label("Dist")
            .tooltip("Detection radius (meters/units)")
            .min(0.1)
            .max(1000.0)
            .pack_group("dist");
    s.prop_float("reset_distance", 15.0)
            .label("Reset")
            .tooltip("Hysteresis distance (prevents flickering)")
            .min(0.1)
            .max(1000.0)
            .pack_group("dist");
    s.prop_bool("expose_data", false)
            .label("Expose")
            .tooltip("Store detected object data in variables")
            .pack_group("flags");
    s.prop_option("expose_scope", "Local", { "Local", "Global" })
            .label("Scope")
            .tooltip("Where exposed near variables are written")
            .visible_if("expose_data", true);
    s.prop_variable("expose_count_var", "")
            .label("Count Var")
            .tooltip("Variable that receives the number of nearby matches")
            .visible_if("expose_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_closest_var", "")
            .label("Closest Var")
            .tooltip("Variable that receives the closest matching object name")
            .visible_if("expose_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_distance_var", "")
            .label("Dist Var")
            .tooltip("Variable that receives the closest matching distance")
            .visible_if("expose_data", true)
            .variable_scope_property("expose_scope");
    s.prop_string("expose_prefix", "near")
            .label("Prefix")
            .tooltip("Compatibility fallback when explicit output variables are empty")
            .hidden();
    s.prop_bool("invert", false).label("Invert").tooltip("Trigger when NO objects in range").pack_group("flags");
}

void NearListener::_bind_methods() {
    ClassDB::bind_method(D_METHOD("evaluate"), &NearListener::evaluate);
    ClassDB::bind_method(D_METHOD("reset_state"), &NearListener::reset_state);
}

NearListener::NearListener() {
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
    set_brick_type(TYPE_LISTENER);
}

NearListener::~NearListener() {
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
}

// Core Evaluation

bool NearListener::evaluate() {
    if (!_cached_game_object) return false;

    Dictionary props = get_properties();
    String target_mode = props.get("target_mode", "Any").operator String();
    double distance = props.get("distance", 10.0).operator double();
    double reset_distance = props.get("reset_distance", 15.0).operator double();
    bool expose_data = props.get("expose_data", false).operator bool();
    bool invert = props.get("invert", false).operator bool();

    Node *parent = _cached_game_object;

    // Collect physics results using sphere/circle query at reset_distance
    Array results;
    Vector<Node *> candidates;

    Node3D *parent_3d = Object::cast_to<Node3D>(parent);
    Node2D *parent_2d = Object::cast_to<Node2D>(parent);

    // Group: the group's own members are the candidates - no physics query (a demo scene at 4 FPS: 16
    // creatures x 3 Near bricks each swept a 10-22 m sphere through the scene every tick). Same rule as the query:
    // collision objects on a collision layer, judged by their origin.
    String group = props.get("group_name", "").operator String();
    bool by_group = target_mode == "Group" && !group.is_empty() && parent->is_inside_tree();
    if (by_group) {
        TypedArray<Node> members = parent->get_tree()->get_nodes_in_group(group);
        for (int i = 0; i < members.size(); i++) {
            Node *m = Object::cast_to<Node>(members[i]);
            if (CollisionObject3D *co3 = Object::cast_to<CollisionObject3D>(m)) {
                if (parent_3d && co3->get_collision_layer() != 0 && co3->is_inside_tree()) candidates.push_back(m);
            } else if (CollisionObject2D *co2 = Object::cast_to<CollisionObject2D>(m)) {
                if (parent_2d && co2->get_collision_layer() != 0 && co2->is_inside_tree()) candidates.push_back(m);
            }
        }
    } else if (parent_3d) {
        Ref<World3D> world = parent_3d->get_world_3d();
        if (world.is_valid()) {
            PhysicsDirectSpaceState3D *space_state = world->get_direct_space_state();
            if (space_state) {
                Ref<PhysicsShapeQueryParameters3D> query;
                query.instantiate();
                Ref<SphereShape3D> shape;
                shape.instantiate();
                shape->set_radius(reset_distance);
                query->set_shape(shape);
                query->set_transform(parent_3d->get_global_transform());
                query->set_collide_with_areas(true);
                query->set_collide_with_bodies(true);
                results = space_state->intersect_shape(query, 32);
            }
        }
    } else if (parent_2d) {
        Ref<World2D> world = parent_2d->get_world_2d();
        if (world.is_valid()) {
            PhysicsDirectSpaceState2D *space_state = world->get_direct_space_state();
            if (space_state) {
                Ref<PhysicsShapeQueryParameters2D> query;
                query.instantiate();
                Ref<CircleShape2D> shape;
                shape.instantiate();
                shape->set_radius(reset_distance);
                query->set_shape(shape);
                query->set_transform(parent_2d->get_global_transform());
                query->set_collide_with_areas(true);
                query->set_collide_with_bodies(true);
                results = space_state->intersect_shape(query, 32);
            }
        }
    }

    // Process results with hysteresis
    struct FoundObject {
        Node *node;
        double dist;
    };
    Vector<FoundObject> found_objects;

    Vector3 parent_pos;
    if (parent_3d) {
        parent_pos = parent_3d->get_global_position();
    } else if (parent_2d) {
        Vector2 p2 = parent_2d->get_global_position();
        parent_pos = Vector3(p2.x, p2.y, 0);
    }

    for (int i = 0; i < results.size(); i++) {
        Dictionary result = results[i].operator Dictionary();
        candidates.push_back(Object::cast_to<Node>(result.get("collider", Variant()).operator Object *()));
    }
    for (int i = 0; i < candidates.size(); i++) {
        Node *collider = candidates[i];
        if (!collider || collider == parent) continue;

        // Get collider position
        Vector3 collider_pos;
        Node3D *c3d = Object::cast_to<Node3D>(collider);
        Node2D *c2d = Object::cast_to<Node2D>(collider);
        if (c3d) {
            collider_pos = c3d->get_global_position();
        } else if (c2d) {
            Vector2 cp = c2d->get_global_position();
            collider_pos = Vector3(cp.x, cp.y, 0);
        } else {
            continue;
        }

        double dist = parent_pos.distance_to(collider_pos);

        // Hysteresis check
        uint64_t id = collider->get_instance_id();
        bool was_detected = detected_objects.has(id);
        double detection_threshold = was_detected ? reset_distance : distance;

        if (dist <= detection_threshold) {
            if (FilterUtils::matches_filter_dict(collider, target_mode, props)) {
                FoundObject fo;
                fo.node = collider;
                fo.dist = dist;
                found_objects.push_back(fo);
            }
        }
    }

    // Update hysteresis state
    detected_objects.clear();
    for (int i = 0; i < found_objects.size(); i++) {
        detected_objects[found_objects[i].node->get_instance_id()] = true;
    }

    // Expose data to local variables
    if (expose_data) {
        bool expose_global = props.get("expose_scope", "Local").operator String() == "Global";
        gdlink_store_listener_value(_cached_runtime_node, parent, expose_global,
                gdlink_listener_output_key(props, "expose_count_var", "expose_prefix", "count", "near"),
                found_objects.size());
        if (found_objects.size() > 0) {
            // Find closest
            int closest_idx = 0;
            for (int i = 1; i < found_objects.size(); i++) {
                if (found_objects[i].dist < found_objects[closest_idx].dist) { closest_idx = i; }
            }
            gdlink_store_listener_value(_cached_runtime_node, parent, expose_global,
                    gdlink_listener_output_key(props, "expose_closest_var", "expose_prefix", "closest", "near"),
                    found_objects[closest_idx].node->get_name());
            gdlink_store_listener_value(_cached_runtime_node, parent, expose_global,
                    gdlink_listener_output_key(props, "expose_distance_var", "expose_prefix", "distance", "near"),
                    found_objects[closest_idx].dist);
        } else {
            gdlink_store_listener_value(_cached_runtime_node, parent, expose_global,
                    gdlink_listener_output_key(props, "expose_closest_var", "expose_prefix", "closest", "near"),
                    String(""));
            gdlink_store_listener_value(_cached_runtime_node, parent, expose_global,
                    gdlink_listener_output_key(props, "expose_distance_var", "expose_prefix", "distance", "near"), 0.0);
        }
    }

    bool has_objects = found_objects.size() > 0;

    // Fires immediately when the query result count changes (e.g. a hand enters/leaves
    // range) instead of only on a fixed timer, which kept missing the actual moment of
    // approach; a slow periodic fallback still runs so a steady-state value is confirmed.
    if (props.get("verbose", false).operator bool()) {
        bool changed = (int)candidates.size() != last_logged_query_results;
        if (changed || ((++verbose_tick) % 60) == 0) {
            last_logged_query_results = (int)candidates.size();
            UtilityFunctions::print(
                    vformat("[Near] %s | mode=%s query_results=%d found=%d has_objects=%s pos=(%.2f,%.2f,%.2f)",
                            String(get_name()), target_mode, candidates.size(), found_objects.size(),
                            has_objects ? "1" : "0", parent_pos.x, parent_pos.y, parent_pos.z));
        }
    }

    return has_objects != invert;
}

void NearListener::reset_state() { detected_objects.clear(); }

void NearListener::_on_tick() {
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) {
            _cached_runtime_node = cpp_mgr->get_parent();
            if (_cached_runtime_node) { _cached_game_object = _cached_runtime_node->get_parent(); }
        }
    }

    set_state(evaluate() ? STATE_ACTIVE : STATE_INACTIVE);
}

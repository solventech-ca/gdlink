/**
 * MovementListener
 */

#include "movement_listener.h"
#include "../core/brick_schema.h"
#include "listener_output_utils.h"

#include <godot_cpp/classes/character_body2d.hpp>
#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/rigid_body2d.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(MovementListener) {
    s.id("movement")
            .name("Movement")
            .category(LogicBrick::TYPE_LISTENER)
            .menu("Physics")
            .menu_slot(306)
            .icon("PathFollow3D");
    s.menu_tooltip("Checks whether an object is moving, stopped, accelerating, or changing direction.");
    s.dimension("Shared");
    s.prop_option("detection_mode", "Velocity",
             { "Velocity", "Acceleration", "Is Moving", "Is Stopped", "Direction Change" })
            .label("Detection")
            .tooltip("What to detect");
    s.prop_float("threshold", 1.0).label("Threshold").tooltip("Minimum value to trigger");
    s.prop_option(
             "comparison", "Greater", { "Greater", "Greater or Equal", "Less", "Less or Equal", "Equal", "Not Equal" })
            .label("Comparison")
            .tooltip("How to compare");
    s.prop_option("axis_filter", "All", { "All", "X Only", "Y Only", "Z Only", "XY", "XZ", "YZ" })
            .label("Axis")
            .tooltip("Movement axis or plane to evaluate");
    s.prop_bool("expose_data", false).label("Expose").tooltip("Write movement sample data into variables");
    s.prop_option("expose_scope", "Local", { "Local", "Global" })
            .label("Scope")
            .tooltip("Where exposed movement variables are written")
            .visible_if("expose_data", true);
    s.prop_variable("expose_velocity_var", "")
            .label("Velocity Var")
            .tooltip("Variable that receives filtered velocity")
            .visible_if("expose_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_speed_var", "")
            .label("Speed Var")
            .tooltip("Variable that receives filtered speed")
            .visible_if("expose_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_acceleration_var", "")
            .label("Accel Var")
            .tooltip("Variable that receives filtered acceleration")
            .visible_if("expose_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_accel_magnitude_var", "")
            .label("Accel Mag Var")
            .tooltip("Variable that receives acceleration magnitude")
            .visible_if("expose_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_value_var", "")
            .label("Value Var")
            .tooltip("Variable that receives the compared sample value")
            .visible_if("expose_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_active_var", "")
            .label("Active Var")
            .tooltip("Variable that receives whether the movement condition is active")
            .visible_if("expose_data", true)
            .variable_scope_property("expose_scope");
    s.prop_string("expose_prefix", "movement")
            .label("Prefix")
            .tooltip("Compatibility fallback when explicit output variables are empty")
            .hidden();
    s.prop_bool("invert", false).label("Invert").tooltip("Trigger when the movement condition is not met");
    s.prop_bool("verbose", false).label("Verbose").tooltip("Log movement listener samples via ladybug").hidden();
}

namespace {

struct MotionSample {
    Vector3 position;
    Vector3 velocity;
    bool has_position = false;
    bool has_velocity = false;
};

double physics_delta() {
    Engine *engine = Engine::get_singleton();
    if (!engine) { return 1.0 / 60.0; }
    double ticks = engine->get_physics_ticks_per_second();
    return ticks > 0.0 ? 1.0 / ticks : 1.0 / 60.0;
}

MotionSample read_motion_sample(Node *target) {
    MotionSample sample;
    if (!target) { return sample; }

    if (RigidBody3D *body = Object::cast_to<RigidBody3D>(target)) {
        sample.velocity = body->get_linear_velocity();
        sample.has_velocity = true;
    } else if (CharacterBody3D *body = Object::cast_to<CharacterBody3D>(target)) {
        sample.velocity = body->get_velocity();
        sample.has_velocity = true;
    } else if (RigidBody2D *body = Object::cast_to<RigidBody2D>(target)) {
        Vector2 v = body->get_linear_velocity();
        sample.velocity = Vector3(v.x, v.y, 0.0);
        sample.has_velocity = true;
    } else if (CharacterBody2D *body = Object::cast_to<CharacterBody2D>(target)) {
        Vector2 v = body->get_velocity();
        sample.velocity = Vector3(v.x, v.y, 0.0);
        sample.has_velocity = true;
    }

    if (Node3D *n3d = Object::cast_to<Node3D>(target)) {
        sample.position = n3d->get_global_transform().origin;
        sample.has_position = true;
    } else if (Node2D *n2d = Object::cast_to<Node2D>(target)) {
        Vector2 p = n2d->get_global_position();
        sample.position = Vector3(p.x, p.y, 0.0);
        sample.has_position = true;
    }

    return sample;
}

Vector3 apply_axis_filter(const Vector3 &value, const String &filter) {
    if (filter == "X Only" || filter == "X") { return Vector3(value.x, 0.0, 0.0); }
    if (filter == "Y Only" || filter == "Y") { return Vector3(0.0, value.y, 0.0); }
    if (filter == "Z Only" || filter == "Z") { return Vector3(0.0, 0.0, value.z); }
    if (filter == "XY") { return Vector3(value.x, value.y, 0.0); }
    if (filter == "XZ") { return Vector3(value.x, 0.0, value.z); }
    if (filter == "YZ") { return Vector3(0.0, value.y, value.z); }
    return value;
}

double axis_scalar(const Vector3 &value, const String &filter) {
    if (filter == "X Only" || filter == "X") { return value.x; }
    if (filter == "Y Only" || filter == "Y") { return value.y; }
    if (filter == "Z Only" || filter == "Z") { return value.z; }
    return apply_axis_filter(value, filter).length();
}

bool compare_numeric(double left, const String &comparison, double right) {
    constexpr double EPS = 0.00001;
    if (comparison == "Equal") { return Math::abs(left - right) <= EPS; }
    if (comparison == "Not Equal") { return Math::abs(left - right) > EPS; }
    if (comparison == "Less") { return left < right; }
    if (comparison == "Less or Equal") { return left <= right || Math::abs(left - right) <= EPS; }
    if (comparison == "Greater or Equal") { return left >= right || Math::abs(left - right) <= EPS; }
    return left > right;
}

void expose_motion_data(Node *runtime_node, Node *target, bool global_scope, const Dictionary &props,
        const Vector3 &velocity, const Vector3 &acceleration, double value, bool result) {
    gdlink_store_listener_value(runtime_node, target, global_scope,
            gdlink_listener_output_key(props, "expose_velocity_var", "expose_prefix", "velocity", "movement"),
            velocity);
    gdlink_store_listener_value(runtime_node, target, global_scope,
            gdlink_listener_output_key(props, "expose_speed_var", "expose_prefix", "speed", "movement"),
            velocity.length());
    gdlink_store_listener_value(runtime_node, target, global_scope,
            gdlink_listener_output_key(props, "expose_acceleration_var", "expose_prefix", "acceleration", "movement"),
            acceleration);
    gdlink_store_listener_value(runtime_node, target, global_scope,
            gdlink_listener_output_key(
                    props, "expose_accel_magnitude_var", "expose_prefix", "accel_magnitude", "movement"),
            acceleration.length());
    gdlink_store_listener_value(runtime_node, target, global_scope,
            gdlink_listener_output_key(props, "expose_value_var", "expose_prefix", "value", "movement"), value);
    gdlink_store_listener_value(runtime_node, target, global_scope,
            gdlink_listener_output_key(props, "expose_active_var", "expose_prefix", "active", "movement"), result);
}

} // namespace

void MovementListener::_bind_methods() {
    ClassDB::bind_method(D_METHOD("evaluate"), &MovementListener::evaluate);
    ClassDB::bind_method(D_METHOD("reset_state"), &MovementListener::reset_state);
}

MovementListener::MovementListener() {
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
    _has_last_sample = false;
    _last_position = Vector3();
    _last_velocity = Vector3();
    set_brick_type(TYPE_LISTENER);
}

MovementListener::~MovementListener() {
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
}

bool MovementListener::evaluate() {
    Node *target = _cached_game_object;
    if (!target) { return false; }

    Dictionary props = get_properties();
    String detection_mode = props.get("detection_mode", "Velocity").operator String();
    String comparison = props.get("comparison", "Greater").operator String();
    String axis_filter = props.get("axis_filter", "All").operator String();
    double threshold = props.get("threshold", 1.0).operator double();
    bool invert = props.get("invert", false).operator bool();

    MotionSample sample = read_motion_sample(target);
    if (!sample.has_position && !sample.has_velocity) { return invert; }

    double delta = physics_delta();
    Vector3 velocity = sample.velocity;
    if (!sample.has_velocity) {
        if (!_has_last_sample || !sample.has_position) {
            _last_position = sample.position;
            _last_velocity = Vector3();
            _has_last_sample = true;
            return invert;
        }
        velocity = (sample.position - _last_position) / delta;
    }

    Vector3 acceleration = _has_last_sample ? ((velocity - _last_velocity) / delta) : Vector3();
    Vector3 filtered_velocity = apply_axis_filter(velocity, axis_filter);
    Vector3 filtered_acceleration = apply_axis_filter(acceleration, axis_filter);
    double scalar = axis_scalar(velocity, axis_filter);
    double accel_scalar = axis_scalar(acceleration, axis_filter);
    bool result = false;
    double measured_value = scalar;

    if (detection_mode == "Acceleration") {
        measured_value = accel_scalar;
        result = _has_last_sample && compare_numeric(measured_value, comparison, threshold);
    } else if (detection_mode == "Is Moving") {
        measured_value = filtered_velocity.length();
        result = measured_value > threshold;
    } else if (detection_mode == "Is Stopped") {
        measured_value = filtered_velocity.length();
        result = measured_value <= threshold;
    } else if (detection_mode == "Direction Change") {
        measured_value = 0.0;
        if (_has_last_sample && filtered_velocity.length() > 0.0001 && _last_velocity.length() > 0.0001) {
            Vector3 previous = apply_axis_filter(_last_velocity, axis_filter);
            if (previous.length() > 0.0001) {
                double dot = previous.normalized().dot(filtered_velocity.normalized());
                if (dot < -1.0) {
                    dot = -1.0;
                } else if (dot > 1.0) {
                    dot = 1.0;
                }
                measured_value = Math::rad_to_deg(Math::acos(dot));
                result = measured_value > threshold;
            }
        }
    } else {
        result = compare_numeric(measured_value, comparison, threshold);
    }

    _last_position = sample.position;
    _last_velocity = velocity;
    _has_last_sample = true;

    if (invert) { result = !result; }

    if (props.get("expose_data", false).operator bool()) {
        bool expose_global = props.get("expose_scope", "Local").operator String() == "Global";
        expose_motion_data(_cached_runtime_node, target, expose_global, props, filtered_velocity, filtered_acceleration,
                measured_value, result);
    }

    if (props.get("verbose", false).operator bool()) {
        UtilityFunctions::print("[MovementListener] ", get_name(), " | ", detection_mode, " value=", measured_value,
                " threshold=", threshold, " result=", result);
    }

    return result;
}

void MovementListener::reset_state() {
    _has_last_sample = false;
    _last_position = Vector3();
    _last_velocity = Vector3();
}

void MovementListener::_on_tick() {
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) {
            _cached_runtime_node = Object::cast_to<Node>(cpp_mgr->get_parent());
            if (_cached_runtime_node) { _cached_game_object = _cached_runtime_node->get_parent(); }
        }
    }

    set_state(evaluate() ? STATE_ACTIVE : STATE_INACTIVE);
}

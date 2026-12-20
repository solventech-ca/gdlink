/**
 * GravityListener
 */

#include "gravity_listener.h"
#include "../core/brick_schema.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(GravityListener) {
    s.id("gravity_listener")
            .name("Gravity")
            .category(LogicBrick::TYPE_LISTENER)
            .menu("Physics")
            .menu_slot(307)
            .icon("RigidBody3D");
    s.menu_tooltip(
            "Checks the object's current gravity state or values so the graph can respond to changes in gravity.");
    s.dimension("Shared").host_labelled();
    s.prop_option("mode", "State", { "State", "Value" })
            .label("Mode")
            .tooltip("State: Check gravity status. Value: Check gravity numbers.");
    s.prop_option("property", "Active", { "Active", "Mode", "Strength", "Direction X", "Direction Y", "Direction Z" })
            .label("Property")
            .tooltip("What to check")
            .visible_if("mode", "Value");
    s.prop_option("target_state", "Directional", { "Directional", "Point", "Zero", "Restore" })
            .label("Target Mode")
            .tooltip("Gravity mode to match")
            .pack_group("modes");
    s.prop_option(
             "comparison", "Equal", { "Equal", "Not Equal", "Greater", "Less", "Greater or Equal", "Less or Equal" })
            .label("Test")
            .tooltip("[Value Mode] Comparison")
            .visible_if("mode", "Value");
    s.prop_float("value", 0.0).label("Value").tooltip("[Value Mode] Threshold value").visible_if("mode", "Value");
    s.prop_bool("invert", false).label("Invert").tooltip("Trigger when the gravity condition is not met");
    s.prop_bool("verbose", false).label("Verbose").tooltip("Log gravity listener state via ladybug").hidden();
}

namespace {

Dictionary get_effective_gravity_state(Node *target) {
    Dictionary state;
    state["mode"] = "Restore";
    state["strength"] = 9.8;
    state["vector"] = Vector3(0, -1, 0);
    state["falloff"] = 100.0;
    state["fall_multiplier"] = 1.0;
    state["active"] = false;

    if (!target || !target->has_meta("_gravity_state")) { return state; }

    Variant raw = target->get_meta("_gravity_state");
    if (raw.get_type() != Variant::DICTIONARY) { return state; }

    Dictionary saved = raw.operator Dictionary();
    state["mode"] = saved.get("mode", state["mode"]);
    state["strength"] = saved.get("strength", state["strength"]);
    state["vector"] = saved.get("vector", state["vector"]);
    state["falloff"] = saved.get("falloff", state["falloff"]);
    state["fall_multiplier"] = saved.get("fall_multiplier", state["fall_multiplier"]);
    state["active"] = saved.get("active", true);
    return state;
}

bool compare_numeric(double left, const String &comparison, double right) {
    constexpr double EPS = 0.00001;
    if (comparison == "Equal") { return Math::abs(left - right) <= EPS; }
    if (comparison == "Not Equal") { return Math::abs(left - right) > EPS; }
    if (comparison == "Greater") { return left > right; }
    if (comparison == "Less") { return left < right; }
    if (comparison == "Greater or Equal") { return left >= right || Math::abs(left - right) <= EPS; }
    if (comparison == "Less or Equal") { return left <= right || Math::abs(left - right) <= EPS; }
    return false;
}

Vector3 parse_vector3_value(const Variant &raw, const Vector3 &fallback = Vector3(0, -1, 0)) {
    if (raw.get_type() == Variant::VECTOR3) { return raw.operator Vector3(); }
    if (raw.get_type() == Variant::VECTOR2) {
        Vector2 v = raw.operator Vector2();
        return Vector3(v.x, v.y, 0.0);
    }
    if (raw.get_type() == Variant::DICTIONARY) {
        Dictionary d = raw.operator Dictionary();
        return Vector3((double)d.get("x", fallback.x), (double)d.get("y", fallback.y), (double)d.get("z", fallback.z));
    }
    return fallback;
}

} // namespace

void GravityListener::_bind_methods() { ClassDB::bind_method(D_METHOD("evaluate"), &GravityListener::evaluate); }

GravityListener::GravityListener() {
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
    set_brick_type(TYPE_LISTENER);
}

GravityListener::~GravityListener() {
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
}

bool GravityListener::evaluate() {
    Node *target = _cached_game_object;
    if (!target) { return false; }

    Dictionary props = get_properties();
    Dictionary state = get_effective_gravity_state(target);
    String mode = props.get("mode", "State").operator String();
    bool invert = props.get("invert", false).operator bool();

    bool result = false;
    if (mode == "State") {
        String target_state = props.get("target_state", "Directional").operator String();
        result = state.get("mode", "Restore").operator String() == target_state;
    } else {
        String property = props.get("property", "Active").operator String();
        String comparison = props.get("comparison", "Equal").operator String();
        double value = props.get("value", 0.0).operator double();
        double current = 0.0;

        if (property == "Active") {
            current = state.get("active", false).operator bool() ? 1.0 : 0.0;
        } else if (property == "Strength") {
            current = state.get("strength", 9.8).operator double();
        } else if (property == "Direction X" || property == "Direction Y" || property == "Direction Z") {
            Vector3 vector = parse_vector3_value(state.get("vector", Vector3(0, -1, 0)));
            if (property == "Direction X") {
                current = vector.x;
            } else if (property == "Direction Y") {
                current = vector.y;
            } else {
                current = vector.z;
            }
        } else if (property == "Mode") {
            String target_state = props.get("target_state", "Directional").operator String();
            bool same_mode = state.get("mode", "Restore").operator String() == target_state;
            result = (comparison == "Not Equal") ? !same_mode : same_mode;
        }

        if (property != "Mode") { result = compare_numeric(current, comparison, value); }
    }

    if (invert) { result = !result; }

    if (props.get("verbose", false).operator bool()) {
        UtilityFunctions::print("[GravityListener] ", get_name(), " | mode=", state.get("mode", "Restore"),
                " strength=", state.get("strength", 9.8), " result=", result);
    }
    return result;
}

void GravityListener::_on_tick() {
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) {
            _cached_runtime_node = Object::cast_to<Node>(cpp_mgr->get_parent());
            if (_cached_runtime_node) { _cached_game_object = _cached_runtime_node->get_parent(); }
        }
    }

    set_state(evaluate() ? STATE_ACTIVE : STATE_INACTIVE);
}

/**
 * GravityExecutor
 *
 * Sets a persistent _gravity_state metadata dict on the owner node.
 * The physics pipeline (Motion post-tick / CharacterBody3D) reads this
 * each tick to override direction, strength, and falloff.
 *
 * Modes: Directional, Point, Surface (crawl on any surface; Motion3D keeps the live direction), Zero, Restore
 */

#include "gravity_executor.h"
#include "../core/brick_schema.h"
#include "../core/node_lookup.h"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(GravityExecutor) {
    s.id("gravity_executor")
            .name("Gravity")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Movement")
            .menu_slot(103)
            .icon("RigidBody3D");
    s.menu_tooltip(
            "Changes the gravity that acts on an object. Set a direction, use point attraction, or turn gravity off.");
    s.dimension("Shared").host_labelled();
    s.prop_option("mode", "Directional", { "Directional", "Point", "Surface", "Zero", "Restore" })
            .label("Mode")
            .tooltip(
                    "Directional: Constant force. Point: Attract to target. Surface (3D Character, Motion3D Gravity Relative): crawl on any surface - walls ahead, edges and ceilings become the floor; Direction is the fall while jumping or with nothing near. Zero: Disable gravity. Restore: Use project default.");
    s.prop("vector", "vector3", Variant(Vector3(0.0, -1.0, 0.0)))
            .label("Direction")
            .tooltip("Direction of gravity (Normalized)")
            .hint("hide_z_in_2d", true);
    s.prop_float("strength", 9.8)
            .label("Strength")
            .tooltip(String::utf8("Gravity strength (9.8 m/s\xc3\x82\xc2\xb2 or 980 px/s\xc3\x82\xc2\xb2)"))
            .min(0.0)
            .max(1000.0);
    s.prop_string("target_object", "").label("Target").tooltip("[Point Mode] Object to be attracted towards");
    s.prop_float("fall_multiplier", 1.0)
            .label("Fall Mult")
            .tooltip("Gravity multiplier when falling (1.0=normal, 2.0=faster fall)")
            .min(0.5)
            .max(5.0);
    s.prop_float("falloff", 100.0)
            .label("Falloff")
            .tooltip("[Point Mode] Radius of influence or attenuation start")
            .min(0.0)
            .max(10000.0);
    s.prop_float("probe", 0.4)
            .label("Probe")
            .tooltip("[Surface] How far the creature looks for surfaces (m) - about its body length.")
            .min(0.02)
            .max(100.0)
            .step(0.01)
            .visible_if("mode", "Surface");
    s.prop_float("turn_rate", 10.0)
            .label("Turn Rate")
            .tooltip("[Surface] How fast it turns onto a new surface (per second; 0 = at once).")
            .min(0.0)
            .max(100.0)
            .step(0.5)
            .visible_if("mode", "Surface");
    s.prop_float("wall_angle", 35.0)
            .label("Wall Angle")
            .tooltip("[Surface] A surface ahead steeper than this (deg) is climbed onto; flatter ones are walked over.")
            .min(1.0)
            .max(89.0)
            .step(1.0)
            .visible_if("mode", "Surface");
    s.prop_float("jump_off_speed", 4.0)
            .label("Jump Off")
            .tooltip(
                    "[Surface] Leaving the surface faster than this (m/s) jumps off it and falls; slower is a hop that comes back to the surface (moving while hopping: further along it).")
            .min(0.0)
            .max(100.0)
            .step(0.1)
            .visible_if("mode", "Surface");
    s.prop_int("collision_mask", 1)
            .label("Mask")
            .tooltip("[Surface] Physics layers it can crawl on (other creatures are never crawled on).")
            .min(0)
            .max(int64_t(4294967295))
            .visible_if("mode", "Surface");
}

void GravityExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &GravityExecutor::execute);
}

GravityExecutor::GravityExecutor() { set_brick_type(TYPE_EXECUTOR); }

static Vector3 parse_vector3_value(const Variant &raw, Vector3 default_val = Vector3(0, -1, 0)) {
    if (raw.get_type() == Variant::VECTOR3) {
        return raw.operator Vector3();
    } else if (raw.get_type() == Variant::DICTIONARY) {
        Dictionary d = raw.operator Dictionary();
        return Vector3((double)d.get("x", default_val.x), (double)d.get("y", default_val.y),
                (double)d.get("z", default_val.z));
    }
    return default_val;
}

void GravityExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *target = runtime_node->get_parent();
    if (!target) return;

    Dictionary props = get_properties();
    String mode = props.get("mode", "Directional").operator String();

    if (mode == "Restore") {
        if (target->has_meta("_gravity_state")) { target->remove_meta("_gravity_state"); }
        return;
    }

    double strength = (double)props.get("strength", 9.8);
    Vector3 vector = parse_vector3_value(props.get("vector", Vector3(0, -1, 0)));
    double falloff = (double)props.get("falloff", 100.0);
    double fall_multiplier = (double)props.get("fall_multiplier", 1.0);

    Dictionary gravity_state;
    gravity_state["mode"] = mode;
    gravity_state["strength"] = strength;
    gravity_state["vector"] = vector;
    gravity_state["falloff"] = falloff;
    gravity_state["fall_multiplier"] = fall_multiplier;
    gravity_state["active"] = true;

    if (mode == "Surface") {
        // Crawl on any surface (see Motion3D surface_crawl_gravity). vector = the fall direction while airborne; the
        // live direction is kept by Motion3D, so the brick firing every tick keeps it.
        gravity_state["fall_vector"] = vector;
        gravity_state["probe"] = (double)props.get("probe", 0.4);
        gravity_state["turn_rate"] = (double)props.get("turn_rate", 10.0);
        gravity_state["wall_angle"] = (double)props.get("wall_angle", 35.0);
        gravity_state["jump_off_speed"] = (double)props.get("jump_off_speed", 4.0);
        gravity_state["collision_mask"] = (int64_t)props.get("collision_mask", 1);
        Dictionary prev = target->get_meta("_gravity_state", Dictionary());
        if (String(prev.get("mode", "")) == "Surface") gravity_state["vector"] = prev.get("vector", vector);
    }
    if (mode == "Point") {
        String target_obj_path = props.get("target_object", "").operator String();
        if (!target_obj_path.is_empty()) {
            Node *found_node = NodeLookup::find_scene_first(target_obj_path, target);
            if (found_node) {
                gravity_state["target_node"] = found_node;
            } else {
                gravity_state["target_path"] = target_obj_path;
            }
        }
    }

    target->set_meta("_gravity_state", gravity_state);
}

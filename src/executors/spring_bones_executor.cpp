/**
 * SpringBonesExecutor
 *
 * Runtime controls for Godot's SpringBoneSimulator3D: Set Params (stiffness, drag, gravity, radius - only the ones
 * toggled on are written, so the inspector stays the source of truth for the rest), Impulse (an external force for
 * a moment: a hit, a landing), Wind (a gusting external force while held), Enable / Disable, Reset, and a teleport
 * guard. The simulation is Godot's; the brick only writes through the simulator's public API.
 */

#include "spring_bones_executor.h"
#include "../core/brick_schema.h"

#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/scene_tree_timer.hpp>
#include <godot_cpp/classes/skeleton3d.hpp>
#include <godot_cpp/classes/spring_bone_simulator3d.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(SpringBonesExecutor) {
    s.id("spring_bones")
            .name("Spring Bones")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Visuals")
            .menu_slot(212)
            .icon("SpringBoneSimulator3D");
    s.menu_tooltip("Adds follow-through to a chain of bones using Godot's SpringBoneSimulator3D.");
    s.dimension("3D").hidden_on_node2d();
    s.prop_option("operation", "Set Params", { "Set Params", "Impulse", "Wind", "Enable", "Disable", "Reset" })
            .label("Operation")
            .tooltip(
                    "Drives Godot's SpringBoneSimulator3D (antennae, tails, hair, ropes) under this node's skeleton. Set Params: stiffness/drag/gravity/radius (only the toggled ones). Impulse: a shove for a moment (a hit, a landing). Wind: a gusting push while this brick keeps firing. Enable/Disable: turn the simulation on/off. Reset: snap the chains to rest.");
    s.prop_int("setting", -1)
            .label("Chain")
            .tooltip("Which chain (the simulator's setting index). -1 = every chain.")
            .min(-1)
            .max(255)
            .visible_if("operation", gdl_array({ "Set Params" }));
    s.prop_bool("apply_stiffness", true)
            .label("Stiffness")
            .tooltip(
                    "Update how strongly the bone chain returns to its rest pose. Turn off to keep its current stiffness.")
            .visible_if("operation", "Set Params")
            .pack_group("sb_stiff");
    s.prop_float("stiffness", 1.0)
            .label("Value")
            .tooltip("How hard the chain returns to its rest pose.")
            .min(0.0)
            .max(10.0)
            .step(0.05)
            .visible_if("apply_stiffness", true)
            .visible_if("operation", "Set Params")
            .pack_group("sb_stiff");
    s.prop_bool("apply_drag", true)
            .label("Drag")
            .tooltip("Update how quickly the bone chain stops oscillating. Turn off to keep its current drag.")
            .visible_if("operation", "Set Params")
            .pack_group("sb_drag");
    s.prop_float("drag", 0.4)
            .label("Value")
            .tooltip("How quickly the wobble dies out.")
            .min(0.0)
            .max(1.0)
            .step(0.01)
            .visible_if("apply_drag", true)
            .visible_if("operation", "Set Params")
            .pack_group("sb_drag");
    s.prop_bool("apply_gravity", false)
            .label("Gravity")
            .tooltip("Write Gravity and its direction.")
            .visible_if("operation", "Set Params")
            .pack_group("sb_grav");
    s.prop_float("gravity", 0.0)
            .label("Value")
            .tooltip("How much the chains droop.")
            .min(0.0)
            .max(10.0)
            .step(0.05)
            .visible_if("apply_gravity", true)
            .visible_if("operation", "Set Params")
            .pack_group("sb_grav");
    s.prop("gravity_direction", "vector3", Variant(Vector3(0.0, -1.0, 0.0)))
            .label("Direction")
            .tooltip("Which way the chains droop.")
            .visible_if("apply_gravity", true)
            .visible_if("gravity_from_body", false)
            .visible_if("operation", "Set Params")
            .hint("whole_vector_binding", true);
    s.prop_bool("gravity_from_body", false)
            .label("From Body")
            .tooltip(
                    "Droop toward this body's own gravity (a Character's floor, a Gravity brick) - parts hang right on walls and ceilings.")
            .visible_if("operation", "Set Params");
    s.prop_bool("apply_radius", false)
            .label("Radius")
            .tooltip("Write the collision Radius.")
            .visible_if("operation", "Set Params")
            .pack_group("sb_rad");
    s.prop_float("radius", 0.02)
            .label("Value")
            .tooltip("Collision thickness of the chain (m).")
            .min(0.0)
            .max(2.0)
            .step(0.005)
            .visible_if("apply_radius", true)
            .visible_if("operation", "Set Params")
            .pack_group("sb_rad");
    s.prop("impulse", "vector3", Variant(Vector3(0.0, 0.0, -1.0)))
            .label("Impulse")
            .tooltip("Push on the chains.")
            .visible_if("operation", "Impulse")
            .hint("whole_vector_binding", true);
    s.prop_option("impulse_space", "Local", { "Local", "World" })
            .label("Space")
            .tooltip("Local = relative to this body.")
            .visible_if("operation", "Impulse")
            .pack_group("sb_imp");
    s.prop_float("impulse_time", 0.1)
            .label("Time")
            .tooltip("Seconds the push lasts.")
            .min(0.0)
            .max(5.0)
            .step(0.01)
            .visible_if("operation", "Impulse")
            .pack_group("sb_imp");
    s.prop("wind", "vector3", Variant(Vector3(1.0, 0.0, 0.0)))
            .label("Wind")
            .tooltip("World push while this brick keeps firing (e.g. from an Always listener in a windy state).")
            .visible_if("operation", "Wind")
            .hint("whole_vector_binding", true);
    s.prop_float("gust", 0.3)
            .label("Gust")
            .tooltip("How much the wind varies.")
            .min(0.0)
            .max(1.0)
            .step(0.05)
            .visible_if("operation", "Wind")
            .pack_group("sb_wind");
    s.prop_float("gust_rate", 0.5)
            .label("Gust Rate")
            .tooltip("Gusts per second.")
            .min(0.0)
            .max(10.0)
            .step(0.05)
            .visible_if("operation", "Wind")
            .pack_group("sb_wind");
    s.prop_float("teleport_distance", 2.0)
            .label("Teleport")
            .tooltip(
                    "If the body jumps farther than this in one tick, the chains reset instead of whipping across (0 = off).")
            .min(0.0)
            .max(1000.0)
            .step(0.1);
    s.prop_string("simulator_path", "")
            .label("Simulator")
            .tooltip("Path from this node to the SpringBoneSimulator3D. Empty = the first one below.");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log each operation (controlled by ladybug button)")
            .hidden();
}

namespace {

const char *BASE_FORCE_META = "_gdlink_spring_base_force";
const char *WIND_UNTIL_META = "_gdlink_spring_wind_until";
const char *WIND_SERIAL_META = "_gdlink_spring_wind_serial";

SpringBoneSimulator3D *find_simulator(Node *n) {
    if (!n) return nullptr;
    if (SpringBoneSimulator3D *s = Object::cast_to<SpringBoneSimulator3D>(n)) return s;
    for (int i = 0; i < n->get_child_count(false); i++) {
        if (SpringBoneSimulator3D *s = find_simulator(n->get_child(i, false))) return s;
    }
    return nullptr;
}

// The force the inspector set, remembered the first time a brick changes it, so impulses and wind return to it.
Vector3 base_force(SpringBoneSimulator3D *sim) {
    if (!sim->has_meta(BASE_FORCE_META)) sim->set_meta(BASE_FORCE_META, sim->get_external_force());
    return sim->get_meta(BASE_FORCE_META);
}

// Wind ends once the brick has stopped firing for WIND_UNTIL_META's moment (wall clock). A scene timer can come due
// early by up to one frame (its first delta counts time from before it was made), so a check that is early waits
// again for the rest instead of leaving the wind blowing. Only the latest fire's check waits again (serial).
void wind_restore_check(SpringBoneSimulator3D *sim, Vector3 base, int64_t serial) {
    if (!sim || !sim->has_meta(WIND_UNTIL_META)) return;
    if ((int64_t)sim->get_meta(WIND_SERIAL_META, int64_t(0)) != serial) return;  // a newer fire owns the restore
    const double left = (double)sim->get_meta(WIND_UNTIL_META) - Time::get_singleton()->get_ticks_msec() / 1000.0;
    if (left <= 0.0) {
        sim->set_external_force(base);
        return;
    }
    SceneTree *tree = sim->get_tree();
    if (!tree) return;
    Ref<SceneTreeTimer> timer = tree->create_timer(left + 0.01, false);
    timer->connect("timeout", callable_mp_static(&wind_restore_check).bind(sim, base, serial));
}

} // namespace

void SpringBonesExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &SpringBonesExecutor::execute);
}

SpringBonesExecutor::SpringBonesExecutor() { set_brick_type(TYPE_EXECUTOR); }

void SpringBonesExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;
    Node3D *host = Object::cast_to<Node3D>(runtime_node->get_parent());
    if (!host) return;
    Dictionary props = get_properties();
    bool verbose = props.get("verbose", false).operator bool();

    String path = props.get("simulator_path", "").operator String();
    SpringBoneSimulator3D *sim = path.is_empty()
            ? find_simulator(host)
            : Object::cast_to<SpringBoneSimulator3D>(host->get_node_or_null(NodePath(path)));
    if (!sim) {
        String why = "no SpringBoneSimulator3D under the host";
        if (warned != why && OS::get_singleton()->is_debug_build()) {
            warned = why;
            UtilityFunctions::push_warning(
                    vformat("[Spring Bones] '%s': %s; the brick does nothing", String(get_name()), why));
        }
        return;
    }
    warned = String();

    // Teleport guard: a jump across the map would whip the chains through the world.
    double teleport = props.get("teleport_distance", 2.0);
    Vector3 pos = host->get_global_position();
    if (has_last_pos && teleport > 0.0 && pos.distance_to(last_pos) > teleport) {
        sim->reset();
        if (verbose) UtilityFunctions::print(vformat("[Spring Bones] %s | teleport reset", String(get_name())));
    }
    last_pos = pos;
    has_last_pos = true;

    String op = props.get("operation", "Set Params").operator String();
    int setting = (int)(int64_t)props.get("setting", -1);
    int count = sim->get_setting_count();
    int first = setting < 0 ? 0 : MIN(setting, count - 1);
    int last = setting < 0 ? count - 1 : first;
    String chains = setting < 0 ? String("all") : String::num_int64(setting);

    if (op == "Set Params") {
        bool from_body = props.get("gravity_from_body", false).operator bool();
        Vector3 gdir = props.get("gravity_direction", Vector3(0, -1, 0));
        if (from_body) {
            CharacterBody3D *cb = Object::cast_to<CharacterBody3D>(host);
            Dictionary gs = host->get_meta("_gravity_state", Dictionary());
            if (cb)
                gdir = -cb->get_up_direction();
            else if (!gs.is_empty() && (bool)gs.get("active", false))
                gdir = gs.get("vector", Vector3(0, -1, 0));
        }
        String log;
        for (int i = first; i <= last && count > 0; i++) {
            if (props.get("apply_stiffness", true).operator bool()) sim->set_stiffness(i, props.get("stiffness", 1.0));
            if (props.get("apply_drag", true).operator bool()) sim->set_drag(i, props.get("drag", 0.4));
            if (props.get("apply_gravity", false).operator bool() || from_body) {
                sim->set_gravity(i, props.get("gravity", 0.0));
                if (gdir.length_squared() > 1e-8) sim->set_gravity_direction(i, gdir.normalized());
            }
            if (props.get("apply_radius", false).operator bool()) sim->set_radius(i, props.get("radius", 0.02));
        }
        if (verbose) {
            UtilityFunctions::print(vformat("[Spring Bones] %s | Set stiffness=%.2f drag=%.2f chains=%s",
                    String(get_name()), (double)props.get("stiffness", 1.0), (double)props.get("drag", 0.4), chains));
        }
    } else if (op == "Impulse") {
        Vector3 impulse = props.get("impulse", Vector3());
        if (props.get("impulse_space", "Local").operator String() == "Local")
            impulse = host->get_global_basis().xform(impulse);
        Vector3 base = base_force(sim);
        sim->set_external_force(base + impulse);
        double t = MAX((double)props.get("impulse_time", 0.1), 0.0);
        SceneTree *tree = host->get_tree();
        if (tree) {
            Ref<SceneTreeTimer> timer = tree->create_timer(t, false);
            timer->connect("timeout", Callable(sim, "set_external_force").bind(base));
        }
        if (verbose)
            UtilityFunctions::print(vformat("[Spring Bones] %s | Impulse (%.2f,%.2f,%.2f) for %.2f s",
                    String(get_name()), impulse.x, impulse.y, impulse.z, t));
    } else if (op == "Wind") {
        // A steady force with a smooth gust while the brick keeps firing; ~0.15 s after the last fire it returns
        // to the inspector's force.
        Vector3 wind = props.get("wind", Vector3(1, 0, 0));
        double gust = CLAMP((double)props.get("gust", 0.3), 0.0, 1.0);
        double rate = MAX((double)props.get("gust_rate", 0.5), 0.0);
        double now = Time::get_singleton()->get_ticks_msec() / 1000.0;
        double g = 1.0 +
                gust * (0.5 * Math::sin(now * rate * Math::TAU) + 0.5 * Math::sin(now * rate * 2.7 * Math::TAU + 1.3));
        Vector3 base = base_force(sim);
        sim->set_external_force(base + wind * g);
        sim->set_meta(WIND_UNTIL_META, now + 0.15);
        const int64_t serial = (int64_t)sim->get_meta(WIND_SERIAL_META, int64_t(0)) + 1;
        sim->set_meta(WIND_SERIAL_META, serial);
        SceneTree *tree = host->get_tree();
        if (tree) {
            Ref<SceneTreeTimer> timer = tree->create_timer(0.16, false);
            timer->connect("timeout", callable_mp_static(&wind_restore_check).bind(sim, base, serial));
        }
        if (verbose)
            UtilityFunctions::print(vformat("[Spring Bones] %s | Wind (%.2f,%.2f,%.2f) gust=%.2f", String(get_name()),
                    wind.x, wind.y, wind.z, gust));
    } else if (op == "Enable" || op == "Disable") {
        sim->set_active(op == "Enable");
        if (verbose) UtilityFunctions::print(vformat("[Spring Bones] %s | %s", String(get_name()), op));
    } else if (op == "Reset") {
        sim->reset();
        if (verbose) UtilityFunctions::print(vformat("[Spring Bones] %s | Reset", String(get_name())));
    }
}

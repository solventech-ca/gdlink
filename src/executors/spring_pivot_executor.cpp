/**
 * SpringPivotExecutor
 *
 * A body hinged at its own origin (a leaf at its stem, a petal, a twig, a plank) that reacts to the bodies of a group:
 * - standing on it bends it down, more toward the tip (and twists it toward the side they stand on);
 * - landing on it kicks it down by the landing speed, then a damped spring settles it with a few wobbles;
 * - crawling underneath lifts it just enough to clear them, so it yields instead of trapping them.
 * The host's whole transform turns about the pivot, so its mesh and collision move together (an AnimatableBody3D
 * carries what stands on it). Run it every tick (Always -> Spring Pivot, Simulate). Push kicks it from a message;
 * Reset snaps it back to rest.
 */

#include "spring_pivot_executor.h"
#include "../core/brick_schema.h"

#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(SpringPivotExecutor) {
    s.id("spring_pivot")
            .name("Spring Pivot")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Movement")
            .menu_slot(107)
            .icon("AnimatableBody3D");
    s.menu_tooltip("Makes a hinged prop bend under a load and spring back as the load changes.");
    s.dimension("3D").hidden_on_node2d();
    s.prop_option("operation", "Simulate", { "Simulate", "Push", "Reset" })
            .label("Operation")
            .tooltip(
                    "A leaf, petal, twig or plank hinged at this node's origin (its stem). Simulate (every tick, e.g. from Always): bodies of the group standing on it bend it, landing on it kicks it down and it wobbles back, a body crawling underneath lifts it out of the way. The whole node turns, so its mesh and collision move together - use an AnimatableBody3D so what stands on it rides along. Push: kick it down once (a message, a hit). Reset: snap back to rest.");
    s.prop_string("group_name", "player")
            .label("Group")
            .tooltip("Bodies in this group bend, kick and lift it.")
            .visible_if("operation", "Simulate");
    s.prop_option("length_axis", "-Z", { "-Z", "+Z", "+X", "-X" })
            .label("Length")
            .tooltip("Which way the leaf grows from its stem, in this node's own axes (-Z = forward). Up is +Y.")
            .visible_if("operation", "Simulate");
    s.prop_float("length", 1.0)
            .label("Length")
            .tooltip("From the stem to the tip (m).")
            .min(0.01)
            .max(100.0)
            .step(0.05)
            .visible_if("operation", "Simulate")
            .pack_group("sp_size");
    s.prop_float("width", 0.6)
            .label("Width")
            .tooltip("Side to side (m).")
            .min(0.01)
            .max(100.0)
            .step(0.05)
            .visible_if("operation", "Simulate")
            .pack_group("sp_size");
    s.prop_float("surface_height", 0.0)
            .label("Surface")
            .tooltip("Height of the top surface above the stem (m).")
            .min(-10.0)
            .max(10.0)
            .step(0.01)
            .visible_if("operation", "Simulate");
    s.prop_float("weight_bend", 12.0)
            .label("Weight Bend")
            .tooltip("Degrees one body bends it, standing at the tip (less toward the stem).")
            .min(0.0)
            .max(90.0)
            .step(0.5)
            .visible_if("operation", "Simulate")
            .pack_group("sp_weight");
    s.prop_float("weight_twist", 6.0)
            .label("Twist")
            .tooltip("Degrees one body twists it, standing at a side edge.")
            .min(0.0)
            .max(90.0)
            .step(0.5)
            .visible_if("operation", "Simulate")
            .pack_group("sp_weight");
    s.prop_float("landing_kick", 60.0)
            .label("Landing Kick")
            .tooltip("How hard a landing kicks it down: degrees per second for each m/s of landing speed, at the tip.")
            .min(0.0)
            .max(500.0)
            .step(1.0)
            .visible_if("operation", "Simulate");
    s.prop_float("stiffness", 60.0)
            .label("Stiffness")
            .tooltip("How hard it springs back (higher = stiffer, faster wobble).")
            .min(0.0)
            .max(2000.0)
            .step(1.0)
            .visible_if("operation", "Simulate")
            .pack_group("sp_spring");
    s.prop_float("damping", 6.0)
            .label("Damping")
            .tooltip("How quickly the wobble dies out.")
            .min(0.0)
            .max(200.0)
            .step(0.5)
            .visible_if("operation", "Simulate")
            .pack_group("sp_spring");
    s.prop_float("max_bend", 35.0)
            .label("Max Bend")
            .tooltip("Most it bends down (degrees).")
            .min(0.0)
            .max(90.0)
            .step(1.0)
            .visible_if("operation", "Simulate")
            .pack_group("sp_limits");
    s.prop_float("max_lift", 70.0)
            .label("Max Lift")
            .tooltip("Most it lifts up for a body underneath (degrees).")
            .min(0.0)
            .max(90.0)
            .step(1.0)
            .visible_if("operation", "Simulate")
            .pack_group("sp_limits");
    s.prop_float("body_height", 0.3)
            .label("Body Height")
            .tooltip("How tall the bodies are, measured up from their origin (their feet), for lifting over them.")
            .min(0.0)
            .max(100.0)
            .step(0.01)
            .visible_if("operation", "Simulate")
            .pack_group("sp_body");
    s.prop_float("body_radius", 0.15)
            .label("Radius")
            .tooltip("How far past the edges a body still counts.")
            .min(0.0)
            .max(100.0)
            .step(0.01)
            .visible_if("operation", "Simulate")
            .pack_group("sp_body");
    s.prop_float("clearance", 0.03)
            .label("Clearance")
            .tooltip("Gap kept between a body underneath and the leaf (m); add the leaf's thickness.")
            .min(0.0)
            .max(10.0)
            .step(0.01)
            .visible_if("operation", "Simulate");
    s.prop_float("push_strength", 60.0)
            .label("Push")
            .tooltip("Degrees per second added (+ = tip down).")
            .min(-1000.0)
            .max(1000.0)
            .step(1.0)
            .visible_if("operation", "Push");
    s.prop_string("expose_prefix", "pivot")
            .label("Prefix")
            .tooltip(
                    "Local variables written each tick: <prefix>_bend, <prefix>_twist (degrees), <prefix>_loaded (bodies on it), <prefix>_lifted (a body underneath holds it up). Empty = none.")
            .visible_if("operation", "Simulate");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log landings and pushes (controlled by ladybug button)")
            .hidden();
}

namespace {

Vector3 length_axis(const String &p_axis) {
    if (p_axis == "+Z") return Vector3(0, 0, 1);
    if (p_axis == "+X") return Vector3(1, 0, 0);
    if (p_axis == "-X") return Vector3(-1, 0, 0);
    return Vector3(0, 0, -1);   // "-Z": the node's forward
}

double num(const Dictionary &p_props, const char *p_key, double p_default) {
    return (double)p_props.get(p_key, p_default);
}

// The spring's state lives on the host (not the brick), so it survives the runtime rebuilding its bricks.
const char *STATE_META = "_gdlink_spring_pivot";

} // namespace

void SpringPivotExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &SpringPivotExecutor::execute);
}

SpringPivotExecutor::SpringPivotExecutor() { set_brick_type(TYPE_EXECUTOR); }

void SpringPivotExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;
    Node3D *host = Object::cast_to<Node3D>(runtime_node->get_parent());
    if (!host || !host->is_inside_tree()) return;
    Dictionary props = get_properties();
    bool verbose = props.get("verbose", false).operator bool();
    String op = props.get("operation", "Simulate").operator String();

    Dictionary st = host->get_meta(STATE_META, Dictionary());
    if (!st.has("rest")) st["rest"] = host->get_transform();   // the unbent pose: where the brick first ran
    Transform3D rest = st["rest"];
    double bend = st.get("bend", 0.0), bend_v = st.get("bend_v", 0.0);       // about the hinge: + = tip down
    double twist = st.get("twist", 0.0), twist_v = st.get("twist_v", 0.0);   // about the length axis: + = right down
    uint64_t last_frame = (uint64_t)(int64_t)st.get("frame", (int64_t)0);
    Dictionary on_top = st.get("on_top", Dictionary());  // bodies standing on it last tick (landings are new)
    Dictionary fall_speed = st.get("fall_speed", Dictionary());  // their falling speed last tick (touchdown zeroes it)
    auto save = [&]() {
        st["bend"] = bend;
        st["bend_v"] = bend_v;
        st["twist"] = twist;
        st["twist_v"] = twist_v;
        st["frame"] = (int64_t)last_frame;
        st["on_top"] = on_top;
        st["fall_speed"] = fall_speed;
        host->set_meta(STATE_META, st);
    };
    Vector3 L = length_axis(props.get("length_axis", "-Z").operator String());
    Vector3 U(0, 1, 0);
    Vector3 hinge = U.cross(L);  // + turns the tip down
    Vector3 R = L.cross(U);  // the right side; + twist turns it down

    if (op == "Reset") {
        bend = bend_v = twist = twist_v = 0.0;
        host->set_transform(rest);
        save();
        if (verbose) UtilityFunctions::print(vformat("[Spring Pivot] %s | Reset", String(get_name())));
        return;
    }
    if (op == "Push") {
        double kick = Math::deg_to_rad(num(props, "push_strength", 60.0));
        bend_v += kick;
        save();
        if (verbose)
            UtilityFunctions::print(
                    vformat("[Spring Pivot] %s | Push %.0f deg/s", String(get_name()), Math::rad_to_deg(kick)));
        return;
    }

    // Simulate: once per physics frame, however many gates fire it.
    uint64_t frame = Engine::get_singleton()->get_physics_frames();
    if (frame == last_frame) {
        save();
        return;
    }
    double delta = last_frame == 0 ? host->get_physics_process_delta_time()
                                   : MIN((double)(frame - last_frame), 4.0) * host->get_physics_process_delta_time();
    last_frame = frame;
    if (delta <= 0.0) return;

    double length = MAX(num(props, "length", 1.0), 0.01);
    double half_width = MAX(num(props, "width", 0.6), 0.01) * 0.5;
    double surface = num(props, "surface_height", 0.0);
    double radius = MAX(num(props, "body_radius", 0.15), 0.0);
    double body_height = MAX(num(props, "body_height", 0.3), 0.0);
    double clearance = MAX(num(props, "clearance", 0.03), 0.0);
    double weight_bend = Math::deg_to_rad(num(props, "weight_bend", 12.0));
    double weight_twist = Math::deg_to_rad(num(props, "weight_twist", 6.0));
    double landing_kick = Math::deg_to_rad(num(props, "landing_kick", 60.0));
    double stiffness = MAX(num(props, "stiffness", 60.0), 0.0);
    double damping = MAX(num(props, "damping", 6.0), 0.0);
    double max_bend = Math::deg_to_rad(MAX(num(props, "max_bend", 35.0), 0.0));
    double max_lift = Math::deg_to_rad(MAX(num(props, "max_lift", 70.0), 0.0));

    // Bodies are measured against the leaf exactly as it is posed (the transform its mesh and collision use, scale
    // included): footprint in the leaf's own units, heights in metres along the rest pose's up.
    Node3D *parent = Object::cast_to<Node3D>(host->get_parent());
    Transform3D rest_global = parent ? parent->get_global_transform() * rest : rest;
    Vector3 up_world = rest_global.basis.xform(U).normalized();
    auto posed = [&](double p_bend, double p_twist) {
        return rest_global * Transform3D(Basis(hinge, p_bend) * Basis(L, p_twist), Vector3());
    };
    // How far the leaf's top surface is above p_point along up_world (negative: the point is above it), for the
    // leaf posed at p_bend/p_twist. False when the surface is edge-on to up (nothing to stand on).
    auto surface_above = [&](const Transform3D &p_pose, const Vector3 &p_point, double &r_dist) {
        Vector3 o = p_pose.xform(U * surface);
        Vector3 n = p_pose.basis.xform(L).cross(p_pose.basis.xform(R));
        double nu = n.dot(up_world);
        if (Math::abs(nu) < 1e-6 * n.length()) return false;
        r_dist = n.dot(o - p_point) / nu;
        return true;
    };
    // Each axis's scale, to turn the body's radius (metres) into the leaf's own units.
    Transform3D pose_now = posed(bend, twist);
    double scale_l = MAX(pose_now.basis.xform(L).length(), 1e-6);
    double scale_r = MAX(pose_now.basis.xform(R).length(), 1e-6);
    Transform3D to_now = pose_now.affine_inverse();
    Transform3D to_rest = rest_global.affine_inverse();

    double target_bend = 0.0, target_twist = 0.0;
    double lift_limit = max_bend;  // the most tip-down the bodies underneath allow
    int loaded = 0;
    bool lifted = false;
    Dictionary now_on_top, now_fall;  // only the bodies seen this tick: freed ones drop out
    String group = props.get("group_name", "player").operator String();
    TypedArray<Node> bodies = host->get_tree()->get_nodes_in_group(group);
    for (int i = 0; i < bodies.size(); i++) {
        Node3D *b = Object::cast_to<Node3D>(bodies[i].operator Object *());
        if (!b || b == host || !b->is_inside_tree()) continue;
        Vector3 pos = b->get_global_position();
        int64_t id = (int64_t)b->get_instance_id();
        Vector3 vel;
        if (CharacterBody3D *cb = Object::cast_to<CharacterBody3D>(b))
            vel = cb->get_velocity();
        else if (RigidBody3D *rb = Object::cast_to<RigidBody3D>(b))
            vel = rb->get_linear_velocity();
        double falling = MAX(-vel.dot(up_world), 0.0);
        double was_falling = (double)fall_speed.get(id, 0.0);
        now_fall[id] = falling;
        // Where it is over the leaf as posed now (it rides the leaf, so it moves with the bend).
        Vector3 q = to_now.xform(pos);
        double along = q.dot(L), across = q.dot(R);
        double above = 0.0;  // the surface's height above the body (its feet), metres
        if (along < 0.0 || along > length + radius / scale_l || Math::abs(across) > half_width + radius / scale_r ||
                !surface_above(pose_now, pos, above)) {
            continue;
        }
        double lever = CLAMP(along / length, 0.0, 1.0);
        double side = CLAMP(across / half_width, -1.0, 1.0);
        double dh = -above;  // the body's height above the surface
        if (dh >= -0.05 && dh < MAX(body_height * 0.5, 0.1)) {
            // Standing on it: its weight bends it; a new arrival coming down fast kicks it.
            loaded++;
            now_on_top[id] = true;
            target_bend += weight_bend * lever;
            target_twist += weight_twist * side * lever;
            double impact = MAX(falling, was_falling);
            if (!on_top.has(id) && impact > 0.5) {
                bend_v += landing_kick * impact * lever;
                twist_v += landing_kick * impact * side * lever * 0.5;
                if (verbose) {
                    UtilityFunctions::print(vformat("[Spring Pivot] %s | landed %s at %.2f m (%.1f m/s)",
                            String(get_name()), String(b->get_name()), along, impact));
                }
            }
        } else if (dh < -0.05 && to_rest.xform(pos).dot(L) > 0.05) {
            // Underneath: the surface must stay above the body's top (plus clearance), so it lifts - only as much as
            // needed. Further tip-down lowers the surface over the body, so the most tip-down bend that still clears
            // it is found by bisection on the leaf's real pose (twist and scale included).
            Vector3 top = pos + up_world * (body_height + clearance);
            double clear = 0.0;
            if (surface_above(posed(max_bend, twist), top, clear) && clear >= 0.0) continue;  // clear even fully down
            double lo = -max_lift, hi = max_bend;
            if (!surface_above(posed(lo, twist), top, clear) || clear < 0.0) {
                lift_limit = -max_lift;  // not even fully lifted clears it: lift all the way
                continue;
            }
            for (int it = 0; it < 24; it++) {
                double mid = (lo + hi) * 0.5;
                if (surface_above(posed(mid, twist), top, clear) && clear >= 0.0)
                    lo = mid;
                else
                    hi = mid;
            }
            if (lo < lift_limit) lift_limit = lo;
        }
    }
    on_top = now_on_top;
    fall_speed = now_fall;

    double k = stiffness;
    double c = damping;
    bend_v += (-(bend - CLAMP(target_bend, -max_lift, max_bend)) * k - bend_v * c) * delta;
    twist_v += (-(twist - CLAMP(target_twist, -max_bend, max_bend)) * k - twist_v * c) * delta;
    bend += bend_v * delta;
    twist += twist_v * delta;
    if (bend > max_bend) {
        bend = max_bend;
        bend_v = MIN(bend_v, 0.0);
    }
    twist = CLAMP(twist, -max_bend, max_bend);
    lift_limit = MAX(lift_limit, -max_lift);
    if (bend > lift_limit) {
        // A body underneath holds it up (it yields at once, then springs back when the body has gone).
        bend = lift_limit;
        bend_v = MIN(bend_v, 0.0);
        lifted = true;
    }
    if (bend < -max_lift) {
        bend = -max_lift;
        bend_v = MAX(bend_v, 0.0);
    }

    host->set_transform(rest * Transform3D(Basis(hinge, bend) * Basis(L, twist), Vector3()));
    save();

    String prefix = props.get("expose_prefix", "pivot").operator String();
    if (!prefix.is_empty()) {
        Dictionary locals = host->get_meta("local_variables", Dictionary());
        locals[prefix + "_bend"] = Math::rad_to_deg(bend);
        locals[prefix + "_twist"] = Math::rad_to_deg(twist);
        locals[prefix + "_loaded"] = (int64_t)loaded;
        locals[prefix + "_lifted"] = lifted;
        host->set_meta("local_variables", locals);
    }
}

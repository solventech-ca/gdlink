/**
 * DynaBonesExecutor + DynaBonesRig
 *
 * DynaBone(s): secondary motion on a single bone or a bone chain (eyes on stalks, antennae, tails, ropes, whips) that
 * reacts to how the body moves and collides with the physics world. The brick names the chain (root bone .. end
 * bone) and tunes it; one internal DynaBonesRig per skeleton (INTERNAL_MODE_BACK, after animation / IK / Procedural
 * Motion) simulates every chain: Verlet particles at the joints and the tip, stiffness back toward the animated pose,
 * exact segment lengths, an optional angle limit, and swept sphere collisions against the world.
 */

#include "dynabones_executor.h"
#include "../core/brick_schema.h"

#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/collision_object3d.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/physics_server3d.hpp>
#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters3d.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/quaternion.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include "executor_helpers.h"

using namespace godot;

GDLINK_BRICK_SCHEMA(DynaBonesExecutor) {
    s.id("dynabones")
            .name("DynaBones")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Visuals")
            .menu_slot(213)
            .icon("Skeleton3D");
    s.menu_tooltip("Adds secondary motion to a bone or bone chain, with collision against the game world.");
    s.dimension("3D").hidden_on_node2d();
    s.prop_option("operation", "Set Params", { "Set Params", "Impulse", "Wind", "Enable", "Disable", "Reset" })
            .label("Operation")
            .tooltip(
                    "DynaBone(s): wiggle / spring / dynamic bones - one bone or a chain (eye stalk, antenna, tail, rope, whip) that follows how the body moves and collides with the world. Set Params: set up and tune the chain (keeps simulating after). Impulse: a kick (a hit, a landing). Wind: a gusting push while this brick keeps firing. Enable/Disable: turn it on/off (off = the animated pose). Reset: snap to the animated pose.");
    s.prop_string("root_bone", "")
            .label("Root Bone")
            .tooltip("First simulated bone (its parent stays animated).")
            .pack_group("db_bones");
    s.prop_string("end_bone", "")
            .label("End Bone")
            .tooltip("Last bone of the chain. Empty = just the Root Bone.")
            .pack_group("db_bones");
    s.prop_float("tip_length", 0.0)
            .label("Tip Length")
            .tooltip("Length of the last segment along the end bone (skeleton units). 0 = from the rig.")
            .min(0.0)
            .max(100.0)
            .step(0.01);
    s.prop_float("stiffness", 0.3)
            .label("Stiffness")
            .tooltip(
                    "Pull back to the animated pose (per 1/60 s): 0 = rope, 0.001-0.02 = a tail that hangs with Gravity, 0.1-0.3 = springy (eye stalk, antenna), 1 = rigid.")
            .min(0.0)
            .max(1.0)
            .step(0.001)
            .visible_if("operation", "Set Params")
            .pack_group("db_spring");
    s.prop_bool("length_scaled", true)
            .label("Length Scaled")
            .tooltip(
                    "On chains longer than 1 m, Stiffness is divided by the chain length squared, so the same number feels alike on a short tail and a long whip or rope. Chains up to 1 m are unchanged.")
            .visible_if("operation", "Set Params");
    s.prop_float("drag", 0.1)
            .label("Drag")
            .tooltip("How quickly the motion dies out.")
            .min(0.0)
            .max(1.0)
            .step(0.01)
            .visible_if("operation", "Set Params")
            .pack_group("db_spring");
    s.prop_option("gravity_mode", "Custom", { "Custom", "Game" })
            .label("Gravity Mode")
            .tooltip(
                    "Custom: the Gravity value below (and From Body). Game: fall the way the game does - this creature's Gravity brick (Directional or Point), else the physics world's gravity - so changing gravity in game moves the chain too.")
            .visible_if("operation", "Set Params");
    s.prop_float("gravity", 0.0)
            .label("Gravity")
            .tooltip("m/s^2: 0 = weightless wiggle, 9.8 = hangs like a rope.")
            .min(0.0)
            .max(100.0)
            .step(0.1)
            .visible_if("gravity_mode", "Custom")
            .visible_if("operation", "Set Params")
            .pack_group("db_grav");
    s.prop_float("gravity_scale", 1.0)
            .label("Gravity Scale")
            .tooltip("Game mode: how much of the game's gravity the chain feels (1 = all of it, 0.5 = floaty).")
            .min(0.0)
            .max(10.0)
            .step(0.05)
            .visible_if("gravity_mode", "Game")
            .visible_if("operation", "Set Params");
    s.prop_bool("gravity_from_body", true)
            .label("From Body")
            .tooltip(
                    "Hang toward this body's own gravity (a Character's floor) - parts hang right on walls and ceilings. Off = world down.")
            .visible_if("gravity_mode", "Custom")
            .visible_if("operation", "Set Params")
            .pack_group("db_grav");
    s.prop_float("angle_limit", 0.0)
            .label("Angle Limit")
            .tooltip("Degrees a segment may bend away from its animated direction. 0 = no limit.")
            .min(0.0)
            .max(180.0)
            .step(1.0)
            .visible_if("operation", "Set Params");
    s.prop_bool("collide", true)
            .label("Collide")
            .tooltip("Collide with the world (floors, walls, posts). This body itself is ignored.")
            .visible_if("operation", "Set Params")
            .pack_group("db_col");
    s.prop_float("radius", 0.02)
            .label("Radius")
            .tooltip("Thickness of the chain for collisions (m).")
            .min(0.001)
            .max(10.0)
            .step(0.005)
            .visible_if("collide", true)
            .visible_if("operation", "Set Params")
            .pack_group("db_col");
    s.prop_int("collision_mask", 1)
            .label("Mask")
            .tooltip("Physics layers the chain collides with.")
            .min(0)
            .max(int64_t(4294967295))
            .visible_if("collide", true)
            .visible_if("operation", "Set Params")
            .pack_group("db_col2");
    s.prop_float("bounce", 0.0)
            .label("Bounce")
            .tooltip("How much it bounces off surfaces.")
            .min(0.0)
            .max(1.0)
            .step(0.05)
            .visible_if("collide", true)
            .visible_if("operation", "Set Params")
            .pack_group("db_col2");
    s.prop_float("friction", 0.1)
            .label("Friction")
            .tooltip("How much sliding along a surface is slowed (per 1/60 s, like Drag).")
            .min(0.0)
            .max(1.0)
            .step(0.05)
            .visible_if("collide", true)
            .visible_if("operation", "Set Params")
            .pack_group("db_col2");
    s.prop_float("influence", 1.0)
            .label("Influence")
            .tooltip("Blend of the simulated pose over the animated one.")
            .min(0.0)
            .max(1.0)
            .step(0.05)
            .visible_if("operation", "Set Params")
            .pack_group("db_misc");
    s.prop_int("substeps", 2)
            .label("Substeps")
            .tooltip(
                    "Simulation rate: 60 x Substeps steps per second. Raise to 4-8 for fast chains (a whip) against thin obstacles.")
            .min(1)
            .max(8)
            .visible_if("operation", "Set Params")
            .pack_group("db_misc");
    s.prop("impulse", "vector3", Variant(Vector3(0.0, 1.0, 0.0)))
            .label("Impulse")
            .tooltip("Kick in m/s (world), strongest at the tip.")
            .visible_if("operation", "Impulse")
            .hint("whole_vector_binding", true);
    s.prop("wind", "vector3", Variant(Vector3(1.0, 0.0, 0.0)))
            .label("Wind")
            .tooltip("World push (m/s^2) while this brick keeps firing.")
            .visible_if("operation", "Wind")
            .hint("whole_vector_binding", true);
    s.prop_float("wind_gust", 0.3)
            .label("Gust")
            .tooltip("How much the wind varies.")
            .min(0.0)
            .max(1.0)
            .step(0.05)
            .visible_if("operation", "Wind");
    s.prop_float("teleport_distance", 2.0)
            .label("Teleport")
            .tooltip(
                    "If the chain's root jumps farther than this in one frame, the chain resets instead of whipping across (0 = off).")
            .min(0.0)
            .max(1000.0)
            .step(0.1);
    s.prop_string("skeleton_path", "")
            .label("Skeleton")
            .tooltip("Path from this node to the Skeleton3D. Empty = the first one below.");
    s.prop_string("expose_prefix", "dyna")
            .label("Expose")
            .tooltip(
                    "Local variables <prefix>_tip_speed (m/s, e.g. a whip crack) and <prefix>_touching (parts touching the world). Empty = none.");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log each operation (controlled by ladybug button)")
            .hidden();
}

namespace {

double num(const Dictionary &d, const char *key, double fallback) {
    Variant v = d.get(key, fallback);
    return v.get_type() == Variant::FLOAT || v.get_type() == Variant::INT ? (double)v : fallback;
}

} // namespace

// DynaBonesRig

DynaBonesRig::Chain *DynaBonesRig::find_chain(const String &p_key) {
    for (Chain &c : chains) {
        if (c.key == p_key) return &c;
    }
    return nullptr;
}

void DynaBonesRig::reset_chain(Chain &c) {
    c.valid = false;
    c.pending_dv = Vector3();
    c.wind_until = -1.0;
    c.time_debt = 0.0;
}

// World positions the animated pose (after earlier modifiers this frame) gives the joints and the tip.
// Forward kinematics from the root's parent with each bone's local pose: inside a modification pass the skeleton's
// cached global poses can lag a pose that was just written (they did for every bone below the first one we turned).
void DynaBonesRig::animated_positions(Skeleton3D *sk, const Chain &c, std::vector<Vector3> &r_out) const {
    Transform3D g = sk->get_global_transform();
    int parent = sk->get_bone_parent(c.bones.front());
    Transform3D t = parent >= 0 ? sk->get_bone_global_pose(parent) : Transform3D();
    r_out.resize(c.bones.size() + 1);
    for (size_t k = 0; k < c.bones.size(); k++) {
        t = t * sk->get_bone_pose(c.bones[k]);
        r_out[k] = g.xform(t.origin);
    }
    r_out[c.bones.size()] = g.xform(t.xform(Vector3(0, c.tip_local, 0)));
}

Vector3 DynaBonesRig::game_gravity(const Chain &c) const {
    for (Node *n = c.host; n; n = n->get_parent()) {
        if (!n->has_meta("_gravity_state")) continue;
        Dictionary gs = n->get_meta("_gravity_state", Dictionary());
        if (gs.is_empty() || !(bool)gs.get("active", false)) continue;
        double strength = (double)gs.get("strength", 9.8);
        if (String(gs.get("mode", "Directional")) == "Point") {
            Node3D *centre = Object::cast_to<Node3D>(Object::cast_to<Object>(gs.get("target_node", Variant())));
            if (centre && c.pos.size() > 0) {
                Vector3 d = centre->get_global_position() - c.pos[0];
                if (d.length() > 1e-4) return d.normalized() * strength;
            }
            break;
        }
        Vector3 v = gs.get("vector", Vector3(0, -1, 0));
        if (v.length() > 1e-6) return v.normalized() * strength;
        break;
    }
    if (c.host && c.host->is_inside_tree()) {
        Ref<World3D> world = c.host->get_world_3d();
        PhysicsServer3D *ps = PhysicsServer3D::get_singleton();
        if (world.is_valid() && ps) {
            RID space = world->get_space();
            double g = ps->area_get_param(space, PhysicsServer3D::AREA_PARAM_GRAVITY);
            Vector3 v = ps->area_get_param(space, PhysicsServer3D::AREA_PARAM_GRAVITY_VECTOR);
            if (v.length() > 1e-6) return v.normalized() * g;
        }
    }
    return Vector3(0, -9.8, 0);
}

// One substep: integrate, pull toward the animated pose, keep lengths and the angle limit, collide.
void DynaBonesRig::step_chain(Chain &c, const std::vector<Vector3> &anim, double h, const Vector3 &root_now) {
    const Dictionary &s = c.settings;
    // Stiffness and drag are fractions per 1/60 s, so the feel does not change with Substeps or the frame rate.
    double frames = h * 60.0;
    double drag = 1.0 - Math::pow(1.0 - CLAMP(num(s, "drag", 0.1), 0.0, 1.0), frames);
    double stiff_in = CLAMP(num(s, "stiffness", 0.3), 0.0, 1.0);
    // Length Scaled (a 3 m whip: only 0 to 0.01 felt like a whip, 0.08 was already a fishing rod): on chains
    // longer than 1 m the pull is divided by length^2, so one Stiffness number feels alike on a 30 cm tail and a 3 m
    // whip. Chains up to 1 m (eye stalks, tails) are unchanged, and 1 still holds the pose exactly.
    if (stiff_in < 1.0 && (bool)s.get("length_scaled", true)) {
        double len = 0.0;
        for (double l : c.seg) len += l;
        if (len > 1.0) stiff_in /= len * len;
    }
    double stiffness = stiff_in >= 1.0 ? 1.0 : 1.0 - Math::pow(1.0 - stiff_in, frames);
    double limit = Math::deg_to_rad(MAX(num(s, "angle_limit", 0.0), 0.0));
    bool do_collide = (bool)s.get("collide", true);
    double radius = MAX(num(s, "radius", 0.02), 0.001);

    Vector3 down(0, -1, 0);
    if ((bool)s.get("gravity_from_body", true)) {
        if (CharacterBody3D *cb = Object::cast_to<CharacterBody3D>(c.host)) {
            Vector3 up = cb->get_up_direction();
            if (up.length() > 1e-4) down = -up.normalized();
        }
        // A creature hanging on a web line (ProcMo Web Hang): the chain falls along the line toward its
        // anchor - the thread leaves the spinneret, so an abdomen points up the line rather than away from it.
        if (c.host && c.host->has_meta("_gdlink_line_pull")) {
            Vector3 pull = c.host->get_meta("_gdlink_line_pull");
            if (pull.length() > 1e-4) down = pull.normalized();
        }
    }
    Vector3 acc = down * num(s, "gravity", 0.0);
    // Gravity Mode Game (follows gravity changed in game): the
    // chain falls the way the game does - the creature's own Gravity brick (Directional, or Point toward its target),
    // found on the host or a parent, else the physics world's gravity (Project Settings, or changed in game through
    // the world's default area) - times Gravity Scale.
    if (String(s.get("gravity_mode", "Custom")) == "Game") acc = game_gravity(c) * num(s, "gravity_scale", 1.0);
    if (c.clock < c.wind_until) {
        double gust = CLAMP(num(s, "wind_gust", 0.3), 0.0, 1.0);
        double t = c.clock;
        acc += c.wind * (1.0 + gust * (0.6 * Math::sin(t * 1.7) + 0.4 * Math::sin(t * 4.3 + 1.0)));
    }

    int n = (int)c.pos.size() - 1;
    c.pos[0] = root_now;
    c.prev[0] = root_now;
    // 1. Integrate every particle (velocity kept as last step's displacement, damped by drag).
    std::vector<Vector3> start(c.pos);  // where each particle was: collisions sweep from here
    for (int k = 1; k <= n; k++) {
        Vector3 old = c.pos[k];
        c.pos[k] = old + (c.pos[k] - c.prev[k]) * (1.0 - drag) + acc * h * h;
        c.prev[k] = old;
    }
    // 2. Stiffness: back toward the animated pose (absolute). Pulling each joint toward "its simulated parent + the
    //    animated offset" instead was one-sided (the parent never felt the child) and kept a whip swinging for 5 s
    //    after the handle stopped; toward the pose itself it settles in ~2 s and still whips.
    if (stiffness > 0.0) {
        for (int k = 1; k <= n; k++) c.pos[k] = c.pos[k].lerp(anim[k], stiffness);
    }
    // 3. Segment lengths by relaxation, both ends moving (the root is pinned) - snapping each child onto its parent
    //    ("follow the leader") kept a heavy tail swinging for seconds - then exact lengths for the bones, and the
    //    angle limit.
    std::vector<Vector3> before(c.pos);
    for (int it = 0; it < 4; it++) {
        for (int k = 1; k <= n; k++) {
            Vector3 d = c.pos[k] - c.pos[k - 1];
            double len = d.length();
            if (len < 1e-9) continue;
            Vector3 fix = d * ((len - c.seg[k - 1]) / len);
            if (k == 1) {
                c.pos[k] -= fix;
            } else {
                c.pos[k - 1] += fix * 0.5;
                c.pos[k] -= fix * 0.5;
            }
        }
    }
    for (int k = 1; k <= n; k++) {
        Vector3 rest_off = anim[k] - anim[k - 1];
        Vector3 d = c.pos[k] - c.pos[k - 1];
        if (d.length() < 1e-6) d = rest_off;
        d = d.normalized();
        if (limit > 0.0 && rest_off.length() > 1e-6) {
            Vector3 a = rest_off.normalized();
            double ang = a.angle_to(d);
            if (ang > limit) d = a.slerp(d, limit / ang).normalized();
        }
        c.pos[k] = c.pos[k - 1] + d * c.seg[k - 1];
    }
    // 4. Length corrections are not motion: carry them into the previous positions too, so the constraints do not
    //    turn into velocity (a swinging chain then loses energy to drag only, as it should).
    for (int k = 1; k <= n; k++) c.prev[k] += c.pos[k] - before[k];
    // 5. Collisions (they set their own velocity response).
    if (do_collide) {
        for (int k = 1; k <= n; k++) {
            if (!collide(c, k, start[k], radius, frames)) continue;
            // A hit stops or pushes the particle off its segment, but bones cannot stretch. Alternate the two rules
            // - back to the segment length toward where it collided, then out of the surface again - so it slides
            // round an obstacle at the right length (a whip wrapping a post: snapping back once cut the chord
            // through the post, 2.5 cm deep). If it has not settled after 4 rounds the surface wins (a few mm of
            // stretch).
            for (int round = 0; round < 4; round++) {
                Vector3 back = c.pos[k] - c.pos[k - 1];
                if (back.length() < 1e-6) break;
                Vector3 outside = c.pos[k];
                c.pos[k] = c.pos[k - 1] + back.normalized() * c.seg[k - 1];
                if (!collide(c, k, outside, radius, frames)) break;
            }
        }
        // Bones against the world, then exact lengths again (the bones are written with exact lengths, which would
        // otherwise slide a pushed-out chain back into the post), then the joints once more. Two rounds.
        for (int round = 0; round < 2; round++) {
            collide_segments(c, start, radius);
            for (int k = 1; k <= n; k++) {
                Vector3 d = c.pos[k] - c.pos[k - 1];
                if (d.length() < 1e-6) continue;
                Vector3 moved = c.pos[k];
                c.pos[k] = c.pos[k - 1] + d.normalized() * c.seg[k - 1];
                c.prev[k] += c.pos[k] - moved;
            }
            for (int k = 1; k <= n; k++) collide(c, k, c.pos[k], radius, frames);
        }
    }
}

// Segments, not just joints (so a whip wraps round a pole instead of passing through it): a
// long bone can straddle a thin post with a joint on each side. Points along each segment are swept
// from where they were to where they are now; a point that hits pushes its segment's two joints out (weighted by how
// close it is to each; the root is pinned), and the length rule then pulls the chain round the post.
void DynaBonesRig::collide_segments(Chain &c, const std::vector<Vector3> &start, double radius) {
    if (!c.host || !c.host->is_inside_tree()) return;
    Ref<World3D> world = c.host->get_world_3d();
    if (world.is_null()) return;
    PhysicsDirectSpaceState3D *space = world->get_direct_space_state();
    if (!space) return;
    if (c.shape.is_null()) c.shape.instantiate();
    c.shape->set_radius(radius);
    Ref<PhysicsShapeQueryParameters3D> q;
    q.instantiate();
    q->set_shape(c.shape);
    q->set_collision_mask((uint32_t)(int64_t)num(c.settings, "collision_mask", 1));
    TypedArray<RID> exclude;
    if (CollisionObject3D *co = Object::cast_to<CollisionObject3D>(c.host)) exclude.append(co->get_rid());
    q->set_exclude(exclude);
    int n = (int)c.pos.size() - 1;
    for (int k = 1; k <= n; k++) {
        int samples = CLAMP((int)Math::ceil(c.seg[k - 1] / (radius * 3.0)) - 1, 0, 6);
        for (int sidx = 1; sidx <= samples; sidx++) {
            double t = (double)sidx / (samples + 1);
            Vector3 from = start[k - 1].lerp(start[k], t);
            Vector3 to = c.pos[k - 1].lerp(c.pos[k], t);
            Vector3 safe = to;
            Vector3 motion = to - from;
            if (motion.length() > 1e-6) {
                q->set_transform(Transform3D(Basis(), from));
                q->set_motion(motion);
                auto frac = space->cast_motion(q);
                if (frac.size() == 2 && frac[0] < 1.0) safe = from + motion * frac[0];
            }
            q->set_motion(Vector3());
            q->set_transform(Transform3D(Basis(), safe));
            Dictionary info = space->get_rest_info(q);
            if (!info.is_empty()) {
                Vector3 nrm = Vector3(info["normal"]).normalized();
                safe = Vector3(info["point"]) + nrm * radius;
            }
            Vector3 delta = safe - to;
            if (delta.length() < 1e-5) continue;
            double w0 = (k == 1) ? 0.0 : 1.0 - t;  // the root joint is pinned
            double w1 = t;
            double norm = w0 * w0 + w1 * w1;
            // A push is a correction, not a launch: carry it into the previous positions too (as the length rules do),
            // except the part that was heading into the surface, which the hit removes.
            Vector3 nrm = delta.normalized();
            for (int j = k - 1; j <= k; j++) {
                double w = (j == k - 1 ? w0 : w1) / norm;
                if (w <= 0.0) continue;
                c.pos[j] += delta * w;
                Vector3 v = c.pos[j] - c.prev[j] - delta * w;
                double into = v.dot(nrm);
                if (into < 0.0) v -= nrm * into;
                c.prev[j] = c.pos[j] - v;
            }
            c.touching++;
        }
    }
}

// Swept sphere against the world (no tunnelling), then a push-out if it still overlaps; velocity into the surface is
// removed (bounce keeps some), sliding is damped by friction.
bool DynaBonesRig::collide(Chain &c, int k, const Vector3 &from, double radius, double frames) {
    if (!c.host || !c.host->is_inside_tree()) return false;
    Ref<World3D> world = c.host->get_world_3d();
    if (world.is_null()) return false;
    PhysicsDirectSpaceState3D *space = world->get_direct_space_state();
    if (!space) return false;
    if (c.shape.is_null()) c.shape.instantiate();
    c.shape->set_radius(radius);
    Ref<PhysicsShapeQueryParameters3D> q;
    q.instantiate();
    q->set_shape(c.shape);
    q->set_collision_mask((uint32_t)(int64_t)num(c.settings, "collision_mask", 1));
    TypedArray<RID> exclude;
    if (CollisionObject3D *co = Object::cast_to<CollisionObject3D>(c.host)) exclude.append(co->get_rid());
    q->set_exclude(exclude);

    bool hit = false;
    Vector3 normal;
    // Stop and slide: a move into a surface stops at the contact and the rest of it continues along the surface
    // (up to 3 times), so a chain wrapped round a post slides round it instead of being held on its far side.
    // Only a move INTO the surface is stopped: a particle that starts touching (cast_motion then reports 0) and moves
    // away or along it is free to leave (a whip test: a joint left 0.6 m behind on the post).
    Vector3 at = from;
    Vector3 motion = c.pos[k] - from;
    for (int slide = 0; slide < 3 && motion.length() > 1e-6; slide++) {
        q->set_transform(Transform3D(Basis(), at));
        q->set_motion(motion);
        auto frac = space->cast_motion(q);  // PackedFloat32Array or PackedFloat64Array, by build precision
        if (frac.size() != 2 || frac[0] >= 1.0) {
            at += motion;
            motion = Vector3();
            break;
        }
        q->set_motion(Vector3());
        q->set_transform(Transform3D(Basis(), at + motion * frac[1]));
        Dictionary contact = space->get_rest_info(q);
        Vector3 n = contact.is_empty() ? -motion.normalized() : Vector3(contact["normal"]);
        if (motion.dot(n) >= 0.0) {
            at += motion;
            motion = Vector3();
            break;
        }
        hit = true;
        normal = n;
        at += motion * frac[0];
        Vector3 rest = motion * (1.0 - frac[0]);
        motion = rest - n * rest.dot(n);
    }
    c.pos[k] = at;  // out of slides: stay at the last safe contact rather than take an unchecked remainder
    q->set_motion(Vector3());
    q->set_transform(Transform3D(Basis(), c.pos[k]));
    Dictionary info = space->get_rest_info(q);
    if (!info.is_empty()) {
        normal = info["normal"];
        Vector3 point = info["point"];
        c.pos[k] = point + normal * radius;
        hit = true;
    }
    if (!hit || normal.length() < 1e-6) return false;
    normal = normal.normalized();
    Vector3 v = c.pos[k] - c.prev[k];
    double into = v.dot(normal);
    if (into < 0.0) {
        Vector3 vn = normal * into;
        // Friction is a fraction per 1/60 s like drag (a whip on the floor "sticks like it has high friction": at
        // 0.3 per substep, 8 substeps took 94% of the sliding speed every frame).
        double friction = 1.0 - Math::pow(1.0 - CLAMP(num(c.settings, "friction", 0.1), 0.0, 1.0), frames);
        double bounce = CLAMP(num(c.settings, "bounce", 0.0), 0.0, 1.0);
        v = (v - vn) * (1.0 - friction) - vn * bounce;
        c.prev[k] = c.pos[k] - v;
    }
    c.touching++;
    return true;
}

// Each bone turns (shortest arc from its current direction) to point at the next particle, blended by influence.
void DynaBonesRig::write_bones(Skeleton3D *sk, Chain &c) {
    double influence = CLAMP(num(c.settings, "influence", 1.0), 0.0, 1.0);
    if (influence <= 0.0) return;
    Basis to_sk = sk->get_global_transform().basis.inverse();
    int root_parent = sk->get_bone_parent(c.bones.front());
    Transform3D parent_g = root_parent >= 0 ? sk->get_bone_global_pose(root_parent) : Transform3D();
    for (size_t k = 0; k < c.bones.size(); k++) {
        int b = c.bones[k];
        Transform3D local = sk->get_bone_pose(b);
        Transform3D gp = parent_g * local;
        Vector3 cur = gp.basis.get_column(1).normalized();
        Vector3 want = to_sk.xform(c.pos[k + 1] - c.pos[k]);
        if (cur.length() > 1e-6 && want.length() > 1e-6 && cur.dot(want.normalized()) < 0.999999) {
            Quaternion q(cur, want.normalized());
            if (influence < 1.0) q = Quaternion().slerp(q, influence);
            Quaternion rot = (parent_g.basis.inverse() * (Basis(q) * gp.basis)).get_rotation_quaternion();
            sk->set_bone_pose_rotation(b, rot);
            local.basis = Basis(rot).scaled(local.basis.get_scale());
        }
        parent_g = parent_g * local;
    }
}

void DynaBonesRig::expose(Chain &c) {
    String prefix = c.settings.get("expose_prefix", "dyna");
    if (prefix.is_empty() || !c.host) return;
    Dictionary locals = c.host->get_meta("local_variables", Dictionary());
    locals[prefix + "_tip_speed"] = c.tip_speed;
    locals[prefix + "_touching"] = (int64_t)c.touching;
    c.host->set_meta("local_variables", locals);
}

void DynaBonesRig::_process_modification_with_delta(double p_delta) {
    Skeleton3D *sk = get_skeleton();
    if (!sk) return;
    std::vector<Vector3> anim;
    for (Chain &c : chains) {
        if (!c.enabled || c.bones.empty()) continue;
        animated_positions(sk, c, anim);
        int n = (int)c.bones.size();
        double teleport = num(c.settings, "teleport_distance", 2.0);
        if (c.valid && teleport > 0.0 && anim[0].distance_to(c.last_root) > teleport) c.valid = false;
        if (!c.valid) {
            c.pos = anim;
            c.prev = anim;
            c.seg.assign(n, 0.0);
            for (int k = 0; k < n; k++) c.seg[k] = MAX(anim[k + 1].distance_to(anim[k]), 1e-4);
            c.last_root = anim[0];
            c.valid = true;
        }
        // Fixed internal step (60 x Substeps per second): Verlet keeps velocity as the last step's displacement, so a
        // varying frame time (0.015-0.06 s seen in a headless demo) replays it over a different time and pumped
        // energy into the chain - a tail that never settled.
        double h = 1.0 / (60.0 * CLAMP((int)num(c.settings, "substeps", 2), 1, 8));
        c.touching = 0;
        if (p_delta > 0.0) {
            c.clock += p_delta;
            c.time_debt = MIN(c.time_debt + p_delta, h * 8.0);
            int steps = (int)Math::floor(c.time_debt / h);
            c.time_debt -= steps * h;
            if (steps > 0 && c.pending_dv.length() > 0.0) {
                for (int k = 1; k <= n; k++) c.prev[k] -= c.pending_dv * h * ((double)k / n);  // tip kicked most
                c.pending_dv = Vector3();
            }
            for (int s = 0; s < steps; s++) {
                step_chain(c, anim, h, c.last_root.lerp(anim[0], (double)(s + 1) / steps));
            }
            if (steps > 0) c.tip_speed = (c.pos[n] - c.prev[n]).length() / h;
        }
        c.last_root = anim[0];
        write_bones(sk, c);
        expose(c);
    }
}

// DynaBonesExecutor

void DynaBonesExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &DynaBonesExecutor::execute);
}

DynaBonesExecutor::DynaBonesExecutor() { set_brick_type(TYPE_EXECUTOR); }

void DynaBonesExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;
    Node3D *host = Object::cast_to<Node3D>(runtime_node->get_parent());
    if (!host) return;
    Dictionary props = get_properties();
    bool verbose = props.get("verbose", false).operator bool();
    String name = get_name();

    String skeleton_path = props.get("skeleton_path", "").operator String();
    Skeleton3D *sk = skeleton_path.is_empty()
            ? gdlink::find_first_skeleton(host)
            : Object::cast_to<Skeleton3D>(host->get_node_or_null(NodePath(skeleton_path)));
    String root_name = props.get("root_bone", "").operator String();
    String end_name = props.get("end_bone", "").operator String();
    int root = sk ? sk->find_bone(root_name) : -1;
    int end = sk ? (end_name.is_empty() ? root : sk->find_bone(end_name)) : -1;
    std::vector<int> bones;
    for (int b = end; b >= 0; b = sk->get_bone_parent(b)) {
        bones.insert(bones.begin(), b);
        if (b == root) break;
    }
    String why;
    if (!sk)
        why = "no Skeleton3D under the host";
    else if (root_name.is_empty())
        why = "no Root Bone set";
    else if (root < 0)
        why = vformat("no bone named '%s'", root_name);
    else if (end < 0)
        why = vformat("no bone named '%s'", end_name);
    else if (bones.empty() || bones.front() != root)
        why = vformat("'%s' is not below '%s'", end_name, root_name);
    if (!why.is_empty()) {
        if (warned != why && OS::get_singleton()->is_debug_build()) {
            warned = why;
            UtilityFunctions::push_warning(vformat("[DynaBones] '%s': %s; the brick does nothing", name, why));
        }
        return;
    }
    warned = String();

    // One rig per skeleton, shared by every DynaBones brick; runs after animation, IK and ProcMo.
    DynaBonesRig *rig = nullptr;
    for (int i = 0; i < sk->get_child_count(true); i++) {
        rig = Object::cast_to<DynaBonesRig>(sk->get_child(i, true));
        if (rig) break;
    }
    if (!rig) {
        rig = memnew(DynaBonesRig);
        rig->set_name("DynaBonesRig");
        sk->add_child(rig, false, Node::INTERNAL_MODE_BACK);
    }
    DynaBonesRig::Chain *c = rig->find_chain(name);
    if (!c || c->bones != bones) {
        if (!c) {
            rig->chains.push_back(DynaBonesRig::Chain());
            c = &rig->chains.back();
            c->key = name;
        }
        c->bones = bones;
        rig->reset_chain(*c);
    }
    // Tip: the given length, else the end bone's length to its first child, else its own length from its parent.
    double tip = props.get("tip_length", 0.0);
    if (tip <= 0.0) {
        PackedInt32Array kids = sk->get_bone_children(end);
        tip = kids.size() > 0
                ? sk->get_bone_rest(kids[0]).origin.length()
                : (end != root || sk->get_bone_parent(end) >= 0 ? sk->get_bone_rest(end).origin.length() : 0.1);
        if (tip < 1e-4) tip = 0.1;
    }
    if (Math::abs(tip - c->tip_local) > 1e-6) {
        c->tip_local = tip;
        rig->reset_chain(*c);
    }
    c->host = host;
    c->settings = props;

    String op = props.get("operation", "Set Params").operator String();
    if (op == "Impulse") {
        c->pending_dv += Vector3(props.get("impulse", Vector3(0, 1, 0)));
    } else if (op == "Wind") {
        c->wind = props.get("wind", Vector3());
        c->wind_until = c->clock + 0.15;
    } else if (op == "Enable") {
        if (!c->enabled) rig->reset_chain(*c);
        c->enabled = true;
    } else if (op == "Disable") {
        c->enabled = false;
        rig->reset_chain(*c);
    } else if (op == "Reset") {
        rig->reset_chain(*c);
    }
    if (verbose) {
        String what;
        if (op == "Impulse") {
            Vector3 dv = props.get("impulse", Vector3(0, 1, 0));
            what = vformat("Impulse (%.2f,%.2f,%.2f)", dv.x, dv.y, dv.z);
        } else if (op == "Wind") {
            what = vformat("Wind (%.2f,%.2f,%.2f)", c->wind.x, c->wind.y, c->wind.z);
        } else if (op == "Set Params") {
            what = vformat("Set Params bones=%d stiffness=%.2f drag=%.2f gravity=%.2f collide=%s", (int)bones.size(),
                    num(props, "stiffness", 0.3), num(props, "drag", 0.1), num(props, "gravity", 0.0),
                    (bool)props.get("collide", true) ? "on" : "off");
        } else {
            what = op;
        }
        UtilityFunctions::print(vformat("[DynaBones] %s | %s", name, what));
    }
}

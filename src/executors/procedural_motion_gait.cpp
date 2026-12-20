// ProceduralMotionRig, continued (see procedural_motion_executor.cpp for the overview).
// Walking: foot probes, foot placement, the gait step loop, step decisions and sway.

#include "procedural_motion_internal.h"

using namespace godot;

bool ProceduralMotionRig::cast_ray(const Vector3 &from, const Vector3 &to, Vector3 *r_pos, Vector3 *r_normal) {
    Ref<World3D> world = host->get_world_3d();
    if (world.is_null() || !world->get_direct_space_state()) return false;
    TypedArray<RID> exclude;
    if (CollisionObject3D *co = Object::cast_to<CollisionObject3D>(host)) exclude.append(co->get_rid());
    Ref<PhysicsRayQueryParameters3D> q =
            PhysicsRayQueryParameters3D::create(from, to, (uint32_t)(int64_t)num("collision_mask", 1), exclude);
    Dictionary hit = world->get_direct_space_state()->intersect_ray(q);
    if (hit.is_empty()) return false;
    if (r_pos) *r_pos = hit["position"];
    if (r_normal) *r_normal = hit["normal"];
    return true;
}

Vector3 ProceduralMotionRig::hip_world(const Leg &l) {
    Skeleton3D *skeleton = get_skeleton();
    if (!skeleton) return host->get_global_position();
    return skeleton->get_global_transform().xform(skeleton->get_bone_global_pose(l.root_bone).origin);
}

// Where leg l's foot meets a surface near p: along the body's down first (normal walking, also on walls once the
// body is aligned), then from the leg's own hip out through p (feet still on the floor while the body is on the wall,
// a corner, a slope under one leg), then straight down. No hit: p itself, with r_hit false.
Vector3 ProceduralMotionRig::foot_ground(const Leg &l, const Vector3 &p, Vector3 *r_normal, bool *r_hit) {
    bool hit = false;
    Vector3 g = ground_point(p, r_normal, &hit);
    if (!hit) {
        Vector3 hip = hip_world(l);
        Vector3 dir = p - hip;
        Vector3 pos, n;
        if (dir.length() > 1e-4 && cast_ray(hip, hip + dir * 1.6, &pos, &n)) {
            g = pos;
            hit = true;
            if (r_normal) *r_normal = n;
        } else if (cast_ray(p + Vector3(0, 0.5, 0), p - Vector3(0, num("ray_down", 1.0), 0), &pos, &n) &&
                hip.distance_to(pos) <= l.chain_length) {
            // World down only finds a foothold the leg can reach: backing down a 0.35 m pillar the side feet missed
            // it and found the floor 1+ m below - half the legs stretched to the floor while the body still stood on
            // the pillar, and the floor normals told the rig it was on the ground.
            g = pos;
            hit = true;
            if (r_normal) *r_normal = n;
        } else {
            // Nothing under the spot (the creature walks along a narrow top - a wall's top, a beam - wider than it is):
            // grip the side. From below the spot, look back toward the line under the body; the face found there
            // (the side of the beam) is the foothold. place_foot keeps it within reach.
            Vector3 up = host->get_global_basis().get_column(1).normalized();
            Vector3 centre = host->get_global_position();
            for (double k : { 0.35, 0.7 }) {
                double d = MAX(l.rest_reach, 0.05) * k;
                Vector3 from = p - up * d;
                Vector3 to = centre - up * d;
                Vector3 side = to - from;
                if (side.length() < 1e-3) continue;
                if (cast_ray(from, to, &pos, &n)) {
                    g = pos;
                    hit = true;
                    if (r_normal) *r_normal = n;
                    break;
                }
            }
        }
    }
    if (r_hit) *r_hit = hit;
    return g;
}

// Every foot target goes through here: if the straight line from the hip to the wanted point crosses a surface, the
// foot stops on that surface instead of going through it (air poses, step arcs, attacks, corners).
void ProceduralMotionRig::place_foot(Leg &l, const Vector3 &p) {
    Vector3 hip = hip_world(l);
    Vector3 pos, n;
    Vector3 q = p;
    if ((p - hip).length() > 1e-4 && cast_ray(hip, p, &pos, &n)) {
        q = pos + n * 0.002;
    } else {
        // The hip itself can dip into a surface while the body rolls over a corner; a ray starting inside geometry
        // sees nothing, so check again from the body's centre.
        Vector3 centre = host->get_global_position() +
                host->get_global_basis().get_column(1).normalized() * MAX(l.rest_reach * 0.5, 0.05);
        if ((p - centre).length() > 1e-4 && cast_ray(centre, p, &pos, &n)) q = pos + n * 0.002;
    }
    l.planted = q;
    // Out of reach (a 3x stress test: a 0.7 m step up a wall left the foothold 0.43 m beyond the leg, and the IK
    // swung the straightened chain 25 cm through the wall): the IK aims at the reachable point on the line to the
    // foothold - outside any surface, since hip and foothold both are - and lands on it once the body catches up.
    double reach = l.chain_length * 0.98;
    Vector3 aim = q;
    if (hip.distance_to(q) > reach) aim = hip + (q - hip).normalized() * reach;
    // Jump cap (turning onto a wall once the body is at it): when the creature's up turns, a foothold can jump
    // 20+ cm in one frame, and the IK - solving from last frame's pose - swings the leg through the wall to get there.
    // The aim moves at most max_aim_step per physics frame in the world, plus twice what the hip moved (fast bodies
    // and their steps keep up; a planted foot is never dragged); a teleport of the whole creature is not capped.
    int64_t frame = Engine::get_singleton()->get_physics_frames();
    if (l.last_aim_frame != frame) {
        l.frame_aim = l.last_aim;
        l.frame_hip = l.last_hip;
    }
    double hip_move = hip.distance_to(l.frame_hip);
    if (l.last_aim_frame >= frame - 1 && hip_move < 0.3) {
        double cap = MAX(num("max_aim_step", 0.08), 0.005) + 2.0 * hip_move;
        Vector3 d = aim - l.frame_aim;
        if (d.length() > cap) {
            aim = l.frame_aim + d.normalized() * cap;
            // The shortcut can cut a corner: keep the capped aim on the hip's side of any surface.
            Vector3 hp, hn;
            if ((aim - hip).length() > 1e-4 && cast_ray(hip, aim, &hp, &hn)) aim = hp + hn * 0.002;
        }
    }
    l.last_aim = aim;
    l.last_hip = hip;
    l.last_aim_frame = frame;
    l.target->set_global_position(aim);
}

// Feet actually standing on something: a short ray from the hip through the foot finds a surface at the foot.
// r_min_away (optional): the slowest speed at which p_velocity leaves any of those feet's surfaces (min over the
// contact normals of velocity . normal) - large only when the body leaves every foothold at once.
int ProceduralMotionRig::feet_in_contact(const Vector3 &p_velocity, double *r_min_away) {
    int count = 0;
    if (r_min_away) *r_min_away = 1e9;
    for (const Leg &l : legs) {
        if (l.stepping) continue;
        Vector3 hip = hip_world(l);
        Vector3 dir = l.planted - hip;
        if (dir.length() < 1e-4) continue;
        Vector3 pos, nrm;
        if (cast_ray(hip, l.planted + dir.normalized() * 0.04, &pos, &nrm) && pos.distance_to(l.planted) < 0.05) {
            count++;
            if (r_min_away) *r_min_away = MIN(*r_min_away, p_velocity.dot(nrm));
        }
    }
    if (r_min_away && count == 0) *r_min_away = 0.0;
    return count;
}

Vector3 ProceduralMotionRig::ground_point(const Vector3 &p, Vector3 *r_normal, bool *r_hit) {
    Vector3 up = host->get_global_basis().get_column(1).normalized();
    double lift = body->get_position().y - body_rest.origin.y;
    Ref<World3D> world = host->get_world_3d();
    if (r_hit) *r_hit = false;
    if (world.is_null()) return p;
    PhysicsDirectSpaceState3D *space = world->get_direct_space_state();
    if (!space) return p;
    TypedArray<RID> exclude;
    if (CollisionObject3D *co = Object::cast_to<CollisionObject3D>(host)) exclude.append(co->get_rid());
    Ref<PhysicsRayQueryParameters3D> q = PhysicsRayQueryParameters3D::create(p + up * (num("ray_up", 0.5) + lift),
            p - up * num("ray_down", 1.0), (uint32_t)(int64_t)num("collision_mask", 1), exclude);
    Dictionary hit = space->intersect_ray(q);
    if (hit.is_empty()) return p;
    if (r_hit) *r_hit = true;
    if (r_normal) *r_normal = hit["normal"];
    return hit["position"];
}

void ProceduralMotionRig::walk_tick(double delta) {
    since_land += delta;
    if (land_dip_time > 0.0) {
        // A landing on the move: the body finishes absorbing it while the legs walk.
        land_dip_t += delta;
        double k = land_dip_t / land_dip_time;
        crouch = k >= 1.0 ? 0.0 : land_dip * (k < 0.25 ? smoothstep01(0.0, 0.25, k) : 1.0 - smoothstep01(0.25, 1.0, k));
        if (k >= 1.0) land_dip_time = 0.0;
    }
    double step_height = num("step_height", 0.08);
    double step_duration = MAX(num("step_duration", 0.22) * style_time(), 0.01);
    double step_threshold =
            num("step_threshold", 0.16) * (style_time() < 1.0 ? 0.85 : (style_time() > 1.0 ? 1.2 : 1.0));
    // Surface gait: on a wall gravity pulls along the surface - shorter, slower steps; on a ceiling it pulls
    // the body off - shorter and slower still (and a Wave gait, see apply_gait).
    if (surface == "wall") {
        step_threshold *= num("wall_step_scale", 0.8);
        step_duration /= MAX(num("wall_speed_scale", 0.7), 0.05);
    } else if (surface == "ceiling") {
        step_threshold *= num("ceiling_step_scale", 0.6);
        step_duration /= MAX(num("ceiling_speed_scale", 0.5), 0.05);
    }
    double step_lead = num("step_lead", 0.18);
    Transform3D xf = host->get_global_transform();
    Vector3 up = xf.basis.get_column(1).normalized();

    velocity = (xf.origin - last_pos) / MAX(delta, 1e-5);
    last_pos = xf.origin;
    Basis basis_now = xf.basis.orthonormalized();
    Quaternion dq = (basis_now * last_basis.inverse()).get_rotation_quaternion();
    double angle = dq.get_angle();
    angular_velocity = angle > 1e-6 ? dq.get_axis() * (angle / MAX(delta, 1e-5)) : Vector3();
    last_basis = basis_now;

    // Where the host will be step_lead seconds from now (linear and turning motion). From the motion smoothed over
    // ~50 ms: a host moved only every other physics tick (a 60 Hz graph driving it) read as moving / still in turn,
    // and every foot's lead spot jumped back and forth by speed x lead each tick (Leg Idling took that for a flip).
    double lead_k = 1.0 - Math::exp(-delta / 0.05);
    lead_velocity = lead_velocity.lerp(velocity, lead_k);
    lead_angular = lead_angular.lerp(angular_velocity, lead_k);
    Transform3D pred = xf;
    if (lead_angular.length() > 1e-4) {
        pred.basis = Basis(lead_angular.normalized(), lead_angular.length() * step_lead) * pred.basis;
    }
    pred.origin += lead_velocity * step_lead;
    clock += delta;

    double speed = (velocity - up * velocity.dot(up)).length();
    double turn_rate = Math::abs(angular_velocity.dot(up));
    double moving = speed + turn_rate * 0.4;  // a spin in place is not "setting off"
    double base_threshold = Math::lerp(
            num("start_threshold", 0.03), step_threshold, CLAMP(moving / MAX(num("start_speed", 0.6), 0.01), 0.0, 1.0));
    double stride = num("stride_per_speed", 0.07);
    recover_threshold = (step_threshold + speed * stride) * 2.0;
    eff_threshold = (base_threshold + speed * stride) / (1.0 + turn_rate * num("turn_tightening", 1.2));
    eff_duration = MAX(num("min_step_duration", 0.09) * style_time(),
            step_duration / (1.0 + speed * num("cadence_per_speed", 1.4)));

    int n = (int)legs.size();
    int airborne = 0;
    for (const Leg &l : legs) airborne += (l.stepping || l.held) ? 1 : 0;
    // Standing still (most creatures in a scene stand and wait; probing every foot every
    // tick costs frames): when the last full tick found every foot on its own spot and
    // the body neither moves nor turns, the footholds are kept and only the body settles; the feet are probed again
    // every 10 ticks, and at once on any move (a foot on a narrow top whose spot moved is not settled).
    if (feet_settled && airborne == 0 && speed < 0.01 && turn_rate < 0.01 && idle_ticks < 10 && surface_allowed) {
        idle_ticks++;
        step_leg = -1;
        for (Leg &leg : legs) place_foot(leg, leg.planted);
        update_sway(delta);
        settle_body(delta);
        return;
    }
    idle_ticks = 0;
    bool any_stepping_in_turn = false;
    int planted = 0;
    int hits = 0;
    Vector3 normal_sum;
    step_leg = -1;
    // Probe every foot first, then classify the surface, then decide steps - so a step is never started onto a
    // surface this tick already knows is not allowed.
    std::vector<Vector3> ideals(n), normals(n);
    for (int i = 0; i < n; i++) {
        Vector3 normal = up;
        bool hit = false;
        ideals[i] = foot_ground(legs[i], pred.xform(legs[i].home_local), &normal, &hit);
        // Reachable lead: fast in a curve, the outer front foot's spot, predicted step_lead seconds ahead, can lie
        // beyond the leg's reach from where its hip is; the step lands out of reach and the leg limps through recover
        // steps. Pull an out-of-reach spot back toward
        // the leg's home spot under the body now until the hip can reach it (max_stretch), and find the ground again.
        {
            Vector3 hip = hip_world(legs[i]);
            double max_reach = num("max_stretch", 0.93) * legs[i].chain_length;
            if (hip.distance_to(ideals[i]) > max_reach) {
                Vector3 now_spot = xf.xform(legs[i].home_local);
                Vector3 lead_spot = pred.xform(legs[i].home_local);
                double lo = 0.0, hi = 1.0;
                for (int it = 0; it < 6; it++) {
                    double mid = (lo + hi) * 0.5;
                    Vector3 n2;
                    bool h2 = false;
                    Vector3 p = foot_ground(legs[i], now_spot.lerp(lead_spot, mid), &n2, &h2);
                    if (hip.distance_to(p) > max_reach)
                        hi = mid;
                    else
                        lo = mid;
                }
                Vector3 n3 = up;
                bool h3 = false;
                Vector3 p = foot_ground(legs[i], now_spot.lerp(lead_spot, lo), &n3, &h3);
                if (hip.distance_to(p) < hip.distance_to(ideals[i])) {
                    ideals[i] = p;
                    normal = n3;
                    hit = h3;
                }
            }
            // Too close: in a hard running turn the inside back foot's lead spot can swing in under its own hip; it
            // lands folded and steps again at once. Pull a folded spot back toward the home spot the same way.
            // (Only when the home spot under the body is itself unfolded - a rig standing low keeps its lead.)
            double min_reach = num("min_fold", 0.8) * legs[i].rest_reach;
            Vector3 home_ground;
            {
                Vector3 n0;
                bool h0 = false;
                home_ground = foot_ground(legs[i], xf.xform(legs[i].home_local), &n0, &h0);
            }
            if (hip.distance_to(ideals[i]) < min_reach && hip.distance_to(home_ground) >= min_reach) {
                Vector3 now_spot = xf.xform(legs[i].home_local);
                Vector3 lead_spot = pred.xform(legs[i].home_local);
                double lo = 0.0, hi = 1.0;
                for (int it = 0; it < 6; it++) {
                    double mid = (lo + hi) * 0.5;
                    Vector3 n2;
                    bool h2 = false;
                    Vector3 p = foot_ground(legs[i], now_spot.lerp(lead_spot, mid), &n2, &h2);
                    if (hip.distance_to(p) < min_reach)
                        hi = mid;
                    else
                        lo = mid;
                }
                Vector3 n3 = up;
                bool h3 = false;
                Vector3 p = foot_ground(legs[i], now_spot.lerp(lead_spot, lo), &n3, &h3);
                if (hip.distance_to(p) > hip.distance_to(ideals[i])) {
                    ideals[i] = p;
                    normal = n3;
                    hit = h3;
                }
            }
        }
        normals[i] = normal;
        if (hit) {
            hits++;
            normal_sum += normal;
        }
    }
    // Surface under the body, classified against world gravity (walls/ceilings for wall-walking creatures).
    probe_normal = hits > 0 ? normal_sum.normalized() : Vector3();
    if (hits == 0) {
        surface = "none";
    } else {
        double d = normal_sum.normalized().dot(Vector3(0, 1, 0));
        surface = d > 0.7 ? "ground" : (d < -0.7 ? "ceiling" : "wall");
    }
    // Allowed surfaces: on a wall or ceiling this creature may not walk, the legs hold their footholds (they do not
    // step onto it) and <prefix>_surface_allowed tells the graph to stop, turn back or let go.
    surface_allowed = !((surface == "wall" && !flag("allow_walls", true)) ||
            (surface == "ceiling" && !flag("allow_ceilings", true)));
    // Reach Ahead before a climb: a wall within reach_ahead leg
    // lengths in front of a front hip pulls that leg's step up toward it - more the closer it is - so the foot paws at
    // and catches the wall (place_foot stops it on the surface) before the body rolls onto it.
    // Wall Reach (so the climb does not read as a dog's hop): the paw aims no higher than wall_reach_height leg lengths
    // above the foot's floor, so a spider's feet touch the wall low. A front foot that touches the wall sets
    // <prefix>_wall_touch, the cue for a graph to turn onto the wall (instead of a ray seeing the wall from afar).
    std::vector<double> wall_k(n, 0.0);
    std::vector<Vector3> wall_pt(n);
    double reach_ahead = MAX(num("reach_ahead", 2.0), 0.0);
    double wall_reach_height = MAX(num("wall_reach_height", 0.5), 0.0);
    wall_touch = false;
    wall_touch_normal = Vector3();
    if (reach_ahead > 0.0 && surface == "ground" && flag("allow_walls", true)) {
        Vector3 fwd = xf.basis.get_column(2).normalized();
        for (int i = 0; i < n; i++) {
            const Leg &l = legs[i];
            if (l.home_local.z <= 0.0) continue;
            double far = reach_ahead * l.chain_length;
            Vector3 hip = hip_world(l);
            Vector3 pos, nrm;
            if (!cast_ray(hip, hip + fwd * far, &pos, &nrm) || Math::abs(nrm.dot(up)) > 0.5) continue;
            wall_k[i] = smoothstep01(far, l.chain_length * 0.3, hip.distance_to(pos));
            wall_pt[i] = pos + nrm * 0.01;
            double above = (wall_pt[i] - (l.stepping ? l.from : l.planted)).dot(up);  // above the foot's floor
            double cap = wall_reach_height * l.chain_length;
            if (above > cap) wall_pt[i] -= up * (above - cap);
        }
    }
    // Needy leg (a 5x stress test: a back foot was left 2.4 m behind on the floor): at speed the other legs keep
    // every air slot busy, so an over-stretched leg never got one. The most stretched planted leg that is past
    // max_stretch (or far from where it should be) gets the next free slot; the others wait for it.
    needy_leg = -1;
    double needy_stretch = 0.0;
    for (int i = 0; i < n; i++) {
        const Leg &l = legs[i];
        if (l.stepping || l.held) continue;
        double stretch = hip_world(l).distance_to(l.planted) / MAX(l.chain_length, 1e-4);
        bool far = l.planted.distance_to(ideals[i]) > recover_threshold && !landed_short(l, ideals[i]);
        if ((stretch > num("max_stretch", 0.93) || far) && stretch > needy_stretch) {
            needy_leg = i;
            needy_stretch = stretch;
        }
    }
    // Steady footholds (no leg jitter):
    // a foot whose ideal spot jumps further in one tick than the body could carry it (3x its motion, at least 4 cm) and
    // back the way it came is flipping between two footholds (a crate's top and side). While it flips the foot keeps
    // the foothold it last committed to - no re-aiming mid-step, no new step to the other one - until the flipping
    // stops.
    bool steady = flag("steady_feet", true);
    for (int i = 0; i < n; i++) {
        Leg &l = legs[i];
        double carry = (speed + turn_rate * Vector2(l.home_local.x, l.home_local.z).length() * 1.2) * delta;
        Vector3 jump = l.last_ideal != Vector3() ? ideals[i] - l.last_ideal : Vector3();
        bool big = jump.length() > MAX(0.04, 3.0 * carry);
        // A flip goes back toward where it came from (top -> side -> top); a body that moves in jumps keeps going.
        bool flip = big && l.last_jump.dot(jump) < 0.0;
        if (big) l.last_jump = jump;
        l.flip_score = l.flip_score * Math::exp(-delta / 0.5) + (flip ? 1.0 : 0.0);
        l.last_ideal = ideals[i];
        // Hysteresis, not a lock (a lock leaves feet stuck behind a moving body): the committed foothold holds through
        // the flipping only while it is still a good one - the leg not stretched past steady_release of its length and
        // the foothold within a step of the foot's home spot under the body now (a foot left behind is far from home; a
        // foot at a flipping edge is not, however far the other foothold is). Past either, the foot takes the new one.
        // Only while travelling (steady_release_speed), and only once it has been a bad foothold for
        // steady_release_hold (0.1 s): turning on a crate edge the body slides for a tick or two, a release there
        // re-committed to whichever foothold the flip showed and the buzz came back.
        bool bad = speed >= num("steady_release_speed", 0.15) &&
                (hip_world(l).distance_to(l.anchor) > num("steady_release", 0.8) * l.chain_length ||
                        l.anchor.distance_to(xf.xform(l.home_local)) > step_threshold + speed * stride);
        l.release_t = bad ? l.release_t + delta : 0.0;
        bool keep = steady && l.flip_score >= 1.5 && l.anchor != Vector3() &&
                !(bad && l.release_t > num("steady_release_hold", 0.1));
        if (!keep)
            l.anchor = ideals[i];
        else
            ideals[i] = l.anchor;
    }
    // Keep Leg Order (off by default; stops the middle legs crossing at a run): along the body a leg's step target does
    // not pass the next leg on its side - where that leg stands, or where it is stepping to. At a run a middle leg
    // could step past its planted neighbour; it stops just short and the neighbour, left behind, steps next (and see
    // "crowded" in wants_step). Legs on the centre line (a ring of legs) have no side neighbours. Only while the body
    // moves along (above leg_order_speed, 0.3 m/s): turning in place on a crate edge it made the feet buzz.
    if (flag("keep_leg_order", false) && n > 2 && speed > num("leg_order_speed", 0.3)) {
        Transform3D inv = xf.affine_inverse();
        for (int i = 0; i < n; i++) {
            const Leg &li = legs[i];
            int side = leg_side(i);
            if (li.held || side == 0) continue;
            double lo = -1e9, hi = 1e9;
            for (int j = 0; j < n; j++) {
                const Leg &lj = legs[j];
                if (j == i || lj.held || leg_side(j) != side || Math::abs(lj.home_local.z - li.home_local.z) < 0.02)
                    continue;
                // A neighbour left behind - its foot more than a leg's length behind its home spot - is no order to
                // keep (setting off at a run, feet can be left behind; if each leg's spot
                // was clamped back to the stranded foot in front of it, and no leg stepped again - the feet trailed
                // 0.5 m behind for good). Only behind: feet gripping a pillar's sides are out of reach too, but up and
                // ahead, and skipping those puts the climb into the air pose.
                if (!lj.stepping && inv.xform(lj.planted).z < lj.home_local.z - lj.chain_length) continue;
                double gap = MAX(0.25 * Math::abs(lj.home_local.z - li.home_local.z), 0.03);
                Vector3 at = lj.stepping ? lj.to : lj.planted;
                double z = inv.xform(at).z;
                if (lj.home_local.z > li.home_local.z)
                    hi = MIN(hi, z - gap);
                else
                    lo = MAX(lo, z + gap);
            }
            if (lo > hi) continue;  // no room between them: leave it
            Vector3 local = inv.xform(ideals[i]);
            double z = CLAMP(local.z, lo, hi);
            if (Math::abs(z - local.z) < 1e-4) continue;
            Vector3 nrm = up;
            bool h = false;
            Vector3 p = foot_ground(li, xf.xform(Vector3(local.x, li.home_local.y, z)), &nrm, &h);
            if (h) {
                ideals[i] = p;
                normals[i] = nrm;
            }
        }
    }
    for (int i = 0; i < n; i++) {
        Leg &leg = legs[i];
        Vector3 ideal = ideals[i];
        Vector3 normal = normals[i];
        if (leg.held) {
            place_foot(leg, leg.planted);  // update_hold puts it on the held object
            continue;
        }
        if (leg.stepping) {
            leg.to = ideal;  // keep re-aiming at the moving ground point
            double dur = eff_duration / (leg.recover ? 1.6 : 1.0);
            leg.step_t = MIN(1.0, leg.step_t + delta / dur);
            double s = smoothstep01(0.0, 1.0, leg.step_t);
            leg.planted = leg.from.lerp(leg.to, s) + up * Math::sin(Math::PI * leg.step_t) * step_height;
            if (wall_k[i] > 0.0)
                leg.planted += (wall_pt[i] - leg.planted) * wall_k[i] * 0.8 * Math::sin(Math::PI * leg.step_t);
            if (leg.step_t >= 1.0) {
                leg.stepping = false;
                leg.recover = false;
                leg.planted = leg.to;
                leg.landed_for = leg.to;
                step_leg = i;
                step_position = leg.to;
                step_normal = normal;
            } else if (leg.group == turn_group) {
                any_stepping_in_turn = true;  // the turn waits for its own group only (not rescue steps)
            }
        } else if (wants_step(i, ideal, airborne)) {
            leg.stepping = true;
            airborne++;
            leg.step_start = clock;
            leg.step_t = 0.0;
            leg.from = leg.planted;
            leg.to = ideal;
            if (leg.group == turn_group) any_stepping_in_turn = true;
        }
        if (!leg.stepping) planted++;
        place_foot(leg, leg.planted);
        if (wall_k[i] > 0.0 && !wall_touch) {
            Vector3 hip = hip_world(leg);
            Vector3 dir = leg.planted - hip;
            Vector3 pos, nrm;
            if (dir.length() > 1e-4 && cast_ray(hip, leg.planted + dir.normalized() * 0.04, &pos, &nrm) &&
                    pos.distance_to(leg.planted) < 0.05 && Math::abs(nrm.dot(up)) < 0.5) {
                wall_touch = true;
                wall_touch_normal = nrm;
            }
        }
    }

    feet_settled = true;
    for (int i = 0; i < n; i++) {
        if (legs[i].stepping || (legs[i].planted.distance_to(ideals[i]) > 0.03 && !landed_short(legs[i], ideals[i])))
            feet_settled = false;
    }
    // Groups take turns once the current group is down (and its delayed legs had their chance).
    int groups = 1;
    double max_delay = 0.0;
    for (const Leg &l : legs) {
        groups = MAX(groups, l.group + 1);
        if (l.group == turn_group) max_delay = MAX(max_delay, l.delay * eff_duration / step_duration);
    }
    if (!any_stepping_in_turn && clock - turn_started >= max_delay) {
        turn_group = (turn_group + 1) % groups;
        turn_started = clock;
        turn_serial++;
    }
    update_sway(delta);
    settle_body(delta);
}

// Landed short (else legs step forever at a tree's root flare): a foothold behind a
// surface the leg cannot pass (under the trunk's root flare) is never reached - place_foot stops the step on the
// blocking surface, 0.58 m short, so the leg counted as far from its spot and stepped again, forever. A leg whose last
// step aimed at (about) this same spot has done what it can: it steps again only once the spot moves on.
// Which side of the body a leg is on, for Legs Keep Their Order: -1 / +1, or 0 for a leg on (or near) the centre line
// (a ring of legs has front and back ones there - they have no side neighbours to stay in order with).
int ProceduralMotionRig::leg_side(int p_leg) const {
    double widest = 0.0;
    for (const Leg &l : legs) widest = MAX(widest, Math::abs(l.home_local.x));
    double x = legs[p_leg].home_local.x;
    if (widest < 1e-4 || Math::abs(x) < 0.2 * widest) return 0;
    return x > 0.0 ? 1 : -1;
}

bool ProceduralMotionRig::landed_short(const Leg &p_leg, const Vector3 &p_ideal) const {
    return p_leg.landed_for != Vector3() && p_leg.landed_for.distance_to(p_ideal) < 0.04 &&
            p_leg.planted.distance_to(p_ideal) > 0.03;
}

bool ProceduralMotionRig::wants_step(int i, const Vector3 &ideal, int airborne) {
    Leg &leg = legs[i];
    int n = (int)legs.size();
    double d = leg.planted.distance_to(ideal);
    // Never lift more than half the legs: the rest hold the body up. Walls and ceilings keep more feet down.
    if (!surface_allowed) return false;
    int max_air = MAX(1, n / 2);
    if (surface == "wall")
        max_air = MIN(max_air, MAX(1, n - (int)num("wall_min_planted", 3)));
    else if (surface == "ceiling")
        max_air = MIN(max_air, MAX(1, n - (int)num("ceiling_min_planted", 3)));
    if (d < 0.03 || airborne >= max_air || landed_short(leg, ideal)) return false;
    // An over-stretched leg goes first. Just after a landing (land_recover_time) its gait partners that are
    // over-stretched too go with it (a running landing can leave all eight feet behind the
    // body, and one rescue step at a time is slow). Not at an ordinary run: there
    // the stretched legs go one at a time, or the middle legs cross.
    bool needy_partner = false;
    if (needy_leg >= 0 && needy_leg != i) {
        if (since_land > num("land_recover_time", 0.6) || legs[needy_leg].group != leg.group) return false;
        double s = hip_world(leg).distance_to(leg.planted) / MAX(leg.chain_length, 1e-4);
        if (s <= num("max_stretch", 0.93)) return false;
        needy_partner = true;
    }
    if (needy_leg == i || needy_partner) {
        leg.recover = true;
        return true;
    }
    bool in_turn = leg.group == turn_group;
    double delay = leg.delay * eff_duration / MAX(num("step_duration", 0.22) * style_time(), 0.01);
    Skeleton3D *skeleton = get_skeleton();
    Vector3 hip = skeleton->get_global_transform().xform(skeleton->get_bone_global_pose(leg.root_bone).origin);
    double reach = hip.distance_to(leg.planted);
    double stretch = reach / leg.chain_length;
    double fold = reach / leg.rest_reach;
    double max_stretch = num("max_stretch", 0.93);
    double min_fold = num("min_fold", 0.8);
    // One regular step per leg per turn: at a run a leg that lands early could step again while its partners are
    // still in the air, so its group's turn never ends and the other trot diagonal only gets rescue steps.
    // Over-stretched or folded legs still step.
    bool fresh = leg.stepped_turn != turn_serial;
    if (in_turn &&
            ((fresh && d > eff_threshold && clock - turn_started >= delay) || stretch > max_stretch ||
                    fold < min_fold)) {
        leg.stepped_turn = turn_serial;
        return true;
    }
    // Crowded (middle legs crossing at a run): a foot left behind until it nearly reaches the foot of the leg
    // behind it on its side steps now, before they cross.
    bool crowded = false;
    if (flag("keep_leg_order", false)) {
        Transform3D inv = host->get_global_transform().affine_inverse();
        double z = inv.xform(leg.planted).z;
        int side = leg_side(i);
        for (int j = 0; j < n && side != 0; j++) {
            const Leg &lj = legs[j];
            if (j == i || lj.held || lj.stepping || leg_side(j) != side) continue;
            if (lj.home_local.z >= leg.home_local.z - 0.02) continue;  // only the legs behind it
            double gap = MAX(0.25 * Math::abs(lj.home_local.z - leg.home_local.z), 0.03);
            if (z < inv.xform(lj.planted).z + gap) crowded = true;
        }
    }
    // Emergency (shoved, sudden stop or turn): out of turn, keeping at least half the legs down.
    bool extreme = stretch > 0.985 || fold < min_fold * 0.8 || d > recover_threshold || (crowded && d > 0.03);
    if (extreme && airborne < max_air) {
        leg.recover = true;
        return true;
    }
    return false;
}

void ProceduralMotionRig::update_sway(double delta) {
    double gain = num("sway_gain", 0.04);
    double stiffness = num("sway_stiffness", 60.0) * style_follow();
    double damping = num("sway_damping", 9.0) * style_follow();
    Vector3 accel = (velocity - prev_velocity) / MAX(delta, 1e-5);
    prev_velocity = velocity;
    // Changes only: a
    // steady curve pulls sideways all the time (v^2/r, growing with speed squared), and Sway would take that for a
    // shove - lean even with Turn Lean 0. Sway feels the acceleration minus its ~0.25 s average, so a shove or a hard
    // stop still swings the body but a steady curve or a steady push settles to none. Averaged in the host's own frame:
    // in a circle the pull turns with the creature, and a world-frame average lags it.
    Vector3 a_local = host->get_global_basis().inverse().xform(accel);
    accel_avg = accel_avg.lerp(a_local, 1.0 - Math::exp(-delta / 0.25));
    a_local -= accel_avg;
    a_local.y = 0.0;
    sway_vel += (-a_local * gain * stiffness - sway * stiffness - sway_vel * damping) * delta;
    sway += sway_vel * delta;
    sway = sway.limit_length(0.12 + 0.08 * flinch);
}

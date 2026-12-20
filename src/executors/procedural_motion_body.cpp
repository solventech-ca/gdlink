// ProceduralMotionRig, continued (see procedural_motion_executor.cpp for the overview).
// Body and legs after the step decisions: body settle and tilt, rest, pole aim and leg collision.

#include "procedural_motion_internal.h"

using namespace godot;

// Body height and tilt from the planted feet, gait rock, sway and turn lean.
void ProceduralMotionRig::settle_body(double delta) {
    int n = (int)legs.size();
    Transform3D inv = host->get_global_transform().affine_inverse();
    double rise = 0.0, front = 0.0, back = 0.0, left = 0.0, right = 0.0;
    int n_front = 0, n_back = 0, n_left = 0, n_right = 0;
    double span_z = 0.0, span_x = 0.0;
    for (const Leg &l : legs) {
        double dy = inv.xform(l.planted).y - l.home_local.y;
        rise += dy / n;
        if (l.home_local.z > 0.0) {
            front += dy;
            n_front++;
        } else {
            back += dy;
            n_back++;
        }
        if (l.home_local.x > 0.0) {
            left += dy;
            n_left++;
        } else {
            right += dy;
            n_right++;
        }
        span_z = MAX(span_z, Math::abs(l.home_local.z) * 2.0);
        span_x = MAX(span_x, Math::abs(l.home_local.x) * 2.0);
    }
    double fb = (n_front ? front / n_front : 0.0) - (n_back ? back / n_back : 0.0);
    double lr = (n_left ? left / n_left : 0.0) - (n_right ? right / n_right : 0.0);
    double pitch = span_z > 1e-4 ? -Math::atan2(fb, span_z) : 0.0;
    double roll = span_x > 1e-4 ? Math::atan2(lr, span_x) : 0.0;
    // Body Orient: Feet = the body leans to a plane fitted through the feet, so it rolls onto a
    // wall as the feet climb it and stays put when the host's own up flips; Ray = the body follows the host (whose up
    // comes from the graph's Ray/Gravity bricks), only tipped by foot heights; Blend = a mix.
    String orient = text("body_orient", "Feet");
    double feet_w = orient == "Ray" ? 0.0 : (orient == "Blend" ? CLAMP(num("orient_blend", 0.5), 0.0, 1.0) : 1.0);
    pitch *= 1.0 - feet_w;
    roll *= 1.0 - feet_w;

    String gait = text("gait", "Trot");
    double swing_lift = num("swing_lift", 0.0);
    double swing_pitch = num("swing_pitch_degrees", 0.0);
    if (swing_lift <= 0.0 && gait == "Gallop") swing_lift = 0.03;
    if (swing_pitch <= 0.0 && gait == "Gallop") swing_pitch = 7.0;
    if (swing_lift <= 0.0 && gait == "Bound") swing_lift = 0.02;
    if (swing_pitch <= 0.0 && gait == "Bound") swing_pitch = 4.0;
    double lift = 0.0, rock = 0.0;
    for (const Leg &l : legs) {
        if (!l.stepping) continue;
        double arc = Math::sin(Math::PI * l.step_t) / n;
        lift += arc;
        rock += l.home_local.z > 0.0 ? arc : -arc;
    }

    // Turn lean: lean into the turn and shift toward its inside; negative = fall outside (goofy).
    Vector3 up = host->get_global_basis().get_column(1).normalized();
    double yaw_rate = angular_velocity.dot(up);  // + = turning left (counter-clockwise seen from above)
    turn_lean_angle = -Math::deg_to_rad(num("turn_lean", 6.0)) * yaw_rate;  // smoothed with the tilt below

    Transform3D want = body_rest;
    bool follow_feet = action.is_empty() || action == "windup" || action == "land" || action.begins_with("attack_");
    if (!follow_feet) {
        rise = 0.0;
        pitch = 0.0;
        roll = 0.0;
    }
    if (action.begins_with("attack_")) {
        // The front feet are lifted on purpose: only the attack's own rear pitch tilts the body.
        rise = 0.0;
        pitch = 0.0;
        roll = 0.0;
    }
    if (flinch > 0.0) flinch = MAX(0.0, flinch - delta * 3.0);
    double flinch_drop = flinch > 0.0 ? Math::sin(Math::PI * (1.0 - flinch)) * 0.05 : 0.0;  // quick drop and back
    want.origin.y += rise + lift * swing_lift * n / 2.0 - crouch - flinch_drop;
    pitch -= rear_pitch;
    want.origin += jump_local * windup_shift;
    if (action == "windup" && crouch_total > 1e-4) {
        // Tip away from the jump: nose up for forward, tail up for back, roll for sideways.
        double tip = 0.25 * crouch / crouch_total * Math::deg_to_rad(8.0);
        pitch -= tip * jump_local.z;
        roll += tip * jump_local.x;
    }
    want.origin += sway;
    double hang = surface == "wall" ? num("wall_hang", 0.03) : (surface == "ceiling" ? num("ceiling_sag", 0.05) : 0.0);
    if (hang > 0.0 && action.is_empty()) {
        Node3D *body_parent = Object::cast_to<Node3D>(body->get_parent());
        Basis to_local = body_parent ? body_parent->get_global_basis().inverse() : Basis();
        want.origin += to_local.xform(Vector3(0, -1, 0)) * hang;  // the body hangs toward world gravity
    }
    want.origin.x += num("turn_shift", 0.03) * yaw_rate;
    pitch -= rock * Math::deg_to_rad(swing_pitch) * n / 2.0;
    roll += turn_lean_angle;
    want.basis = Basis::from_euler(Vector3(pitch, 0.0, roll)) * body_rest.basis;
    want.basis = Basis::from_euler(Vector3(sway.z * 1.5, 0.0, -sway.x * 1.5)) * want.basis;  // regain balance
    if (feet_w > 0.0 && follow_feet && !action.begins_with("attack_")) {
        Vector3 feet_up = feet_plane_normal();
        Node3D *body_parent = Object::cast_to<Node3D>(body->get_parent());
        if (feet_up != Vector3() && body_parent) {
            Quaternion lean_world(up, feet_up);  // host up -> feet plane normal (shortest arc)
            lean_world = Quaternion().slerp(lean_world, feet_w);
            Basis pb = body_parent->get_global_basis().orthonormalized();
            want.basis = (pb.inverse() * Basis(lean_world) * pb) * want.basis;
        }
    }
    double k = 1.0 - Math::exp(-num("body_follow", 10.0) * style_follow() * delta);
    // Attacks are fast, deliberate poses: the body follows them tightly so Rear Pitch is reached.
    double tilt_rate = action.begins_with("attack_") ? MAX(num("tilt_follow", 6.0), 30.0)
                                                     : num("tilt_follow", 6.0) * style_follow();
    double kt = 1.0 - Math::exp(-tilt_rate * delta);
    Transform3D b = body->get_transform();
    b.origin = b.origin.lerp(want.origin, k);
    Node3D *body_parent = Object::cast_to<Node3D>(body->get_parent());
    if (feet_w > 0.0 && follow_feet && body_parent) {
        // Feet/Blend ease the body's rotation in world space: when the host's own up flips (a Gravity brick snapping
        // to a wall), the body keeps its world pose and turns at the Tilt Follow rate instead of being carried along.
        Quaternion pq = body_parent->get_global_basis().orthonormalized().get_rotation_quaternion();
        Quaternion cur = body_world_valid ? body_world_q : pq * b.basis.get_rotation_quaternion();
        // ... with a turn-rate cap, so a foot stepping onto a new surface (the plane target jumps) still turns
        // smoothly.
        Quaternion goal = pq * want.basis.get_rotation_quaternion();
        double gap = cur.angle_to(goal);
        // ... and keeps pace with the creature (a 3x stress test: the body was still rolling onto the wall when
        // the front feet were already up it, and a front leg reached through the wall): at least a quarter turn in
        // the time it travels one leg length, so fast movers turn as fast as their feet cross the corner.
        double leg = 0.0;
        for (const Leg &l : legs) leg += l.chain_length / legs.size();
        // Leg lengths per second, smoothed over ~0.25 s: sustained speed counts, the corner's own velocity spike does
        // not.
        double pace_now = (velocity - up * velocity.dot(up)).length() / MAX(leg, 0.01);
        pace_smooth += (pace_now - pace_smooth) * MIN(1.0, delta * 4.0);
        double pace = pace_smooth;
        double rate = MAX(tilt_rate, 3.0 * pace);
        double kw = 1.0 - Math::exp(-rate * delta);
        double max_deg = MAX(num("tilt_max_speed", 120.0) * style_follow(), 1.2 * 90.0 * pace);
        double max_turn = Math::deg_to_rad(max_deg) * delta;
        double f = gap > 1e-6 ? MIN(kw, max_turn / gap) : 1.0;
        body_world_q = cur.slerp(goal, f).normalized();
        body_world_valid = true;
        b.basis = Basis(pq.inverse() * body_world_q).scaled(body_rest.basis.get_scale());
    } else {
        body_world_valid = false;
        b.basis = Basis(b.basis.get_rotation_quaternion().slerp(want.basis.get_rotation_quaternion(), kt))
                          .scaled(body_rest.basis.get_scale());
    }
    body->set_transform(b);
}

// Normal of the plane through the feet (Newell's method over the feet in order round the body), on the host's up
// side; zero when the feet are too few or too close to define a plane.
Vector3 ProceduralMotionRig::feet_plane_normal() const {
    int n = (int)legs.size();
    if (n < 3) return Vector3();
    std::vector<int> order(n);
    for (int i = 0; i < n; i++) order[i] = i;
    std::sort(order.begin(), order.end(), [this](int a, int b) {
        return Math::atan2(legs[a].home_local.x, legs[a].home_local.z) <
                Math::atan2(legs[b].home_local.x, legs[b].home_local.z);
    });
    Vector3 nrm;
    for (int k = 0; k < n; k++) {
        const Vector3 &p = legs[order[k]].planted;
        const Vector3 &q = legs[order[(k + 1) % n]].planted;
        nrm += Vector3((p.y - q.y) * (p.z + q.z), (p.z - q.z) * (p.x + q.x), (p.x - q.x) * (p.y + q.y));
    }
    if (nrm.length() < 1e-6) return Vector3();
    nrm = nrm.normalized();
    Vector3 up = host->get_global_basis().get_column(1).normalized();
    return nrm.dot(up) < 0.0 ? -nrm : nrm;
}

// Not walking (no Walk tick for 2 frames): legs and body ease back to their rest pose over ~0.2 s.
void ProceduralMotionRig::rest_tick(double delta) {
    if (inactive_k >= 1.0) return;
    inactive_k = MIN(1.0, inactive_k + delta / 0.2);
    double k = smoothstep01(0.0, 1.0, inactive_k);
    Node3D *parent = nullptr;
    for (Leg &l : legs) {
        parent = Object::cast_to<Node3D>(l.target->get_parent());
        Vector3 rest_world =
                parent ? parent->get_global_transform().xform(l.target_rest_local.origin) : l.target_rest_local.origin;
        l.target->set_global_position(l.target->get_global_position().lerp(rest_world, k));
        l.planted = l.target->get_global_position();
        l.stepping = false;
        if (inactive_k >= 1.0) {
            l.target->set_as_top_level(false);
            l.target->set_transform(l.target_rest_local);
        }
    }
    Transform3D b = body->get_transform();
    b.origin = b.origin.lerp(body_rest.origin, k);
    b.basis = Basis(b.basis.get_rotation_quaternion().slerp(body_rest.basis.get_rotation_quaternion(), k))
                      .scaled(body_rest.basis.get_scale());
    body->set_transform(b);
    last_pos = host->get_global_position();
    last_basis = host->get_global_basis().orthonormalized();
    velocity = Vector3();
    prev_velocity = Vector3();
    sway = Vector3();
    sway_vel = Vector3();
    accel_avg = Vector3();
}

// Pole aim: each leg's root bone yaws about its parent's up so the leg's rest bending plane contains the foot
// target (Blender pole-target behaviour); the hinged joints then solve without twisting the leg.
void ProceduralMotionRig::aim_poles() {
    if (!flag("pole_aim", true)) return;
    Skeleton3D *skeleton = get_skeleton();
    Transform3D sk_inv = skeleton->get_global_transform().affine_inverse();
    for (const Leg &l : legs) {
        int ri = l.root_bone;
        int pi = skeleton->get_bone_parent(ri);
        Transform3D parent_g = pi >= 0 ? skeleton->get_bone_global_pose(pi) : Transform3D();
        Transform3D rest_g = parent_g * skeleton->get_bone_rest(ri);
        Vector3 up = parent_g.basis.get_column(1).normalized();
        Vector3 hip = rest_g.origin;
        Vector3 tgt = sk_inv.xform(l.target->get_global_position());
        Transform3D parent_rest_g = pi >= 0 ? skeleton->get_bone_global_rest(pi) : Transform3D();
        Vector3 rest_tip = (parent_g * parent_rest_g.affine_inverse() * skeleton->get_bone_global_rest(l.end_bone))
                                   .xform(Vector3(0, l.tip_length, 0));
        Vector3 a = rest_tip - hip;
        Vector3 b = tgt - hip;
        a -= up * a.dot(up);
        b -= up * b.dot(up);
        if (a.length() < 1e-4 || b.length() < 1e-4) continue;
        double yaw = a.signed_angle_to(b, up);
        // A foot target nearly straight below the hip (a foothold at a ledge's edge, the feet on a narrow top) has no
        // meaningful heading: the yaw could swing the leg's bending plane round and fold the leg into the body.
        // Ease the yaw out as the target comes in under the hip.
        double reach = MAX(l.rest_reach, 1e-3);
        double k = CLAMP((b.length() / reach - 0.15) / 0.25, 0.0, 1.0);
        yaw *= k * k * (3.0 - 2.0 * k);
        Basis turned = Basis(up, yaw) * rest_g.basis;
        // Pole Outward: a leg behind the body's centre turns about its hip -> foot line so its knee bows away from the
        // body's middle, around the abdomen instead of past it.
        double outward = Math::deg_to_rad(num("pole_outward", 0.0));
        if (outward != 0.0 && l.home_local.z < 0.0 && (tgt - hip).length() > 1e-4) {
            Vector3 axis = (tgt - hip).normalized();
            Vector3 side = Vector3(hip.x >= 0.0 ? 1.0 : -1.0, 0.0, 0.0);
            double s = axis.cross(up).dot(side) >= 0.0 ? 1.0 : -1.0;
            turned = Basis(axis, outward * s) * turned;
        }
        Transform3D g(turned, hip);
        skeleton->set_bone_pose_rotation(ri, (parent_g.affine_inverse() * g).basis.get_rotation_quaternion());
    }
}

// A leg segment a -> b crossing a surface: the surface normal where it enters and how far the segment reaches
// behind that surface along the normal (its far end, or where it leaves again). Within a millimetre does not count
// (a foot tip resting on its foothold, 2 mm out) - a joint left just inside would hide the rest of the leg from rays.
bool ProceduralMotionRig::segment_clip(
        const Vector3 &a, const Vector3 &b, Vector3 *r_normal, double *r_depth, bool *r_start_inside) {
    // A hit right at a (a knee resting on a wall face) still counts: the depth is measured along the surface normal.
    // From inside a mesh a ray sees no faces (no back faces), so a segment that starts inside is seen from b, and it
    // is a (r_start_inside) that has to come out.
    *r_start_inside = false;
    Vector3 h1, n1;
    if (!cast_ray(a, b, &h1, &n1)) {
        Vector3 h2, n2;
        if (!cast_ray(b, a, &h2, &n2)) return false;
        double back = -(a - h2).dot(n2);
        if (back < 0.001) return false;
        *r_normal = n2;
        *r_depth = back;
        *r_start_inside = true;
        return true;
    }
    double depth = -(b - h1).dot(n1);
    Vector3 h2, n2;
    if (cast_ray(b, a, &h2, &n2) && h2.distance_to(h1) > 1e-3) depth = MAX(depth, -(h2 - h1).dot(n1));
    if (depth < 0.001) return false;
    *r_normal = n1;
    *r_depth = depth;
    return true;
}

// A segment whose two ends rest on two faces of a block (ankle on the top, tip on the front) cuts through the edge
// between them, and rays cast from points on a surface see nothing. Points along it are judged from the hip, which is
// always outside: r_point is the deepest one found behind a surface.
bool ProceduralMotionRig::segment_cut(
        const Vector3 &hip, const Vector3 &a, const Vector3 &b, Vector3 *r_normal, double *r_depth, Vector3 *r_point) {
    bool found = false;
    for (double f : { 0.25, 0.5, 0.75 }) {
        Vector3 p = a.lerp(b, f);
        Vector3 n;
        double d = 0.0;
        bool start_inside = false;
        if (!segment_clip(hip, p, &n, &d, &start_inside) || start_inside) continue;
        if (!found || d > *r_depth) {
            found = true;
            *r_normal = n;
            *r_depth = d;
            *r_point = p;
        }
    }
    return found;
}

// Turns bone p_bone about its own origin so that the world direction p_from_dir becomes p_to_dir (shortest arc).
void ProceduralMotionRig::swing_bone(int p_bone, const Vector3 &p_from_dir, const Vector3 &p_to_dir) {
    Skeleton3D *skeleton = get_skeleton();
    Basis sk_inv = skeleton->get_global_transform().basis.inverse();
    Vector3 f = sk_inv.xform(p_from_dir).normalized();
    Vector3 t = sk_inv.xform(p_to_dir).normalized();
    if (f.length() < 1e-6 || t.length() < 1e-6) return;
    Vector3 axis = f.cross(t);
    if (axis.length() < 1e-6) return;
    Basis turn(axis.normalized(), f.angle_to(t));
    Transform3D g = skeleton->get_bone_global_pose(p_bone);
    int pi = skeleton->get_bone_parent(p_bone);
    Transform3D parent_g = pi >= 0 ? skeleton->get_bone_global_pose(pi) : Transform3D();
    Basis local = parent_g.basis.orthonormalized().inverse() * (turn * g.basis.orthonormalized());
    skeleton->set_bone_pose_rotation(p_bone, local.get_rotation_quaternion());
}

void ProceduralMotionRig::collide_legs() {
    if (!flag("leg_collision", true)) return;
    Skeleton3D *skeleton = get_skeleton();
    if (!skeleton) return;
    Transform3D skx = skeleton->get_global_transform();
    // Range (each leg casts dozens of rays a tick): the legs of a creature far from the camera are a few pixels tall,
    // so it is not worth the rays.
    double range = num("leg_collision_range", 15.0);
    if (range > 0.0) {
        Viewport *vp = skeleton->get_viewport();
        Camera3D *cam = vp ? vp->get_camera_3d() : nullptr;
        if (cam && cam->get_global_position().distance_to(skx.origin) > range) {
            for (Leg &l : legs) l.push_off.clear();  // out of range: no stale push when it comes back
            return;
        }
    }
    // Standing still with every leg clean last time: the IK pose is the same, so is the answer (re-checked when the
    // feet are probed again).
    bool unchanged = legs_clean && idle_ticks > 1;
    if (!unchanged) legs_clean = true;
    double margin = MAX(num("leg_radius", 0.01), 0.0);
    for (Leg &l : legs) {
        std::vector<int> chain;
        for (int b = l.end_bone; b >= 0; b = skeleton->get_bone_parent(b)) {
            chain.insert(chain.begin(), b);
            if (b == l.root_bone) break;
        }
        if (chain.empty() || chain.front() != l.root_bone) continue;
        std::vector<Quaternion> ik_rot;
        ik_rot.reserve(chain.size());
        for (int b : chain) ik_rot.push_back(skeleton->get_bone_pose_rotation(b));
        // Re-aim at where the IK put the tip (its target may not be ours: a graph can retarget a leg).
        Vector3 target = skx.xform(skeleton->get_bone_global_pose(l.end_bone).xform(Vector3(0, l.tip_length, 0)));
        // Warm start (no wiggle on a thin rim): the IK solves from the rest pose each frame, so
        // on a thin edge it puts a knee ~10 cm into the surface every frame, and pushing it out from scratch picks a
        // different segment to swing from one frame to the next - the leg flicks between two pushed-out poses. Last
        // frame's push (per bone, on top of the IK's pose) is put back first, relaxing 40% a frame, and only what still
        // clips is pushed: the push follows the leg instead of being re-found. The fast relax matters: a push carried
        // for long (10% a frame) went stale as the body swung over a corner onto a wall and, sitting on top of the IK
        // outside its joint limits, folded a back leg into the body.
        int64_t frame = (int64_t)Engine::get_singleton()->get_physics_frames();
        if (l.push_off.size() == chain.size()) {
            // It relaxes only while the IK's own pose moves: a leg standing still keeps its push (no creep).
            double moved = 0.0;
            if (l.push_ik.size() == chain.size()) {
                for (size_t k = 0; k < chain.size(); k++) moved = MAX(moved, (double)l.push_ik[k].angle_to(ik_rot[k]));
            } else {
                moved = 1.0;
            }
            double keep = (frame != l.push_frame && !unchanged && moved > 0.002) ? 0.6 : 1.0;
            for (size_t k = 0; k < chain.size(); k++) {
                Quaternion off = Quaternion().slerp(l.push_off[k], keep);
                skeleton->set_bone_pose_rotation(chain[k], (off * ik_rot[k]).normalized());
            }
        } else {
            l.push_off.clear();
        }
        l.push_frame = frame;
        l.push_ik = ik_rot;
        if (unchanged) continue;
        bool touched = false;  // a clean leg on the first look needs no sweep (it would cast the same rays again)
        for (int iter = 0; iter < 4; iter++) {
            std::vector<Vector3> pts;
            pts.reserve(chain.size());
            for (int b : chain) pts.push_back(skx.xform(skeleton->get_bone_global_pose(b).origin));
            pts.push_back(skx.xform(skeleton->get_bone_global_pose(l.end_bone).xform(Vector3(0, l.tip_length, 0))));
            int k = 0;
            Vector3 n;
            double depth = 0.0;
            bool start_inside = false;
            Vector3 cut;
            bool cutting = false;
            for (; k < (int)chain.size(); k++) {
                if (segment_clip(pts[k], pts[k + 1], &n, &depth, &start_inside)) break;
                // A joint sitting exactly on a face hides what lies past it from rays cast there; the hip is always
                // outside, so the line from the hip tells whether the next joint is behind a surface.
                if (k > 0 && segment_clip(pts[0], pts[k + 1], &n, &depth, &start_inside) && !start_inside) break;
                start_inside = false;
                if (k > 0 && segment_cut(pts[0], pts[k], pts[k + 1], &n, &depth, &cut)) {
                    cutting = true;
                    break;
                }
            }
            if (k == (int)chain.size()) break;
            touched = true;
            legs_clean = false;
            // Swing the bone whose far end is inside (the clipping bone, or the one above it when the segment starts
            // inside) so that end comes out along the surface normal, then let each bone below it point the foot back
            // at its target (one CCD pass) - the next round checks what that changed.
            if (start_inside) {
                if (k == 0) break;  // the hip itself is inside: nothing in the leg can fix that
                k--;
            }
            Vector3 moved = cutting ? cut : pts[k + 1];
            swing_bone(chain[k], moved - pts[k], moved + n * (depth + margin) - pts[k]);
            for (int j = k + 1; j < (int)chain.size(); j++) {
                Vector3 joint = skx.xform(skeleton->get_bone_global_pose(chain[j]).origin);
                Vector3 tip = skx.xform(skeleton->get_bone_global_pose(l.end_bone).xform(Vector3(0, l.tip_length, 0)));
                swing_bone(chain[j], tip - joint, target - joint);
            }
        }
        // A target that cannot be reached without crossing a surface (a foothold just over an edge): staying out of
        // the world wins over touching the target - push each segment out in turn, hip to tip, without re-aiming.
        for (int sweep = 0; touched && sweep < 2; sweep++) {
            bool clean = true;
            for (int k = 0; k < (int)chain.size(); k++) {
                Vector3 a = skx.xform(skeleton->get_bone_global_pose(chain[k]).origin);
                Vector3 b = k + 1 < (int)chain.size()
                        ? skx.xform(skeleton->get_bone_global_pose(chain[k + 1]).origin)
                        : skx.xform(skeleton->get_bone_global_pose(l.end_bone).xform(Vector3(0, l.tip_length, 0)));
                Vector3 n;
                double depth = 0.0;
                bool start_inside = false;
                Vector3 moved = b;
                if (!segment_clip(a, b, &n, &depth, &start_inside)) {
                    Vector3 hip = skx.xform(skeleton->get_bone_global_pose(chain[0]).origin);
                    if (k == 0) continue;
                    if (!segment_clip(hip, b, &n, &depth, &start_inside) || start_inside) {
                        start_inside = false;
                        if (!segment_cut(hip, a, b, &n, &depth, &moved)) continue;
                    }
                }
                clean = false;
                if (!start_inside) {
                    swing_bone(chain[k], moved - a, moved + n * (depth + margin) - a);
                } else if (k > 0) {
                    Vector3 up_joint = skx.xform(skeleton->get_bone_global_pose(chain[k - 1]).origin);
                    swing_bone(chain[k - 1], a - up_joint, a + n * (depth + margin) - up_joint);
                }
            }
            if (clean) break;
        }
        // The push this frame, per bone, for the next frame's warm start (none once the leg is back on its IK pose).
        double push_total = 0.0;
        std::vector<Quaternion> offs;
        for (size_t k = 0; k < chain.size(); k++) {
            Quaternion off = (skeleton->get_bone_pose_rotation(chain[k]) * ik_rot[k].inverse()).normalized();
            if (off.w < 0.0) off = -off;
            push_total += off.get_angle();
            offs.push_back(off);
        }
        if (push_total > 1e-3)
            l.push_off = offs;
        else
            l.push_off.clear();
    }
}

void ProceduralMotionCollide::_process_modification_with_delta(double p_delta) {
    if (rig && rig->ready_ok && rig->host) rig->collide_legs();
}

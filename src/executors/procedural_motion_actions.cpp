// ProceduralMotionRig, continued (see procedural_motion_executor.cpp for the overview).
// Actions: jump, attack (fangs, lunge), take hit, and the per-frame action loop.

#include "procedural_motion_internal.h"

using namespace godot;

// Jump: wind-up (feet planted, body sinks and leans away from the jump), launch, then the "air" and
// "land" steps below. Anticipation grows with the jump; a running jump gets a short wind-up inside the stride.
bool ProceduralMotionRig::start_jump(const Dictionary &p_props) {
    if (!action.is_empty() || !ready_ok) return false;
    CharacterBody3D *cb = Object::cast_to<CharacterBody3D>(host);
    if (cb && !cb->is_on_floor()) return false;
    jump_settings = p_props;
    double height = MAX((double)p_props.get("jump_height", 0.3), 0.0);
    String dir = p_props.get("jump_direction", "Forward");
    Vector3 up = host->get_global_basis().get_column(1).normalized();
    Vector3 planar = velocity - up * velocity.dot(up);
    bool running = planar.length() > 0.25;
    if (dir == "Back")
        jump_local = Vector3(0, 0, -1);
    else if (dir == "Left")
        jump_local = Vector3(1, 0, 0);
    else if (dir == "Right")
        jump_local = Vector3(-1, 0, 0);
    else if (dir == "Velocity" && running) {
        Vector3 l = host->get_global_basis().inverse().xform(planar);
        l.y = 0.0;
        jump_local = l.normalized();
    } else
        jump_local = Vector3(0, 0, 1);
    double windup = (double)p_props.get("windup_time", -1.0);
    windup_total = windup >= 0.0 ? windup : (0.3 + 1.0 * height) * style_time();
    if (running && windup < 0.0 && (bool)p_props.get("running_blend", true)) windup_total = MIN(windup_total, 0.15);
    windup_total = MAX(windup_total, 0.0);
    double depth = (double)p_props.get("crouch_depth", -1.0);
    crouch_total = (depth >= 0.0 ? depth : 0.08 + 0.12 * height) * CLAMP(windup_total / 0.45, 0.35, 1.0);
    for (Leg &l : legs) {
        if (l.stepping) {
            l.stepping = false;
            l.from = l.planted;
            l.to = foot_ground(l, l.planted);
        } else {
            l.from = l.planted;
            l.to = l.planted;
        }
    }
    action = "windup";
    act_t = 0.0;
    return true;
}

// Fangs (Attack, Fang Bones e.g. "fang.L,fang.R"): open while rearing, snap shut on the strike, by Bite Angle degrees
// about each bone's own X axis from its rest pose.
void ProceduralMotionRig::pose_fangs() {
    String list = attack_settings.get("fang_bones", "");
    if (list.is_empty()) return;
    Skeleton3D *skeleton = get_skeleton();
    double angle = Math::deg_to_rad((double)attack_settings.get("bite_angle", 25.0)) * bite_k;
    PackedStringArray names = list.split(",", false);
    for (int i = 0; i < names.size(); i++) {
        int b = skeleton->find_bone(names[i].strip_edges());
        if (b < 0) continue;
        Quaternion rest = skeleton->get_bone_rest(b).basis.get_rotation_quaternion();
        skeleton->set_bone_pose_rotation(b, rest * Quaternion(Vector3(1, 0, 0), angle));
    }
}

// Attack lunge (toward the prey and back, on any surface): the host's velocity
// along its own forward, flat to its up (floor, wall or ceiling alike). p_hop >= 0 sets the speed off the surface
// (once, as a hop starts); a negative p_hop leaves it to gravity, which brings the creature back onto its surface.
void ProceduralMotionRig::attack_lunge(double p_along, double p_hop) {
    CharacterBody3D *cb = Object::cast_to<CharacterBody3D>(host);
    if (!cb) return;
    Basis b = host->get_global_basis().orthonormalized();
    Vector3 up = b.get_column(1);
    Vector3 fwd = b.get_column(2);
    fwd = (fwd - up * fwd.dot(up)).normalized();
    Vector3 v = cb->get_velocity();
    v -= fwd * v.dot(fwd);
    if (p_hop >= 0.0) v -= up * v.dot(up);
    cb->set_velocity(v + fwd * p_along + up * MAX(p_hop, 0.0));
}

bool ProceduralMotionRig::start_attack(const Dictionary &p_props) {
    if (!action.is_empty() || !ready_ok) return false;
    attack_settings = p_props;
    for (Leg &l : legs) {
        if (l.stepping) {
            l.stepping = false;
            l.planted = foot_ground(l, l.planted);
        }
        l.from = l.planted;
    }
    jump_local = Vector3(0, 0, 1);
    action = "attack_rear";
    act_t = 0.0;
    return true;
}

// Knocked away from p_from_dir (world, pointing from the attacker to us) by p_strength m/s of shove; the body
// flinches and the legs stagger to catch it through normal recovery stepping.
void ProceduralMotionRig::take_hit(const Vector3 &p_from_dir, double p_strength) {
    if (!ready_ok || p_from_dir.length_squared() < 1e-8) return;
    Vector3 local = host->get_global_basis().inverse().xform(p_from_dir.normalized());
    local.y = 0.0;
    if (local.length_squared() < 1e-8) local = Vector3(0, 0, -1);
    sway_vel += local.normalized() * p_strength;
    flinch = 1.0;
}

void ProceduralMotionRig::action_tick(double delta) {
    act_t += delta;
    clock += delta;
    land_dip_time = 0.0;   // any action ends a walking landing's dip (a landing on the move starts a new one below)
    CharacterBody3D *cb = Object::cast_to<CharacterBody3D>(host);
    Transform3D xf = host->get_global_transform();
    Vector3 up = xf.basis.get_column(1).normalized();
    double land_crouch = (double)jump_settings.get("land_crouch", num("land_crouch", 0.06));
    double land_time = MAX((double)jump_settings.get("land_time", num("land_time", 0.35)) * style_time(), 0.01);

    // On a line the thread pulls at the spinneret: a body-gravity DynaBones chain there (an abdomen) hangs along the
    // line toward its anchor instead of falling with the body's up.
    if (action == "web" || action == "web_land") {
        Vector3 spin_at_w = host->get_global_transform().xform(
                Vector3(web_settings.get("spinneret_offset", Vector3(0, 0.05, -0.12))));
        Vector3 pull = web_anchor - spin_at_w;
        if (pull.length() > 1e-3) host->set_meta("_gdlink_line_pull", pull.normalized());
    } else if (host->has_meta("_gdlink_line_pull")) {
        host->remove_meta("_gdlink_line_pull");
    }
    if (action == "web" || action == "web_land") {
        if (cb) cb->set_velocity(Vector3());  // the thread holds the body; physics must not pull it this frame
        // Gravity mode Surface must not pull a creature on a line toward the wall it hangs beside (nor after a Cut).
        if (action == "web") host->set_meta("_gdlink_force_air", true);
        double descend = MAX((double)web_settings.get("descend_speed", 0.45), 0.0);
        double upright_h = MAX((double)web_settings.get("upright_height", 0.45), 0.06);
        double touch_gap = MAX((double)web_settings.get("touch_gap", 0.12), 0.0);
        if (action == "web") {
            // Body height above the floor where the pendulum really holds it (swung out it hangs higher than the line
            // is long - a creature caught mid-jump hangs well to the side of its anchor).
            double height = web_anchor.y - web_length * Math::cos(web_sway.x) * Math::cos(web_sway.y) - web_floor;
            // ...of the body, not the end of the line (else the front legs crumple under the face): with the Spinneret
            // at the abdomen tip the body hangs ~0.5 m below the line's end, so measured at the line the landing began
            // with the face already on the floor.
            Vector3 spin_at = web_settings.get("spinneret_offset", Vector3(0, 0.05, -0.12));
            height -= host->get_global_basis().xform(spin_at).y;
            if (web_mode == "lower" && height > 0.02)
                web_length += descend * delta * CLAMP(height / 0.3, 0.25, 1.0);  // slows near the floor
            else if (web_mode == "climb")
                web_length = MAX(web_length - web_climb_speed * delta, 0.15);  // reels back up the line
            // Damped pendulum on the thread and a slow back-and-forth spin about it.
            double w0 = Math::sqrt(9.8 / MAX(web_length, 0.1));
            web_sway_v +=
                    (-web_sway * w0 * w0 - web_sway_v * MAX((double)web_settings.get("swing_damping", 0.6), 0.0)) *
                    delta;  // Swing Damping: air drag
            web_sway += web_sway_v * delta;
            double spin = Math::sin(act_t * 0.9) * 0.6;
            double reach = 0.0;
            for (const Leg &l : legs) reach = MAX(reach, l.rest_reach);
            double touch_h = MAX(reach * 0.9, 0.05);  // feet start reaching for the floor from this height
            web_up_k = smoothstep01(upright_h, touch_h, height);
            Vector3 dir = Vector3(
                    Math::sin(web_sway.y), -Math::cos(web_sway.x) * Math::cos(web_sway.y), Math::sin(web_sway.x))
                                  .normalized();
            Vector3 pos = web_anchor + dir * web_length;
            // Hanging: thread at the rear, nose down (front = world down); upright: normal stance.
            // Hanging: front (+Z) points down, back (+Y) faces web_back; upright: back up, front toward web_back
            // (it walks away from the wall it dropped off). Both turn slowly about the thread.
            Basis spin_b(Vector3(0, 1, 0), spin);
            // Hanging along the thread, not straight down: held nose-down while the line swings out, the abdomen
            // would point away from the wire.
            // The front points down the line, the spin turns it about the line itself.
            Vector3 hz = dir.normalized();
            Vector3 hy = web_back - hz * web_back.dot(hz);
            hy = hy.length() > 1e-3 ? hy.normalized() : (Vector3(0, 0, 1) - hz * hz.z).normalized();
            Basis hang_basis(hy.cross(hz), hy, hz);
            Vector3 uz = web_back;
            Vector3 uy = Vector3(0, 1, 0);
            Basis up_basis(uy.cross(uz), uy, uz);
            Quaternion hang = Quaternion(Basis(hz, spin) * hang_basis);
            Quaternion upright = Quaternion(spin_b * up_basis);
            Basis b(hang.slerp(upright, web_up_k));
            Vector3 spin_off = web_settings.get("spinneret_offset", Vector3(0, 0.05, -0.12));
            Basis bs = b.scaled(host->get_global_basis().get_scale());
            // Righting itself near the floor turns the body about the spinneret, which lifted it (and the front feet
            // that had just touched) ~0.15 m: while lowering, pay out that much more line instead - the body never
            // rises.
            Vector3 body_at = pos - bs.xform(spin_off);
            if (act_t <= delta) web_body_y = body_at.y;
            if (web_mode == "lower" && web_up_k > 0.0 && body_at.y > web_body_y) {  // righting only, not a swing
                double rise = body_at.y - web_body_y;
                web_length += rise / MAX(-dir.y, 0.2);
                pos = web_anchor + dir * web_length;
                body_at = pos - bs.xform(spin_off);
            }
            web_body_y = body_at.y;
            host->set_global_transform(Transform3D(bs, body_at));  // spinneret at the end of the line
            Transform3D hx = host->get_global_transform();
            capture_tick(delta);
            // The silk leaves the rear; hind legs work the thread (reach back and up along it, alternating),
            // front legs reach down ahead and shape the landing. As it rights itself the front legs take stance first.
            // Leg Relax: 0 = stiff, held-out poses; 1 = knees bent in close, each leg
            // paddling on its own slow beat, the front legs feeling down for the floor.
            double relax = CLAMP((double)web_settings.get("leg_relax", 0.6), 0.0, 1.0);
            double reach_far =
                    touch_h + MAX((double)web_settings.get("reach_ahead", num("reach_ahead", 2.0)), 0.0) * reach;
            double reach_k = reach_far > touch_h ? smoothstep01(reach_far, touch_h, height) : 0.0;
            relax *= 1.0 - reach_k;  // reaching legs stop paddling
            for (size_t i = 0; i < legs.size(); i++) {
                Leg &l = legs[i];
                Vector3 h = l.home_local;
                double reach = MAX(l.rest_reach, 0.05);
                double beat = act_t * (2.0 + 0.37 * (double)i) + 1.7 * (double)i;
                Vector3 local;
                if (h.z <= 0.0) {
                    double pull = (0.03 + 0.02 * relax) * Math::sin(act_t * 6.0 + (h.x > 0.0 ? 0.0 : Math::PI));
                    double fold = 1.0 - 0.35 * relax;
                    // The back legs hold the wire (or appear to) behind the abdomen: just past the
                    // spinneret along the thread (the thread leaves toward this node's -Z while it hangs nose-down).
                    Vector3 spin_off = web_settings.get("spinneret_offset", Vector3(0, 0.05, -0.12));
                    // Beside the abdomen's tip, not on its centre line: held closer in and further back, the back
                    // legs run through the abdomen on the line.
                    Vector3 on_thread(h.x * 0.9, spin_off.y + 0.02, spin_off.z - reach * 0.2 * fold + pull);
                    local = on_thread.lerp(Vector3(h.x * 0.9, h.y + 0.06, h.z * 0.9), web_up_k);
                } else {
                    double fold = 1.0 - 0.45 * relax;
                    double feel = relax * reach * 0.12;
                    Vector3 reaching(h.x * (0.85 - 0.1 * relax) + feel * 0.5 * Math::cos(beat),
                            h.y + 0.02 + feel * 0.4 * Math::sin(beat * 0.7),
                            h.z + reach * 0.45 * fold + feel * (0.5 + 0.5 * Math::sin(beat)));
                    local = reaching.lerp(Vector3(h.x * 1.05, h.y - 0.02, h.z * 1.05), web_up_k);
                }
                l.planted = hx.xform(local);
                // Reach Ahead (the fore limbs stretch to catch the ground as it nears): within reach_ahead leg lengths
                // of the floor the front legs stretch toward the spot below where they will stand, more the closer it
                // is.
                if (h.z > 0.0 && reach_k > 0.0) {
                    Vector3 hip = hip_world(l);
                    Vector3 stand = Transform3D(Basis(upright), Vector3(pos.x, web_floor, pos.z)).xform(h);
                    Vector3 aim = Vector3(stand.x, web_floor, stand.z) - hip;
                    if (aim.length() > 1e-4) {
                        Vector3 stretched = hip + aim.normalized() * MIN(aim.length(), l.chain_length * 0.95);
                        l.planted = l.planted.lerp(stretched, reach_k);
                    }
                }
                if (!capture_phase.is_empty()) {
                    Vector3 cp;
                    double cw = capture_leg((int)i, hx, &cp);
                    l.planted = l.planted.lerp(cp, cw);
                }
                place_foot(l, l.planted);
            }
            if (height <= touch_h && web_up_k >= 0.999) {
                Basis ub = Basis(upright).scaled(host->get_global_basis().get_scale());
                host->set_global_transform(Transform3D(ub, pos - ub.xform(spin_off)));  // the body, not the line end
                // One foot, then the other, then the other two one by one - front legs first.
                int n = (int)legs.size();
                std::vector<int> order(n);
                for (int i = 0; i < n; i++) order[i] = i;
                std::sort(order.begin(), order.end(), [this](int a, int b) {
                    if (Math::abs(legs[a].home_local.z - legs[b].home_local.z) > 0.01)
                        return legs[a].home_local.z > legs[b].home_local.z;
                    return legs[a].home_local.x > legs[b].home_local.x;
                });
                web_order.assign(n, 0);
                for (int k = 0; k < n; k++) web_order[order[k]] = k;
                web_from.clear();
                for (Leg &l : legs) web_from.push_back(l.planted);
                action = "web_land";
                act_t = 0.0;
            }
        } else {
            bool all_down = true;
            // Lower the body the rest of the way, quickly once the first feet are down (they take its weight).
            Transform3D hx = host->get_global_transform();
            double above = hx.origin.y - web_floor;
            if (above > 0.0) {
                double rate = MAX(descend, 0.3) * (act_t > touch_gap ? 1.5 : 1.0);
                hx.origin.y = MAX(web_floor, hx.origin.y - rate * delta);
                host->set_global_transform(hx);
            }
            Transform3D home = hx;
            home.origin.y = web_floor;  // where the body will stand
            for (size_t i = 0; i < legs.size(); i++) {
                Leg &l = legs[i];
                double k = CLAMP((act_t - web_order[i] * touch_gap) / 0.12, 0.0, 1.0);
                Vector3 to = foot_ground(l, home.xform(l.home_local));
                // Reach: a short lift then a fast plant (ease-in), so each foot visibly touches down.
                double e = k * k;
                l.planted = web_from[i].lerp(to, e) + Vector3(0, Math::sin(Math::PI * k) * 0.02, 0);
                place_foot(l, l.planted);
                if (k < 1.0) all_down = false;
            }
            if (all_down && hx.origin.y <= web_floor + 1e-4) {
                plant_all_on_ground();
                land_prev_pos = host->get_global_position();
                land_impact = 0.0;  // lowered onto the floor on the line: no impact
                action = "land";
                act_t = 0.0;
                landed_tick = true;
                event_is_strike = false;
                crouch_total = 0.0;
            }
        }
        return;
    }

    if (action.begins_with("attack_")) {
        double rear_time = MAX((double)attack_settings.get("rear_time", 0.35) * style_time(), 0.01);
        double strike_time = MAX((double)attack_settings.get("strike_time", 0.09) * style_time(), 0.01);
        double recover_time = MAX((double)attack_settings.get("recover_time", 0.3) * style_time(), 0.01);
        double rear_deg = (double)attack_settings.get("rear_pitch", 22.0);
        double reach = (double)attack_settings.get("strike_reach", 0.18);
        if (action == "attack_rear") {
            // Rear up: weight back, front legs lift high and cock back.
            double k = smoothstep01(0.0, 1.0, act_t / rear_time);
            rear_pitch = Math::deg_to_rad(rear_deg) * k;
            crouch = -0.04 * k;
            windup_shift = -0.05 * k;
            bite_k = -k;  // fangs open
            for (Leg &l : legs) {
                if (l.home_local.z <= 0.0) continue;
                Vector3 raised = xf.xform(
                        Vector3(l.home_local.x * 0.8, l.home_local.y + l.chain_length * 0.6, l.home_local.z * 0.75));
                l.planted = l.from.lerp(raised, k);
                place_foot(l, l.planted);
            }
            if (act_t >= rear_time) {
                for (Leg &l : legs) l.from = l.planted;
                action = "attack_strike";
                act_t = 0.0;
            }
        } else if (action == "attack_strike") {
            // Fast and accelerating: the body drops forward and the front feet slam down ahead.
            double k = CLAMP(act_t / strike_time, 0.0, 1.0);
            k = k * k;
            rear_pitch = Math::deg_to_rad(rear_deg) * (1.0 - k) - Math::deg_to_rad(6.0) * k;
            crouch = Math::lerp(-0.04, 0.05, k);
            windup_shift = Math::lerp(-0.05, 0.06, k);
            bite_k = Math::lerp(-1.0, 1.0, k);  // snap shut
            double lunge = MAX((double)attack_settings.get("lunge_distance", 0.0), 0.0);
            if (lunge > 0.0 && act_t <= delta)
                attack_origin = host->get_global_position();  // the jump back returns here
            if (lunge > 0.0)
                attack_lunge(lunge / MAX(strike_time, 0.02),
                        act_t <= delta ? (double)attack_settings.get("lunge_hop", 0.6) : -1.0);
            for (Leg &l : legs) {
                if (l.home_local.z <= 0.0) continue;
                Vector3 strike = foot_ground(l, xf.xform(l.home_local + Vector3(-l.home_local.x * 0.35, 0.0, reach)));
                l.planted = l.from.lerp(strike, k);
                place_foot(l, l.planted);
            }
            if (act_t >= strike_time) {
                for (Leg &l : legs) l.from = l.planted;
                landed_tick = true;  // reported as the strike moment (motion_struck)
                event_is_strike = true;
                action = "attack_recover";
                act_t = 0.0;
            }
        } else {
            double k = smoothstep01(0.0, 1.0, act_t / recover_time);
            bite_k = 1.0 - k;
            double lunge = MAX((double)attack_settings.get("lunge_distance", 0.0), 0.0);
            if (lunge > 0.0) {
                double back_time = MAX(recover_time * 0.5, 0.02);
                if (act_t < back_time) {
                    // Aim at the start every tick (the strike can overshoot the set distance, and frame counts round):
                    // the remaining distance over the remaining time, so the last tick lands on it.
                    Basis hb = host->get_global_basis().orthonormalized();
                    Vector3 hf = hb.get_column(2) - hb.get_column(1) * hb.get_column(2).dot(hb.get_column(1));
                    double left = MAX((host->get_global_position() - attack_origin).dot(hf.normalized()), 0.0);
                    attack_lunge(-left / MAX(back_time - act_t, delta),
                            act_t <= delta ? (double)attack_settings.get("lunge_hop", 0.6) : -1.0);
                } else if (act_t - delta < back_time)
                    attack_lunge(0.0, -1.0);  // stop once it is back
            }
            rear_pitch = -Math::deg_to_rad(6.0) * (1.0 - k);
            crouch = 0.05 * (1.0 - k);
            windup_shift = 0.06 * (1.0 - k);
            for (Leg &l : legs) {
                if (l.home_local.z <= 0.0) continue;
                l.planted =
                        l.from.lerp(foot_ground(l, xf.xform(l.home_local)), k) + up * Math::sin(Math::PI * k) * 0.05;
                place_foot(l, l.planted);
            }
            if (act_t >= recover_time) {
                for (Leg &l : legs) {
                    if (l.home_local.z > 0.0) place_foot(l, foot_ground(l, xf.xform(l.home_local)));
                }
                rear_pitch = 0.0;
                crouch = 0.0;
                windup_shift = 0.0;
                bite_k = 0.0;
                action = String();
            }
        }
        return;
    }

    if (action == "windup") {
        double kp = smoothstep01(0.0, MIN(0.15, MAX(windup_total, 0.001)), act_t);
        for (Leg &l : legs) {
            l.planted = l.from.lerp(l.to, kp);
            place_foot(l, l.planted);
        }
        double kw = windup_total > 0.0 ? act_t / windup_total : 1.0;
        crouch = crouch_total * smoothstep01(0.0, 0.8, kw);
        double lean = (double)jump_settings.get("windup_lean", 0.05);
        windup_shift = -lean * smoothstep01(0.0, 0.8, kw) * (1.0 - smoothstep01(0.85, 1.0, kw));
        if (act_t >= windup_total) {
            double height = MAX((double)jump_settings.get("jump_height", 0.3), 0.01);
            double distance = MAX((double)jump_settings.get("jump_distance", 1.0), 0.0);
            double g = (double)jump_settings.get("gravity", 0.0);
            if (g <= 0.0) {
                Dictionary gs = host->get_meta("_gravity_state", Dictionary());
                g = (!gs.is_empty() && (bool)gs.get("active", false)) ? (double)gs.get("strength", 20.0)
                                                                      : 20.0;  // Motion3D 3D default
            }
            double vy = Math::sqrt(2.0 * g * height);
            double flight = 2.0 * vy / g;
            Vector3 dir = xf.basis.xform(jump_local);
            dir = (dir - up * dir.dot(up)).normalized();
            Vector3 launch = dir * (distance / flight) + up * vy;
            if (cb) {
                Vector3 planar = cb->get_velocity() - up * cb->get_velocity().dot(up);
                if (planar.length() > distance / flight) launch = planar + up * vy;  // a running jump keeps its speed
                cb->set_velocity(launch);
            } else {
                jump_settings["_kin_velocity"] = launch;
                jump_settings["_kin_gravity"] = g;
                jump_settings["_kin_ground_y"] = xf.origin.dot(up);
            }
            action = "air";
            takeoff = xf.origin;
            surface_leave = takeoff;
            act_t = 0.0;
            air_peak_up = 0.0;
            air_fall_speed = 0.0;
            windup_shift = 0.0;
        }
        return;
    }

    if (action == "air") {
        // Kinematic hosts (plain Node3D) fly a ballistic arc here; physics hosts fly with their own physics.
        Vector3 vel = cb ? cb->get_velocity() : Vector3();
        if (!cb && jump_settings.has("_kin_velocity")) {
            Vector3 v = jump_settings["_kin_velocity"];
            v -= up * (double)jump_settings["_kin_gravity"] * delta;
            jump_settings["_kin_velocity"] = v;
            host->set_global_position(host->get_global_position() + v * delta);
            vel = v;
        }
        double v_up = vel.dot(up);
        air_peak_up = MAX(air_peak_up, v_up);
        if (v_up < 0.0) air_fall_speed = -v_up;  // the last falling speed before touchdown (the floor zeroes it)
        // The legs push the body out of the crouch, trail off the push-off, then swing forward and spread under
        // the body, set for the landing well before touchdown - they never tuck.
        crouch = act_t < 0.08 ? Math::lerp(crouch_total, -0.02, act_t / 0.08)
                              : Math::lerp(-0.02, 0.0, CLAMP((act_t - 0.08) / 0.2, 0.0, 1.0));
        double ready = smoothstep01(0.3 * air_peak_up, -0.5, v_up);  // 0 rising fast .. 1 falling
        double trail = (1.0 - smoothstep01(0.0, 0.3, act_t)) * (1.0 - ready);
        Vector3 jl = jump_local;
        bool sailing = (int64_t)Engine::get_singleton()->get_physics_frames() - glide_frame <= tick_frames + 1;
        sail_k = Math::move_toward(sail_k, sailing ? 1.0 : 0.0, delta / 0.2);
        double spread = MAX((double)glide_settings.get("glide_spread", 1.6), 1.0);
        for (Leg &l : legs) {
            Vector3 h = l.home_local;
            Vector3 trailing = Vector3(h.x * 0.95, h.y - 0.06, h.z * 0.9) - jl * 0.12;
            Vector3 landing = Vector3(h.x * 1.08, h.y - 0.05, h.z * 1.05) + jl * 0.06;
            // Silk Sail: the legs reach out flat to the sides, level with the body - the frame of the sail.
            Vector3 sailing_pose(h.x * spread, h.y * 0.2 + 0.02, h.z * spread);
            Vector3 local = h.lerp(trailing, trail).lerp(landing, ready).lerp(sailing_pose, sail_k);
            l.planted = xf.xform(local);
            place_foot(l, l.planted);
        }
        bool down = cb ? (cb->is_on_floor() && act_t > 0.05) : false;
        if (!cb && jump_settings.has("_kin_velocity")) {
            Vector3 hit_normal;
            bool hit = false;
            Vector3 ground = ground_point(xf.origin, &hit_normal, &hit);
            if (v_up < 0.0 && hit && (xf.origin - ground).dot(up) <= 0.0) {
                host->set_global_position(xf.origin - up * (xf.origin - ground).dot(up));
                down = true;
            }
        }
        if (down) {
            sail_k = 0.0;
            // Feet first: every foot goes straight onto the ground under it; the body absorbs after. Landing on the
            // move (a running jump with run still held), the feet land ahead by half the ground the body covers while
            // it absorbs, so the body passes over them instead of dragging them behind (a "squid swim").
            Vector3 lead;
            if (cb) {
                double reach = 0.0;
                for (const Leg &l : legs) reach += l.chain_length;
                reach = legs.empty() ? 0.0 : 0.35 * reach / legs.size();
                lead = (vel - up * vel.dot(up)) * (0.5 * land_time);
                lead = lead.limit_length(reach);
            }
            plant_all_on_ground(lead);
            land_prev_pos = xf.origin;
            land_impact = air_fall_speed;
            jump_settings.erase("_kin_velocity");
            action = "land";
            act_t = 0.0;
            landed_tick = true;
            event_is_strike = false;
        }
        return;
    }

    if (action == "land") {
        // Landing on the move, the planted feet cannot hold long: the body absorbs faster (down to a third at a
        // run) and the walk takes the legs back (a "squid swim"). Measured from the body's own travel, not a
        // velocity: Motion3D may clear the body's velocity after it moves it.
        Vector3 moved = xf.origin - land_prev_pos;
        land_prev_pos = xf.origin;
        double planar = (moved - up * moved.dot(up)).length() / MAX(delta, 1e-5);
        land_speed = act_t <= delta + 1e-6 ? planar : Math::lerp(land_speed, planar, 0.3);
        land_time = MAX(land_time / (1.0 + land_speed * num("land_move_quicken", 1.2)), MIN(land_time, 0.12));
        double k = act_t / land_time;
        crouch = land_crouch * (k < 0.25 ? smoothstep01(0.0, 0.25, k) : 1.0 - smoothstep01(0.25, 1.0, k));
        // Landing on the move (after a running jump it keeps walking): holding every foot planted
        // for the landing while the body runs on left all of them stretched behind, and the walk then had to rescue
        // them. Moving at Land Walk Speed or faster, the walk takes the legs back at once; the absorbing dip goes on
        // as a body bob while it walks.
        double walk_through = num("land_walk_speed", 0.5);
        if (walk_through > 0.0 && land_speed >= walk_through && act_t < land_time) {
            land_dip = land_crouch;
            land_dip_t = act_t;
            land_dip_time = land_time;
            since_land = 0.0;
            action = String();
            return;
        }
        for (Leg &l : legs) place_foot(l, l.planted);
        if (act_t >= land_time) {
            crouch = 0.0;
            since_land = 0.0;
            action = String();
            last_pos = host->get_global_position();
            last_basis = host->get_global_basis().orthonormalized();
            velocity = Vector3();
            prev_velocity = Vector3();
        }
        return;
    }
    action = String();
}

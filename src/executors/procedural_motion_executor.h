#ifndef PROCEDURAL_MOTION_EXECUTOR_H
#define PROCEDURAL_MOTION_EXECUTOR_H

#include "../core/logic_brick.h"

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/skeleton3d.hpp>
#include <godot_cpp/classes/skeleton_modifier3d.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <vector>

namespace godot {

// Runtime-only helper the ProcMo brick adds in front of the creature's IK node (an internal child of the
// Skeleton3D, never saved). Its physics step plans the feet and settles the body (late in the frame, after the
// controller moved); its modifier pass, which runs right before the IK node's, applies joint axes and pole aim.
// The body is never moved during the modifier pass: changing the skeleton's parent mid-pass throws the IK off.
class MeshInstance3D;

class ProceduralMotionRig : public SkeletonModifier3D {
    GDCLASS(ProceduralMotionRig, SkeletonModifier3D)

public:
    struct Leg {
        int root_bone = -1;
        int64_t stepped_turn = -1;      // turn_serial of the leg's last regular step
        int end_bone = -1;
        double tip_length = 0.0;
        Node3D *target = nullptr;
        Transform3D target_rest_local;   // target's local transform at setup (legs return here when inactive)
        Vector3 home_local;              // rest foot tip in host space
        double chain_length = 0.0;
        double rest_reach = 0.0;
        int group = 0;
        double delay = 0.0;
        bool stepping = false;
        bool held = false;               // a front leg holding a grabbed object (out of the gait)
        // Steady footholds: flips of its ideal spot, decaying; while flipping it keeps "anchor".
        Vector3 last_ideal;
        Vector3 last_jump;               // the last big jump of the ideal spot (a flip goes back the way it came)
        double flip_score = 0.0;
        Vector3 anchor;                  // the foothold it holds to while its ideal spot flips
        double release_t = 0.0;          // how long its held foothold has been a bad one while travelling
        Vector3 landed_for;  // the ideal spot its last step aimed at (blocked short of it: not stepped again)
        bool recover = false;
        double step_t = 0.0;
        double step_start = 0.0;
        Vector3 from;
        Vector3 to;
        Vector3 planted;  // current world target
        Vector3 last_aim;  // IK aim written last (jump cap)
        Vector3 last_hip;
        Vector3 frame_aim;  // aim and hip as the current physics frame began (a leg can be placed twice a frame)
        Vector3 frame_hip;
        int64_t last_aim_frame = -1;
        std::vector<Quaternion> push_off;  // Leg Collision's push per chain bone, on top of the IK pose (warm start)
        int64_t push_frame = -1;
        std::vector<Quaternion> push_ik;  // the IK's pose last frame (the push relaxes only while it moves)
    };

protected:
    static void _bind_methods();
    void _notification(int p_what);  // leaving the tree: let go of a captured prey (it would stay paused)

public:
    Node3D *host = nullptr;
    Node3D *body = nullptr;
    Node *ik = nullptr;
    Dictionary settings;
    int64_t walk_frame = -1000;  // physics frame of the last Walk execute
    // Physics frames from one logic tick to the next (at least 1): a brick that runs every tick is "still held" as long
    // as its last run is no older than this.
    int64_t tick_frames = 1;
    void set_tick_delta(double p_tick_delta);
    std::vector<Leg> legs;
    bool ready_ok = false;
    bool axes_applied = false;
    String gait_applied;
    String setup_error;

    Transform3D body_rest;
    Vector3 last_pos;
    Basis last_basis;
    Vector3 velocity;
    Vector3 prev_velocity;
    Vector3 angular_velocity;
    Vector3 sway;
    Vector3 sway_vel;
    Vector3 accel_avg;  // ~0.25 s running average of the host-local acceleration (Sway reacts to changes only)
    double clock = 0.0;
    int turn_group = 0;
    int64_t turn_serial = 0;  // counts group turns (a leg steps once per turn)
    Vector3 lead_velocity, lead_angular;  // smoothed motion for the step lead (no tick-to-tick flicker)
    int idle_ticks = 0;  // ticks standing still since the feet were last probed
    bool feet_settled = false;  // last full tick: every foot planted on its own ideal spot
    bool legs_clean = false;  // the last Leg Collision pass found every leg out of the world
    double turn_started = 0.0;
    double eff_threshold = 0.16;
    double recover_threshold = 0.32;
    double eff_duration = 0.22;
    double inactive_k = 1.0;  // 0 = walking, 1 = back at rest
    int step_leg = -1;
    double since_land = 1e9;  // seconds since the last landing ended (its stretched legs recover together)
    // A landing on the move hands the legs straight to the walk; its absorbing dip goes on as a body bob while walking.
    double land_dip = 0.0, land_dip_t = 0.0, land_dip_time = 0.0;
    int needy_leg = -1;  // over-stretched planted leg that gets the next free step slot
    Vector3 probe_normal;  // average surface normal the foot probes found this tick (zero when none)
    Vector3 step_position;
    Vector3 step_normal;
    String surface = "none";
    bool surface_allowed = true;
    bool wall_touch = false;  // a front foot reaching ahead touched a wall this tick (Reach Ahead, on the ground)
    Vector3 wall_touch_normal;  // that wall's surface normal (zero when none)
    double turn_lean_angle = 0.0;

    // Actions: "" = walking, "windup" / "air" / "land". "air" also starts by itself whenever a
    // CharacterBody3D host leaves the floor (a Motion3D jump, a fall), so the legs always look right in the air.
    String action;
    double act_t = 0.0;
    double airborne_time = 0.0;
    double crouch = 0.0;
    double crouch_total = 0.08;
    double windup_total = 0.3;
    double windup_shift = 0.0;
    double air_peak_up = 0.0;
    Vector3 jump_local = Vector3(0, 0, 1);  // jump direction in host space (+Z = the creature's front)
    Dictionary jump_settings;  // the Jump brick's properties, captured when it fired
    Vector3 land_prev_pos;  // where the body was last tick while landing (its travel speeds the landing)
    double land_speed = 0.0;
    double air_fall_speed = 0.0;  // falling speed in the air (kept at touchdown, when the floor zeroes it)
    double land_impact = 0.0;  // falling speed of the last landing (motion_land_speed)
    bool landed_tick = false;  // set on touchdown / strike, cleared by the Walk brick's next execute
    bool event_is_strike = false;
    bool start_jump(const Dictionary &p_props);
    // Attack (rear up, strike down-forward with the front legs, recover) and Take Hit (knocked away,
    // flinch, legs re-plant through normal recovery stepping).
    double rear_pitch = 0.0;
    double flinch = 0.0;
    Dictionary attack_settings;
    bool start_attack(const Dictionary &p_props);
    Vector3 web_push_dir;  // Swing: the direction being pushed, since which frame, for how long
    int64_t web_push_frame = -10;
    double web_push_t = 0.0;
    double web_body_y = 0.0;  // lowest body height so far while lowering on a line
    double bite_k = 0.0;  // fangs: -1 open .. 0 rest .. 1 shut
    Vector3 attack_origin;  // where the lunge started (the jump back returns there)
    void attack_lunge(double p_along, double p_hop);
    void pose_fangs();
    void take_hit(const Vector3 &p_from_dir, double p_strength);
    // Web Hang: drop on a thread from the rear of the body, hang nose-down with pendulum sway and a slow
    // spin, right itself near the floor, feet touch down one at a time (front first), walk on.
    Dictionary web_settings;
    Quaternion body_world_q;  // Body Orient Feet/Blend: the body's eased world rotation
    bool body_world_valid = false;
    double pace_smooth = 0.0;  // leg lengths per second, smoothed (Body Orient keeps pace with fast movers)
    Vector3 web_anchor;
    double web_length = 0.0;
    double web_floor = 0.0;
    Vector2 web_sway = Vector2(0.18, 0.0);
    Vector2 web_sway_v;
    double web_up_k = 0.0;
    Vector3 web_back = Vector3(0, 0, 1);  // horizontal direction the creature's back faces while hanging
    String web_mode = "lower";  // on the line: lower (paying out) / hold / climb
    double web_climb_speed = 0.4;
    double web_swing = 8.0;
    Vector3 takeoff;  // where the last jump or fall left the surface (web anchor Takeoff)
    Vector3 surface_leave;  // the same, but never a let-go point in mid-air (a web line's anchor)
    void web_control(const Dictionary &p_props, double p_delta);
    Vector3 host_velocity() const;
    void update_thread();
    void glide(const Dictionary &p_props, double p_delta);  // Silk Sail (action Glide)
    bool grab(const Dictionary &p_props);  // action Grab: carry a light body, drag a heavy one
    bool release(const Dictionary &p_props);  // action Release: Drop or Throw
    void update_hold(double p_delta);
    void end_hold();
    ObjectID held_id;
    String hold_mode;  // "" / "carry" / "drag"
    Dictionary hold_settings;
    Vector3 drag_local;  // a dragged body's place in the host's frame (kept while dragging)
    double hold_radius = 0.1;
    bool tow(const Dictionary &p_props);  // action Tow: a web line to a body that is pulled along behind
    double tow_length = 0.0;
    Vector3 tow_attach_local;  // where the line holds the towed body (its near side), from its centre
    double tow_yaw = 0.0;  // how far the towed body has turned about world up since it was tied
    bool tow_could_sleep = true;  // the towed body's own can_sleep, given back when let go
    double tow_reel_speed = 0.0;  // Reel: metres per second, + in
    double tow_reel_time = 0.0;  // seconds Reel still runs: the time its last logic tick covers
    bool tow_wrapped = false;  // the line runs over something (a branch): a pulley
    Vector3 tow_pulley;  // where it goes over
    ObjectID tow_id;  // the towed body (its own slot: the front legs can hold something too)
    Dictionary tow_settings;
    Dictionary tow_riders;  // instance id -> place on the towed body (a sled's load)
    void update_tow();
    bool tow_line_blocked(
            const Vector3 &p_from, const Vector3 &p_to, Object *p_towed, Vector3 *r_pos, Vector3 *r_normal);
    bool reel(const Dictionary &p_props, double p_delta);
    void end_tow();
    MeshInstance3D *tow_line = nullptr;  // the tow thread (spinneret to the towed body)
    void update_sail();
    MeshInstance3D *sail = nullptr;  // the silk between the spread legs
    // Capture: hanging on a line, the legs open wide, close round the prey (front pair first, the others
    // following), hold it, and open again to let it go.
    bool capture(const Dictionary &p_props);  // action Capture: start one, or let go of what is held
    void capture_tick(double p_delta);  // advances the phases (while hanging on the line)
    double capture_leg(int p_leg, const Transform3D &p_xf, Vector3 *r_point);  // this leg's capture pose and weight
    void end_capture(bool p_let_go);
    String capture_phase;  // "" / "open" / "close" / "hold" / "reopen"
    double capture_t = 0.0;
    double capture_hold_t = 0.0;  // time closed with nothing caught (it opens again by itself)
    ObjectID capture_id;  // the prey, if one was in reach
    int capture_prey_mode = 0;  // its process mode before it was caught (given back when let go)
    Vector3 capture_from;  // where the prey was when the legs began to close
    double capture_radius = 0.06;  // the prey's size: the legs close round it
    Vector3 capture_local;  // where it is held, in the host's frame (in front of the head)
    std::vector<int> capture_rank;  // order the legs close in, per side (0 = the front pair)
    int capture_ranks = 1;
    Dictionary capture_settings;
    Dictionary glide_settings;
    int64_t glide_frame = -100;
    double sail_k = 0.0;  // 0 folded .. 1 spread
    double gliding_lift = 0.0;
    MeshInstance3D *thread = nullptr;  // the drawn web line (Draw Thread)
    std::vector<int> web_order;
    std::vector<Vector3> web_from;
    bool start_web(const Dictionary &p_props);

    bool setup(Node3D *p_host, Skeleton3D *p_skeleton, Node *p_ik, Node3D *p_body);
    void apply_gait();
    void _physics_process(double p_delta) override;
    void _process_modification_with_delta(double p_delta) override;
    void collide_legs();  // ProceduralMotionCollide calls this after the IK
    void update_skeleton_rest();  // Rest Range: stop the skeleton's modifiers while at rest far from the camera
    bool skeleton_resting = false;
    double rest_time = 0.0;  // seconds fully at rest (inactive, no action, nothing held or towed)
    int saved_modifier_mode = 1;  // the skeleton's own modifier callback mode, restored on waking

private:
    double num(const char *key, double fallback) const;
    void limit_knee(int p_leg, int p_joint, const Vector3 &p_axis = Vector3(1, 0, 0));
    void limit_hip(int p_leg, const Vector3 &p_axis);
    Vector3 leg_bend_normal(int p_leg) const;  // skeleton space, from the rest pose; zero if straight
    Vector3 feet_plane_normal() const;
    // Style: Normal / Agile / Heavy scale the
    // timings (steps, wind-ups, landings, attacks) and how tightly the body follows.
    double style_time() const;
    double style_follow() const;
    bool flag(const char *key, bool fallback) const;
    String text(const char *key, const String &fallback) const;
    void apply_joint_axes();
    void walk_tick(double delta);
    void action_tick(double delta);
    void plant_all_on_ground(const Vector3 &p_lead = Vector3());
    void rest_tick(double delta);
    bool landed_short(const Leg &p_leg, const Vector3 &p_ideal) const;
    int leg_side(int p_leg) const;
    bool wants_step(int i, const Vector3 &ideal, int airborne);
    Vector3 ground_point(const Vector3 &p, Vector3 *r_normal = nullptr, bool *r_hit = nullptr);
    // Each leg finds its own surface (floor, slope, wall, corner) and no foot is ever placed
    // inside geometry - feet left on the floor while the body is on a wall used to sink 20 cm.
    bool cast_ray(const Vector3 &from, const Vector3 &to, Vector3 *r_pos, Vector3 *r_normal);
    Vector3 hip_world(const Leg &l);
    Vector3 foot_ground(const Leg &l, const Vector3 &p, Vector3 *r_normal = nullptr, bool *r_hit = nullptr);
    void place_foot(Leg &l, const Vector3 &p);
    int feet_in_contact(const Vector3 &p_velocity = Vector3(), double *r_min_away = nullptr);
    void settle_body(double delta);
    void update_sway(double delta);
    void aim_poles();
    // Legs never go through objects: after the IK has solved, a leg bone that crosses a
    // surface swings out of it and the bones below re-aim at the foot target (ProceduralMotionCollide runs this).
    bool segment_clip(const Vector3 &a, const Vector3 &b, Vector3 *r_normal, double *r_depth, bool *r_start_inside);
    bool segment_cut(const Vector3 &hip, const Vector3 &a, const Vector3 &b, Vector3 *r_normal, double *r_depth,
            Vector3 *r_point);
    void swing_bone(int p_bone, const Vector3 &p_from_dir, const Vector3 &p_to_dir);
    void expose();
};

// Runs after the IK node (an internal child at the back of the Skeleton3D) and keeps the solved legs out of the
// world: see ProceduralMotionRig::collide_legs.
class ProceduralMotionCollide : public SkeletonModifier3D {
    GDCLASS(ProceduralMotionCollide, SkeletonModifier3D)
protected:
    static void _bind_methods() {}

public:
    ProceduralMotionRig *rig = nullptr;
    void _process_modification_with_delta(double p_delta) override;
};

// ProcMo executor: clip-free legs for any legged creature. Lives on the creature's controller
// (the node that moves), reaches the Skeleton3D and IK node below it (Vehicle3D pattern), and drives the IK foot
// targets while something else (Motion3D, Servo, physics, a path) moves the body.
class ProceduralMotionExecutor : public LogicBrick {
    GDCLASS(ProceduralMotionExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    String warned;

public:
    ProceduralMotionExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

}  // namespace godot

#endif  // PROCEDURAL_MOTION_EXECUTOR_H

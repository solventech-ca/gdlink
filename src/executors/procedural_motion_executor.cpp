/**
 * ProceduralMotionExecutor
 *
 * Clip-free legs for any legged creature. The brick lives on the controller (the node that moves); it finds the
 * Skeleton3D and the IK node (CCDIK3D / any IterateIK3D) below it and drives the IK foot targets. Per frame work
 * runs in ProceduralMotionRig, a runtime-only SkeletonModifier3D placed in front of the IK node, so targets, body
 * settle and pole aim are set right before the IK solves.
 *
 * Walk: gaits (Trot, Bound, Gallop, Wave, Custom), planted feet, stepping arcs with lead,
 * speed / start / turn response, reach guard and recovery steps, sway, turn lean, body height and tilt from the
 * feet, pole aim, runtime joint axes, surface classification and exposed variables.
 *
 * Files: this one (schema, rig setup and frame loop, exposed variables, the executor);
 * procedural_motion_gait.cpp (walking), procedural_motion_body.cpp (body settle, rest, pole aim, leg collision),
 * procedural_motion_actions.cpp (jump, attack, take hit, the action loop), procedural_motion_web.cpp (web line,
 * glide, tow, grab, capture); shared includes and helpers in procedural_motion_internal.h.
 */

#include "procedural_motion_internal.h"
#include "../core/brick_schema.h"

using namespace godot;

GDLINK_BRICK_SCHEMA(ProceduralMotionExecutor) {
    s.id("procedural_motion")
            .name("ProcMo")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Movement")
            .menu_slot(106)
            .icon("Skeleton3D");
    s.menu_tooltip(
            "Moves a rig's legs procedurally so its feet find the ground, stay planted, and step as the body moves.");
    s.dimension("3D").hidden_on_node2d();
    s.prop_option("action", "Walk",
             { "Walk", "Jump", "Attack", "Take Hit", "Web Hang", "Web Control", "Glide", "Grab", "Release", "Tow",
                     "Reel", "Capture" })
            .label("Action")
            .tooltip(
                    "Capture (pulse, hanging on a Web Hang line): the legs open wide, close round the nearest body of the Capture Group in reach (front pair first), hold it paused; Capture again (or Release) opens them and lets go. Tow (pulse): a web line to the nearest body of the Tow Group in front within Tow Range; walking away pulls it along once the line is taut, turning it to trail the line (Release lets go). Reel (every tick while held): pull the tow line in, or let it out with a negative Reel Speed. Grab (pulse): the front legs take the nearest body of the Grab Group in front - a light one (up to Lift Mass) is carried in front of the head, a heavy one is dragged (walk into it to push, back up to pull). Release (pulse): Drop it, or Throw a carried one forward. Glide (every tick while held, in the air): Silk Sail - legs spread with silk between them, a slow descent, lift zones carry it up. Walk: while this brick runs (e.g. from an Always listener) the legs plant, step and carry the body as the creature moves; they also pose themselves in the air and land feet-first whenever the body leaves the ground. Jump / Attack / Take Hit: pulses (e.g. Keyboard On Press, Collision) that need a Walk brick on the same creature. Jump: wind-up, launch, air pose, feet-first landing. Attack: rear up, strike down-forward with the front legs, recover. Take Hit: knocked away from a direction, flinch, legs re-plant. Web Hang: drop on a thread, hang nose-down, right itself near the floor, touch down one foot at a time.");
    s.prop_float("rear_time", 0.35)
            .label("Rear Time")
            .tooltip("Seconds to rear up.")
            .min(0.01)
            .max(5.0)
            .step(0.01)
            .visible_if("action", "Attack")
            .pack_group("pm_atk");
    s.prop_float("rear_pitch", 22.0)
            .label("Rear Pitch")
            .tooltip("How far the body rears up (deg).")
            .min(0.0)
            .max(80.0)
            .step(0.5)
            .visible_if("action", "Attack")
            .pack_group("pm_atk");
    s.prop_float("strike_time", 0.09)
            .label("Strike Time")
            .tooltip("Seconds for the fast strike down and forward.")
            .min(0.01)
            .max(2.0)
            .step(0.01)
            .visible_if("action", "Attack")
            .pack_group("pm_atk2");
    s.prop_float("strike_reach", 0.18)
            .label("Reach")
            .tooltip("How far ahead the front feet strike (m).")
            .min(0.0)
            .max(5.0)
            .step(0.01)
            .visible_if("action", "Attack")
            .pack_group("pm_atk2");
    s.prop_float("recover_time", 0.3)
            .label("Recover")
            .tooltip("Seconds to settle back to the stance.")
            .min(0.01)
            .max(5.0)
            .step(0.01)
            .visible_if("action", "Attack");
    s.prop_float("lunge_distance", 0.0)
            .label("Lunge")
            .tooltip(
                    "Attack: hop this far forward on the strike and straight back on the recover, along whatever surface it stands on (0 = strike in place).")
            .min(0.0)
            .max(10.0)
            .step(0.05)
            .visible_if("action", "Attack");
    s.prop_float("lunge_hop", 0.6)
            .label("Lunge Hop")
            .tooltip("Attack: speed off the surface for the lunge and the jump back (m/s).")
            .min(0.0)
            .max(10.0)
            .step(0.05)
            .visible_if("action", "Attack");
    s.prop_string("fang_bones", "")
            .label("Fang Bones")
            .tooltip("Attack: bones that open while rearing and snap shut on the strike, e.g. fang.L,fang.R.")
            .visible_if("action", "Attack");
    s.prop_float("bite_angle", 25.0)
            .label("Bite Angle")
            .tooltip("Attack: how far the fangs open / shut (deg, about each bone's X axis).")
            .min(0.0)
            .max(90.0)
            .step(1.0)
            .visible_if("action", "Attack");
    s.prop("hit_direction", "vector3", Variant(Vector3(0.0, 0.0, -1.0)))
            .label("From")
            .tooltip(
                    "World direction the hit travels (from the attacker toward this creature). Bind it to a variable, e.g. a Collision listener's exposed direction.")
            .visible_if("action", "Take Hit")
            .hint("whole_vector_binding", true);
    s.prop_float("hit_strength", 1.6)
            .label("Strength")
            .tooltip("How hard the shove is (m/s).")
            .min(0.0)
            .max(50.0)
            .step(0.1)
            .visible_if("action", "Take Hit");
    s.prop_option("anchor_mode", "Above", { "Above", "Point", "Takeoff" })
            .label("Anchor")
            .tooltip(
                    "Above: the thread starts Start Length straight above the creature (drop from here). Point: the thread hangs from the Anchor Point. Takeoff: mid-jump or mid-fall, a safety line from where it left the surface catches it - the flight becomes a swing, then it hangs (Web Control to climb, lower, swing or cut).")
            .visible_if("action", "Web Hang")
            .pack_group("pm_web");
    s.prop_float("start_length", 0.3)
            .label("Start Length")
            .tooltip("Thread already out when the drop starts (m).")
            .min(0.02)
            .max(100.0)
            .step(0.01)
            .visible_if("action", "Web Hang")
            .visible_if("anchor_mode", "Above")
            .pack_group("pm_web");
    s.prop("web_anchor", "vector3", Variant(Vector3(0.0, 2.0, 0.0)))
            .label("Anchor Point")
            .tooltip("World point the thread hangs from (bind it to a variable, e.g. a Ray hit on the ceiling).")
            .visible_if("action", "Web Hang")
            .visible_if("anchor_mode", "Point")
            .hint("whole_vector_binding", true);
    s.prop_float("descend_speed", 0.45)
            .label("Descend")
            .tooltip("How fast the thread pays out (m/s); slows near the floor.")
            .min(0.0)
            .max(20.0)
            .step(0.05)
            .visible_if("action", "Web Hang")
            .pack_group("pm_web2");
    s.prop_float("climb_speed", 0.4)
            .label("Climb")
            .tooltip("How fast Web Control Climb reels back up the line (m/s).")
            .min(0.0)
            .max(20.0)
            .step(0.05)
            .visible_if("action", "Web Hang")
            .pack_group("pm_web2");
    s.prop_float("swing_strength", 8.0)
            .label("Swing")
            .tooltip("How hard Web Control Swing pushes the pendulum (per second while it fires).")
            .min(0.0)
            .max(50.0)
            .step(0.1)
            .visible_if("action", gdl_array({ "Web Hang", "Web Control" }))
            .pack_group("pm_web2");
    s.prop_float("push_time", 0.35)
            .label("Push Time")
            .tooltip(
                    "Web Control Swing: how long one press pushes. A held direction pushes this long, then nothing until released or changed - rock in time with the swing to build height.")
            .min(0.0)
            .max(5.0)
            .step(0.05)
            .visible_if("action", gdl_array({ "Web Hang", "Web Control" }))
            .pack_group("pm_web2");
    s.prop_float("swing_damping", 0.6)
            .label("Swing Damping")
            .tooltip(
                    "Web Hang: air drag on the swing (per second). Lower keeps a swing going longer, so rocking builds it higher.")
            .min(0.0)
            .max(5.0)
            .step(0.05)
            .visible_if("action", gdl_array({ "Web Hang" }))
            .pack_group("pm_web2");
    s.prop_float("web_range", 6.0)
            .label("Web Range")
            .tooltip(
                    "Web Hang, Anchor Takeoff: the line must reach a surface within this distance (toward where the creature left a surface, else straight up); none in range, no line.")
            .min(0.1)
            .max(50.0)
            .step(0.1)
            .visible_if("action", gdl_array({ "Web Hang" }))
            .pack_group("pm_web2");
    s.prop_string("tow_group", "towable")
            .label("Tow Group")
            .tooltip("Only RigidBody3D nodes in this group can be towed.")
            .visible_if("action", "Tow")
            .pack_group("pm_grab");
    s.prop_float("tow_range", 6.0)
            .label("Tow Range")
            .tooltip("How far ahead (m, within 60 degrees) the tow line reaches; the line keeps that length.")
            .min(0.1)
            .max(50.0)
            .step(0.5)
            .visible_if("action", "Tow")
            .pack_group("pm_grab");
    s.prop_float("reel_speed", 1.0)
            .label("Reel Speed")
            .tooltip("How fast (m/s) Reel takes the tow line in; negative lets it out.")
            .min(-10.0)
            .max(10.0)
            .step(0.1)
            .visible_if("action", "Reel")
            .pack_group("pm_grab");
    s.prop_string("capture_group", "fly")
            .label("Capture Group")
            .tooltip(
                    "Prey: the nearest Node3D in this group within Capture Range of the hold point is caught (empty = none: the legs close on the air).")
            .visible_if("action", "Capture")
            .pack_group("pm_capture");
    s.prop_float("capture_range", 0.9)
            .label("Capture Range")
            .tooltip("How far from the hold point (m) the prey may be.")
            .min(0.05)
            .max(5.0)
            .step(0.05)
            .visible_if("action", "Capture")
            .pack_group("pm_capture");
    s.prop_float("capture_reach", 0.35)
            .label("Hold Reach")
            .tooltip("Where the prey is held: leg lengths ahead of the middle of the front feet.")
            .min(0.0)
            .max(2.0)
            .step(0.05)
            .visible_if("action", "Capture")
            .pack_group("pm_capture");
    s.prop_float("prey_radius", 0.06)
            .label("Prey Radius")
            .tooltip("How close round the prey the feet close (m).")
            .min(0.01)
            .max(1.0)
            .step(0.01)
            .visible_if("action", "Capture")
            .pack_group("pm_capture");
    s.prop_float("open_time", 0.3)
            .label("Open Time")
            .tooltip("Seconds for the legs to open wide (and to open again when letting go).")
            .min(0.05)
            .max(3.0)
            .step(0.05)
            .visible_if("action", "Capture")
            .pack_group("pm_capture");
    s.prop_float("close_time", 0.25)
            .label("Close Time")
            .tooltip("Seconds for each leg to close round the prey.")
            .min(0.05)
            .max(3.0)
            .step(0.05)
            .visible_if("action", "Capture")
            .pack_group("pm_capture");
    s.prop_float("capture_stagger", 0.08)
            .label("Stagger")
            .tooltip("Seconds between pairs closing: the front pair first, each pair behind a little later.")
            .min(0.0)
            .max(1.0)
            .step(0.01)
            .visible_if("action", "Capture")
            .pack_group("pm_capture");
    s.prop_float("capture_hold", 0.5)
            .label("Empty Hold")
            .tooltip("Closed on nothing: seconds before the legs open again by themselves.")
            .min(0.0)
            .max(5.0)
            .step(0.05)
            .visible_if("action", "Capture")
            .pack_group("pm_capture");
    s.prop_string("grab_group", "grabbable")
            .label("Grab Group")
            .tooltip("Only RigidBody3D nodes in this group can be grabbed.")
            .visible_if("action", "Grab")
            .pack_group("pm_grab");
    s.prop_float("grab_range", 0.7)
            .label("Grab Range")
            .tooltip("How far in front of the creature (m) it reaches for something to grab.")
            .min(0.05)
            .max(5.0)
            .step(0.05)
            .visible_if("action", "Grab")
            .pack_group("pm_grab");
    s.prop_float("lift_mass", 2.0)
            .label("Lift Mass")
            .tooltip(
                    "Heaviest body it lifts and carries (kg); anything heavier is dragged - pushed and pulled along the ground.")
            .min(0.0)
            .max(1000.0)
            .step(0.1)
            .visible_if("action", "Grab")
            .pack_group("pm_grab");
    s.prop_float("carry_height", 0.25)
            .label("Carry Height")
            .tooltip("How high (m) a carried thing is held above the body.")
            .min(0.0)
            .max(5.0)
            .step(0.01)
            .visible_if("action", "Grab")
            .pack_group("pm_grab");
    s.prop_float("carry_reach", 0.55)
            .label("Carry Reach")
            .tooltip("How far in front a carried thing is held, in leg lengths (more: held out over a rim).")
            .min(0.0)
            .max(3.0)
            .step(0.05)
            .visible_if("action", "Grab")
            .pack_group("pm_grab");
    s.prop_float("drag_speed", 2.5)
            .label("Drag Speed")
            .tooltip("Fastest a dragged body follows (m/s); it lets go if left too far behind.")
            .min(0.0)
            .max(20.0)
            .step(0.1)
            .visible_if("action", "Grab")
            .pack_group("pm_grab");
    s.prop_option("release_mode", "Drop", { "Drop", "Throw", "Tow Line" })
            .label("Release")
            .tooltip(
                    "Drop: let what the front legs hold go where it is. Throw: fling a carried thing forward. Tow Line: let go of the tow line (the front legs keep what they hold).")
            .visible_if("action", "Release")
            .pack_group("pm_grab");
    s.prop_float("throw_speed", 6.0)
            .label("Throw Speed")
            .tooltip("How fast a thrown thing leaves (m/s).")
            .min(0.0)
            .max(50.0)
            .step(0.5)
            .visible_if("action", "Release")
            .visible_if("release_mode", "Throw")
            .pack_group("pm_grab");
    s.prop_float("throw_arc", 0.15)
            .label("Throw Arc")
            .tooltip("How much of the throw goes up: 0 = flat, 1 = 45 degrees. Low arcs hit things on the ground.")
            .min(0.0)
            .max(2.0)
            .step(0.05)
            .visible_if("action", "Release")
            .visible_if("release_mode", "Throw")
            .pack_group("pm_grab");
    s.prop_float("glide_speed", 2.5)
            .label("Glide Speed")
            .tooltip("Glide: forward drift while the sail is open (m/s); turning steers it.")
            .min(0.0)
            .max(50.0)
            .step(0.1)
            .visible_if("action", "Glide")
            .pack_group("pm_glide");
    s.prop_float("glide_fall", 0.8)
            .label("Glide Fall")
            .tooltip("Glide: the fastest it sinks with the sail open (m/s).")
            .min(0.0)
            .max(50.0)
            .step(0.1)
            .visible_if("action", "Glide")
            .pack_group("pm_glide");
    s.prop_float("glide_spread", 1.6)
            .label("Leg Spread")
            .tooltip("Glide: how far the legs reach out (times their standing spot).")
            .min(1.0)
            .max(3.0)
            .step(0.05)
            .visible_if("action", "Glide")
            .pack_group("pm_glide");
    s.prop_float("lift_speed", 3.0)
            .label("Lift Speed")
            .tooltip("Glide inside a lift zone: the up speed, unless the zone has its own \"lift\" meta.")
            .min(0.0)
            .max(50.0)
            .step(0.1)
            .visible_if("action", "Glide")
            .pack_group("pm_glide");
    s.prop_string("lift_group", "lift_zone")
            .label("Lift Zones")
            .tooltip("Glide: Area3D nodes in this group are up-currents.")
            .visible_if("action", "Glide");
    s.prop_option("web_command", "Hold", { "Hold", "Lower", "Climb", "Cut", "Swing" })
            .label("Command")
            .tooltip(
                    "On the web line: Hold stops paying it out (hang), Lower lets it out again, Climb reels back up toward the anchor, Cut lets go (falls with its swing), Swing pushes the pendulum while this fires.")
            .visible_if("action", "Web Control");
    s.prop("swing_direction", "vector3", Variant(Vector3(0.0, 0.0, 1.0)))
            .label("Swing Dir")
            .tooltip("x = right, z = forward, in the heading the creature hung from.")
            .visible_if("action", "Web Control")
            .visible_if("web_command", "Swing")
            .hint("whole_vector_binding", true);
    s.prop_float("upright_height", 0.45)
            .label("Upright At")
            .tooltip("Height above the floor where the creature starts turning upright (m).")
            .min(0.06)
            .max(10.0)
            .step(0.01)
            .visible_if("action", "Web Hang")
            .pack_group("pm_web2");
    s.prop_float("touch_gap", 0.12)
            .label("Touch Gap")
            .tooltip("Seconds between feet touching down (front feet first).")
            .min(0.0)
            .max(2.0)
            .step(0.01)
            .visible_if("action", "Web Hang")
            .pack_group("pm_web3");
    s.prop_float("reach_ahead", 2.0)
            .label("Reach Ahead")
            .tooltip(
                    "Leg lengths. Walk: a wall this close in front makes the front legs reach up for it before climbing. Web Hang: the floor this close makes the front legs stretch down to catch it. 0 = off.")
            .min(0.0)
            .max(20.0)
            .step(0.1)
            .visible_if("action", gdl_array({ "Walk", "Web Hang" }));
    s.prop_float("wall_reach_height", 0.5)
            .label("Wall Reach")
            .tooltip(
                    "Leg lengths. Walk: how high up a wall ahead the front feet reach before climbing (low = a spider touching the wall low; high = a dog-like hop). A front foot touching the wall sets <prefix>_wall_touch (and _wall_touch_normal) - the cue to turn onto the wall.")
            .min(0.0)
            .max(5.0)
            .step(0.05)
            .visible_if("action", "Walk");
    s.prop_float("leg_relax", 0.6)
            .label("Leg Relax")
            .tooltip(
                    "How loose the legs hang on the thread: 0 = held out stiff; 1 = bent in close, paddling, front legs feeling for the floor.")
            .min(0.0)
            .max(1.0)
            .step(0.05)
            .visible_if("action", "Web Hang")
            .pack_group("pm_web3");
    s.prop("spinneret_offset", "vector3", Variant(Vector3(0.0, 0.05, -0.12)))
            .label("Spinneret")
            .tooltip(
                    "Where the thread leaves the body (this node's space) - the web line and the tow line. Exposed as <prefix>_web_spinneret with <prefix>_web_anchor so a line can draw the thread.")
            .visible_if("action", gdl_array({ "Web Hang", "Tow" }));
    s.prop_bool("draw_thread", true)
            .label("Draw Thread")
            .tooltip("Draw the web line from the anchor to the spinneret while on it.")
            .visible_if("action", "Web Hang")
            .pack_group("pm_thread");
    s.prop_float("thread_radius", 0.004)
            .label("Thread Radius")
            .tooltip("Thickness of the drawn web line and tow line (m).")
            .min(0.0005)
            .max(0.1)
            .step(0.0005)
            .visible_if("action", gdl_array({ "Web Hang", "Tow" }))
            .pack_group("pm_thread");
    s.prop("thread_color", "color", Variant(Color(0.92, 0.92, 0.95, 1.0)))
            .label("Thread Color")
            .tooltip("Colour of the drawn web line (unshaded).")
            .visible_if("action", "Web Hang")
            .visible_if("draw_thread", true);
    s.prop_float("jump_distance", 1.0)
            .label("Distance")
            .tooltip("How far the jump carries (m).")
            .min(0.0)
            .max(50.0)
            .step(0.05)
            .visible_if("action", "Jump")
            .pack_group("pm_jump");
    s.prop_float("jump_height", 0.3)
            .label("Height")
            .tooltip("Apex height above the take-off (m).")
            .min(0.0)
            .max(20.0)
            .step(0.05)
            .visible_if("action", "Jump")
            .pack_group("pm_jump");
    s.prop_option("jump_direction", "Forward", { "Forward", "Back", "Left", "Right", "Velocity" })
            .label("Direction")
            .tooltip(
                    "Relative to the creature (Forward = its front, the side its front legs are on); Velocity = the way it is moving.")
            .visible_if("action", "Jump");
    s.prop_float("windup_time", -1.0)
            .label("Wind-up")
            .tooltip(
                    "Anticipation in seconds. -1 = automatic (0.3 s + 1 s per m of height; short inside a run). Insects: 0.08.")
            .min(-1.0)
            .max(5.0)
            .step(0.01)
            .visible_if("action", "Jump")
            .pack_group("pm_jump2");
    s.prop_float("crouch_depth", -1.0)
            .label("Crouch")
            .tooltip("How far the body sinks before the launch (m). -1 = automatic (0.08 + 0.12 per m of height).")
            .min(-1.0)
            .max(2.0)
            .step(0.01)
            .visible_if("action", "Jump")
            .pack_group("pm_jump2");
    s.prop_float("windup_lean", 0.05)
            .label("Lean Back")
            .tooltip("Weight shifts away from the jump during the wind-up (m).")
            .min(0.0)
            .max(1.0)
            .step(0.01)
            .visible_if("action", "Jump")
            .pack_group("pm_jump3");
    s.prop_bool("running_blend", true)
            .label("Run Blend")
            .tooltip("Jumping while moving keeps the speed with a short, shallow wind-up inside the stride.")
            .visible_if("action", "Jump")
            .pack_group("pm_jump3");
    s.prop_float("gravity", 0.0)
            .label("Gravity")
            .tooltip(
                    "Gravity used to aim the jump (m/s2). 0 = the creature's Gravity brick strength, else Motion3D's default (20).")
            .min(0.0)
            .max(200.0)
            .step(0.1)
            .visible_if("action", "Jump");
    s.prop_float("land_crouch", 0.06)
            .label("Land Crouch")
            .tooltip("How far the body sinks to absorb a landing (m).")
            .min(0.0)
            .max(1.0)
            .step(0.01)
            .visible_if("action", gdl_array({ "Walk", "Jump" }))
            .pack_group("pm_land");
    s.prop_float("land_time", 0.35)
            .label("Land Time")
            .tooltip("Seconds to absorb a landing.")
            .min(0.05)
            .max(3.0)
            .step(0.01)
            .visible_if("action", gdl_array({ "Walk", "Jump" }))
            .pack_group("pm_land");
    s.prop_option("style", "Normal", { "Normal", "Agile", "Heavy" })
            .label("Style")
            .tooltip(
                    "Agile: quick, snappy steps, short wind-ups and landings, fast attacks, a tight body (insects). Heavy: slow, lumbering, loose. Scales the timings below; Jump/Attack bricks on the creature follow it.")
            .visible_if("action", "Walk");
    s.prop_option("gait", "Trot", { "Trot", "Bound", "Gallop", "Wave", "Custom" })
            .label("Gait")
            .tooltip(
                    "Trot: diagonal pairs. Bound: back pair then front pair. Gallop: bound with lead-leg offsets, lift and rock. Wave: one leg at a time, back to front. Custom: Leg Groups / Leg Delays.")
            .visible_if("action", "Walk");
    s.prop_string("leg_groups", "")
            .label("Leg Groups")
            .tooltip(
                    "Custom gait: a group per leg in the IK node's setting order, e.g. 0,1,1,0. Legs in a group step together; groups take turns.")
            .visible_if("action", "Walk")
            .visible_if("gait", "Custom");
    s.prop_string("leg_delays", "")
            .label("Leg Delays")
            .tooltip("Custom gait: seconds after its group's turn starts that each leg lifts, e.g. 0.1,0,0.1,0.")
            .visible_if("action", "Walk")
            .visible_if("gait", "Custom");
    s.prop_float("step_height", 0.08)
            .label("Step Height")
            .tooltip("How high a foot lifts during a step (m).")
            .min(0.0)
            .max(2.0)
            .step(0.01)
            .visible_if("action", "Walk")
            .pack_group("pm_step");
    s.prop_float("step_duration", 0.22)
            .label("Step Time")
            .tooltip("Seconds a step takes at low speed (faster movement shortens it).")
            .min(0.02)
            .max(3.0)
            .step(0.01)
            .visible_if("action", "Walk")
            .pack_group("pm_step");
    s.prop_float("step_threshold", 0.16)
            .label("Step Distance")
            .tooltip("How far a planted foot may fall behind its ideal spot before it steps (m).")
            .min(0.01)
            .max(5.0)
            .step(0.01)
            .visible_if("action", "Walk")
            .pack_group("pm_step2");
    s.prop_float("step_lead", 0.18)
            .label("Step Lead")
            .tooltip("Feet aim this many seconds ahead along the movement.")
            .min(0.0)
            .max(2.0)
            .step(0.01)
            .visible_if("action", "Walk")
            .pack_group("pm_step2");
    s.prop_float("turn_lean", 6.0)
            .label("Turn Lean")
            .tooltip(
                    "Degrees the body leans per rad/s of turning. Positive leans into the turn; negative falls outside (goofy).")
            .min(-60.0)
            .max(60.0)
            .step(0.5)
            .visible_if("action", "Walk")
            .pack_group("pm_lean");
    s.prop_float("turn_shift", 0.03)
            .label("Turn Shift")
            .tooltip("Metres the body shifts toward the inside of the turn per rad/s.")
            .min(-1.0)
            .max(1.0)
            .step(0.01)
            .visible_if("action", "Walk")
            .pack_group("pm_lean");
    s.prop_bool("pole_aim", true)
            .label("Pole Aim")
            .tooltip(
                    "Before the IK solves, each leg's hip turns so the leg bends toward its foot (like a pole target) - no twisting legs.")
            .visible_if("action", "Walk")
            .pack_group("pm_joints");
    s.prop_float("pole_outward", 0.0)
            .label("Pole Outward")
            .tooltip(
                    "Legs behind the body's centre turn their knee this many degrees away from the body's middle (around an abdomen instead of past it).")
            .min(-90.0)
            .max(90.0)
            .step(1.0)
            .visible_if("action", "Walk")
            .pack_group("pm_joints");
    s.prop_string("joint_axes", "auto")
            .label("Joint Axes")
            .tooltip(
                    "auto = hip free, every other joint hinges about its bone's X (knees, ankles). Or per leg: free,x,x;free,x,x,x. Set at runtime so the scene stores no joint data.")
            .visible_if("action", "Walk")
            .pack_group("pm_joints");
    s.prop_option("body_orient", "Feet", { "Feet", "Ray", "Blend" })
            .label("Body Orient")
            .tooltip(
                    "Feet: the body leans to a plane through the feet - it rolls onto a wall as the feet climb it, smoothly through corners. Ray: the body follows this node's own up (set by your Ray/Gravity bricks), only tipped by foot heights. Blend: a mix.")
            .visible_if("action", "Walk")
            .pack_group("pm_orient");
    s.prop_float("orient_blend", 0.5)
            .label("Feet Weight")
            .tooltip("Blend: 0 = Ray, 1 = Feet.")
            .min(0.0)
            .max(1.0)
            .step(0.05)
            .visible_if("action", "Walk")
            .visible_if("body_orient", "Blend")
            .pack_group("pm_orient");
    s.prop_bool("knee_limits", true)
            .label("Knee Limits")
            .tooltip(
                    "Knees and tips fold only to the side their rest pose bends to, never backwards through straight. Off: free hinges. A limitation already set on the IK node is kept.")
            .visible_if("action", "Walk");
    s.prop_bool("advanced_tuning", false)
            .label("Advanced")
            .tooltip("Show speed response, balance, body follow, reach limits, probes and node paths.")
            .visible_if("action", "Walk");
    s.prop_float("stride_per_speed", 0.07)
            .label("Stride/Speed")
            .tooltip("Extra step distance per m/s: faster movement gives longer strides.")
            .min(0.0)
            .max(2.0)
            .step(0.01)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_speed");
    s.prop_float("cadence_per_speed", 1.4)
            .label("Cadence/Speed")
            .tooltip("Step speed-up per m/s: faster movement gives quicker steps.")
            .min(0.0)
            .max(10.0)
            .step(0.1)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_speed");
    s.prop_float("min_step_duration", 0.09)
            .label("Min Step Time")
            .tooltip("Shortest step time at full speed.")
            .min(0.02)
            .max(2.0)
            .step(0.01)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_speed2");
    s.prop_float("turn_tightening", 1.2)
            .label("Turn Tighten")
            .tooltip("Turning gives shorter, more frequent steps (per rad/s).")
            .min(0.0)
            .max(10.0)
            .step(0.1)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_speed2");
    s.prop_float("start_speed", 0.6)
            .label("Start Speed")
            .tooltip("Below this speed steps shrink toward Start Distance, so setting off takes small early steps.")
            .min(0.01)
            .max(10.0)
            .step(0.01)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_start");
    s.prop_float("start_threshold", 0.03)
            .label("Start Distance")
            .tooltip("Step distance when just setting off (m).")
            .min(0.0)
            .max(1.0)
            .step(0.01)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_start");
    s.prop_float("max_stretch", 0.93)
            .label("Max Stretch")
            .tooltip("A leg stretched past this fraction of its length steps at once in its turn.")
            .min(0.5)
            .max(1.0)
            .step(0.01)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_reach");
    s.prop_float("min_fold", 0.8)
            .label("Min Fold")
            .tooltip("A leg folded tighter than this fraction of its rest reach steps at once in its turn.")
            .min(0.1)
            .max(1.0)
            .step(0.01)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_reach");
    s.prop_float("sway_gain", 0.04)
            .label("Sway")
            .tooltip("Balance: how far the body lags behind sudden accelerations (a shove, a hard stop).")
            .min(0.0)
            .max(1.0)
            .step(0.01)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_sway");
    s.prop_float("sway_stiffness", 60.0)
            .label("Sway Stiff")
            .tooltip("How hard the body springs back.")
            .min(0.0)
            .max(500.0)
            .step(1.0)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_sway");
    s.prop_float("sway_damping", 9.0)
            .label("Sway Damp")
            .tooltip("How quickly the sway settles.")
            .min(0.0)
            .max(100.0)
            .step(0.5)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_sway");
    s.prop_float("swing_lift", 0.0)
            .label("Swing Lift")
            .tooltip("Body lift while legs swing (suspension). 0 = the gait's own (Bound/Gallop).")
            .min(0.0)
            .max(1.0)
            .step(0.01)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_swing");
    s.prop_float("swing_pitch_degrees", 0.0)
            .label("Swing Pitch")
            .tooltip("Body rock while front or back legs swing (deg). 0 = the gait's own (Bound/Gallop).")
            .min(0.0)
            .max(45.0)
            .step(0.5)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_swing");
    s.prop_float("body_follow", 10.0)
            .label("Body Follow")
            .tooltip("How fast the body height follows the feet.")
            .min(0.1)
            .max(100.0)
            .step(0.5)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_follow");
    s.prop_float("tilt_follow", 6.0)
            .label("Tilt Follow")
            .tooltip("How fast the body tilt follows the ground under the feet.")
            .min(0.1)
            .max(100.0)
            .step(0.5)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_follow");
    s.prop_float("tilt_max_speed", 120.0)
            .label("Max Tilt Speed")
            .tooltip(
                    "Body Orient Feet/Blend: the fastest the body turns (deg/s, scaled by Style), so a foot stepping onto a wall or a flip of this node's up never snaps the body.")
            .min(1.0)
            .max(3600.0)
            .step(5.0)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_follow2");
    s.prop_bool("allow_walls", true)
            .label("Walls")
            .tooltip(
                    "This creature may walk on walls. Off: on a wall its legs hold their footholds and <prefix>_surface_allowed turns false.")
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_allow");
    s.prop_bool("allow_ceilings", true)
            .label("Ceilings")
            .tooltip("This creature may walk on ceilings. Off: as Walls.")
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_allow");
    s.prop_float("wall_step_scale", 0.8)
            .label("Wall Step")
            .tooltip("On a wall (gravity along the surface): step distance x this.")
            .min(0.1)
            .max(2.0)
            .step(0.05)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_wall");
    s.prop_float("wall_speed_scale", 0.7)
            .label("Wall Speed")
            .tooltip("On a wall: step speed x this (lower = slower, more careful steps).")
            .min(0.05)
            .max(2.0)
            .step(0.05)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_wall");
    s.prop_int("wall_min_planted", 3)
            .label("Wall Grip")
            .tooltip("On a wall at least this many feet stay planted.")
            .min(1)
            .max(16)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_wall2");
    s.prop_float("wall_hang", 0.03)
            .label("Wall Hang")
            .tooltip("On a wall the body hangs this far toward gravity (m).")
            .min(0.0)
            .max(1.0)
            .step(0.01)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_wall2");
    s.prop_float("ceiling_step_scale", 0.6)
            .label("Ceiling Step")
            .tooltip("On a ceiling: step distance x this.")
            .min(0.1)
            .max(2.0)
            .step(0.05)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_ceil");
    s.prop_float("ceiling_speed_scale", 0.5)
            .label("Ceiling Speed")
            .tooltip("On a ceiling: step speed x this.")
            .min(0.05)
            .max(2.0)
            .step(0.05)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_ceil");
    s.prop_int("ceiling_min_planted", 3)
            .label("Ceiling Grip")
            .tooltip("On a ceiling at least this many feet stay planted.")
            .min(1)
            .max(16)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_ceil2");
    s.prop_float("ceiling_sag", 0.05)
            .label("Ceiling Sag")
            .tooltip("On a ceiling the body sags this far toward gravity (m).")
            .min(0.0)
            .max(1.0)
            .step(0.01)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_ceil2");
    s.prop_option("ceiling_gait", "Wave", { "Wave", "Trot", "Bound", "Gallop", "Custom" })
            .label("Ceiling Gait")
            .tooltip("Gait used on a ceiling (Wave = one leg at a time).")
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true);
    s.prop_float("ray_up", 0.5)
            .label("Probe Up")
            .tooltip("Foot probes start this far above the foot (m).")
            .min(0.0)
            .max(10.0)
            .step(0.05)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_probe");
    s.prop_float("ray_down", 1.0)
            .label("Probe Down")
            .tooltip("Foot probes reach this far below the foot (m).")
            .min(0.0)
            .max(20.0)
            .step(0.05)
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_probe");
    s.prop_int("collision_mask", 1)
            .label("Mask")
            .tooltip("Physics layers the feet stand on.")
            .min(0)
            .max(int64_t(4294967295))
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true)
            .pack_group("pm_probe");
    s.prop_bool("leg_collision", true)
            .label("Leg Collision")
            .tooltip(
                    "Legs never go through the world: after the IK, a leg bone that crosses a floor, wall or block swings back out (on Mask layers). Off = the IK pose as solved.")
            .visible_if("action", "Walk")
            .pack_group("pm_legcol");
    s.prop_float("leg_radius", 0.01)
            .label("Leg Radius")
            .tooltip("How far a pushed-out leg stays off the surface (m) - about the leg's thickness.")
            .min(0.0)
            .max(1.0)
            .step(0.005)
            .visible_if("action", "Walk")
            .visible_if("leg_collision", true)
            .pack_group("pm_legcol");
    s.prop_float("leg_collision_range", 15.0)
            .label("Leg Collision Range")
            .tooltip(
                    "Only creatures this close to the camera (m) push their legs out of the world - far away it is a few pixels and costs ~60 rays per leg a frame. 0 = always.")
            .min(0.0)
            .max(200.0)
            .step(1.0)
            .visible_if("action", "Walk")
            .visible_if("leg_collision", true)
            .pack_group("pm_legcol");
    s.prop_float("rest_range", 15.0)
            .label("Rest Range")
            .tooltip(
                    "A creature standing at rest (not walking, no action, nothing held or towed) this far from the camera (m) stops updating its skeleton (IK, spring bones, leg collision) after 1 s - its pose does not change. Any movement or coming closer wakes it the same tick. 0 = always update.")
            .min(0.0)
            .max(200.0)
            .step(1.0)
            .visible_if("action", "Walk")
            .pack_group("pm_legcol");
    s.prop_bool("steady_feet", true)
            .label("Steady Feet")
            .tooltip(
                    "A foot whose foothold keeps flipping between two spots (an edge, a corner) holds the spot it last committed to until the flipping stops - no buzzing back and forth.")
            .visible_if("action", "Walk")
            .pack_group("pm_legcol");
    s.prop_bool("keep_leg_order", false)
            .label("Keep Leg Order")
            .tooltip(
                    "Along the body, a leg never steps past the next leg on its side (fast gaits: legs crossing); a foot left behind steps before it reaches the one behind it.")
            .visible_if("action", "Walk")
            .pack_group("pm_legcol");
    s.prop_float("hip_limit", 60.0)
            .label("Hip Limit")
            .tooltip(
                    "Degrees a hinged leg root may swing up or down from its rest direction, so legs cannot fold under or into the body (0 = no limit). Applied when the rig is set up.")
            .min(0.0)
            .max(179.0)
            .step(1.0)
            .visible_if("action", "Walk")
            .pack_group("pm_legcol");
    s.prop_string("skeleton_path", "")
            .label("Skeleton")
            .tooltip("Path from this node to the Skeleton3D. Empty = the first Skeleton3D below.")
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true);
    s.prop_string("ik_path", "")
            .label("IK Node")
            .tooltip(
                    "Path from the Skeleton3D to the IK node (CCDIK3D) whose settings are the legs. Empty = the first one.")
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true);
    s.prop_string("body_path", "")
            .label("Body")
            .tooltip(
                    "Path from this node to the node raised and tilted to follow the feet. Empty = the skeleton's parent.")
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true);
    s.prop_string("expose_prefix", "motion")
            .label("Expose")
            .tooltip(
                    "Local variables written each frame: <prefix>_surface (ground/wall/ceiling/none), _feet_planted, _speed, _action, _step_leg, _step_position, _step_normal, _feet_touching, _surface_allowed.")
            .visible_if("action", "Walk")
            .visible_if("advanced_tuning", true);
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log rig setup and each foot plant (controlled by ladybug button)")
            .hidden();
}

// ProceduralMotionRig

void ProceduralMotionRig::_bind_methods() {}

double ProceduralMotionRig::num(const char *key, double fallback) const {
    Variant v = settings.get(key, fallback);
    return v.get_type() == Variant::NIL ? fallback : (double)v;
}

double ProceduralMotionRig::style_time() const {
    String st = settings.get("style", "Normal");
    return st == "Agile" ? 0.6 : (st == "Heavy" ? 1.5 : 1.0);
}

double ProceduralMotionRig::style_follow() const {
    String st = settings.get("style", "Normal");
    return st == "Agile" ? 1.8 : (st == "Heavy" ? 0.6 : 1.0);
}

bool ProceduralMotionRig::flag(const char *key, bool fallback) const { return (bool)settings.get(key, fallback); }

String ProceduralMotionRig::text(const char *key, const String &fallback) const {
    return settings.get(key, fallback).operator String();
}

bool ProceduralMotionRig::setup(Node3D *p_host, Skeleton3D *p_skeleton, Node *p_ik, Node3D *p_body) {
    host = p_host;
    ik = p_ik;
    body = p_body;
    legs.clear();
    int count = (int)(int64_t)ik->call("get_setting_count");
    if (count <= 0) {
        setup_error = "the IK node has no settings (legs)";
        return false;
    }
    Transform3D host_inv = host->get_global_transform().affine_inverse();
    Transform3D sk_g = p_skeleton->get_global_transform();
    for (int i = 0; i < count; i++) {
        Leg leg;
        leg.root_bone = p_skeleton->find_bone(ik->call("get_root_bone_name", i));
        leg.end_bone = p_skeleton->find_bone(ik->call("get_end_bone_name", i));
        bool extend = (bool)ik->call("is_end_bone_extended", i);
        leg.tip_length = extend ? (double)ik->call("get_end_bone_length", i) : 0.0;
        NodePath tp = ik->call("get_target_node", i);
        leg.target = Object::cast_to<Node3D>(ik->get_node_or_null(tp));
        if (leg.root_bone < 0 || leg.end_bone < 0 || !leg.target) {
            setup_error = vformat("leg %d: root/end bone or target node not found on the IK node", i);
            return false;
        }
        leg.target_rest_local = leg.target->get_transform();
        Vector3 tip_sk = p_skeleton->get_bone_global_rest(leg.end_bone).xform(Vector3(0, leg.tip_length, 0));
        Vector3 tip_world = sk_g.xform(tip_sk);
        leg.home_local = host_inv.xform(tip_world);
        Vector3 hip_sk = p_skeleton->get_bone_global_rest(leg.root_bone).origin;
        double length = leg.tip_length;
        int b = leg.end_bone;
        while (b != leg.root_bone && b >= 0) {
            int parent = p_skeleton->get_bone_parent(b);
            if (parent < 0) break;
            length += p_skeleton->get_bone_global_rest(b).origin.distance_to(
                    p_skeleton->get_bone_global_rest(parent).origin);
            b = parent;
        }
        leg.chain_length = MAX(length, 0.001);
        leg.rest_reach = MAX(hip_sk.distance_to(tip_sk), 0.001);
        leg.planted = tip_world;
        leg.from = tip_world;
        leg.to = tip_world;
        legs.push_back(leg);
    }
    body_rest = body->get_transform();
    set_physics_process_priority(1000);
    set_physics_process(true);
    last_pos = host->get_global_position();
    last_basis = host->get_global_basis().orthonormalized();
    ready_ok = true;
    gait_applied = String();
    apply_gait();
    return true;
}

// Gait presets fill each leg's group (legs in a group step together, groups take turns) and lift delay.
void ProceduralMotionRig::apply_gait() {
    String gait = surface == "ceiling" ? text("ceiling_gait", "Wave") : text("gait", "Trot");
    String custom_groups = text("leg_groups", "");
    String custom_delays = text("leg_delays", "");
    String key = gait + "|" + custom_groups + "|" + custom_delays;
    if (key == gait_applied) return;
    gait_applied = key;
    int n = (int)legs.size();
    if (gait == "Custom" && !custom_groups.is_empty()) {
        PackedStringArray g = split_list(custom_groups);
        for (int i = 0; i < n; i++) legs[i].group = i < g.size() ? (int)g[i].to_int() : 0;
    } else if (gait == "Wave") {
        // One leg at a time, back to front, alternating sides.
        std::vector<int> order(n);
        for (int i = 0; i < n; i++) order[i] = i;
        std::sort(order.begin(), order.end(), [this](int a, int b) {
            if (Math::abs(legs[a].home_local.z - legs[b].home_local.z) > 0.01)
                return legs[a].home_local.z < legs[b].home_local.z;
            return legs[a].home_local.x > legs[b].home_local.x;
        });
        for (int k = 0; k < n; k++) legs[order[k]].group = k;
    } else if (gait == "Bound" || gait == "Gallop") {
        for (int i = 0; i < n; i++) legs[i].group = legs[i].home_local.z > 0.0 ? 1 : 0;
    } else {
        // Trot: diagonal pairs (alternating tripods for 6 legs, alternating sets for any count): rank each leg
        // front-to-back on its own side, then alternate the rank's parity between sides.
        for (int i = 0; i < n; i++) {
            bool left = legs[i].home_local.x > 0.0;
            int rank = 0;
            for (int j = 0; j < n; j++) {
                if (j != i && (legs[j].home_local.x > 0.0) == left && legs[j].home_local.z > legs[i].home_local.z)
                    rank++;
            }
            legs[i].group = (rank + (left ? 0 : 1)) % 2;
        }
    }
    for (int i = 0; i < n; i++) {
        double d = 0.0;
        if (gait == "Trot" || gait == "Custom")
            d = legs[i].home_local.z > 0.0 ? 0.1 : 0.0;   // front legs trail their partner
        if (gait == "Gallop") d = legs[i].home_local.x < 0.0 ? 0.05 : 0.0;                   // lead-leg offset
        legs[i].delay = d;
    }
    if (gait == "Custom" && !custom_delays.is_empty()) {
        PackedStringArray dl = split_list(custom_delays);
        for (int i = 0; i < n && i < dl.size(); i++) legs[i].delay = dl[i].to_float();
    }
    turn_group = 0;
    turn_started = clock;
}

// Hinge knees and ankles applied at runtime (scenes store no per-joint axes - Godot 4.7.2 prints
// "Index p_bone = -1" for saved joint data). "auto" = every joint hinges about its bone's local X; the hip's yaw
// comes from pole aim (with pole aim off the hip joint is free). Or an explicit list per leg: "free,x,x;free,x,x,x".
void ProceduralMotionRig::apply_joint_axes() {
    if (axes_applied || !ik) return;
    int n = (int)legs.size();
    for (int i = 0; i < n; i++) {
        if ((int64_t)ik->call("get_joint_count", i) <= 0) return;   // the IK node has not validated yet
    }
    String spec = text("joint_axes", "auto").strip_edges();
    PackedStringArray per_leg = spec.split(";", false);
    for (int i = 0; i < n; i++) {
        int joints = (int)(int64_t)ik->call("get_joint_count", i);
        PackedStringArray mine;
        if (spec != "auto" && !spec.is_empty()) mine = split_list(per_leg[MIN(i, (int)per_leg.size() - 1)]);
        // Auto hinge (a spider: the mid legs' bones are rolled 12-28 deg off their bending plane, so a hinge on
        // the bone's X could neither straighten nor fold the leg - tips missed by up to 8 cm in turns): each hinge
        // turns about the normal of the plane through the leg's rest joints and tip. A bone whose X already lies on
        // that normal (within 3 deg - the usual Blender roll, the bug, the spider's front and back legs) keeps the
        // plain X hinge; otherwise the hinge is a custom axis in that bone's own space.
        Vector3 bend_n = (spec == "auto" || spec.is_empty()) ? leg_bend_normal(i) : Vector3();
        Skeleton3D *skeleton = get_skeleton();
        for (int j = 0; j < joints; j++) {
            String axis = spec == "auto" || spec.is_empty() ? ((j == 0 && !flag("pole_aim", true)) ? "free" : "x")
                                                            : (j < mine.size() ? mine[j].to_lower() : String("free"));
            int a = SkeletonModifier3D::ROTATION_AXIS_ALL;
            if (axis == "x" || axis == "-x")
                a = SkeletonModifier3D::ROTATION_AXIS_X;
            else if (axis == "y" || axis == "-y")
                a = SkeletonModifier3D::ROTATION_AXIS_Y;
            else if (axis == "z" || axis == "-z")
                a = SkeletonModifier3D::ROTATION_AXIS_Z;
            Vector3 hinge(1, 0, 0);
            if (a == SkeletonModifier3D::ROTATION_AXIS_X && bend_n.length() > 0.5 && skeleton) {
                int bone = (int)(int64_t)ik->call("get_joint_bone", i, j);
                if (bone >= 0) {
                    Vector3 local = skeleton->get_bone_global_rest(bone)
                                            .basis.orthonormalized()
                                            .inverse()
                                            .xform(bend_n)
                                            .normalized();
                    if (local.x < 0.0) local = -local;
                    if (local.x < Math::cos(Math::deg_to_rad(3.0))) {
                        a = SkeletonModifier3D::ROTATION_AXIS_CUSTOM;
                        hinge = local;
                    }
                }
            }
            ik->call("set_joint_rotation_axis", i, j, a);
            if (a == SkeletonModifier3D::ROTATION_AXIS_CUSTOM) ik->call("set_joint_rotation_axis_vector", i, j, hinge);
            if (j > 0 && (a == SkeletonModifier3D::ROTATION_AXIS_X || a == SkeletonModifier3D::ROTATION_AXIS_CUSTOM))
                limit_knee(i, j, hinge);
            else if (j == 0 &&
                    (a == SkeletonModifier3D::ROTATION_AXIS_X || a == SkeletonModifier3D::ROTATION_AXIS_CUSTOM))
                limit_hip(i, hinge);
        }
    }
    axes_applied = true;
}

// Knee Limits: an unlimited hinge lets the
// IK solve a knee or tip bent backwards past straight. Each X hinge
// gets a one-sided cone: it folds 3..150 deg on the side its rest pose bends to, never through straight. The cone's
// space is the bone's rest direction, so its centre is offset from rest about X. A joint straight at rest has no
// known side and stays free; a limitation already set on the IK node is kept.
// The plane a leg bends in at rest: through its root joint, its middle joint and its tip (skeleton space).
Vector3 ProceduralMotionRig::leg_bend_normal(int p_leg) const {
    Skeleton3D *skeleton = const_cast<ProceduralMotionRig *>(this)->get_skeleton();
    if (!skeleton || !ik || p_leg < 0 || p_leg >= (int)legs.size()) return Vector3();
    int joints = (int)(int64_t)ik->call("get_joint_count", p_leg);
    if (joints < 2) return Vector3();
    int b0 = (int)(int64_t)ik->call("get_joint_bone", p_leg, 0);
    int bm = (int)(int64_t)ik->call("get_joint_bone", p_leg, joints / 2);
    int be = legs[p_leg].end_bone;
    if (b0 < 0 || bm < 0 || be < 0) return Vector3();
    Vector3 p0 = skeleton->get_bone_global_rest(b0).origin;
    Vector3 pm = skeleton->get_bone_global_rest(bm).origin;
    Vector3 tip = skeleton->get_bone_global_rest(be).xform(Vector3(0, legs[p_leg].tip_length, 0));
    Vector3 n = (pm - p0).cross(tip - p0);
    return n.length() > 1e-6 ? n.normalized() : Vector3();
}

// Hip Limit: the hinged hip swings at most Hip Limit degrees up or down from its rest direction, so a leg cannot
// fold under or into the body. Pole aim still yaws the hip freely toward its foot.
void ProceduralMotionRig::limit_hip(int p_leg, const Vector3 &p_axis) {
    double range = num("hip_limit", 60.0);
    if (range <= 0.0 || range >= 179.0) return;
    if (Ref<JointLimitation3D>(ik->call("get_joint_limitation", p_leg, 0)).is_valid()) return;
    Ref<JointLimitationCone3D> cone;
    cone.instantiate();
    cone->set_angle(Math::deg_to_rad(range * 2.0));  // full apex angle, centred on the rest direction
    ik->call("set_joint_limitation", p_leg, 0, cone);
    if (!p_axis.is_equal_approx(Vector3(1, 0, 0))) {
        ik->call("set_joint_limitation_right_axis", p_leg, 0, SkeletonModifier3D::SECONDARY_DIRECTION_CUSTOM);
        ik->call("set_joint_limitation_right_axis_vector", p_leg, 0, p_axis);
    }
}

void ProceduralMotionRig::limit_knee(int p_leg, int p_joint, const Vector3 &p_axis) {
    if (!flag("knee_limits", true)) return;
    Skeleton3D *skeleton = get_skeleton();
    if (!skeleton) return;
    if (Ref<JointLimitation3D>(ik->call("get_joint_limitation", p_leg, p_joint)).is_valid()) return;
    int bone = (int)(int64_t)ik->call("get_joint_bone", p_leg, p_joint);
    if (bone < 0) return;
    Basis rest_b = skeleton->get_bone_rest(bone).basis;
    Vector3 dir = rest_b.xform(Vector3(0, 1, 0));
    Vector3 ax = rest_b.xform(p_axis).normalized();  // hinge in the parent's space
    Vector3 u = Vector3(0, 1, 0) - ax * ax.y;  // parent +Y, laid onto the hinge's plane
    if (u.length() < 1e-4) return;
    u = u.normalized();
    Vector3 w = ax.cross(u);
    double rest_bend = Math::atan2(dir.dot(w), dir.dot(u));  // = atan2(dir.z, dir.y) for the X hinge
    if (Math::abs(rest_bend) < Math::deg_to_rad(2.0)) return;
    double side = rest_bend < 0.0 ? -1.0 : 1.0;
    double lo = Math::deg_to_rad(3.0), hi = Math::deg_to_rad(150.0);
    Ref<JointLimitationCone3D> cone;
    cone.instantiate();
    cone->set_angle(hi - lo);  // full apex angle
    ik->call("set_joint_limitation", p_leg, p_joint, cone);
    if (!p_axis.is_equal_approx(Vector3(1, 0, 0))) {
        ik->call("set_joint_limitation_right_axis", p_leg, p_joint, SkeletonModifier3D::SECONDARY_DIRECTION_CUSTOM);
        ik->call("set_joint_limitation_right_axis_vector", p_leg, p_joint, p_axis);
    }
    ik->call("set_joint_limitation_rotation_offset", p_leg, p_joint,
            Quaternion(Vector3(1, 0, 0), side * (lo + hi) * 0.5 - rest_bend));
}

void ProceduralMotionRig::set_tick_delta(double p_tick_delta) {
    const double steps = p_tick_delta * Engine::get_singleton()->get_physics_ticks_per_second();
    tick_frames = MAX((int64_t)1, (int64_t)Math::ceil(steps - 1e-3));
}

void ProceduralMotionRig::_physics_process(double p_delta) {
    if (!ready_ok || !host || !body || !is_inside_tree()) return;
    apply_gait();
    int64_t frame = (int64_t)Engine::get_singleton()->get_physics_frames();
    if (frame - walk_frame <= tick_frames + 1) {
        if (inactive_k > 0.0) {
            // (Re)start walking: the foot targets become world-space (top_level) so planted feet stay put while
            // the body moves; they go back to their parent when the legs are at rest again.
            for (Leg &l : legs) {
                Vector3 p = l.target->get_global_position();
                l.target->set_as_top_level(true);
                l.target->set_global_position(p);
                l.planted = p;
                l.from = p;
                l.to = p;
            }
            last_pos = host->get_global_position();
            last_basis = host->get_global_basis().orthonormalized();
        }
        inactive_k = 0.0;
        CharacterBody3D *cb = Object::cast_to<CharacterBody3D>(host);
        bool on_floor = !cb || cb->is_on_floor();
        if (!on_floor && action.is_empty()) {
            // is_on_floor() flickers for a frame or two while walking and turning; only real clearance counts.
            bool hit = false;
            Vector3 ground = ground_point(host->get_global_position(), nullptr, &hit);
            Vector3 up = host->get_global_basis().get_column(1).normalized();
            on_floor = hit && (host->get_global_position() - ground).dot(up) < 0.04;
            // Rolling over a corner onto a wall the body is briefly off the floor, but its feet still stand on
            // surfaces: that is not "air".
            // A jump launch moves fast away from every surface under the feet (> 1 m/s along each contact normal)
            // and still counts as air while the feet have not left their footholds yet. Measured against the
            // contact normals, not world vertical: a fast climb over a floor/wall corner (a 5x stress test:
            // 2.25 m/s up) moves away from the floor but into the wall, so it is not a launch.
            if (!on_floor) {
                double away = 0.0;
                Vector3 v = cb ? cb->get_velocity() : Vector3();
                int touching = feet_in_contact(v, &away);
                // The surface the foot probes see ahead counts too: at 3x the front feet are mid-step onto the wall,
                // only the back feet stand (on the floor), yet the body is moving into the wall the probes found.
                if (probe_normal != Vector3()) away = MIN(away, v.dot(probe_normal));
                if (touching >= 2 && away < 1.0) on_floor = true;
                // Cresting a narrow top (a pillar's): the feet grip its sides, so only one or none counts as touching,
                // yet the body moves into its footholds (at least 0.1 m/s), not away from them, and is not falling onto
                // them (that is a landing) - that is not air (else the landing pose pulls all eight feet in).
                if (touching >= 1 && away < -0.1 && v.dot(up) > -0.3)
                    on_floor = true;  // not falling onto it (a landing)
            }
        }
        airborne_time = on_floor ? 0.0 : airborne_time + p_delta;
        if (action.is_empty() && airborne_time > 0.06) {
            // Left the floor without a Jump action (a Motion3D jump, walking off a ledge): air pose + landing.
            action = "air";
            takeoff = host->get_global_position() - host_velocity() * airborne_time;
            surface_leave = takeoff;
            act_t = 0.0;
            air_peak_up = 0.0;
            air_fall_speed = 0.0;
            crouch_total = MAX(crouch, 0.0);
            for (Leg &l : legs) l.stepping = false;
        }
        if (action.is_empty()) {
            walk_tick(p_delta);
        } else {
            action_tick(p_delta);
            settle_body(p_delta);
            if (action.is_empty()) {
                last_pos = host->get_global_position();
                last_basis = host->get_global_basis().orthonormalized();
            }
        }
    } else {
        rest_tick(p_delta);
    }
    if (!capture_phase.is_empty() && action != "web") end_capture(false);  // off the line (landed, cut): let go
    update_hold(p_delta);
    update_tow();
    update_thread();
    if (action != "air") sail_k = 0.0;
    update_sail();
    update_skeleton_rest();
    expose();
}

// Rest Range (benchmark: 16 sleeping enemy bugs still cost ~0.27 ms each a tick): a creature that
// stands at rest far from the camera has the same pose every frame, yet its skeleton re-ran the IK, spring bones and
// leg collision every frame. After 1 s at rest beyond the range its skeleton's modifiers are switched to manual (the
// pose stays as it is); any step, action, hold, tow or coming into range switches them back the same tick.
void ProceduralMotionRig::update_skeleton_rest() {
    Skeleton3D *skeleton = get_skeleton();
    if (!skeleton) return;
    double range = num("rest_range", 15.0);
    bool still = range > 0.0 && inactive_k >= 1.0 && action.is_empty() && sail_k <= 0.0 && !held_id.is_valid() &&
            !tow_id.is_valid();
    bool far = false;
    if (still) {
        Viewport *vp = skeleton->get_viewport();
        Camera3D *cam = vp ? vp->get_camera_3d() : nullptr;
        far = cam && cam->get_global_position().distance_to(skeleton->get_global_position()) > range;
    }
    rest_time = (still && far) ? rest_time + get_physics_process_delta_time() : 0.0;
    bool rest = rest_time >= 1.0;
    if (rest == skeleton_resting) return;
    skeleton_resting = rest;
    if (rest) {
        saved_modifier_mode = (int)skeleton->get_modifier_callback_mode_process();
        skeleton->set_modifier_callback_mode_process(Skeleton3D::MODIFIER_CALLBACK_MODE_PROCESS_MANUAL);
    } else {
        skeleton->set_modifier_callback_mode_process((Skeleton3D::ModifierCallbackModeProcess)saved_modifier_mode);
    }
}

void ProceduralMotionRig::_process_modification_with_delta(double p_delta) {
    if (!ready_ok || !host || !get_skeleton()) return;
    apply_joint_axes();
    aim_poles();
    pose_fangs();
}

void ProceduralMotionRig::plant_all_on_ground(const Vector3 &p_lead) {
    Transform3D xf = host->get_global_transform();
    for (Leg &l : legs) {
        l.stepping = false;
        place_foot(l, foot_ground(l, xf.xform(l.home_local) + p_lead));
    }
}

void ProceduralMotionRig::_notification(int p_what) {
    if (p_what == NOTIFICATION_EXIT_TREE && capture_id.is_valid()) end_capture(false);
}

Vector3 ProceduralMotionRig::host_velocity() const {
    if (CharacterBody3D *cb = Object::cast_to<CharacterBody3D>(host)) return cb->get_velocity();
    return velocity;
}

// Local variables on the host (prefix default "motion") for the graph: surface, feet, speed, steps.
void ProceduralMotionRig::expose() {
    String prefix = text("expose_prefix", "motion");
    if (prefix.is_empty()) return;
    int planted = 0;
    for (const Leg &l : legs) planted += l.stepping ? 0 : 1;
    Vector3 up = host->get_global_basis().get_column(1).normalized();
    Dictionary locals = host->get_meta("local_variables", Dictionary());
    locals[prefix + "_surface"] = inactive_k >= 1.0 && surface == "none" ? String("none") : surface;
    locals[prefix + "_feet_planted"] = (int64_t)planted;
    // Feet actually standing on a surface (a ceiling walker below Ceiling Grip of these should let go - the graph
    // decides, e.g. Variable listener -> Gravity down + Air state).
    locals[prefix + "_feet_touching"] = (int64_t)feet_in_contact();
    locals[prefix + "_surface_allowed"] = surface_allowed;
    locals[prefix + "_wall_touch"] = wall_touch;
    locals[prefix + "_wall_touch_normal"] = wall_touch_normal;
    locals[prefix + "_speed"] = (velocity - up * velocity.dot(up)).length();
    locals[prefix + "_action"] = inactive_k > 0.0 ? String("rest") : (action.is_empty() ? String("walk") : action);
    if (action == "web" || action == "web_land") {
        Transform3D hx = host->get_global_transform();
        Vector3 spin_off = web_settings.get("spinneret_offset", Vector3(0, 0.05, -0.12));
        locals[prefix + "_web_anchor"] = web_anchor;
        locals[prefix + "_web_spinneret"] = hx.xform(spin_off);
        locals[prefix + "_web_mode"] = web_mode;  // lower / hold / climb
    }
    locals[prefix + "_landed"] = landed_tick && !event_is_strike;
    locals[prefix + "_land_speed"] =
            land_impact;  // how fast the last landing came down (m/s): bouncy surfaces scale with it
    locals[prefix + "_struck"] = landed_tick && event_is_strike;
    locals[prefix + "_flinch"] = flinch;
    locals[prefix + "_holding"] = hold_mode;  // "" / "carry" / "drag"
    locals[prefix + "_capture"] = capture_phase;  // "" / "open" / "close" / "hold" / "reopen"
    locals[prefix + "_captured"] = capture_phase == "hold" && capture_id.is_valid();  // holding a prey
    locals[prefix + "_towing"] = tow_id.is_valid();
    locals[prefix + "_gliding"] = sail_k > 0.5;  // Silk Sail open
    locals[prefix + "_lift"] = sail_k > 0.5 ? gliding_lift : 0.0;  // inside a lift zone: its up speed
    locals[prefix + "_step_leg"] = (int64_t)step_leg;
    if (step_leg >= 0) {
        locals[prefix + "_step_position"] = step_position;
        locals[prefix + "_step_normal"] = step_normal;
    }
    host->set_meta("local_variables", locals);
}

// ProceduralMotionExecutor

void ProceduralMotionExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &ProceduralMotionExecutor::execute);
}

ProceduralMotionExecutor::ProceduralMotionExecutor() { set_brick_type(TYPE_EXECUTOR); }

void ProceduralMotionExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;
    Node3D *host = Object::cast_to<Node3D>(runtime_node->get_parent());
    if (!host) return;
    Dictionary props = get_properties();
    bool verbose = props.get("verbose", false).operator bool();

    Skeleton3D *skeleton = nullptr;
    String skeleton_path = props.get("skeleton_path", "").operator String();
    skeleton = skeleton_path.is_empty() ? gdlink::find_first_skeleton(host)
                                        : Object::cast_to<Skeleton3D>(host->get_node_or_null(NodePath(skeleton_path)));
    Node *ik = nullptr;
    if (skeleton) {
        String ik_path = props.get("ik_path", "").operator String();
        ik = ik_path.is_empty() ? find_ik(skeleton) : skeleton->get_node_or_null(NodePath(ik_path));
    }
    Node3D *body = nullptr;
    if (skeleton) {
        String body_path = props.get("body_path", "").operator String();
        body = body_path.is_empty() ? Object::cast_to<Node3D>(skeleton->get_parent())
                                    : Object::cast_to<Node3D>(host->get_node_or_null(NodePath(body_path)));
    }
    if (!skeleton || !ik || !body) {
        String why = !skeleton ? "no Skeleton3D under the host"
                               : (!ik ? "no IK node (CCDIK3D) under the Skeleton3D" : "no body node");
        if (warned != why && OS::get_singleton()->is_debug_build()) {
            warned = why;
            UtilityFunctions::push_warning(
                    vformat("[ProcMo] '%s': %s; the brick does nothing", String(get_name()), why));
        }
        return;
    }

    // One rig per skeleton, shared by every ProcMo brick on this creature.
    ProceduralMotionRig *rig = nullptr;
    for (int i = 0; i < skeleton->get_child_count(true); i++) {
        rig = Object::cast_to<ProceduralMotionRig>(skeleton->get_child(i, true));
        if (rig) break;
    }
    if (!rig) {
        rig = memnew(ProceduralMotionRig);
        rig->set_name("ProceduralMotionRig");
        skeleton->add_child(rig, false, Node::INTERNAL_MODE_FRONT);  // runtime only, runs before the IK node
        ProceduralMotionCollide *collide = memnew(ProceduralMotionCollide);
        collide->set_name("ProceduralMotionCollide");
        collide->rig = rig;
        skeleton->add_child(collide, false, Node::INTERNAL_MODE_BACK);  // runs after the IK node: legs out of the world
        rig->settings = props;
        if (!rig->setup(host, skeleton, ik, body)) {
            if (warned != rig->setup_error && OS::get_singleton()->is_debug_build()) {
                warned = rig->setup_error;
                UtilityFunctions::push_warning(
                        vformat("[ProcMo] '%s': %s; the brick does nothing", String(get_name()), rig->setup_error));
            }
        } else if (verbose) {
            UtilityFunctions::print(vformat("[ProcMo] %s | rig ready: %d legs, gait %s", String(get_name()),
                    (int)rig->legs.size(), props.get("gait", "Trot").operator String()));
        }
    }
    const double tick_delta = LogicBrick::logic_tick_delta(runtime_node);
    rig->set_tick_delta(tick_delta);
    String action = props.get("action", "Walk").operator String();
    if (action == "Walk") {
        rig->settings = props;
        rig->walk_frame = (int64_t)Engine::get_singleton()->get_physics_frames();
    } else if (action == "Jump") {
        // A pulse: starts a jump when the creature is on its feet and not already busy (motion_action says when).
        bool started = rig->start_jump(props);
        if (verbose && started) {
            UtilityFunctions::print(vformat("[ProcMo] %s | Jump %s distance=%.2f height=%.2f windup=%.2f",
                    String(get_name()), props.get("jump_direction", "Forward").operator String(),
                    (double)props.get("jump_distance", 1.0), (double)props.get("jump_height", 0.3), rig->windup_total));
        }
    } else if (action == "Grab") {
        bool started = rig->grab(props);
        if (verbose && started)
            UtilityFunctions::print(vformat("[ProcMo] %s | Grab %s", String(get_name()), rig->hold_mode));
    } else if (action == "Capture") {
        bool done = rig->capture(props);
        if (verbose && done) {
            Node *prey = Object::cast_to<Node>(ObjectDB::get_instance(rig->capture_id));
            UtilityFunctions::print(rig->capture_phase == "open"
                            ? vformat("[ProcMo] %s | Capture: legs open, prey %s", String(get_name()),
                                      prey ? String(prey->get_name()) : String("none"))
                            : vformat("[ProcMo] %s | Capture: let go", String(get_name())));
        }
    } else if (action == "Tow") {
        bool started = rig->tow(props);
        if (verbose && started)
            UtilityFunctions::print(vformat("[ProcMo] %s | Tow length=%.2f", String(get_name()), rig->tow_length));
    } else if (action == "Reel") {
        rig->reel(props, tick_delta);
    } else if (action == "Release") {
        String mode = props.get("release_mode", "Drop").operator String();
        bool done = rig->release(props);
        if (verbose && done) UtilityFunctions::print(vformat("[ProcMo] %s | Release %s", String(get_name()), mode));
    } else if (action == "Glide") {
        rig->glide(props, tick_delta);
    } else if (action == "Attack") {
        bool started = rig->start_attack(props);
        if (verbose && started)
            UtilityFunctions::print(vformat("[ProcMo] %s | Attack rear=%.0f deg strike=%.2f s", String(get_name()),
                    (double)props.get("rear_pitch", 22.0), (double)props.get("strike_time", 0.09)));
    } else if (action == "Web Hang") {
        bool started = rig->start_web(props);
        if (verbose && started)
            UtilityFunctions::print(vformat("[ProcMo] %s | Web Hang length=%.2f floor=%.2f", String(get_name()),
                    rig->web_length, rig->web_floor));
    } else if (action == "Web Control") {
        rig->web_control(props, tick_delta);
        if (verbose)
            UtilityFunctions::print(vformat("[ProcMo] %s | Web Control %s (line %s)", String(get_name()),
                    props.get("web_command", "Hold").operator String(), rig->web_mode));
    } else if (action == "Take Hit") {
        Vector3 from_dir = props.get("hit_direction", Vector3(0, 0, -1));
        double strength = props.get("hit_strength", 1.6);
        rig->take_hit(from_dir, strength);
        if (verbose)
            UtilityFunctions::print(vformat("[ProcMo] %s | Take Hit from (%.2f,%.2f,%.2f) strength=%.2f",
                    String(get_name()), from_dir.x, from_dir.y, from_dir.z, strength));
    }
    if (rig->landed_tick && action == "Walk") {
        // Landing / strike flags last one GDLink tick (graph listeners read the exposed variables during the tick
        // before executors run), then the creature's Walk brick clears them - physics may tick faster than GDLink.
        if (verbose)
            UtilityFunctions::print(vformat("[ProcMo] %s | %s", String(get_name()),
                    rig->event_is_strike ? String("strike landed") : String("landed feet-first")));
        rig->landed_tick = false;
    }
    if (verbose && rig->step_leg >= 0) {
        UtilityFunctions::print(
                vformat("[ProcMo] %s | step leg=%d surface=%s planted=(%.2f,%.2f,%.2f)", String(get_name()),
                        rig->step_leg, rig->surface, rig->step_position.x, rig->step_position.y, rig->step_position.z));
    }
}

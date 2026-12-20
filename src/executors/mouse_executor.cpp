/**
 * MouseExecutor - cursor visibility and mouse look.
 *
 * Modes: Cursor Visibility, Mouse Look ("FPS Look" is accepted as another name for Mouse Look).
 *
 * Mouse Look reads mouse_delta from runtime's _mouse_state dict,
 * applies yaw/pitch rotation with optional smoothing and pitch clamping.
 */

#include "mouse_executor.h"
#include "../core/brick_schema.h"
#include "../core/runtime_look.h"
#include "../core/node_lookup.h"
#include "../core/path_policy.h"
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(MouseExecutor) {
    s.id("mouse_executor")
            .name("Mouse")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("System")
            .menu_slot(307)
            .menu_separator()
            .icon("Mouse");
    s.dimension("Shared")
            .hosts({ "Node2D", "Node3D", "Control" })
            .menu_tooltip(
                    "Turns mouse motion into 3D camera look. Use Cursor for changing the cursor graphic or capture behavior.");
    s.prop_option("mode", "Cursor Visibility", { "Cursor Visibility", "Mouse Look" })
            .label("Mode")
            .tooltip(
                    "Cursor Visibility handles cursor show/hide/lock/cursor art. Mouse Look handles captured look rotation.");
    s.prop_bool("visible", true)
            .label("Visible")
            .tooltip("[Cursor Visibility] Show or hide the cursor.")
            .visible_if("mode", "Cursor Visibility");
    s.prop_option("cursor_state", "None", { "None", "On Over", "On Press", "On Release" })
            .label("Cursor State")
            .tooltip("[Cursor Visibility] Choose which custom cursor slot to apply.")
            .visible_if("mode", "Cursor Visibility");
    s.prop_string("cursor_none", "")
            .label("Cursor (None)")
            .tooltip("[Cursor Visibility] Default cursor texture path (empty = system cursor).")
            .visible_if("cursor_state", "None")
            .visible_if("mode", "Cursor Visibility");
    s.prop_string("cursor_over", "")
            .label("Cursor (Over)")
            .tooltip("[Cursor Visibility] Cursor texture while hovering.")
            .visible_if("cursor_state", "On Over")
            .visible_if("mode", "Cursor Visibility");
    s.prop_string("cursor_press", "")
            .label("Cursor (Press)")
            .tooltip("[Cursor Visibility] Cursor texture while pressed.")
            .visible_if("cursor_state", "On Press")
            .visible_if("mode", "Cursor Visibility");
    s.prop_string("cursor_release", "")
            .label("Cursor (Release)")
            .tooltip("[Cursor Visibility] Cursor texture on release.")
            .visible_if("cursor_state", "On Release")
            .visible_if("mode", "Cursor Visibility");
    s.prop_option("cursor_behavior", "Default", { "Default", "Screen Locked", "Center Locked" })
            .label("Behavior")
            .tooltip(
                    "[Cursor Visibility] Default = visible/hidden. Screen Locked = confined to window. Center Locked = captured to center.")
            .visible_if("mode", "Cursor Visibility");
    s.prop_option("activation", "Always",
             { "Always", "Left Click", "Right Click", "Middle Click", "Not Left Click", "Not Right Click",
                     "Not Middle Click" })
            .label("Activation")
            .tooltip("[Mouse Look] Always-on or hold-to-look activation.")
            .visible_if("mode", "Mouse Look");
    s.prop_string("pivot_node", "")
            .label("Pivot Node")
            .tooltip("[Mouse Look] Optional pitch pivot node. Empty = parent handles both axes.")
            .visible_if("mode", "Mouse Look");
    s.prop_option("axis_mapping", "Both", { "Both", "Horizontal", "Vertical" })
            .label("Axis")
            .tooltip("[Mouse Look] Which axes to affect.")
            .visible_if("mode", "Mouse Look");
    s.prop_option("yaw_axis", "Parent Up", { "Parent Up", "Own Up", "Follow Node Up" })
            .label("Yaw Axis")
            .tooltip(
                    "[Mouse Look] What left / right turns about. Parent Up: the parent's up (the world's for a top-level node). Own Up: the node's own up, so a creature on a wall or ceiling turns on its surface. Follow Node Up: the node's up follows Up Node's up (smoothly, keeping the heading) and it turns about that - an orbit camera that stands on the surface its character stands on.")
            .visible_if("mode", "Mouse Look");
    s.prop_string("up_node", "")
            .label("Up Node")
            .tooltip(
                    "[Mouse Look] Path from this node to the node whose up it follows (e.g. .. for the character a top-level camera pivot belongs to).")
            .visible_if("mode", "Mouse Look")
            .visible_if("yaw_axis", "Follow Node Up");
    s.prop_float("up_follow_speed", 8.0)
            .label("Up Follow Speed")
            .tooltip("[Mouse Look] How fast the up catches up (per second; 0 = at once).")
            .min(0.0)
            .max(60.0)
            .step(0.5)
            .visible_if("mode", "Mouse Look")
            .visible_if("yaw_axis", "Follow Node Up");
    s.prop_float("sensitivity", 0.2)
            .label("Sensitivity")
            .tooltip("[Mouse Look] Mouse movement multiplier.")
            .min(0.01)
            .max(2.0)
            .visible_if("mode", "Mouse Look");
    s.prop_float("min_pitch", -90.0)
            .label("Min Pitch")
            .tooltip("[Mouse Look] Minimum pitch angle.")
            .min(-90.0)
            .max(0.0)
            .visible_if("mode", "Mouse Look");
    s.prop_float("max_pitch", 90.0)
            .label("Max Pitch")
            .tooltip("[Mouse Look] Maximum pitch angle.")
            .min(0.0)
            .max(90.0)
            .visible_if("mode", "Mouse Look");
    s.prop_bool("gamepad_look", true)
            .label("Gamepad Look")
            .tooltip("[Mouse Look] The right stick turns the view too (alongside the mouse).")
            .visible_if("mode", "Mouse Look");
    s.prop_float("gamepad_look_speed", 120.0)
            .label("Stick Speed")
            .tooltip("[Mouse Look] Degrees per second at full tilt of the right stick.")
            .min(0.0)
            .max(1080.0)
            .step(5.0)
            .visible_if("gamepad_look", true)
            .visible_if("mode", "Mouse Look");
    s.prop_float("gamepad_dead_zone", 0.15)
            .label("Stick Dead Zone")
            .tooltip("[Mouse Look] Right-stick tilt below this is ignored.")
            .min(0.0)
            .max(0.95)
            .step(0.01)
            .visible_if("gamepad_look", true)
            .visible_if("mode", "Mouse Look");
    s.prop_int("gamepad_device", 0)
            .label("Stick Device")
            .tooltip("[Mouse Look] Which gamepad (0 = first).")
            .min(0)
            .max(7)
            .visible_if("gamepad_look", true)
            .visible_if("mode", "Mouse Look");
    s.prop_option("gamepad_button", "None", { "None", "A", "B", "X", "Y", "LB", "RB", "LS", "RS", "Back", "Start" })
            .label("Pad Button")
            .tooltip(
                    "[Mouse Look] A held gamepad button counts as the activation's mouse button (Right Click + LB: steer with either; Not Right Click + LB: pauses while either is held).")
            .visible_if("mode", "Mouse Look");
    s.prop_float("smoothing", 0.0)
            .label("Smoothing")
            .tooltip("[Mouse Look] Camera lag/weight (0 = instant).")
            .min(0.0)
            .max(0.99)
            .visible_if("mode", "Mouse Look");
    s.prop_bool("invert_y", false)
            .label("Invert Y")
            .tooltip("[Mouse Look] Invert vertical mouse movement.")
            .visible_if("mode", "Mouse Look");
    s.prop_bool("capture_mouse", true)
            .label("Capture Mouse")
            .tooltip("[Mouse Look] Capture and center-lock the mouse while active.")
            .visible_if("mode", "Mouse Look");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log mouse executor mode and parameters when the brick executes.")
            .hidden();
}

void MouseExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &MouseExecutor::execute);
}

MouseExecutor::MouseExecutor() { set_brick_type(TYPE_EXECUTOR); }

static void execute_cursor_visibility(const gdlink::MouseConfig &c, const String &brick_label) {
    Input *input = Input::get_singleton();
    if (!input) return;

    const bool visible = c.visible;
    const String &cursor_behavior = c.cursor_behavior;

    if (cursor_behavior == "Center Locked") {
        input->set_mouse_mode(Input::MOUSE_MODE_CAPTURED);
    } else if (cursor_behavior == "Screen Locked") {
        if (visible) {
            input->set_mouse_mode(Input::MOUSE_MODE_CONFINED);
        } else {
            input->set_mouse_mode(Input::MOUSE_MODE_CONFINED_HIDDEN);
        }
    } else {
        // Default
        if (visible) {
            input->set_mouse_mode(Input::MOUSE_MODE_VISIBLE);
        } else {
            input->set_mouse_mode(Input::MOUSE_MODE_HIDDEN);
        }
    }

    // Custom cursor (cursor_<state>)
    const String &cursor_path = c.cursor_path;
    if (!cursor_path.is_empty()) {
        Ref<Resource> res = GDLinkPathPolicy::load_resource(cursor_path, "Mouse");
        Ref<Texture2D> tex = res;
        if (tex.is_valid()) { input->set_custom_mouse_cursor(tex); }
    }

    if (c.verbose) {
        UtilityFunctions::print(vformat("[Mouse] %s | Cursor Visibility | visible=%s behavior=%s state=%s cursor=%s",
                brick_label, visible ? "true" : "false", cursor_behavior, c.cursor_state,
                cursor_path.is_empty() ? "<system>" : cursor_path));
    }
}

// This tick's length: the runtime's physics step (the Mouse brick runs from the GDLink tick).
static double runtime_delta(Node *runtime_node) {
    (void)runtime_node;
    return 1.0 / MAX((double)Engine::get_singleton()->get_physics_ticks_per_second(), 1.0);
}

static void execute_fps_look(Node *runtime_node, const gdlink::MouseConfig &c, const String &brick_label) {
    Node *parent = runtime_node->get_parent();
    if (!parent) return;

    Node3D *parent3d = Object::cast_to<Node3D>(parent);
    if (!parent3d) return;

    const double sensitivity = c.sensitivity * 0.01;
    const bool capture_mouse = c.capture_mouse;
    const String &pivot_name = c.pivot_node;

    Input *input = Input::get_singleton();
    if (!input) return;

    // Escape suspends mouse motion and capture. The right stick can still turn the camera.
    const bool mouse_paused = GDLinkRuntimeLook::is_mouse_look_paused(runtime_node);
    // Determine pitch target (pivot node or parent itself)
    Node3D *pitch_target = parent3d;
    if (!pivot_name.is_empty()) {
        Node *pivot = NodeLookup::find_scene_first(pivot_name, parent);
        Node3D *pivot3d = pivot ? Object::cast_to<Node3D>(pivot) : nullptr;
        if (pivot3d) pitch_target = pivot3d;
    }

    // Yaw Axis (turning on a wall or upside down):
    // - "Parent Up" (the default): turn about the parent's up - the world's for a top-level node.
    // - "Own Up": turn about the node's own up, so a creature on a wall or a ceiling turns on its surface.
    // - "Follow Node Up": the node's up follows Up Node's up (smoothly, Up Follow Speed per second, keeping the
    // heading)
    //   and it turns about that up: a free orbit camera that stands on whatever surface the character stands on.
    //   The following runs every tick, also while the look is inactive or the mouse is still.
    Vector3 yaw_up;   // the global axis to turn about (zero: the parent's up)
    if (c.yaw_axis == gdlink::MouseConfig::OWN_UP) {
        yaw_up = parent3d->get_global_transform().basis.get_column(1).normalized();
    } else if (c.yaw_axis == gdlink::MouseConfig::FOLLOW_NODE_UP) {
        Node3D *up_node = Object::cast_to<Node3D>(NodeLookup::find_scene_first(c.up_node, parent));
        Basis gb = parent3d->get_global_transform().basis.orthonormalized();
        Vector3 cur = gb.get_column(1);
        if (up_node) {
            Vector3 want = up_node->get_global_transform().basis.get_column(1).normalized();
            double speed = c.up_follow_speed;
            double w = speed <= 0.0 ? 1.0 : 1.0 - Math::exp(-speed * runtime_delta(runtime_node));
            double angle = cur.angle_to(want);
            if (angle > 1e-4) {
                Vector3 axis = cur.cross(want);
                // upside down in one step: turn about the forward axis, which keeps the heading
                axis = axis.length() > 1e-6 ? axis.normalized() : gb.get_column(2).normalized();
                Transform3D g = parent3d->get_global_transform();
                g.basis = Basis(axis, angle * w) * g.basis;
                parent3d->set_global_transform(g);
                cur = g.basis.get_column(1).normalized();
            }
        }
        yaw_up = cur;
    }
    // The mouse: GDLinkRuntime turns a Mouse Look per mouse event (GDLinkRuntimeLook::on_input), always
    // about the parent's up. A look on another Yaw Axis takes the mouse here instead, from the runtime's mouse_state,
    // and marks it (fps_look_native) so that path leaves this runtime's mouse alone.
    const bool native_mouse = c.yaw_axis != gdlink::MouseConfig::PARENT_UP;
    const String ms_key = native_mouse ? "mouse_state" : "_mouse_state";
    if (native_mouse) {
        Variant rms = runtime_node->get("mouse_state");
        if (rms.get_type() == Variant::DICTIONARY) {
            Dictionary d = rms;
            d["fps_look_native"] = true;
        }
    }

    // Activation check
    bool should_activate = false;
    switch (c.activation) {
        case gdlink::MouseConfig::ALWAYS: should_activate = true; break;
        case gdlink::MouseConfig::HELD: should_activate = input->is_mouse_button_pressed(c.activation_button); break;
        // "Not Right Click" = steer mode (WoW style): the free orbit pauses while right mouse steers the creature.
        case gdlink::MouseConfig::NOT_HELD:
            should_activate = !input->is_mouse_button_pressed(c.activation_button);
            break;
        case gdlink::MouseConfig::NEVER: break;
    }

    // Gamepad Button: a held pad button counts as this
    // look's mouse button - with "Right Click" (the WoW steer) holding LB steers too, and a "Not Right Click" orbit
    // pauses while it is held.
    if (c.gamepad_button >= 0 && c.activation != gdlink::MouseConfig::ALWAYS) {
        const bool held = input->is_joy_button_pressed(c.gamepad_device, (JoyButton)c.gamepad_button);
        if (c.activation_not)
            should_activate = should_activate && !held;
        else
            should_activate = should_activate || held;
    }

    if (!should_activate) {
        // Motion while inactive is not for this look: drop it, or it lands all at once when the look turns on again (a
        // jerk on pressing / releasing the button).
        Variant idle_ms = runtime_node->get(ms_key);
        if (idle_ms.get_type() == Variant::DICTIONARY) {
            Dictionary idle_state = idle_ms;
            idle_state["mouse_delta"] = Vector2();
        }
        // A "Not ... Click" look is inactive exactly while another look (that button's) takes over: keep the capture,
        // or the two would grab and release the cursor in turn every tick.
        if (!mouse_paused && capture_mouse && !c.activation_not &&
                GDLinkRuntimeLook::get_mouse_mode() == Input::MOUSE_MODE_CAPTURED &&
                GDLinkRuntimeLook::may_drive_capture(runtime_node)) {
            // Release capture and warp mouse to center
            Viewport *viewport = parent->get_viewport();
            if (viewport) {
                Vector2 center = viewport->get_visible_rect().size / 2.0;
                input->warp_mouse(center);
            }
            GDLinkRuntimeLook::release_mouse(runtime_node);
        }
        return;
    }

    // Capture mouse - only when it is not captured yet (else the cursor flickers at the centre of the
    // screen): setting the mode again every tick re-applies the capture each time, and a game running embedded in the
    // editor passes every change through the editor's window.
    if (capture_mouse) GDLinkRuntimeLook::capture_mouse(runtime_node);

    if (c.verbose) {
        UtilityFunctions::print(
                vformat("[Mouse] %s | Mouse Look | activation=%s capture=%s sensitivity=%.3f axis=%s pivot=%s",
                        brick_label, c.activation_name, capture_mouse ? "true" : "false", c.sensitivity, c.axis_mapping,
                        pivot_name.is_empty() ? "<self>" : pivot_name));
    }

    // Get mouse delta from the runtime's mouse state (see native_mouse above)
    // (No mouse state yet - the mouse has not moved - still lets the right stick turn the view.)
    Variant ms_var = runtime_node->get(ms_key);
    Vector2 mouse_delta;
    if (ms_var.get_type() == Variant::DICTIONARY) {
        Dictionary mouse_state = ms_var;
        if (!mouse_paused) mouse_delta = mouse_state.get("mouse_delta", Vector2()).operator Vector2();
        // Clear delta after reading (dict is reference-counted, modifies in-place)
        mouse_state["mouse_delta"] = Vector2();
    }

    // Right stick: Gamepad Look turns at
    // Stick Speed deg/s at full tilt, outside a small dead zone, alongside the mouse.
    Vector2 stick;
    if (c.gamepad_look) {
        const int device = c.gamepad_device;
        stick = Vector2(input->get_joy_axis(device, JOY_AXIS_RIGHT_X), input->get_joy_axis(device, JOY_AXIS_RIGHT_Y));
        const double dz = c.gamepad_dead_zone;
        double len = stick.length();
        stick = len > dz ? stick * ((len - dz) / (1.0 - dz)) / len : Vector2();
    }
    if (mouse_delta.is_zero_approx() && stick.is_zero_approx()) return;

    // Calculate rotation amounts
    double stick_rate = Math::deg_to_rad(c.gamepad_look_speed) * MAX(runtime_delta(runtime_node), 0.0);
    double yaw_amount = -mouse_delta.x * sensitivity - stick.x * stick_rate;
    double pitch_amount = -mouse_delta.y * sensitivity - stick.y * stick_rate;

    if (c.invert_y) pitch_amount = -pitch_amount;

    // Apply smoothing
    if (c.smoothing > 0.0) {
        double smooth_factor = 1.0 - c.smoothing;
        yaw_amount *= smooth_factor;
        pitch_amount *= smooth_factor;
    }

    // Apply yaw (horizontal rotation on parent)
    if (c.yaw) {
        if (yaw_up.is_zero_approx()) {
            parent3d->rotate_y(yaw_amount);
        } else {
            parent3d->global_rotate(yaw_up, yaw_amount);
        }
    }

    // Apply pitch (vertical rotation on pitch target)
    if (c.pitch) {
        pitch_target->rotate_object_local(Vector3(1, 0, 0), pitch_amount);

        // Clamp pitch
        Vector3 rot = pitch_target->get_rotation();
        if (rot.x < c.min_pitch_rad)
            rot.x = c.min_pitch_rad;
        else if (rot.x > c.max_pitch_rad)
            rot.x = c.max_pitch_rad;
        pitch_target->set_rotation(rot);
    }

    // Warp mouse to center to prevent drift - not while captured: Godot already keeps a captured cursor centred, and a
    // warp there can come back as a motion event of its own, a jerk in the view.
    if (!mouse_paused && capture_mouse && GDLinkRuntimeLook::get_mouse_mode() != Input::MOUSE_MODE_CAPTURED) {
        Viewport *viewport = parent->get_viewport();
        if (viewport) {
            Vector2 center = viewport->get_visible_rect().size / 2.0;
            input->warp_mouse(center);
        }
    }
}

void MouseExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    const gdlink::MouseConfig &c = config_cache.get(this);
    String brick_label = get_name().is_empty() ? String("mouse_executor") : String(get_name());

    if (c.mode == gdlink::MouseConfig::CURSOR_VISIBILITY) {
        execute_cursor_visibility(c, brick_label);
    } else if (c.mode == gdlink::MouseConfig::MOUSE_LOOK) {
        execute_fps_look(runtime_node, c, brick_label);
    } else if (c.verbose) {
        UtilityFunctions::print(vformat("[Mouse] %s | Unsupported mode=%s", brick_label, c.mode_name));
    }
}

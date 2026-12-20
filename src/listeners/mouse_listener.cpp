/**
 * MouseListener
 *
 * All mouse events (button, movement, wheel, mouse-over) evaluated natively.
 * Movement/Wheel read the runtime's mouse_state (filled by GDLinkRuntimeInput::capture_input).
 * Mouse Over uses physics raycasting + visual node hit testing.
 */

#include "mouse_listener.h"
#include "../core/brick_schema.h"
#include "listener_output_utils.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/sprite2d.hpp>
#include <godot_cpp/classes/animated_sprite2d.hpp>
#include <godot_cpp/classes/sprite_frames.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/collision_object2d.hpp>
#include <godot_cpp/classes/collision_object3d.hpp>
#include <godot_cpp/classes/area2d.hpp>
#include <godot_cpp/classes/world2d.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/classes/physics_direct_space_state2d.hpp>
#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters3d.hpp>
#include <godot_cpp/classes/physics_point_query_parameters2d.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(MouseListener) {
    s.id("mouse_listener").name("Mouse").category(LogicBrick::TYPE_LISTENER).menu("Input").menu_slot(202).icon("Mouse");
    s.dimension("Shared")
            .hosts({ "Node2D", "Node3D", "Control" })
            .menu_tooltip(
                    "Reacts to mouse buttons, movement, wheel, or hover and can write input data into variables.");
    s.prop_option("mouse_event", "Left Button",
             { "Left Button", "Right Button", "Middle Button", "Button 4", "Button 5", "Any Button", "Movement X",
                     "Movement Y", "Movement XY", "Wheel Up", "Wheel Down", "Wheel Delta", "Mouse Over",
                     "Mouse Over Any" })
            .label("Event")
            .tooltip("Type of mouse event to detect");
    s.prop_option("input_mode", "On Press", { "While Held", "On Press", "On Release" })
            .label("Input")
            .tooltip("When to trigger (for button events)");
    s.prop_float("movement_threshold", 1.0)
            .label("Move Thresh")
            .tooltip("Minimum pixel movement to trigger (for Movement events)")
            .min(0.1)
            .max(100.0);
    s.prop_float("wheel_sensitivity", 1.0)
            .label("Wheel Sens")
            .tooltip("Wheel scroll sensitivity multiplier (for Wheel events)")
            .min(0.1)
            .max(10.0);
    s.prop_bool("expose_mouse_data", false)
            .label("Expose Data")
            .tooltip("Write mouse position, world position, delta, and wheel values into variables");
    s.prop_option("expose_scope", "Local", { "Local", "Global" })
            .label("Expose Scope")
            .tooltip("Where exposed mouse variables are written")
            .visible_if("expose_mouse_data", true);
    s.prop_variable("expose_position_var", "")
            .label("Position Var")
            .tooltip("Variable that receives screen/viewport mouse position")
            .visible_if("expose_mouse_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_world_2d_var", "")
            .label("World2D Var")
            .tooltip("Variable that receives 2D world mouse position")
            .visible_if("expose_mouse_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_delta_var", "")
            .label("Delta Var")
            .tooltip("Variable that receives mouse delta")
            .visible_if("expose_mouse_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_wheel_delta_var", "")
            .label("Wheel Var")
            .tooltip("Variable that receives wheel delta")
            .visible_if("expose_mouse_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_x_var", "")
            .label("X Var")
            .tooltip("Variable that receives mouse screen X")
            .visible_if("expose_mouse_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_y_var", "")
            .label("Y Var")
            .tooltip("Variable that receives mouse screen Y")
            .visible_if("expose_mouse_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_world_x_var", "")
            .label("World X Var")
            .tooltip("Variable that receives 2D world X")
            .visible_if("expose_mouse_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_world_y_var", "")
            .label("World Y Var")
            .tooltip("Variable that receives 2D world Y")
            .visible_if("expose_mouse_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_delta_x_var", "")
            .label("Delta X Var")
            .tooltip("Variable that receives mouse delta X")
            .visible_if("expose_mouse_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_delta_y_var", "")
            .label("Delta Y Var")
            .tooltip("Variable that receives mouse delta Y")
            .visible_if("expose_mouse_data", true)
            .variable_scope_property("expose_scope");
    s.prop_string("expose_prefix", "mouse")
            .label("Expose Prefix")
            .tooltip("Compatibility fallback when explicit output variables are empty")
            .hidden();
    s.prop_bool("lock_to_center", false)
            .label("Lock Center")
            .tooltip("Capture mouse to center (FPS Mode)")
            .pack_group("constraints");
    s.prop_bool("keep_in_screen", false)
            .label("Confine")
            .tooltip("Keep mouse within window (RTS Mode)")
            .pack_group("constraints");
    s.prop_bool("invert", false)
            .label("Invert")
            .tooltip("Invert the listener output (True becomes False, False becomes True)");
}

namespace {

void expose_mouse_payload(Node *runtime_node, Node *target, bool use_global_scope, const Dictionary &props,
        const Dictionary &mouse_state) {
    Vector2 screen_position = mouse_state.get("mouse_position", Vector2()).operator Vector2();
    Vector2 world_position_2d = mouse_state.get("mouse_position_world_2d", Vector2()).operator Vector2();
    Vector2 mouse_delta = mouse_state.get("mouse_delta", Vector2()).operator Vector2();
    double wheel_delta = mouse_state.get("wheel_delta", 0.0).operator double();

    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_position_var", "expose_prefix", "position", "mouse"),
            screen_position);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_world_2d_var", "expose_prefix", "world_2d", "mouse"),
            world_position_2d);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_delta_var", "expose_prefix", "delta", "mouse"), mouse_delta);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_wheel_delta_var", "expose_prefix", "wheel_delta", "mouse"),
            wheel_delta);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_x_var", "expose_prefix", "x", "mouse"), screen_position.x);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_y_var", "expose_prefix", "y", "mouse"), screen_position.y);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_world_x_var", "expose_prefix", "world_x", "mouse"),
            world_position_2d.x);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_world_y_var", "expose_prefix", "world_y", "mouse"),
            world_position_2d.y);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_delta_x_var", "expose_prefix", "delta_x", "mouse"),
            mouse_delta.x);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_delta_y_var", "expose_prefix", "delta_y", "mouse"),
            mouse_delta.y);
}

} // namespace

void MouseListener::_bind_methods() {
    ClassDB::bind_method(D_METHOD("evaluate"), &MouseListener::evaluate);
    ClassDB::bind_method(D_METHOD("reset_state"), &MouseListener::reset_state);
}

bool MouseListener::is_complex_mouse_event(const String &event_name) {
    return event_name == "Movement X" || event_name == "Movement Y" || event_name == "Movement XY" ||
            event_name == "Wheel Up" || event_name == "Wheel Down" || event_name == "Wheel Delta" ||
            event_name == "Mouse Over" || event_name == "Mouse Over Any";
}

MouseListener::MouseListener() {
    was_left_pressed = false;
    was_right_pressed = false;
    was_middle_pressed = false;
    was_xbutton1_pressed = false;
    was_xbutton2_pressed = false;
    _is_complex_event = false;
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
    set_brick_type(TYPE_LISTENER);
}

MouseListener::~MouseListener() {
    _cached_runtime_node = nullptr;
    _cached_game_object = nullptr;
}

void MouseListener::_on_property_changed(const String &p_name, const Variant &p_old_value, const Variant &p_new_value) {
    if (p_name == "mouse_event") {
        _is_complex_event = is_complex_mouse_event(p_new_value.operator String());
        _cached_runtime_node = nullptr;
        _verbose_hold_active = false;
    }
}

bool MouseListener::get_was_pressed(int button_index) const {
    switch (button_index) {
        case MOUSE_BUTTON_LEFT: return was_left_pressed;
        case MOUSE_BUTTON_RIGHT: return was_right_pressed;
        case MOUSE_BUTTON_MIDDLE: return was_middle_pressed;
        case MOUSE_BUTTON_XBUTTON1: return was_xbutton1_pressed;
        case MOUSE_BUTTON_XBUTTON2: return was_xbutton2_pressed;
        default: return false;
    }
}

void MouseListener::set_was_pressed(int button_index, bool value) {
    switch (button_index) {
        case MOUSE_BUTTON_LEFT: was_left_pressed = value; break;
        case MOUSE_BUTTON_RIGHT: was_right_pressed = value; break;
        case MOUSE_BUTTON_MIDDLE: was_middle_pressed = value; break;
        case MOUSE_BUTTON_XBUTTON1: was_xbutton1_pressed = value; break;
        case MOUSE_BUTTON_XBUTTON2: was_xbutton2_pressed = value; break;
        default: break;
    }
}

// Movement events
bool MouseListener::evaluate_movement(const Dictionary &props, const Dictionary &mouse_state) {
    String mouse_event = props.get("mouse_event", "Movement X").operator String();
    double movement_threshold = props.get("movement_threshold", 1.0).operator double();

    Vector2 mouse_delta = mouse_state.get("mouse_delta", Vector2()).operator Vector2();

    if (mouse_event == "Movement X") {
        return Math::abs(mouse_delta.x) >= movement_threshold;
    } else if (mouse_event == "Movement Y") {
        return Math::abs(mouse_delta.y) >= movement_threshold;
    } else { // "Movement XY"
        return mouse_delta.length() >= movement_threshold;
    }
}

// Wheel events
bool MouseListener::evaluate_wheel(const Dictionary &props, const Dictionary &mouse_state) {
    String mouse_event = props.get("mouse_event", "Wheel Up").operator String();
    double wheel_sensitivity = props.get("wheel_sensitivity", 1.0).operator double();
    double wheel_delta = mouse_state.get("wheel_delta", 0.0).operator double();

    if (mouse_event == "Wheel Up") {
        return wheel_delta > 0;
    } else if (mouse_event == "Wheel Down") {
        return wheel_delta < 0;
    } else { // "Wheel Delta"
        return Math::abs(wheel_delta * wheel_sensitivity) > 0.01;
    }
}

// Mouse Over events
bool MouseListener::evaluate_mouse_over(bool any_object, bool mouse_over_flag) {
    Node *parent = _cached_game_object;
    if (!parent) return false;

    if (!any_object) {
        // Check specific object (Self)
        if (mouse_over_flag) return true;

        // Fallback: visual node hit testing without physics
        if (!_cached_runtime_node) return false;
        Viewport *viewport = _cached_runtime_node->get_viewport();
        if (!viewport) return false;

        // Control nodes (UI)
        Control *ctrl = Object::cast_to<Control>(parent);
        if (ctrl) {
            if (ctrl->get_mouse_filter() == Control::MOUSE_FILTER_IGNORE) return false;
            return ctrl->get_global_rect().has_point(viewport->get_mouse_position());
        }

        // Sprite2D
        Sprite2D *sprite = Object::cast_to<Sprite2D>(parent);
        if (sprite) {
            Vector2 local_pos = sprite->to_local(sprite->get_global_mouse_position());
            Rect2 rect = sprite->get_rect();
            if (sprite->is_centered()) { rect.position -= rect.size / 2.0; }
            return rect.has_point(local_pos);
        }

        // AnimatedSprite2D
        AnimatedSprite2D *anim_sprite = Object::cast_to<AnimatedSprite2D>(parent);
        if (anim_sprite) {
            Ref<SpriteFrames> frames = anim_sprite->get_sprite_frames();
            if (frames.is_valid()) {
                Ref<Texture2D> tex = frames->get_frame_texture(anim_sprite->get_animation(), anim_sprite->get_frame());
                if (tex.is_valid()) {
                    Vector2 local_pos = anim_sprite->to_local(anim_sprite->get_global_mouse_position());
                    Vector2 size = tex->get_size();
                    Rect2 rect(Vector2(), size);
                    if (anim_sprite->is_centered()) { rect.position -= size / 2.0; }
                    return rect.has_point(local_pos);
                }
            }
        }

        // 3D fallback: physics raycast
        Node3D *parent_3d = Object::cast_to<Node3D>(parent);
        if (parent_3d) {
            Camera3D *cam = viewport->get_camera_3d();
            if (cam) {
                Vector2 mpos = viewport->get_mouse_position();
                Vector3 from = cam->project_ray_origin(mpos);
                Vector3 to = from + cam->project_ray_normal(mpos) * 1000.0;

                Ref<World3D> world_3d = parent_3d->get_world_3d();
                if (world_3d.is_valid()) {
                    PhysicsDirectSpaceState3D *space_state = world_3d->get_direct_space_state();
                    if (space_state) {
                        Ref<PhysicsRayQueryParameters3D> query = PhysicsRayQueryParameters3D::create(from, to);
                        query->set_collide_with_bodies(true);
                        query->set_collide_with_areas(true);
                        Dictionary result = space_state->intersect_ray(query);
                        if (!result.is_empty()) {
                            Object *hit = Object::cast_to<Object>(result.get("collider", Variant()));
                            Node *hit_node = Object::cast_to<Node>(hit);
                            return hit_node == parent || (hit_node && parent->is_ancestor_of(hit_node));
                        }
                    }
                }
            }
        }

        return false;
    }

    // "Mouse Over Any" — check if mouse is over anything at mouse position
    if (!_cached_runtime_node) return false;
    Viewport *viewport = _cached_runtime_node->get_viewport();
    if (!viewport) return false;

    Vector2 mouse_pos = viewport->get_mouse_position();

    // Try 2D point query
    Node2D *parent_2d = Object::cast_to<Node2D>(parent);
    if (parent_2d || Object::cast_to<Area2D>(parent)) {
        Node2D *spatial_2d = parent_2d ? parent_2d : Object::cast_to<Node2D>(parent);
        if (spatial_2d) {
            Ref<World2D> world_2d = spatial_2d->get_world_2d();
            if (world_2d.is_valid()) {
                PhysicsDirectSpaceState2D *space_state = world_2d->get_direct_space_state();
                if (space_state) {
                    Ref<PhysicsPointQueryParameters2D> query;
                    query.instantiate();
                    query->set_position(spatial_2d->get_global_mouse_position());
                    query->set_collide_with_areas(true);
                    query->set_collide_with_bodies(true);
                    query->set_collision_mask(0xFFFFFFFF);

                    TypedArray<Dictionary> results = space_state->intersect_point(query, 1);
                    return results.size() > 0;
                }
            }
        }
    }

    // Try 3D raycast
    Node3D *parent_3d = Object::cast_to<Node3D>(parent);
    if (parent_3d) {
        Camera3D *cam = viewport->get_camera_3d();
        if (!cam) return false;

        Vector3 from = cam->project_ray_origin(mouse_pos);
        Vector3 to = from + cam->project_ray_normal(mouse_pos) * 1000.0;

        Ref<World3D> world_3d = parent_3d->get_world_3d();
        if (!world_3d.is_valid()) return false;

        PhysicsDirectSpaceState3D *space_state = world_3d->get_direct_space_state();
        if (!space_state) return false;

        Ref<PhysicsRayQueryParameters3D> query = PhysicsRayQueryParameters3D::create(from, to);
        query->set_collide_with_bodies(true);
        query->set_collide_with_areas(true);
        Dictionary result = space_state->intersect_ray(query);

        return !result.is_empty();
    }

    return false;
}

bool MouseListener::evaluate() {
    Dictionary props = get_properties();
    String mouse_event = props.get("mouse_event", "Left Button").operator String();
    if (mouse_event.is_empty()) mouse_event = "Left Button";

    String input_mode = props.get("input_mode", "While Held").operator String();
    if (input_mode.is_empty()) input_mode = "While Held";

    bool invert = props.get("invert", false).operator bool();
    bool result = false;
    bool verbose = props.get("verbose", false).operator bool();
    bool verbose_candidate = false;
    bool verbose_treat_hold = false;
    String verbose_payload;
    bool expose_mouse = props.get("expose_mouse_data", false).operator bool();
    bool expose_global = props.get("expose_scope", "Local").operator String() == "Global";
    Dictionary mouse_state =
            _cached_runtime_node ? _cached_runtime_node->get("mouse_state").operator Dictionary() : Dictionary();

    // Complex events (Movement / Wheel / Mouse Over)
    if (mouse_event.begins_with("Movement")) {
        if (_cached_runtime_node) {
            result = evaluate_movement(props, mouse_state);
            if (verbose && result) {
                Vector2 mouse_delta = mouse_state.get("mouse_delta", Vector2()).operator Vector2();
                double movement_threshold = props.get("movement_threshold", 1.0).operator double();
                verbose_payload = vformat("event=%s delta=(%.2f,%.2f) threshold=%.2f", mouse_event, mouse_delta.x,
                        mouse_delta.y, movement_threshold);
                verbose_candidate = true;
                verbose_treat_hold = true;
            }
        }
    } else if (mouse_event.begins_with("Wheel")) {
        if (_cached_runtime_node) {
            double wheel_delta = mouse_state.get("wheel_delta", 0.0).operator double();
            result = evaluate_wheel(props, mouse_state);
            if (verbose && result) {
                double wheel_sensitivity = props.get("wheel_sensitivity", 1.0).operator double();
                verbose_payload = vformat("event=%s delta=%.2f sens=%.2f", mouse_event, wheel_delta, wheel_sensitivity);
                verbose_candidate = true;
                verbose_treat_hold = true;
            }
        }
    } else if (mouse_event == "Mouse Over" || mouse_event == "Mouse Over Any") {
        if (_cached_runtime_node) {
            bool mouse_over_flag = _cached_runtime_node->get("mouse_over_target").operator bool();
            result = evaluate_mouse_over(mouse_event == "Mouse Over Any", mouse_over_flag);
            if (verbose && result) {
                verbose_payload =
                        vformat("event=%s target=%s", mouse_event, mouse_event == "Mouse Over Any" ? "any" : "self");
                verbose_candidate = true;
                verbose_treat_hold = true;
            }
        }
    } else {
        // Simple button events
        Input *input = Input::get_singleton();
        if (!input) return false;

        if (mouse_event == "Any Button") {
            // Any of the five buttons, each edge-tracked on its own: On Press fires when any button
            // goes down (also a second button while another is held), On Release when any goes up.
            static const MouseButton buttons[] = { MOUSE_BUTTON_LEFT, MOUSE_BUTTON_RIGHT, MOUSE_BUTTON_MIDDLE,
                MOUSE_BUTTON_XBUTTON1, MOUSE_BUTTON_XBUTTON2 };
            _latch.step(GDLinkInputLatch::MOUSE_BUTTON, GDLinkInputLatch::ANY);  // clicks between two ticks
            bool any_held = false, any_pressed = _latch.pressed, any_released = _latch.released;
            for (MouseButton b : buttons) {
                bool now = input->is_mouse_button_pressed(b);
                bool before = get_was_pressed(static_cast<int>(b));
                any_held = any_held || now;
                any_pressed = any_pressed || (now && !before);
                any_released = any_released || (!now && before);
                set_was_pressed(static_cast<int>(b), now);
            }
            if (input_mode == "While Held") {
                result = any_held || any_pressed;
            } else if (input_mode == "On Press") {
                result = any_pressed;
            } else if (input_mode == "On Release") {
                result = any_released;
            }
            if (verbose && result) {
                verbose_payload =
                        vformat("event=%s mode=%s button=%s", mouse_event, input_mode, any_held ? "down" : "up");
                verbose_candidate = true;
                verbose_treat_hold = (input_mode == "While Held");
            }
            if (verbose && input_mode == "While Held" && !any_held) { _verbose_hold_active = false; }
        } else {
            MouseButton button_index = MOUSE_BUTTON_NONE;
            if (mouse_event == "Left Button") {
                button_index = MOUSE_BUTTON_LEFT;
            } else if (mouse_event == "Right Button") {
                button_index = MOUSE_BUTTON_RIGHT;
            } else if (mouse_event == "Middle Button") {
                button_index = MOUSE_BUTTON_MIDDLE;
            } else if (mouse_event == "Button 4") {
                button_index = MOUSE_BUTTON_XBUTTON1;
            } else if (mouse_event == "Button 5") {
                button_index = MOUSE_BUTTON_XBUTTON2;
            } else {
                return false;
            }

            bool currently_pressed = input->is_mouse_button_pressed(button_index);
            bool was_pressed_last = get_was_pressed(static_cast<int>(button_index));
            _latch.step(GDLinkInputLatch::MOUSE_BUTTON, (int64_t)button_index);  // a click between two ticks

            if (input_mode == "While Held") {
                result = currently_pressed || _latch.pressed;
            } else if (input_mode == "On Press") {
                result = (currently_pressed && !was_pressed_last) || _latch.pressed;
            } else if (input_mode == "On Release") {
                result = (!currently_pressed && was_pressed_last) || _latch.released;
            }

            set_was_pressed(static_cast<int>(button_index), currently_pressed);

            if (verbose && result) {
                verbose_payload = vformat(
                        "event=%s mode=%s button=%s", mouse_event, input_mode, currently_pressed ? "down" : "up");
                verbose_candidate = true;
                verbose_treat_hold = (input_mode == "While Held");
            }
            if (verbose && input_mode == "While Held" && !currently_pressed) { _verbose_hold_active = false; }
        }
    }

    if (verbose) {
        if (verbose_candidate) {
            bool should_log = true;
            if (verbose_treat_hold) {
                if (_verbose_hold_active) {
                    should_log = false;
                } else {
                    _verbose_hold_active = true;
                }
            } else {
                _verbose_hold_active = false;
            }

            if (should_log) {
                String label = String(get_name());
                String msg = vformat("[Mouse] %s | %s", label, verbose_payload);
                LogicBrick::verbose_log(Object::cast_to<Node>(get_parent()), label, msg);
            }
        } else if (!result) {
            _verbose_hold_active = false;
        }
    }

    bool final_result = invert ? !result : result;
    // Expose mouse data unconditionally every tick when enabled,
    // so position/delta variables are always populated regardless of event type.
    if (expose_mouse) {
        expose_mouse_payload(_cached_runtime_node, _cached_game_object, expose_global, props, mouse_state);
    }

    return final_result;
}

void MouseListener::reset_state() {
    was_left_pressed = false;
    was_right_pressed = false;
    was_middle_pressed = false;
    was_xbutton1_pressed = false;
    was_xbutton2_pressed = false;
    _latch.reset();
}

void MouseListener::_on_tick() {
    // Cache runtime and game object on first use
    if (!_cached_runtime_node) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) {
            _cached_runtime_node = Object::cast_to<Node>(cpp_mgr->get_parent());
            if (_cached_runtime_node) { _cached_game_object = _cached_runtime_node->get_parent(); }
        }
    }

    // All events (button + complex) evaluated natively
    set_state(evaluate() ? STATE_ACTIVE : STATE_INACTIVE);
}

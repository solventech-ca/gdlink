#include "runtime_look.h"
#include "runtime_node.h"
#include "runtime_tick.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

Callable *GDLinkRuntimeLook::quit_hook = nullptr;
ObjectID GDLinkRuntimeLook::mouse_mode_hook = ObjectID();
ObjectID GDLinkRuntimeLook::paused_scene = ObjectID();
ObjectID GDLinkRuntimeLook::capture_owner = ObjectID();
Vector<ObjectID> GDLinkRuntimeLook::look_runtimes;

namespace {
constexpr int64_t AXIS_HORIZONTAL = 1;
constexpr int64_t AXIS_VERTICAL = 2;
constexpr int64_t AXIS_BOTH = AXIS_HORIZONTAL | AXIS_VERTICAL;

// A live Object held in a Variant (null, or freed, gives nullptr: GDScript's "if not x").
Object *live(const Variant &p_value) {
    if (p_value.get_type() != Variant::OBJECT) return nullptr;
    const ObjectID id = p_value.operator ObjectID();
    return id.is_valid() ? ObjectDB::get_instance(id) : nullptr;
}

bool button_down(MouseButton p_button) { return Input::get_singleton()->is_mouse_button_pressed(p_button); }

bool captured() { return GDLinkRuntimeLook::get_mouse_mode() == Input::MOUSE_MODE_CAPTURED; }

ObjectID look_scene(Node *p_runtime) {
    if (!p_runtime->is_inside_tree()) return ObjectID();
    SceneTree *tree = p_runtime->get_tree();
    if (!tree) return ObjectID();
    Node *scene = tree->get_current_scene();
    if (!scene) scene = p_runtime->get_viewport();
    return scene ? ObjectID(scene->get_instance_id()) : ObjectID();
}

// The hold-mode buttons ("Left Click" / "Right Click" / "Middle Click"); anything else is not held.
void set_mode(Input::MouseMode p_mode);

bool activation_button_held(const String &p_activation) {
    if (p_activation == "Left Click") return button_down(MOUSE_BUTTON_LEFT);
    if (p_activation == "Right Click") return button_down(MOUSE_BUTTON_RIGHT);
    if (p_activation == "Middle Click") return button_down(MOUSE_BUTTON_MIDDLE);
    return false;
}

int64_t axis_mapping_to_mask(const String &p_mapping) {
    if (p_mapping == "Horizontal") return AXIS_HORIZONTAL;
    if (p_mapping == "Vertical") return AXIS_VERTICAL;
    return AXIS_BOTH;
}

String mask_to_axis_string(int64_t p_mask) {
    if (p_mask == AXIS_HORIZONTAL) return "Horizontal";
    if (p_mask == AXIS_VERTICAL) return "Vertical";
    return "Both";
}

void reset_axis_cache(Dictionary &p_mouse) {
    p_mouse["fps_look_axis_mask"] = 0;
    p_mouse["fps_look_axis"] = "Both";
    p_mouse["fps_look_profiles"] = Array();
    p_mouse["fps_look_profiles_map"] = Dictionary();
}

double prop_double(const Dictionary &p_props, const char *p_key, double p_default) {
    return (double)p_props.get(p_key, p_default);
}

void initialize(Node *p_runtime, Dictionary &p_mouse, const Dictionary &p_props) {
    GDLinkRuntimeLook::register_look_runtime(p_runtime);
    reset_axis_cache(p_mouse);
    p_mouse["fps_look_active"] = true;
    p_mouse["fps_look_sensitivity"] = prop_double(p_props, "sensitivity", 0.2) * 0.01;
    p_mouse["fps_look_min_pitch"] = Math::deg_to_rad(prop_double(p_props, "min_pitch", -90.0));
    p_mouse["fps_look_max_pitch"] = Math::deg_to_rad(prop_double(p_props, "max_pitch", 90.0));
    p_mouse["fps_look_invert_y"] = p_props.get("invert_y", false);
    p_mouse["fps_look_capture"] = p_props.get("capture_mouse", true);
    p_mouse["fps_look_activation"] = p_props.get("activation", "Always");
    p_mouse["fps_look_parent"] = p_runtime->get_parent();
    p_mouse["fps_look_pivot"] = Variant();
    p_mouse["fps_look_profiles"] = Array();
    p_mouse["fps_look_profiles_map"] = Dictionary();
}

void merge_axis(Dictionary &p_mouse, const String &p_mapping) {
    const int64_t combined = (int64_t)p_mouse.get("fps_look_axis_mask", 0) | axis_mapping_to_mask(p_mapping);
    p_mouse["fps_look_axis_mask"] = combined;
    p_mouse["fps_look_axis"] = mask_to_axis_string(combined);
}

// Pivot Node: a path from the look's parent, else a direct Node3D child by name. Empty or "self": none (the parent).
Node3D *resolve_pivot(Node *p_runtime, const Dictionary &p_mouse, const Dictionary &p_props) {
    const String path = p_props.get("pivot_node", "");
    if (path.is_empty() || path == "self") return nullptr;
    Node *parent = Object::cast_to<Node>(live(p_mouse.get("fps_look_parent", p_runtime->get_parent())));
    if (!parent) return nullptr;
    if (Node *found = parent->get_node_or_null(NodePath(path))) {
        return Object::cast_to<Node3D>(found);  // a non-3D node there was a script error that returned null
    }
    const TypedArray<Node> children = parent->get_children();
    for (int64_t i = 0; i < children.size(); i++) {
        Node *child = Object::cast_to<Node>(children[i].operator Object *());
        if (child && String(child->get_name()) == path) {
            if (Node3D *child3d = Object::cast_to<Node3D>(child)) return child3d;
        }
    }
    return nullptr;
}

void register_profile(Node *p_runtime, Dictionary &p_mouse, const String &p_mapping, const Dictionary &p_props,
        const String &p_executor_id) {
    PackedStringArray axes;
    if (p_mapping == "Horizontal") {
        axes.push_back("Horizontal");
    } else if (p_mapping == "Vertical") {
        axes.push_back("Vertical");
    } else {
        axes.push_back("Horizontal");
        axes.push_back("Vertical");
    }
    for (const String &axis : axes) {
        merge_axis(p_mouse, axis);
        if (!p_mouse.has("fps_look_profiles")) p_mouse["fps_look_profiles"] = Array();
        if (!p_mouse.has("fps_look_profiles_map")) p_mouse["fps_look_profiles_map"] = Dictionary();
        Dictionary profile;
        profile["axis"] = axis;
        profile["sensitivity"] = prop_double(p_props, "sensitivity", 0.2) * 0.01;
        if (axis == "Vertical") {
            profile["invert_y"] = p_props.get("invert_y", false);
            profile["min_pitch"] = Math::deg_to_rad(prop_double(p_props, "min_pitch", -90.0));
            profile["max_pitch"] = Math::deg_to_rad(prop_double(p_props, "max_pitch", 90.0));
            Node3D *pivot = resolve_pivot(p_runtime, p_mouse, p_props);
            profile["pivot"] = pivot ? Variant(pivot) : Variant();
            if (pivot && p_mouse.get("fps_look_pivot", Variant()).get_type() == Variant::NIL) {
                p_mouse["fps_look_pivot"] = pivot;
            }
        }
        Dictionary map = p_mouse["fps_look_profiles_map"];
        map[vformat("%s:%s", p_executor_id, axis)] = profile;
        p_mouse["fps_look_profiles"] = map.values();
    }
}

void process_look(Node *p_runtime, Dictionary &p_mouse, const Ref<InputEventMouseMotion> &p_event) {
    if (!(bool)p_mouse.get("fps_look_active", false)) return;
    if ((bool)p_mouse.get("fps_look_native", false)) return;  // a Mouse Look on Own Up / Follow Node Up turns natively
    Node3D *parent = Object::cast_to<Node3D>(live(p_mouse.get("fps_look_parent", Variant())));
    if (!parent) return;

    // A mouse captured by this look (or by nobody known: game code, a freed owner) means look mode; otherwise this look
    // follows its own activation, so another controller's capture does not turn it.
    bool should_look = false;
    if (captured() && GDLinkRuntimeLook::may_drive_capture(p_runtime)) {
        should_look = true;
    } else {
        const String activation = p_mouse.get("fps_look_activation", "Always");
        if (activation == "Always")
            should_look = true;
        else if (activation == "Left Click")
            should_look = button_down(MOUSE_BUTTON_LEFT);
        else if (activation == "Right Click")
            should_look = button_down(MOUSE_BUTTON_RIGHT);
        else if (activation == "Middle Click")
            should_look = button_down(MOUSE_BUTTON_MIDDLE);
        else if (activation == "Not Left Click")
            should_look = !button_down(MOUSE_BUTTON_LEFT);
        else if (activation == "Not Right Click")
            should_look = !button_down(MOUSE_BUTTON_RIGHT);
        else if (activation == "Not Middle Click")
            should_look = !button_down(MOUSE_BUTTON_MIDDLE);
    }
    if (!should_look) return;

    const Vector2 rel = p_event->get_relative();
    Array profiles = p_mouse.get("fps_look_profiles", Array());
    if (profiles.is_empty()) {
        Dictionary fallback;
        fallback["axis"] = p_mouse.get("fps_look_axis", "Both");
        fallback["sensitivity"] = p_mouse.get("fps_look_sensitivity", 0.003);
        fallback["invert_y"] = p_mouse.get("fps_look_invert_y", false);
        fallback["min_pitch"] = p_mouse.get("fps_look_min_pitch", -1.5708);
        fallback["max_pitch"] = p_mouse.get("fps_look_max_pitch", 1.5708);
        fallback["pivot"] = p_mouse.get("fps_look_pivot", Variant());
        profiles = Array();
        profiles.push_back(fallback);
    }
    for (int64_t i = 0; i < profiles.size(); i++) {
        const Dictionary profile = profiles[i];
        const String axis = profile.get("axis", "Both");
        const double sensitivity = profile.get("sensitivity", 0.003);
        if (axis == "Horizontal" || axis == "Both") {
            const double yaw = -(double)rel.x * sensitivity;
            if (yaw != 0.0) parent->rotate_y(yaw);
        }
        if (axis == "Vertical" || axis == "Both") {
            double pitch = -(double)rel.y * sensitivity;
            if ((bool)profile.get("invert_y", false)) pitch *= -1.0;
            Node3D *pivot =
                    Object::cast_to<Node3D>(live(profile.get("pivot", p_mouse.get("fps_look_pivot", Variant()))));
            Node3D *target = pivot ? pivot : parent;
            target->rotate_object_local(Vector3(1, 0, 0), pitch);
            const double min_pitch = profile.get("min_pitch", p_mouse.get("fps_look_min_pitch", -1.5708));
            const double max_pitch = profile.get("max_pitch", p_mouse.get("fps_look_max_pitch", 1.5708));
            Vector3 rotation = target->get_rotation();
            rotation.x = CLAMP((double)rotation.x, min_pitch, max_pitch);
            target->set_rotation(rotation);
        }
    }
}

bool is_demo_scene_path(const String &p_path) {
    const String path = p_path.replace("\\", "/").to_lower();
    return path.contains("/demos/") || path.contains("demo") || path.contains("examples") || path.contains("/tests/") ||
            path.contains("test");
}
}  // namespace

namespace {
void set_mode(Input::MouseMode p_mode) {
    if (p_mode != Input::MOUSE_MODE_CAPTURED) GDLinkRuntimeLook::capture_owner = ObjectID();
    Object *h = GDLinkRuntimeLook::mouse_mode_hook_object();
    if (h) {
        h->call("_mm_set", (int64_t)p_mode);
        return;
    }
    Input::get_singleton()->set_mouse_mode(p_mode);
}
}  // namespace

void GDLinkRuntimeLook::_bind_methods() {
    ClassDB::bind_static_method(
            "GDLinkRuntimeLook", D_METHOD("on_input", "runtime", "event"), &GDLinkRuntimeLook::on_input);
    ClassDB::bind_static_method("GDLinkRuntimeLook", D_METHOD("pre_init_for_state", "runtime", "mask"),
            &GDLinkRuntimeLook::pre_init_for_state);
    ClassDB::bind_static_method(
            "GDLinkRuntimeLook", D_METHOD("execute_look", "runtime", "executor"), &GDLinkRuntimeLook::execute_look);
    ClassDB::bind_static_method(
            "GDLinkRuntimeLook", D_METHOD("check_release", "runtime"), &GDLinkRuntimeLook::check_release);
    ClassDB::bind_static_method("GDLinkRuntimeLook", D_METHOD("deactivate", "runtime"), &GDLinkRuntimeLook::deactivate);
    ClassDB::bind_static_method(
            "GDLinkRuntimeLook", D_METHOD("set_quit_hook", "hook"), &GDLinkRuntimeLook::set_quit_hook);
    ClassDB::bind_static_method(
            "GDLinkRuntimeLook", D_METHOD("set_mouse_mode_hook", "hook"), &GDLinkRuntimeLook::set_mouse_mode_hook);
    ClassDB::bind_static_method(
            "GDLinkRuntimeLook", D_METHOD("get_capture_owner_id"), &GDLinkRuntimeLook::get_capture_owner_id);
}

void GDLinkRuntimeLook::set_mouse_mode_hook(Object *p_hook) {
    mouse_mode_hook = p_hook ? p_hook->get_instance_id() : ObjectID();
    capture_owner = ObjectID();  // a new mouse-mode source: no capture is owned yet
    paused_scene = ObjectID();
}

int64_t GDLinkRuntimeLook::get_mouse_mode() {
    if (Object *h = mouse_mode_hook.is_valid() ? ObjectDB::get_instance(mouse_mode_hook) : nullptr)
        return h->call("_mm_get");
    return Input::get_singleton()->get_mouse_mode();
}

void GDLinkRuntimeLook::set_quit_hook(const Callable &p_hook) {
    if (quit_hook) {
        memdelete(quit_hook);
        quit_hook = nullptr;
    }
    if (p_hook.is_valid()) quit_hook = memnew(Callable(p_hook));
}

void GDLinkRuntimeLook::on_input(Node *p_runtime, const Ref<InputEvent> &p_event) {
    if (!p_runtime || p_event.is_null()) return;
    if (is_mouse_look_paused(p_runtime)) {
        if (Ref<InputEventMouseButton> click = p_event;
                click.is_valid() && click->is_pressed() && !click->is_canceled()) {
            const MouseButton button = click->get_button_index();
            if (button == MOUSE_BUTTON_LEFT || button == MOUSE_BUTTON_RIGHT || button == MOUSE_BUTTON_MIDDLE ||
                    button == MOUSE_BUTTON_XBUTTON1 || button == MOUSE_BUTTON_XBUTTON2) {
                paused_scene = ObjectID();
            }
        }
        if (Ref<InputEventMouseMotion> motion = p_event; motion.is_valid()) {
            Dictionary mouse = p_runtime->get("mouse_state");
            mouse["mouse_delta"] = Vector2();
            return;
        }
    }
    if (Ref<InputEventMouseMotion> motion = p_event; motion.is_valid()) {
        Dictionary mouse = p_runtime->get("mouse_state");
        process_look(p_runtime, mouse, motion);
    }
    // Escape: release a captured mouse first; otherwise quit a demo / example / test scene.
    Ref<InputEventKey> key = p_event;
    if (key.is_null() || !key->is_pressed() || key->is_echo() || key->get_keycode() != KEY_ESCAPE) return;
    if (Engine::get_singleton()->is_editor_hint()) return;
    Viewport *viewport = p_runtime->get_viewport();
    if (!viewport || viewport->is_input_handled()) return;
    if (captured()) {
        // One mouse, so Escape releases it for every controller, not only the first runtime to receive the key.
        paused_scene = look_scene(p_runtime);
        set_mode(Input::MOUSE_MODE_VISIBLE);
        Dictionary mouse = p_runtime->get("mouse_state");
        mouse["mouse_delta"] = Vector2();
        deactivate(p_runtime);
        for (int64_t i = look_runtimes.size() - 1; i >= 0; i--) {
            Node *other = Object::cast_to<Node>(ObjectDB::get_instance(look_runtimes[i]));
            if (!other) {
                look_runtimes.remove_at(i);
                continue;
            }
            if (other != p_runtime) {
                Dictionary other_mouse = other->get("mouse_state");
                other_mouse["mouse_delta"] = Vector2();
                deactivate(other);
            }
        }
        viewport->set_input_as_handled();
        return;
    }
    SceneTree *tree = p_runtime->get_tree();
    Node *scene = tree ? tree->get_current_scene() : nullptr;
    if (scene && is_demo_scene_path(scene->get_scene_file_path())) {
        if (quit_hook) {
            quit_hook->call();
        } else {
            tree->quit();
        }
    }
}

bool GDLinkRuntimeLook::is_look_executor(const Dictionary &p_brick) {
    if (String(p_brick.get("category", "")) != "Executor") return false;
    if (String(p_brick.get("brick_type", "")) != "Mouse") return false;
    const Dictionary props = p_brick.get("properties", Dictionary());
    const String mode = props.get("mode", "");
    return mode == "FPS Look" || mode == "Mouse Look";
}

void GDLinkRuntimeLook::pre_init_for_state(Node *p_runtime, int64_t p_mask) {
    if (!p_runtime || is_mouse_look_paused(p_runtime)) return;
    const GDLinkTickKeys &k = GDLinkRuntimeTick::keys();
    GDLinkRuntime *rt = Object::cast_to<GDLinkRuntime>(p_runtime);
    Dictionary mouse = rt ? rt->_rt_get_mouse_state() : Dictionary(p_runtime->get(k.mouse_state));
    if ((bool)mouse.get(k.fps_look_active, false)) return;  // already initialised until deactivate()
    // A GDLinkRuntime keeps the list from its graph; any other runtime node is scanned.
    Array looks;
    if (rt) {
        looks = rt->get_look_executors();
    } else {
        const Dictionary brick_data = p_runtime->get(k.brick_data);
        const Array ids = brick_data.keys();
        for (int64_t i = 0; i < ids.size(); i++) {
            const Dictionary brick = brick_data[ids[i]];
            if (is_look_executor(brick)) looks.push_back(brick);
        }
    }
    for (int64_t i = 0; i < looks.size(); i++) {
        const Dictionary brick = looks[i];
        const Dictionary props = brick.get(k.properties, Dictionary());
        if (((int64_t)props.get(k.state_mask_key, 1) & p_mask) == 0) continue;
        execute_look(p_runtime, brick);
        if ((bool)mouse.get(k.fps_look_active, false) && (int64_t)mouse.get("fps_look_axis_mask", 0) == AXIS_BOTH)
            break;
    }
}

void GDLinkRuntimeLook::execute_look(Node *p_runtime, const Dictionary &p_executor) {
    if (!p_runtime || is_mouse_look_paused(p_runtime)) return;
    Dictionary mouse = p_runtime->get("mouse_state");
    const Dictionary props = p_executor.get("properties", Dictionary());
    const String executor_id = p_executor.get("brick_id", p_executor.get("name", "mouse_executor"));
    const String axis_mapping = props.get("axis_mapping", "Both");
    if (!(bool)mouse.get("fps_look_active", false)) initialize(p_runtime, mouse, props);
    register_profile(p_runtime, mouse, axis_mapping, props, executor_id);

    // Capture per activation mode (the only part that runs every tick).
    const String activation = mouse.get("fps_look_activation", "");
    const bool capture = mouse.get("fps_look_capture", false);
    const bool always_capture = activation == "Always" || activation.begins_with("Not ");
    if (capture && always_capture) {
        capture_mouse(p_runtime);
    } else if (capture) {
        // Hold mode: capture on press, release on button up (only the controller that captured releases).
        if (activation_button_held(activation)) {
            if (!captured()) {
                capture_mouse(p_runtime);
                // Some platforms (Windows) flush the button state on capture: skip the release check for 2 ticks.
                mouse["fps_look_capture_grace"] = 2;
            }
        } else {
            release_mouse(p_runtime);
        }
    }
}

void GDLinkRuntimeLook::check_release(Node *p_runtime) {
    if (!p_runtime) return;
    if (!captured()) return;
    Dictionary mouse = p_runtime->get("mouse_state");
    const int64_t grace = mouse.get("fps_look_capture_grace", 0);
    if (grace > 0) {
        mouse["fps_look_capture_grace"] = grace - 1;
        return;
    }
    const String activation = mouse.get("fps_look_activation", "");
    if (activation.is_empty() || activation == "Always" || activation.begins_with("Not ")) return;
    if (!may_drive_capture(p_runtime)) return;  // another controller's capture is not this hold's to release
    if (!activation_button_held(activation)) {
        release_mouse(p_runtime);
        deactivate(p_runtime);
    }
}

bool GDLinkRuntimeLook::is_mouse_look_paused(Node *p_runtime) {
    return paused_scene.is_valid() && p_runtime && paused_scene == look_scene(p_runtime);
}

void GDLinkRuntimeLook::deactivate(Node *p_runtime) {
    if (!p_runtime) return;
    Dictionary mouse = p_runtime->get("mouse_state");
    mouse["fps_look_active"] = false;
    mouse["_fps_look_log_count"] = 0;
    reset_axis_cache(mouse);
    mouse["fps_look_pivot"] = Variant();
}

bool GDLinkRuntimeLook::may_drive_capture(Node *p_runtime) {
    Object *owner = capture_owner.is_valid() ? ObjectDB::get_instance(capture_owner) : nullptr;
    return !owner || (p_runtime && owner == p_runtime);
}

void GDLinkRuntimeLook::capture_mouse(Node *p_runtime) {
    if (captured() || is_mouse_look_paused(p_runtime)) return;
    set_mode(Input::MOUSE_MODE_CAPTURED);
    capture_owner = ObjectID(p_runtime->get_instance_id());
}

void GDLinkRuntimeLook::release_mouse(Node *p_runtime) {
    if (captured() && may_drive_capture(p_runtime)) set_mode(Input::MOUSE_MODE_VISIBLE);
}

void GDLinkRuntimeLook::register_look_runtime(Node *p_runtime) {
    if (!p_runtime) return;
    const ObjectID id = ObjectID(p_runtime->get_instance_id());
    if (look_runtimes.find(id) < 0) look_runtimes.push_back(id);
}

int64_t GDLinkRuntimeLook::get_capture_owner_id() {
    return capture_owner.is_valid() && ObjectDB::get_instance(capture_owner) ? (int64_t)(uint64_t)capture_owner : 0;
}

void GDLinkRuntimeLook::release_statics() {
    capture_owner = ObjectID();
    paused_scene = ObjectID();
    look_runtimes.clear();
}

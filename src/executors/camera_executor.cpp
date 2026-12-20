/**
 * CameraExecutor
 */

#include "camera_executor.h"
#include "../core/brick_schema.h"
#include "../core/node_lookup.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/camera2d.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/classes/property_tweener.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace {

// One transition per camera property. Running the brick again with the same value (an Always or held listener) lets
// the running transition finish instead of restarting it every tick; a new value or an instant set replaces it. The
// tween belongs to the camera, so it ends with the camera.
void apply_camera_value(Node *p_camera, const String &p_property, const Variant &p_to, double p_time) {
    const String tween_key = String("_gdlink_camera_tween_") + p_property;
    const String to_key = tween_key + String("_to");
    Tween *running = p_camera->has_meta(tween_key)
            ? Object::cast_to<Tween>(p_camera->get_meta(tween_key).operator Object *())
            : nullptr;
    if (running && running->is_valid() && running->is_running()) {
        if (p_time > 0.0 && p_camera->get_meta(to_key, Variant()) == p_to) { return; }
        running->kill();
    }
    if (p_time > 0.0) {
        Ref<Tween> tween = p_camera->create_tween();
        tween->tween_property(p_camera, NodePath(p_property), p_to, p_time);
        p_camera->set_meta(tween_key, tween);
        p_camera->set_meta(to_key, p_to);
        return;
    }
    if (p_camera->has_meta(tween_key)) {
        p_camera->remove_meta(tween_key);
        p_camera->remove_meta(to_key);
    }
    p_camera->set(p_property, p_to);
}

} // namespace

GDLINK_BRICK_SCHEMA(CameraExecutor) {
    s.id("camera").name("Camera").category(LogicBrick::TYPE_EXECUTOR).menu("System").menu_slot(301).icon("Camera");
    s.dimension("Shared")
            .host_labelled()
            .menu_icons("Camera", "Camera")
            .menu_tooltip(
                    "Switches to a camera or changes its settings. Use FOV on Camera3D, and zoom or offset on Camera2D.");
    s.prop_option("mode", "Set Active", { "Set Active", "Set FOV", "Set Zoom", "Set Offset" })
            .label("Mode")
            .tooltip("Camera operation. FOV is for 3D cameras; Zoom and Offset are for 2D cameras.")
            .hint("options_2d", gdl_array({ "Set Active", "Set Zoom", "Set Offset" }))
            .hint("options_3d", gdl_array({ "Set Active", "Set FOV" }));
    s.prop_string("camera_name", "").label("Camera Name").tooltip("Name/path of Camera2D or Camera3D node");
    s.prop_float("transition_time", 0.0)
            .label("Trans (s)")
            .tooltip("Smooth transition duration (0 = instant)")
            .min(0.0)
            .max(5.0)
            .visible_if("mode", gdl_array({ "Set FOV", "Set Zoom", "Set Offset" }))
            .pack_group("cam_param");
    s.prop_float("fov", 75.0)
            .label("FOV")
            .tooltip("[Set FOV] Field of view (3D only)")
            .min(10.0)
            .max(170.0)
            .visible_if("mode", "Set FOV")
            .pack_group("cam_param");
    s.prop("zoom", "vector2", Variant(Vector2(1.0, 1.0)))
            .label("Zoom")
            .tooltip("[Set Zoom] Zoom level (2D only). (1,1)=Normal")
            .visible_if("mode", "Set Zoom");
    s.prop("offset", "vector2", Variant(Vector2(0.0, 0.0)))
            .label("Offset")
            .tooltip("[Set Offset] Camera offset in pixels (2D only)")
            .visible_if("mode", "Set Offset");
    s.prop_bool("verbose", false).label("Verbose").tooltip("Log camera operation to console for debugging").hidden();
}

void CameraExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &CameraExecutor::execute);
}

CameraExecutor::CameraExecutor() { set_brick_type(TYPE_EXECUTOR); }

void CameraExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Dictionary props = get_properties();
    String mode = props.get("mode", "Set Active").operator String();
    String camera_name = props.get("camera_name", "").operator String();
    double transition_time = props.get("transition_time", 0.0).operator double();
    bool verbose = props.get("verbose", false).operator bool();
    String label = String(get_name());

    if (camera_name.is_empty()) return;

    Node *camera = NodeLookup::find_scene_first(camera_name, runtime_node);
    if (!camera) return;

    Camera3D *cam3d = Object::cast_to<Camera3D>(camera);
    Camera2D *cam2d = Object::cast_to<Camera2D>(camera);
    String cam_class = camera->get_class();

    if (mode == "Set Active") {
        if (cam3d) {
            cam3d->make_current();
        } else if (cam2d) {
            cam2d->make_current();
        } else {
            LogicBrick::warn_once(runtime_node, "camera_type_" + label,
                    vformat("GDLink Camera '%s': '%s' is a %s, not a Camera2D or Camera3D; nothing changes", label,
                            camera_name, cam_class));
        }
        if (verbose) { UtilityFunctions::print(vformat("[Camera] %s | Set Active | camera=%s", label, cam_class)); }
        return;
    }

    // Set FOV needs a Camera3D; Set Zoom and Set Offset need a Camera2D. A graph can still name the other kind (a
    // shared graph, a renamed node): say so once instead of doing nothing silently.
    const bool wants_3d = (mode == "Set FOV");
    if (wants_3d ? !cam3d : !cam2d) {
        LogicBrick::warn_once(runtime_node, "camera_type_" + label,
                vformat("GDLink Camera '%s': %s needs a %s; '%s' is a %s, so nothing changes", label, mode,
                        wants_3d ? "Camera3D" : "Camera2D", camera_name, cam_class));
        return;
    }
    if (mode == "Set FOV") {
        const double fov = props.get("fov", 75.0).operator double();
        apply_camera_value(camera, "fov", fov, transition_time);
        if (verbose) {
            UtilityFunctions::print(vformat(
                    "[Camera] %s | Set FOV | camera=%s | fov=%.1f dur=%.2f", label, cam_class, fov, transition_time));
        }
    } else if (mode == "Set Zoom") {
        const Vector2 zoom = props.get("zoom", Vector2(1, 1)).operator Vector2();
        apply_camera_value(camera, "zoom", zoom, transition_time);
        if (verbose) {
            UtilityFunctions::print(vformat("[Camera] %s | Set Zoom | camera=%s | zoom=(%.1f, %.1f) dur=%.2f", label,
                    cam_class, zoom.x, zoom.y, transition_time));
        }
    } else if (mode == "Set Offset") {
        const Vector2 offset = props.get("offset", Vector2(0, 0)).operator Vector2();
        apply_camera_value(camera, "offset", offset, transition_time);
        if (verbose) {
            UtilityFunctions::print(vformat("[Camera] %s | Set Offset | camera=%s | offset=(%.1f, %.1f) dur=%.2f",
                    label, cam_class, offset.x, offset.y, transition_time));
        }
    }
}

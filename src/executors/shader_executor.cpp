/**
 * ShaderExecutor
 *
 * Generic ShaderMaterial uniform control. Modes:
 *   - Set Parameter: immediate scalar/vector/color uniform
 *   - Tween Parameter: animate uniform over duration
 *   - Set Texture: assign Texture2D to sampler uniform
 *   - Set Instance: per-instance shader parameter
 *   - Set Global: project-wide global shader parameter
 */

#include "shader_executor.h"
#include "../core/brick_schema.h"
#include "../core/node_lookup.h"
#include "../core/path_policy.h"

#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/geometry_instance3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/classes/method_tweener.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(ShaderExecutor) {
    s.id("shader")
            .name("Shader")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Visuals")
            .menu_slot(205)
            .icon("ShaderMaterial");
    s.menu_tooltip("Sets a named ShaderMaterial uniform. Use it to drive custom shader effects from a brick graph.");
    s.prop_string("target_node", "")
            .label("Target")
            .tooltip("Node with ShaderMaterial (empty = parent). Supports name, relative path, or absolute path.");
    s.prop_option("mode", "Set Parameter",
             { "Set Parameter", "Tween Parameter", "Set Texture", "Set Instance", "Set Global" })
            .label("Mode")
            .tooltip("How to interact with the shader uniform");
    s.prop_string("parameter_name", "")
            .label("Uniform")
            .tooltip("Exact uniform name in the shader (e.g. vertex_blend_weight, tex1_uv_scale)");
    s.prop_option("data_type", "Scalar", { "Scalar", "Vector2", "Vector3", "Color" })
            .label("Type")
            .tooltip("Data type of the uniform value")
            .visible_if("mode", gdl_array({ "Set Parameter", "Tween Parameter", "Set Instance", "Set Global" }));
    s.prop_float("float_value", 0.0)
            .label("Value")
            .tooltip("Scalar uniform value")
            .min(-1000.0)
            .max(1000.0)
            .visible_if("data_type", "Scalar")
            .visible_if("mode", gdl_array({ "Set Parameter", "Tween Parameter", "Set Instance", "Set Global" }));
    s.prop("vector2_value", "vector2", Variant(Vector2(1.0, 1.0)))
            .label("Value")
            .tooltip("Vector2 uniform (UV scale, offset)")
            .visible_if("data_type", "Vector2")
            .visible_if("mode", gdl_array({ "Set Parameter", "Tween Parameter", "Set Instance", "Set Global" }));
    s.prop("vector3_value", "vector3", Variant(Vector3(1.0, 1.0, 1.0)))
            .label("Value")
            .tooltip("Vector3 uniform (position, direction)")
            .visible_if("data_type", "Vector3")
            .visible_if("mode", gdl_array({ "Set Parameter", "Tween Parameter", "Set Instance", "Set Global" }));
    s.prop("color_value", "color", Variant(Color(1.0, 1.0, 1.0, 1.0)))
            .label("Color")
            .tooltip("Color uniform (tints, HDR values)")
            .visible_if("data_type", "Color")
            .visible_if("mode", gdl_array({ "Set Parameter", "Tween Parameter", "Set Instance", "Set Global" }));
    s.prop_string("texture_path", "")
            .label("Texture")
            .tooltip("Resource path to Texture2D (e.g. res://textures/lava.png)")
            .visible_if("mode", "Set Texture");
    s.prop_bool("animate", false)
            .label("Animate")
            .tooltip("Tween the value change over duration")
            .visible_if("mode", "Set Parameter");
    s.prop_float("duration", 0.4)
            .label("Dur")
            .tooltip("Tween duration in seconds")
            .min(0.01)
            .max(60.0)
            .visible_if("mode", gdl_array({ "Set Parameter", "Tween Parameter" }));
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log shader parameter changes (controlled by ladybug button)")
            .hidden();
}

void ShaderExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &ShaderExecutor::execute);
    ClassDB::bind_method(D_METHOD("_shader_param_setter", "interpolated_value", "material_obj", "param_name"),
            &ShaderExecutor::_shader_param_setter);
}

ShaderExecutor::ShaderExecutor() { set_brick_type(TYPE_EXECUTOR); }

// --- Helper: tween callback that correctly orders args for set_shader_parameter ---
void ShaderExecutor::_shader_param_setter(
        const Variant &interpolated_value, Object *material_obj, const String &param_name) {
    ShaderMaterial *mat = Object::cast_to<ShaderMaterial>(material_obj);
    if (mat) { mat->set_shader_parameter(param_name, interpolated_value); }
}

// --- Helpers ---
namespace {

String _variant_to_string(const Variant &value) {
    switch (value.get_type()) {
        case Variant::BOOL: return value.operator bool() ? "true" : "false";
        case Variant::FLOAT: return vformat("%.2f", value.operator double());
        case Variant::INT: return String::num_int64(value.operator int64_t());
        case Variant::COLOR: {
            Color c = value.operator Color();
            return vformat("(%.2f,%.2f,%.2f,%.2f)", c.r, c.g, c.b, c.a);
        }
        case Variant::VECTOR2: {
            Vector2 v = value.operator Vector2();
            return vformat("(%.2f,%.2f)", v.x, v.y);
        }
        case Variant::VECTOR3: {
            Vector3 v = value.operator Vector3();
            return vformat("(%.2f,%.2f,%.2f)", v.x, v.y, v.z);
        }
        default: return value.stringify();
    }
}

} // namespace

// --- Resolve ShaderMaterial from a target node ---
static Ref<ShaderMaterial> resolve_shader_material(Node *target) {
    // Try GeometryInstance3D material_override first
    GeometryInstance3D *geo = Object::cast_to<GeometryInstance3D>(target);
    if (geo) {
        Ref<ShaderMaterial> mat = geo->get_material_override();
        if (mat.is_valid()) { return mat; }
    }

    // Try MeshInstance3D surface material
    MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(target);
    if (mesh) {
        Ref<ShaderMaterial> mat = mesh->get_active_material(0);
        if (mat.is_valid()) { return mat; }
    }

    // Try CanvasItem material
    CanvasItem *ci = Object::cast_to<CanvasItem>(target);
    if (ci) {
        Ref<ShaderMaterial> mat = ci->get_material();
        if (mat.is_valid()) { return mat; }
    }

    return Ref<ShaderMaterial>();
}

// --- Build Variant from data_type + resolved properties ---
static Variant build_value(const String &data_type, const Dictionary &resolved) {
    if (data_type == "Scalar") {
        return resolved.get("float_value", 0.0);
    } else if (data_type == "Vector2") {
        return resolved.get("vector2_value", Vector2(1.0, 1.0));
    } else if (data_type == "Vector3") {
        return resolved.get("vector3_value", Vector3(1.0, 1.0, 1.0));
    } else if (data_type == "Color") {
        return resolved.get("color_value", Color(1.0, 1.0, 1.0, 1.0));
    }
    return Variant();
}

// --- Main execute ---
void ShaderExecutor::execute(Node *runtime_node) {
    if (!runtime_node) { return; }

    Node *context = runtime_node->get_parent();
    if (!context) { context = runtime_node; }

    Dictionary props = get_properties();
    Dictionary resolved = LogicBrick::resolve_variable_bindings(runtime_node, props, this);

    String mode = resolved.get("mode", "Set Parameter").operator String();
    String target_name = resolved.get("target_node", "").operator String();
    String param_name = resolved.get("parameter_name", "").operator String();
    bool verbose = resolved.get("verbose", false).operator bool();

    if (param_name.is_empty()) { return; }

    // Resolve target node
    Node *target = NodeLookup::find_scene_first(target_name, context);
    if (!target) { return; }

    String label = String(get_name());
    String target_type = target->get_class();
    bool changed = false;
    Array details;

    // --- Set Global: no material needed ---
    if (mode == "Set Global") {
        String data_type = resolved.get("data_type", "Scalar").operator String();
        Variant value = build_value(data_type, resolved);
        RenderingServer::get_singleton()->global_shader_parameter_set(param_name, value);
        changed = true;
        details.append(param_name + "=" + _variant_to_string(value));

        if (verbose && changed) {
            String message = vformat("[Shader] %s | %s | %s", label, mode, String(details[0]));
            LogicBrick::verbose_log(runtime_node, label, message);
        }
        return;
    }

    // --- Set Instance: uses GeometryInstance3D API, no ShaderMaterial needed ---
    if (mode == "Set Instance") {
        GeometryInstance3D *geo = Object::cast_to<GeometryInstance3D>(target);
        if (!geo) { return; }

        String data_type = resolved.get("data_type", "Scalar").operator String();
        Variant value = build_value(data_type, resolved);
        geo->set_instance_shader_parameter(param_name, value);
        changed = true;
        details.append(param_name + "=" + _variant_to_string(value));

        if (verbose && changed) {
            String message = vformat("[Shader] %s | %s | target=%s | %s", label, mode, target_type, String(details[0]));
            LogicBrick::verbose_log(runtime_node, label, message);
        }
        return;
    }

    // --- All other modes need a ShaderMaterial ---
    Ref<ShaderMaterial> mat = resolve_shader_material(target);
    if (mat.is_null()) { return; }

    if (mode == "Set Texture") {
        String texture_path = resolved.get("texture_path", "").operator String();
        if (texture_path.is_empty()) { return; }
        Ref<Texture2D> tex = GDLinkPathPolicy::load_resource(texture_path, "Advanced Material", "Texture2D");
        if (tex.is_valid()) {
            mat->set_shader_parameter(param_name, tex);
            changed = true;
            details.append(param_name + "=" + texture_path);
        }
    } else {
        // Set Parameter or Tween Parameter
        String data_type = resolved.get("data_type", "Scalar").operator String();
        Variant target_value = build_value(data_type, resolved);

        bool should_tween = (mode == "Tween Parameter");
        if (!should_tween) { should_tween = resolved.get("animate", false).operator bool(); }
        double duration = should_tween ? resolved.get("duration", 0.4).operator double() : 0.0;

        if (should_tween && duration > 0.0 && target->is_inside_tree()) {
            // Tween debounce (Material Executor pattern)
            String active_key = "gdlink_shader_tween_active_" + param_name;
            String value_key = "gdlink_shader_tween_value_" + param_name;

            if (target->has_meta(active_key) && target->get_meta(active_key).operator bool() &&
                    target->has_meta(value_key)) {
                Variant prior_target = target->get_meta(value_key);
                if (prior_target.get_type() == target_value.get_type() && prior_target == target_value) {
                    return; // Already tweening to same value
                }
            }

            Variant current_value = mat->get_shader_parameter(param_name);
            if (current_value.get_type() == Variant::NIL) {
                // Provide sensible start value — prevents tween from→to same value
                if (data_type == "Color") {
                    current_value = Color(1, 1, 1, 1);
                } else if (data_type == "Vector2") {
                    current_value = Vector2(1, 1);
                } else if (data_type == "Vector3") {
                    current_value = Vector3(1, 1, 1);
                } else {
                    current_value = 0.0;
                }
            }

            Ref<Tween> tween = target->create_tween();
            if (tween.is_valid()) {
                // Use registered _shader_param_setter method for correct arg ordering
                Callable setter = Callable(this, "_shader_param_setter").bind(mat.ptr(), param_name);
                tween->tween_method(setter, current_value, target_value, duration);
                target->set_meta(active_key, true);
                target->set_meta(value_key, target_value);
                tween->connect("finished", Callable(target, "set_meta").bind(active_key, false));
                tween->connect("finished", Callable(target, "remove_meta").bind(value_key));
                changed = true;
            }
        } else {
            // Immediate set
            Variant current = mat->get_shader_parameter(param_name);
            if (current != target_value) {
                mat->set_shader_parameter(param_name, target_value);
                changed = true;
            }
        }

        details.append(param_name + "=" + _variant_to_string(target_value));
        if (should_tween && duration > 0.0) { details.append(vformat("dur=%.2f", duration)); }
    }

    // Verbose logging with throttle
    if (verbose && changed) {
        String message = vformat("[Shader] %s | %s | target=%s", label, mode, target_type);
        for (int i = 0; i < details.size(); i++) {
            message += i == 0 ? " | " : " ";
            message += String(details[i]);
        }

        // Throttle identical messages (150ms)
        uint64_t now = Time::get_singleton()->get_ticks_msec();
        if (message != last_verbose_signature || (now - last_verbose_ticks) >= 150) {
            LogicBrick::verbose_log(runtime_node, label, message);
            last_verbose_ticks = now;
            last_verbose_signature = message;
        }
    }
}

void ShaderExecutor::_on_tick() {
    // Executor activation handled by runtime LGE pipeline.
}

/**
 * LightExecutor: the gameplay-facing light settings (energy, color, range, shadows) for 2D and 3D lights.
 */

#include "light_executor.h"
#include "../core/brick_schema.h"
#include "../core/node_lookup.h"

#include <godot_cpp/classes/directional_light2d.hpp>
#include <godot_cpp/classes/directional_light3d.hpp>
#include <godot_cpp/classes/light2d.hpp>
#include <godot_cpp/classes/light3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/point_light2d.hpp>
#include <godot_cpp/classes/property_tweener.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/spot_light3d.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(LightExecutor) {
    s.id("light").name("Light").category(LogicBrick::TYPE_EXECUTOR).menu("Visuals").menu_slot(206).icon("PreviewSun");
    s.dimension("Shared")
            .host_labelled()
            .menu_icons("PreviewSun", "PreviewSun")
            .menu_tooltip("Changes settings such as color or energy on a Light2D or Light3D node.");
    s.prop_string("target_node", "")
            .label("Target")
            .tooltip("Light node name or relative path (empty = self/first child Light3D)");
    s.prop_option("mode", "Intensity", { "State", "Intensity", "Color", "Temperature", "Reach", "Atmosphere" })
            .label("Mode")
            .tooltip("Which light setting to change");
    s.prop_bool("animate", false)
            .label("Animate")
            .tooltip("Tween numeric/color changes instead of applying them instantly")
            .visible_if("mode", gdl_array({ "Intensity", "Color", "Temperature", "Reach", "Atmosphere" }));
    s.prop_float("duration", 0.4)
            .label("Dur")
            .tooltip("Tween duration in seconds")
            .min(0.01)
            .max(60.0)
            .visible_if("animate", true)
            .visible_if("mode", gdl_array({ "Intensity", "Color", "Temperature", "Reach", "Atmosphere" }));
    s.prop_bool("enabled_state", true)
            .label("On")
            .tooltip("Show or hide the target light")
            .visible_if("mode", "State")
            .pack_group("state");
    s.prop_bool("shadow_enabled", true)
            .label("Shadows")
            .tooltip("Toggle shadow casting")
            .visible_if("mode", "State")
            .pack_group("state");
    s.prop_float("energy", 1.0)
            .label("Energy")
            .tooltip("Light intensity multiplier")
            .min(0.0)
            .max(64.0)
            .visible_if("mode", "Intensity");
    s.prop("light_color", "color", Variant(Color(1.0, 1.0, 1.0, 1.0)))
            .label("Color")
            .tooltip("Light color tint")
            .visible_if("mode", "Color");
    s.prop_float("temperature", 6500.0)
            .label("Kelvin")
            .tooltip("Color temperature in Kelvin")
            .min(1000.0)
            .max(20000.0)
            .visible_if("mode", "Temperature");
    s.prop_float("range", 8.0)
            .label("Range")
            .tooltip("Reach for Omni/Spot lights")
            .min(0.1)
            .max(2000.0)
            .visible_if("mode", "Reach")
            .pack_group("reach");
    s.prop_float("attenuation", 1.0)
            .label("Falloff")
            .tooltip("Distance attenuation for Omni/Spot lights")
            .min(0.0)
            .max(10.0)
            .visible_if("mode", "Reach")
            .pack_group("reach");
    s.prop_float("cone_angle", 45.0)
            .label("Cone")
            .tooltip("SpotLight3D cone angle in degrees")
            .min(1.0)
            .max(179.0)
            .visible_if("mode", "Reach");
    s.prop_float("indirect_energy", 1.0)
            .label("Indirect")
            .tooltip("GI bounce multiplier")
            .min(0.0)
            .max(16.0)
            .visible_if("mode", "Atmosphere")
            .pack_group("atmo");
    s.prop_float("volumetric_fog_energy", 1.0)
            .label("Fog")
            .tooltip("Volumetric fog contribution")
            .min(0.0)
            .max(16.0)
            .visible_if("mode", "Atmosphere")
            .pack_group("atmo");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log Light executor mode, target, and values (controlled by ladybug button)")
            .hidden();
}

void LightExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &LightExecutor::execute);
}

LightExecutor::LightExecutor() { set_brick_type(TYPE_EXECUTOR); }

namespace {

bool _set_or_tween(
        Node *host, Object *target, const String &property_name, const Variant &target_value, double duration) {
    if (!target) { return false; }

    Variant current_value = target->get(property_name);
    if (duration > 0.0 && host && host->is_inside_tree() && current_value.get_type() != Variant::NIL &&
            current_value.get_type() == target_value.get_type()) {
        String active_key = "gdlink_light_tween_active_" + property_name;
        String value_key = "gdlink_light_tween_value_" + property_name;
        if (target->has_meta(active_key) && target->get_meta(active_key).operator bool() &&
                target->has_meta(value_key)) {
            Variant prior_target = target->get_meta(value_key);
            if (prior_target.get_type() == target_value.get_type() && prior_target == target_value) { return false; }
        }

        Ref<Tween> tween = host->create_tween();
        if (tween.is_valid()) {
            Ref<PropertyTweener> tweener =
                    tween->tween_property(target, NodePath(property_name), target_value, duration);
            if (tweener.is_valid()) {
                target->set_meta(active_key, true);
                target->set_meta(value_key, target_value);
                tween->connect("finished", Callable(target, "set_meta").bind(active_key, false));
                tween->connect("finished", Callable(target, "remove_meta").bind(value_key));
                return true;
            }
        }
    }

    if (current_value != target_value) {
        target->set(property_name, target_value);
        return true;
    }
    return false;
}

String _variant_to_string(const Variant &value) {
    switch (value.get_type()) {
        case Variant::BOOL: return value.operator bool() ? "true" : "false";
        case Variant::FLOAT: return vformat("%.2f", value.operator double());
        case Variant::INT: return String::num_int64(value.operator int64_t());
        case Variant::COLOR: {
            Color c = value.operator Color();
            return vformat("(%.2f,%.2f,%.2f,%.2f)", c.r, c.g, c.b, c.a);
        }
        default: return value.stringify();
    }
}

bool _is_light_node(Node *node) { return Object::cast_to<Light2D>(node) || Object::cast_to<Light3D>(node); }

} // namespace

Node *LightExecutor::resolve_target_light(const String &identifier, Node *context) {
    Node *candidate = NodeLookup::find_scene_first(identifier, context);
    if (!candidate) { return nullptr; }

    if (_is_light_node(candidate)) { return candidate; }
    if (Node *child_light = Object::cast_to<Node>(candidate->find_child("*Light*", true, false))) {
        if (_is_light_node(child_light)) { return child_light; }
    }
    if (Node *child_light = Object::cast_to<Node>(candidate->find_child("PointLight2D", true, false))) {
        return child_light;
    }
    if (Node *child_light = Object::cast_to<Node>(candidate->find_child("DirectionalLight2D", true, false))) {
        return child_light;
    }

    Array stack;
    stack.push_back(candidate);
    while (!stack.is_empty()) {
        Node *node = Object::cast_to<Node>(stack.pop_back());
        if (!node) { continue; }
        if (_is_light_node(node)) { return node; }
        for (int i = 0; i < node->get_child_count(); i++) { stack.push_back(node->get_child(i)); }
    }
    return nullptr;
}

void LightExecutor::execute(Node *runtime_node) {
    if (!runtime_node) { return; }

    Node *context = runtime_node->get_parent();
    if (!context) { context = runtime_node; }

    Dictionary props = get_properties();
    Dictionary resolved = LogicBrick::resolve_variable_bindings(runtime_node, props, this);

    String mode = resolved.get("mode", "Intensity").operator String();
    String target_name = resolved.get("target_node", "").operator String();
    bool animate = resolved.get("animate", false).operator bool();
    double duration = animate ? resolved.get("duration", 0.4).operator double() : 0.0;
    bool verbose = resolved.get("verbose", false).operator bool();

    Node *light = resolve_target_light(target_name, context);
    if (!light) { return; }

    String label = String(get_name());
    String target_type = light->get_class();
    Light2D *light2d = Object::cast_to<Light2D>(light);
    Light3D *light3d = Object::cast_to<Light3D>(light);
    bool changed = false;
    Array details;

    if (mode == "State") {
        bool enabled_state = resolved.get("enabled_state", true).operator bool();
        bool shadow_enabled = resolved.get("shadow_enabled", true).operator bool();
        if (light2d) {
            changed |= _set_or_tween(runtime_node, light2d, "enabled", enabled_state, 0.0);
            changed |= _set_or_tween(runtime_node, light2d, "shadow_enabled", shadow_enabled, 0.0);
        } else {
            changed |= _set_or_tween(runtime_node, light3d, "visible", enabled_state, 0.0);
            changed |= _set_or_tween(runtime_node, light3d, "shadow_enabled", shadow_enabled, 0.0);
        }
        details.append("enabled=" + _variant_to_string(enabled_state));
        details.append("shadows=" + _variant_to_string(shadow_enabled));
    } else if (mode == "Intensity") {
        double energy = resolved.get("energy", 1.0).operator double();
        changed |= _set_or_tween(runtime_node, light, light2d ? "energy" : "light_energy", energy, duration);
        details.append("energy=" + _variant_to_string(energy));
    } else if (mode == "Color") {
        Color color = resolved.get("light_color", Color(1, 1, 1, 1)).operator Color();
        changed |= _set_or_tween(runtime_node, light, light2d ? "color" : "light_color", color, duration);
        details.append("color=" + _variant_to_string(color));
    } else if (mode == "Temperature") {
        double kelvin = resolved.get("temperature", 6500.0).operator double();
        if (light3d) {
            changed |= _set_or_tween(runtime_node, light3d, "light_temperature", kelvin, duration);
        } else {
            details.append("light2d=unsupported");
        }
        details.append("kelvin=" + _variant_to_string(kelvin));
    } else if (mode == "Reach") {
        double range = resolved.get("range", 8.0).operator double();
        double attenuation = resolved.get("attenuation", 1.0).operator double();
        details.append("range=" + _variant_to_string(range));
        details.append("falloff=" + _variant_to_string(attenuation));

        if (PointLight2D *point2d = Object::cast_to<PointLight2D>(light)) {
            changed |= _set_or_tween(runtime_node, point2d, "texture_scale", range, duration);
        } else if (DirectionalLight2D *directional2d = Object::cast_to<DirectionalLight2D>(light)) {
            changed |= _set_or_tween(runtime_node, directional2d, "max_distance", range, duration);
        } else if (SpotLight3D *spot = Object::cast_to<SpotLight3D>(light)) {
            double cone = resolved.get("cone_angle", 45.0).operator double();
            changed |= _set_or_tween(runtime_node, spot, "spot_range", range, duration);
            changed |= _set_or_tween(runtime_node, spot, "spot_angle", cone, duration);
            changed |= _set_or_tween(runtime_node, spot, "spot_attenuation", attenuation, duration);
            details.append("cone=" + _variant_to_string(cone));
        } else if (OmniLight3D *omni = Object::cast_to<OmniLight3D>(light)) {
            changed |= _set_or_tween(runtime_node, omni, "omni_range", range, duration);
            changed |= _set_or_tween(runtime_node, omni, "omni_attenuation", attenuation, duration);
        } else if (DirectionalLight3D *directional = Object::cast_to<DirectionalLight3D>(light)) {
            (void)directional;
            details.append("directional=unsupported");
        }
    } else if (mode == "Atmosphere") {
        double indirect = resolved.get("indirect_energy", 1.0).operator double();
        double fog = resolved.get("volumetric_fog_energy", 1.0).operator double();
        if (light3d) {
            changed |= _set_or_tween(runtime_node, light3d, "light_indirect_energy", indirect, duration);
            changed |= _set_or_tween(runtime_node, light3d, "light_volumetric_fog_energy", fog, duration);
        } else {
            details.append("light2d=unsupported");
        }
        details.append("indirect=" + _variant_to_string(indirect));
        details.append("fog=" + _variant_to_string(fog));
    }

    if (verbose && changed) {
        String message = vformat("[Light] %s | %s | target=%s", label, mode, target_type);
        for (int i = 0; i < details.size(); i++) {
            message += i == 0 ? " | " : " ";
            message += String(details[i]);
        }
        if (animate && mode != "State") { message += vformat(" dur=%.2f", duration); }
        LogicBrick::verbose_log(runtime_node, label, message);
    }
}

void LightExecutor::_on_tick() {
    // Executor activation handled by runtime LGE pipeline.
}

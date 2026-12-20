/**
 * MaterialExecutor
 *
 * Handles 2D (CanvasItem modulate) and 3D (StandardMaterial3D property set)
 * with optional tween animation and tween debouncing.
 */

#include "material_executor.h"
#include "../core/brick_schema.h"

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/geometry_instance3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/callback_tweener.hpp>
#include <godot_cpp/classes/property_tweener.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(MaterialExecutor) {
    s.id("material")
            .name("Material")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Visuals")
            .menu_slot(204)
            .icon("StandardMaterial3D");
    s.menu_tooltip("Changes built-in material settings such as color, roughness, metallic, or emission.");
    s.prop_option("property_type", "Albedo Color",
             { "Albedo Color", "Modulate Color", "Self Modulate", "Metallic", "Roughness", "Emission",
                     "Emission Energy", "UV1 Scale", "UV1 Offset", "UV2 Scale", "UV2 Offset" })
            .label("Mode")
            .tooltip("Which material channel to modify");
    s.prop("color_value", "color", Variant(Color(1.0, 1.0, 1.0, 1.0)))
            .label("Color")
            .tooltip("Color to set (for color-based properties)")
            .visible_if("property_type", gdl_array({ "Albedo Color", "Modulate Color", "Self Modulate", "Emission" }));
    s.prop_float("float_value", 0.0)
            .label("Value")
            .tooltip("Numeric value (for Metallic, Roughness, or Emission Energy)")
            .visible_if("property_type", gdl_array({ "Metallic", "Roughness", "Emission Energy" }));
    s.prop("vector3_value", "vector3", Variant(Vector3(1.0, 1.0, 1.0)))
            .label("UV Value")
            .tooltip("UV scale or offset (Vector3)")
            .visible_if("property_type", gdl_array({ "UV1 Scale", "UV1 Offset", "UV2 Scale", "UV2 Offset" }));
    s.prop_bool("animate", false)
            .label("Animate")
            .tooltip("Animate the material property transition (single-tick triggers only)");
    s.prop_float("duration", 1.0)
            .label("Duration")
            .tooltip("Animation duration in seconds")
            .min(0.01)
            .max(100.0)
            .visible_if("animate", true);
}

void MaterialExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &MaterialExecutor::execute);
}

MaterialExecutor::MaterialExecutor() { set_brick_type(TYPE_EXECUTOR); }

namespace {

bool tween_canvas_property(
        CanvasItem *canvas_item, const NodePath &property_path, const Variant &target_value, double duration) {
    if (!canvas_item || !canvas_item->is_inside_tree() || duration <= 0.0) { return false; }
    String prop_token = String(property_path);
    String meta_key = "_gdlink_material_canvas_tween_" + prop_token;
    if (canvas_item->has_meta(meta_key) && canvas_item->get_meta(meta_key).operator bool()) {
        // Tween already running for this property — let it finish to avoid restarting every tick.
        return false;
    }

    Ref<Tween> tween = canvas_item->create_tween();
    if (!tween.is_valid()) { return false; }
    Ref<PropertyTweener> tweener = tween->tween_property(canvas_item, property_path, target_value, duration);
    if (!tweener.is_valid()) { return false; }
    canvas_item->set_meta(meta_key, true);
    tween->connect("finished", Callable(canvas_item, "remove_meta").bind(meta_key));
    return true;
}

void warn_unsupported_material(Node *warn_target, const String &property_type) {
    if (!warn_target) { return; }
    LogicBrick::warn_once(warn_target, "material_unsupported",
            vformat("GDLink Material: only StandardMaterial3D supports '%s' (node '%s'); skipped.", property_type,
                    warn_target->get_name()));
}

} // namespace

// Type-safe color extraction (handles Dictionary, bool, null serialization)

bool MaterialExecutor::resolve_color_variant(
        const Variant &value, Color &out_color, Node *warn_target, const String &property_name) {
    Variant::Type type = value.get_type();
    if (type == Variant::NIL) {
        out_color = Color(1, 1, 1, 1);
        return true;
    }

    if (type == Variant::COLOR) {
        out_color = value.operator Color();
        return true;
    }

    if (type == Variant::DICTIONARY) {
        Dictionary d = value;
        if (d.has("r")) {
            out_color = Color(
                    (double)d.get("r", 1.0), (double)d.get("g", 1.0), (double)d.get("b", 1.0), (double)d.get("a", 1.0));
            return true;
        }
    }

    warn_invalid_color(warn_target, value, property_name);
    return false;
}

void MaterialExecutor::warn_invalid_color(Node *warn_target, const Variant &value, const String &property_name) {
    LogicBrick::warn_once(warn_target, String("material_color_") + property_name,
            vformat("GDLink Material: '%s' is a %s, expected a Color; update skipped.", property_name,
                    Variant::get_type_name(value.get_type())));
}

// Main Entry Point

void MaterialExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *target = runtime_node->get_parent();
    if (!target) return;

    Dictionary props = get_properties();
    Dictionary resolved = LogicBrick::resolve_variable_bindings(runtime_node, props, this);

    String property_type = resolved.get("property_type", String("Albedo Color")).operator String();
    Color color_value = Color(1, 1, 1, 1);
    bool color_required = property_type == "Albedo Color" || property_type == "Modulate Color" ||
            property_type == "Self Modulate" || property_type == "Emission";
    if (color_required) {
        Variant color_variant = resolved.get("color_value", Color(1, 1, 1, 1));
        if (!resolve_color_variant(color_variant, color_value, target, "color_value")) { return; }
    }
    double float_value = (double)resolved.get("float_value", 0.0);
    bool animate = (bool)resolved.get("animate", false);
    double duration = (double)resolved.get("duration", 1.0);

    // Verbose logging
    bool verbose = (bool)resolved.get("verbose", false);
    String verbose_label;
    String verbose_msg;
    if (verbose) {
        verbose_label = String(get_name());
        String val_str = color_required ? vformat("(%s)", String(color_value)) : String::num(float_value, 2);
        verbose_msg = vformat("[Material] %s | %s = %s | animate=%s dur=%.2f", verbose_label, property_type, val_str,
                animate ? "true" : "false", duration);
    }
    auto log_if_needed = [&](bool changed) {
        if (!verbose || !changed) { return; }
        bool allow_verbose = true;
        Time *time_singleton = Time::get_singleton();
        uint64_t now = time_singleton ? time_singleton->get_ticks_msec() : 0;
        if (!last_verbose_signature.is_empty() && last_verbose_signature == verbose_msg && now != 0) {
            if (now - last_verbose_ticks < 150) { allow_verbose = false; }
        }
        if (allow_verbose) {
            last_verbose_signature = verbose_msg;
            last_verbose_ticks = now;
            LogicBrick::verbose_log(runtime_node, verbose_label, verbose_msg);
        }
    };

    // 2D / UI: CanvasItem handling

    CanvasItem *canvas_item = Object::cast_to<CanvasItem>(target);
    if (!canvas_item) {
        int count = target->get_child_count();
        for (int i = 0; i < count; i++) {
            canvas_item = Object::cast_to<CanvasItem>(target->get_child(i));
            if (canvas_item) break;
        }
    }

    if (canvas_item) {
        if (property_type == "Albedo Color" || property_type == "Modulate Color") {
            bool changed = false;
            bool tween_started = false;
            if (animate && duration > 0.0) {
                tween_started = tween_canvas_property(canvas_item, NodePath("modulate"), color_value, duration);
                changed = tween_started;
            }
            if (!changed) {
                Variant current_var = canvas_item->get("modulate");
                bool needs_set = true;
                if (current_var.get_type() == Variant::COLOR) {
                    needs_set = current_var.operator Color() != color_value;
                }
                if (needs_set) {
                    canvas_item->set("modulate", color_value);
                    changed = true;
                }
            }
            log_if_needed(changed);
        } else if (property_type == "Self Modulate") {
            bool changed = false;
            bool tween_started = false;
            if (animate && duration > 0.0) {
                tween_started = tween_canvas_property(canvas_item, NodePath("self_modulate"), color_value, duration);
                changed = tween_started;
            }
            if (!changed) {
                Variant current_var = canvas_item->get("self_modulate");
                bool needs_set = true;
                if (current_var.get_type() == Variant::COLOR) {
                    needs_set = current_var.operator Color() != color_value;
                }
                if (needs_set) {
                    canvas_item->set("self_modulate", color_value);
                    changed = true;
                }
            }
            log_if_needed(changed);
        }
        return;
    }

    // 3D: MeshInstance3D / CSGShape3D handling

    Node *geometric_node = nullptr;

    // Check target itself
    if (Object::cast_to<MeshInstance3D>(target) || target->is_class("CSGShape3D")) {
        geometric_node = target;
    } else {
        // Search children
        int count = target->get_child_count();
        for (int i = 0; i < count; i++) {
            Node *child = target->get_child(i);
            if (Object::cast_to<MeshInstance3D>(child) || child->is_class("CSGShape3D")) {
                geometric_node = child;
                break;
            }
        }
    }

    if (!geometric_node) return;

    // Get or create material
    // Strategy: prefer material_override (already unique). If none, DUPLICATE the
    // mesh's surface material to preserve textures. Only create a new
    // StandardMaterial3D if no material exists at all.

    Variant material_holder;  // Holds ref to keep material alive
    Object *material = nullptr;

    // Check material_override first (GeometryInstance3D)
    GeometryInstance3D *geo_inst = Object::cast_to<GeometryInstance3D>(geometric_node);
    if (geo_inst) {
        material_holder = geo_inst->get("material_override");
        if (material_holder.get_type() == Variant::OBJECT) { material = material_holder.operator Object *(); }
    }

    if (!material) {
        MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(geometric_node);
        if (mesh) {
            // MeshInstance3D path
            Variant mesh_res = mesh->get("mesh");
            if (mesh_res.get_type() == Variant::OBJECT && mesh_res.operator Object *() != nullptr) {
                Variant surface_mat = mesh->call("get_active_material", 0);
                if (surface_mat.get_type() == Variant::OBJECT && surface_mat.operator Object *() != nullptr) {
                    // Duplicate to preserve textures
                    material_holder = surface_mat.operator Object *()->call("duplicate");
                    material = material_holder.operator Object *();
                } else {
                    // No surface material — create new
                    Ref<StandardMaterial3D> new_mat;
                    new_mat.instantiate();
                    material_holder = Variant(new_mat);
                    material = new_mat.ptr();
                }
            } else {
                Ref<StandardMaterial3D> new_mat;
                new_mat.instantiate();
                material_holder = Variant(new_mat);
                material = new_mat.ptr();
            }
            mesh->call("set_surface_override_material", 0, material_holder);

        } else if (geometric_node->is_class("CSGPrimitive3D")) {
            Variant mat = geometric_node->get("material");
            if (mat.get_type() == Variant::OBJECT && mat.operator Object *() != nullptr) {
                material_holder = mat.operator Object *()->call("duplicate");
                material = material_holder.operator Object *();
            } else {
                Ref<StandardMaterial3D> new_mat;
                new_mat.instantiate();
                material_holder = Variant(new_mat);
                material = new_mat.ptr();
            }
            geometric_node->set("material", material_holder);

        } else if (geometric_node->is_class("CSGShape3D")) {
            Variant mat = geometric_node->get("material_override");
            if (mat.get_type() == Variant::OBJECT && mat.operator Object *() != nullptr) {
                material_holder = mat.operator Object *()->call("duplicate");
                material = material_holder.operator Object *();
            } else {
                Ref<StandardMaterial3D> new_mat;
                new_mat.instantiate();
                material_holder = Variant(new_mat);
                material = new_mat.ptr();
            }
            geometric_node->set("material_override", material_holder);
        }
    }

    if (!material) return;

    StandardMaterial3D *standard_material = Object::cast_to<StandardMaterial3D>(material);
    if (!standard_material) {
        warn_unsupported_material(target, property_type);
        return;
    }

    // Determine target property and value
    String target_prop;
    Variant target_val;

    if (property_type == "Albedo Color") {
        target_prop = "albedo_color";
        target_val = color_value;
    } else if (property_type == "Metallic") {
        target_prop = "metallic";
        target_val = float_value;
    } else if (property_type == "Roughness") {
        target_prop = "roughness";
        target_val = float_value;
    } else if (property_type == "Emission") {
        target_prop = "emission";
        target_val = color_value;
        material->set("emission_enabled", true);
    } else if (property_type == "Emission Energy") {
        target_prop = "emission_energy_multiplier";
        target_val = float_value;
        material->set("emission_enabled", true);
    } else if (property_type == "UV1 Scale") {
        target_prop = "uv1_scale";
        target_val = resolved.get("vector3_value", Vector3(1, 1, 1)).operator Vector3();
    } else if (property_type == "UV1 Offset") {
        target_prop = "uv1_offset";
        target_val = resolved.get("vector3_value", Vector3(0, 0, 0)).operator Vector3();
    } else if (property_type == "UV2 Scale") {
        target_prop = "uv2_scale";
        target_val = resolved.get("vector3_value", Vector3(1, 1, 1)).operator Vector3();
    } else if (property_type == "UV2 Offset") {
        target_prop = "uv2_offset";
        target_val = resolved.get("vector3_value", Vector3(0, 0, 0)).operator Vector3();
    }

    if (target_prop.is_empty()) return;

    bool changed = false;
    // Apply property (with optional tween animation)
    if (animate && duration > 0.0) {
        Variant current_val = standard_material->get(target_prop);
        bool can_tween = current_val.get_type() != Variant::NIL && current_val.get_type() == target_val.get_type();
        if (!can_tween) {
            if (current_val != target_val) {
                standard_material->set(target_prop, target_val);
                changed = true;
            }
        } else {
            String meta_val_key = "gdlink_twn_val_" + target_prop;
            String meta_act_key = "gdlink_twn_act_" + target_prop;

            Variant last_target;
            if (material->has_meta(meta_val_key)) { last_target = material->get_meta(meta_val_key); }
            bool is_active = false;
            if (material->has_meta(meta_act_key)) { is_active = material->get_meta(meta_act_key).operator bool(); }

            if (is_active && last_target.get_type() != Variant::NIL &&
                    last_target.get_type() == target_val.get_type() && last_target == target_val) {
                // Already tweening to this exact value - let it finish
            } else {
                Node *tween_host = Object::cast_to<Node>(target);
                bool tween_started = false;
                if (tween_host && tween_host->is_inside_tree()) {
                    Ref<Tween> tween = tween_host->create_tween();
                    if (tween.is_valid()) {
                        Ref<PropertyTweener> tweener =
                                tween->tween_property(material, NodePath(target_prop), target_val, duration);
                        if (tweener.is_valid()) {
                            material->set_meta(meta_val_key, target_val);
                            material->set_meta(meta_act_key, true);
                            tween_started = true;
                            changed = true;
                            Array bind_args;
                            bind_args.append(meta_act_key);
                            bind_args.append(false);
                            tween->tween_callback(Callable(material, "set_meta").bindv(bind_args));
                        }
                    }
                }

                if (!tween_started) {
                    Variant prior_val = standard_material->get(target_prop);
                    if (prior_val != target_val) {
                        standard_material->set(target_prop, target_val);
                        changed = true;
                    }
                    material->set_meta(meta_act_key, false);
                    if (material->has_meta(meta_val_key)) { material->remove_meta(meta_val_key); }
                }
            }
        }
    } else {
        Variant prior_val = standard_material->get(target_prop);
        if (prior_val != target_val) {
            standard_material->set(target_prop, target_val);
            changed = true;
        }
    }

    log_if_needed(changed);
}

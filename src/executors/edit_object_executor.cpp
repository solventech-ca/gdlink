/**
 * EditObjectExecutor
 *
 * Operations: Add Object, End Object, Replace Mesh, Track To
 */

#include "edit_object_executor.h"
#include "../core/brick_schema.h"
#include "../core/node_lookup.h"
#include "../core/path_policy.h"

#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/timer.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/mesh_instance2d.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include "executor_helpers.h"

using namespace godot;

GDLINK_BRICK_SCHEMA(EditObjectExecutor) {
    s.id("edit_object")
            .name("Edit Object")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("System")
            .menu_slot(304)
            .icon("MeshInstance3D");
    s.dimension("Shared").host_labelled().menu_tooltip(
            "Changes objects in the scene at runtime. Use it to spawn or remove objects, replace a mesh, or orient a target.");
    s.prop_option("operation", "Add Object", { "Add Object", "End Object", "Replace Mesh", "Track To", "Set Scale" })
            .label("Operation")
            .tooltip(
                    "Choose whether to spawn or remove a node, replace its mesh, make it face a target, or change its scale.");
    s.prop_string("scene_path", "")
            .label("Scene Path")
            .tooltip("[Add Object] Path to .tscn file to instantiate")
            .visible_if("operation", "Add Object");
    s.prop("position", "vector3", Variant(Vector3(0.0, 0.0, 0.0)))
            .label("Position")
            .tooltip("[Add Object] Spawn position offset from spawn node (X/Y/Z)")
            .visible_if("operation", "Add Object")
            .hint("hide_z_in_2d", true);
    s.prop("rotation", "vector3", Variant(Vector3(0.0, 0.0, 0.0)))
            .label("Rotation (deg)")
            .tooltip("[Add Object] Spawn rotation offset in degrees")
            .visible_if("operation", "Add Object")
            .hint("hide_xy_in_2d", true);
    s.prop_option("parent_mode", "Self", { "Self", "Parent", "Scene Root", "Named Node" })
            .label("Parent Mode")
            .tooltip("[Add Object] Where to parent spawned object")
            .visible_if("operation", "Add Object");
    s.prop_string("parent_path", "")
            .label("Parent Path")
            .tooltip("[Add Object] NodePath or name for Named Node parent mode")
            .visible_if("operation", "Add Object")
            .visible_if("parent_mode", "Named Node");
    s.prop_variable("store_name_in", "")
            .label("Store Name")
            .tooltip("[Add Object] Store spawned node name in a local variable")
            .visible_if("operation", "Add Object")
            .hint("variable_scope_fixed", "Local");
    s.prop_float("lifetime", 0.0)
            .label("Lifetime (s)")
            .tooltip("[Add Object] Auto-delete spawned node after N seconds (0 = never)")
            .min(0.0)
            .max(600.0)
            .visible_if("operation", "Add Object");
    s.prop_string("object_name", "self")
            .label("Object Name")
            .tooltip("[End Object] Name/path of object to delete (self = owner, * = wildcard prefix)")
            .visible_if("operation", "End Object");
    s.prop_bool("end_children", true)
            .label("End Children")
            .tooltip("[End Object] queue_free the target itself (true) or only its children (false)")
            .visible_if("operation", "End Object");
    s.prop_string("mesh_path", "")
            .label("Mesh Path")
            .tooltip("[Replace Mesh] Path to mesh resource (.tres or .res)")
            .visible_if("operation", "Replace Mesh");
    s.prop("scale", "vector3", Variant(Vector3(1.0, 1.0, 1.0)))
            .label("Scale")
            .tooltip("[Set Scale] New scale to apply (works on Node2D and Node3D)")
            .visible_if("operation", gdl_array({ "Set Scale", "Add Object" }))
            .hint("hide_z_in_2d", true);
    s.prop_option("target_mode", "Object", { "Object", "Position" })
            .label("Target Mode")
            .tooltip("[Track To] Track a named object or a fixed world-space position")
            .visible_if("operation", "Track To");
    s.prop_string("target_object", "")
            .label("Target Object")
            .tooltip("[Track To] Name/path of the object to face")
            .visible_if("operation", "Track To")
            .visible_if("target_mode", "Object");
    s.prop("target_position", "vector3", Variant(Vector3(0.0, 0.0, 0.0)))
            .label("Target Position")
            .tooltip("[Track To] World-space position to face")
            .visible_if("operation", "Track To")
            .visible_if("target_mode", "Position")
            .hint("hide_z_in_2d", true);
    s.prop_option("track_axis", "-Z", { "-Z", "+Z", "+X", "-X", "+Y", "-Y" })
            .label("Track Axis")
            .tooltip("[Track To] Which local axis points at the target. -Z = Godot forward, +Z = models that face +Z")
            .visible_if("operation", "Track To")
            .hint("option_aliases", gdl_dict({ { "X", "+X" }, { "Y", "+Y" }, { "Y (Up)", "-Z" }, { "Z", "+Z" } }));
    s.prop_option("track_turn", "Full", { "Full", "Turn About Up" })
            .label("Turn")
            .tooltip(
                    "[Track To] Full: look straight at the target (world up). Turn About Up: turn only about the owner's own up (a creature on a wall or ceiling keeps standing on it).")
            .visible_if("operation", "Track To");
    s.prop_float("turn_rate", 0.0)
            .label("Turn Rate")
            .tooltip("[Track To, Turn About Up] Degrees per second at most (0 = at once).")
            .min(0.0)
            .max(3600.0)
            .step(10.0)
            .visible_if("operation", "Track To")
            .visible_if("track_turn", "Turn About Up");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log operation details to console (controlled by ladybug button)")
            .hidden();
    s.prop_string("target", "")
            .label("Spawn Source")
            .tooltip("Node whose transform a spawn uses (empty = this node)")
            .hidden();
}

void EditObjectExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &EditObjectExecutor::execute);
}

EditObjectExecutor::EditObjectExecutor() { set_brick_type(TYPE_EXECUTOR); }

// --- Helpers ---

static Node *resolve_parent(Node *owner, const Dictionary &props) {
    String mode = props.get("parent_mode", "Self").operator String();
    if (mode == "Self") return owner;
    if (mode == "Parent") {
        Node *p = owner->get_parent();
        return p ? p : owner;
    }
    if (mode == "Scene Root") {
        SceneTree *tree = owner->get_tree();
        return (tree && tree->get_current_scene()) ? tree->get_current_scene() : owner;
    }
    if (mode == "Named Node") {
        String path = props.get("parent_path", "").operator String();
        if (path.is_empty()) return owner;
        Node *res = NodeLookup::find_host_first(path, owner);
        return res ? res : owner;
    }
    return owner;
}

static void gather_nodes_with_prefix(Node *root, const String &prefix, TypedArray<Node> &results) {
    String name = root->get_name();
    if (prefix.is_empty() || name.begins_with(prefix)) { results.append(root); }
    for (int i = 0; i < root->get_child_count(); i++) { gather_nodes_with_prefix(root->get_child(i), prefix, results); }
}

static TypedArray<Node> resolve_targets(Node *owner, const String &object_name) {
    TypedArray<Node> results;

    if (object_name.is_empty() || object_name == "self") {
        results.append(owner);
        return results;
    }

    SceneTree *tree = owner->get_tree();
    if (!tree) return results;

    if (object_name.begins_with("/")) {
        Node *abs_node = Object::cast_to<Node>(tree->get_root())->get_node_or_null(NodePath(object_name));
        if (abs_node) results.append(abs_node);
        return results;
    }

    if (object_name.ends_with("*")) {
        String prefix = object_name.left(object_name.length() - 1);
        Node *root = tree->get_current_scene();
        if (root) gather_nodes_with_prefix(root, prefix, results);
        return results;
    }

    Node *scene_root = tree->get_current_scene();
    if (scene_root) {
        Node *found = scene_root->find_child(object_name, true, false);
        if (found) results.append(found);
    }

    // Fallback to owner's hierarchy
    if (results.is_empty()) {
        Node *found_local = owner->find_child(object_name, true, false);
        if (found_local) results.append(found_local);
    }

    return results;
}

// --- Operations ---

static void edit_object_add(Node *owner, Node *runtime_node, const Dictionary &props, LogicBrick *brick_node) {
    String scene_path = props.get("scene_path", "").operator String();
    if (scene_path.is_empty()) return;
    Ref<PackedScene> packed = GDLinkPathPolicy::load_resource(scene_path, "Edit Object", "PackedScene");
    if (packed.is_null()) return;

    // Resolve transform source
    String target_name = props.get("target", "").operator String();
    Node *spawn_node = owner;
    if (!target_name.is_empty()) {
        Node *t = NodeLookup::find_host_first(target_name, owner);
        if (t) spawn_node = t;
    }

    Node *parent_node = resolve_parent(owner, props);
    if (!parent_node) return;

    Node *instance = packed->instantiate();
    // force_readable_name keeps spawned copies as HeroShot2D, HeroShot2D2, ... instead of
    // @Area2D@11 when a sibling already has the scene's name, so Object Name matches like
    // "HeroShot2D*" keep working for rapid-fire and stacked spawns.
    parent_node->add_child(instance, true);

    Vector3 spawn_pos = gdlink::vector3_from_value(props.get("position", Vector3()));
    Vector3 spawn_rot = gdlink::vector3_from_value(props.get("rotation", Vector3()));

    // Apply transform relative to spawn node
    Node3D *inst3d = Object::cast_to<Node3D>(instance);
    Node2D *inst2d = Object::cast_to<Node2D>(instance);
    Node3D *spawn3d = Object::cast_to<Node3D>(spawn_node);
    Node2D *spawn2d = Object::cast_to<Node2D>(spawn_node);

    if (inst2d && spawn2d) {
        inst2d->set_global_position(spawn2d->get_global_position() + Vector2(spawn_pos.x, spawn_pos.y));
        inst2d->set_global_rotation(spawn2d->get_global_rotation() + Math::deg_to_rad(spawn_rot.z));
    } else if (inst3d && spawn3d) {
        inst3d->set_global_position(spawn3d->get_global_position() + spawn_pos);
        Vector3 rot_rad(Math::deg_to_rad(spawn_rot.x), Math::deg_to_rad(spawn_rot.y), Math::deg_to_rad(spawn_rot.z));
        inst3d->set_global_rotation(spawn3d->get_global_rotation() + rot_rad);
    } else if (inst3d) {
        inst3d->set_global_position(spawn_pos);
        inst3d->set_global_rotation(
                Vector3(Math::deg_to_rad(spawn_rot.x), Math::deg_to_rad(spawn_rot.y), Math::deg_to_rad(spawn_rot.z)));
    } else if (inst2d) {
        inst2d->set_global_position(Vector2(spawn_pos.x, spawn_pos.y));
        inst2d->set_global_rotation(Math::deg_to_rad(spawn_rot.z));
    }

    // Lifetime auto-destroy
    double lifetime = (double)props.get("lifetime", 0.0);
    if (lifetime > 0.0) {
        Timer *timer = memnew(Timer);
        timer->set_one_shot(true);
        timer->set_wait_time(lifetime);
        instance->add_child(timer);
        timer->connect("timeout", Callable(instance, "queue_free"));
        timer->start();
    }

    // Store spawned name in local variable
    String store_name = props.get("store_name_in", "").operator String();
    if (!store_name.is_empty()) {
        Dictionary local_vars = owner->get_meta("local_variables", Dictionary()).operator Dictionary();
        local_vars[store_name] = instance->get_name();
        owner->set_meta("local_variables", local_vars);
        if (props.get("store_name_in_var_debug", false).operator bool()) {
            LogicBrick::log_variable_debug(runtime_node, brick_node, "store_name_in", "Local", store_name,
                    instance->get_name(), false, "write");
        }
    }
}

static void edit_object_end(Node *owner, const Dictionary &props) {
    String object_name = props.get("object_name", "self").operator String();
    TypedArray<Node> targets = resolve_targets(owner, object_name);

    bool end_children = props.get("end_children", true).operator bool();
    for (int i = 0; i < targets.size(); i++) {
        Node *target = Object::cast_to<Node>(targets[i]);
        if (!target) continue;
        if (end_children) {
            target->queue_free();
        } else {
            for (int j = 0; j < target->get_child_count(); j++) { target->get_child(j)->queue_free(); }
        }
    }
}

static void edit_object_replace_mesh(Node *owner, const Dictionary &props) {
    // Find MeshInstance
    Node *mesh_node = nullptr;
    if (Object::cast_to<MeshInstance3D>(owner) || Object::cast_to<MeshInstance2D>(owner)) {
        mesh_node = owner;
    } else {
        for (int i = 0; i < owner->get_child_count(); i++) {
            Node *child = owner->get_child(i);
            if (Object::cast_to<MeshInstance3D>(child) || Object::cast_to<MeshInstance2D>(child)) {
                mesh_node = child;
                break;
            }
        }
    }
    if (!mesh_node) return;

    String mesh_path = props.get("mesh_path", "").operator String();
    if (mesh_path.is_empty()) return;
    Ref<Resource> mesh_resource = GDLinkPathPolicy::load_resource(mesh_path, "Edit Object");
    if (mesh_resource.is_null()) return;

    mesh_node->set("mesh", mesh_resource);
}

static void edit_object_track_to(Node *owner, const Dictionary &props, double tick_delta) {
    String target_mode = props.get("target_mode", "Object").operator String();
    String target_name = props.get("target_object", "").operator String();
    Variant target_position_value = props.get("target_position", Vector3());
    Vector3 target_position = gdlink::vector3_from_value(target_position_value);

    Node *target_node = nullptr;
    if (target_mode != "Position") {
        if (target_name.is_empty()) return;
        target_node = NodeLookup::find_host_first(target_name, owner);
        if (!target_node) return;
    }

    String track_axis = props.get("track_axis", "-Z").operator String();
    if (track_axis == "X") {
        track_axis = "+X";
    } else if (track_axis == "Y") {
        track_axis = "+Y";
    } else if (track_axis == "Z") {
        track_axis = "+Z";
    }

    Node3D *owner3d = Object::cast_to<Node3D>(owner);
    Node2D *owner2d = Object::cast_to<Node2D>(owner);

    if (owner3d) {
        Vector3 target_pos = target_position;
        if (target_mode != "Position") {
            Node3D *target3d = Object::cast_to<Node3D>(target_node);
            if (!target3d) return;
            target_pos = target3d->get_global_position();
        }
        if (owner3d->get_global_position().distance_to(target_pos) <= 0.0001) return;

        // Basis correction for track axis
        Basis correction;
        if (track_axis == "-Z") {
            // Default — no correction
        } else if (track_axis == "+Z") {
            correction = Basis(Vector3(0, 1, 0), Math::PI);
        } else if (track_axis == "+X") {
            correction = Basis(Vector3(0, 1, 0), Math::PI / 2.0);
        } else if (track_axis == "-X") {
            correction = Basis(Vector3(0, 1, 0), -Math::PI / 2.0);
        } else if (track_axis == "+Y") {
            correction = Basis(Vector3(1, 0, 0), -Math::PI / 2.0);
        } else if (track_axis == "-Y") {
            correction = Basis(Vector3(1, 0, 0), Math::PI / 2.0);
        }

        Transform3D current = owner3d->get_global_transform();
        // Turn About Up (target lock: aim at the closest target and strafe round it): turn only about the owner's own
        // up - a creature on a wall or a ceiling keeps standing on it - at most Turn Rate deg/s (0 = at once).
        if (props.get("track_turn", "Full").operator String() == "Turn About Up") {
            Basis b = current.basis.orthonormalized();
            Vector3 up = b.get_column(1);
            if (CharacterBody3D *cb = Object::cast_to<CharacterBody3D>(owner3d)) {
                if (cb->get_up_direction().length() > 1e-4) up = cb->get_up_direction().normalized();
            }
            Vector3 fwd;
            if (track_axis == "+Z")
                fwd = b.get_column(2);
            else if (track_axis == "+X")
                fwd = b.get_column(0);
            else if (track_axis == "-X")
                fwd = -b.get_column(0);
            else
                fwd = -b.get_column(2);
            Vector3 want = target_pos - current.origin;
            fwd -= up * fwd.dot(up);
            want -= up * want.dot(up);
            if (fwd.length() < 1e-4 || want.length() < 1e-4) return;
            double angle = fwd.normalized().signed_angle_to(want.normalized(), up);
            double rate = Math::deg_to_rad((double)props.get("turn_rate", 0.0));
            if (rate > 0.0) {
                double step = rate * tick_delta;  // degrees per second over one logic tick
                angle = CLAMP(angle, -step, step);
            }
            Basis turned = Basis(up, angle) * current.basis;
            owner3d->set_global_transform(Transform3D(turned, current.origin));
            return;
        }
        Transform3D look = current.looking_at(target_pos, Vector3(0, 1, 0));

        look.basis = look.basis * correction;
        owner3d->set_global_transform(look);

    } else if (owner2d) {
        Vector2 target_pos = Vector2(target_position.x, target_position.y);
        if (target_mode != "Position") {
            Node2D *target2d = Object::cast_to<Node2D>(target_node);
            if (!target2d) return;
            target_pos = target2d->get_global_position();
        }
        Vector2 current_pos = owner2d->get_global_position();
        if (current_pos.distance_to(target_pos) <= 0.0001) return;
        double angle = (target_pos - current_pos).angle();

        // 2D axis correction
        if (track_axis == "-X") {
            angle += Math::PI;
        } else if (track_axis == "+Y") {
            angle -= Math::PI / 2.0;
        } else if (track_axis == "-Y") {
            angle += Math::PI / 2.0;
        }
        // "+X", "-Z", "+Z" = default (no correction)

        owner2d->set_global_rotation(angle);
    }
}

static void edit_object_set_scale(Node *owner, const Dictionary &props) {
    Vector3 scale = gdlink::vector3_from_value(props.get("scale", Vector3(1.0, 1.0, 1.0)));
    Node3D *node3d = Object::cast_to<Node3D>(owner);
    Node2D *node2d = Object::cast_to<Node2D>(owner);
    if (node3d) {
        node3d->set_scale(scale);
    } else if (node2d) {
        node2d->set_scale(Vector2(scale.x, scale.y));
    }
}

void EditObjectExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *target = runtime_node->get_parent();
    if (!target) return;

    Dictionary props = get_properties();
    String operation = props.get("operation", "Add Object").operator String();
    bool verbose = props.get("verbose", false).operator bool();

    if (operation == "Add Object") {
        edit_object_add(target, runtime_node, props, this);
        if (verbose) {
            String scene_path = props.get("scene_path", "").operator String();
            String stored = props.get("store_name_in", "").operator String();
            String spawned_name;
            if (!stored.is_empty()) {
                Dictionary local_vars = target->get_meta("local_variables", Dictionary()).operator Dictionary();
                spawned_name = local_vars.get(stored, "").operator String();
            }
            UtilityFunctions::print(
                    "[EditObject] ", get_name(), " | Add Object | scene=", scene_path, " spawned=", spawned_name);
        }
    } else if (operation == "End Object") {
        String object_name = props.get("object_name", "self").operator String();
        if (verbose) { UtilityFunctions::print("[EditObject] ", get_name(), " | End Object | target=", object_name); }
        edit_object_end(target, props);
    } else if (operation == "Replace Mesh") {
        edit_object_replace_mesh(target, props);
        if (verbose) {
            String mesh_path = props.get("mesh_path", "").operator String();
            UtilityFunctions::print("[EditObject] ", get_name(), " | Replace Mesh | path=", mesh_path);
        }
    } else if (operation == "Track To") {
        edit_object_track_to(target, props, LogicBrick::logic_tick_delta(runtime_node));
        if (verbose) {
            String target_obj = props.get("target_object", "").operator String();
            UtilityFunctions::print("[EditObject] ", get_name(), " | Track To | target=", target_obj);
        }
    } else if (operation == "Set Scale") {
        edit_object_set_scale(target, props);
        if (verbose) {
            Vector3 scale = gdlink::vector3_from_value(props.get("scale", Vector3(1.0, 1.0, 1.0)));
            UtilityFunctions::print(
                    "[EditObject] ", get_name(), " | Set Scale | scale=(", scale.x, ", ", scale.y, ", ", scale.z, ")");
        }
    }
}

/**
 * CollisionListener
 */

#include "collision_listener.h"
#include "../core/brick_schema.h"
#include "listener_output_utils.h"
#include "filter_utils.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/classes/rigid_body2d.hpp>
#include <godot_cpp/classes/area3d.hpp>
#include <godot_cpp/classes/area2d.hpp>
#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/character_body2d.hpp>
#include <godot_cpp/classes/kinematic_collision3d.hpp>
#include <godot_cpp/classes/kinematic_collision2d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/node2d.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(CollisionListener) {
    s.id("collision")
            .name("Collision")
            .category(LogicBrick::TYPE_LISTENER)
            .menu("Physics")
            .menu_slot(301)
            .icon("CollisionShape3D");
    s.menu_tooltip(
            "Triggers when this object collides or overlaps with a matching physics object. Filter the target to react to specific contacts.");
    s.dimension("Shared");
    // "Material" was offered but never matched anything; surfaces are marked with a group, so old graphs read it as
    // Group.
    s.prop_option("collision_type", "Any", { "Any", "Object Name", "Group", "Property" })
            .label("Type")
            .tooltip("What to check on collision")
            .hint("option_aliases", gdl_dict({ { "Material", "Group" } }));
    s.prop_string("target", "")
            .label("Target")
            .tooltip(
                    "Object name (Player* matches names that start with Player), group, or metadata/local variable name to match");
    s.prop_string("property_value", "")
            .label("Value")
            .tooltip("[Property] Expected value; empty = the object only has to have it")
            .visible_if("collision_type", "Property");
    s.prop_bool("expose_collision_data", false)
            .label("Expose Data")
            .tooltip("Write collider name, group, position, normal, and count into variables when the listener fires");
    s.prop_option("expose_scope", "Local", { "Local", "Global" })
            .label("Expose Scope")
            .tooltip("Where exposed collision variables are written")
            .visible_if("expose_collision_data", true);
    s.prop_variable("expose_target_name_var", "")
            .label("Name Var")
            .tooltip("Variable that receives the first matching collider name")
            .visible_if("expose_collision_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_target_group_var", "")
            .label("Group Var")
            .tooltip("Variable that receives the matched collider group")
            .visible_if("expose_collision_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_position_var", "")
            .label("Position Var")
            .tooltip("Variable that receives collision position/contact point")
            .visible_if("expose_collision_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_normal_var", "")
            .label("Normal Var")
            .tooltip("Variable that receives collision normal")
            .visible_if("expose_collision_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_count_var", "")
            .label("Count Var")
            .tooltip("Variable that receives matching collision count")
            .visible_if("expose_collision_data", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_is_colliding_var", "")
            .label("Active Var")
            .tooltip("Variable that receives raw colliding state")
            .visible_if("expose_collision_data", true)
            .variable_scope_property("expose_scope");
    s.prop_string("expose_prefix", "collision")
            .label("Expose Prefix")
            .tooltip("Compatibility fallback when explicit output variables are empty")
            .hidden();
    s.prop_bool("invert", false)
            .label("Invert")
            .tooltip("Invert the listener output (True becomes False, False becomes True)");
    s.prop_bool("pulse", false).label("Pulse").tooltip("Fire on the first contact tick only").hidden();
}

namespace {

void expose_collision_payload(Node *runtime_node, Node *target, bool use_global_scope, const Dictionary &props,
        const String &target_name, const String &target_group, const Variant &position, const Variant &normal,
        int count, bool is_colliding) {
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_target_name_var", "expose_prefix", "target_name", "collision"),
            target_name);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_target_group_var", "expose_prefix", "target_group", "collision"),
            target_group);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_position_var", "expose_prefix", "position", "collision"),
            position);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_normal_var", "expose_prefix", "normal", "collision"), normal);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_count_var", "expose_prefix", "count", "collision"), count);
    gdlink_store_listener_value(runtime_node, target, use_global_scope,
            gdlink_listener_output_key(props, "expose_is_colliding_var", "expose_prefix", "is_colliding", "collision"),
            is_colliding);
}

String first_matching_group(Node *collider, const String &wanted_group) {
    if (!collider) return String();
    if (!wanted_group.is_empty() && collider->is_in_group(wanted_group)) { return wanted_group; }
    TypedArray<StringName> groups = collider->get_groups();
    if (groups.size() > 0) { return String(groups[0]); }
    return String();
}

}  // namespace

void CollisionListener::_bind_methods() {
    ClassDB::bind_method(D_METHOD("evaluate", "parent_node"), &CollisionListener::evaluate);
    ClassDB::bind_method(D_METHOD("reset_state"), &CollisionListener::reset_state);
}

CollisionListener::CollisionListener() {
    was_colliding = false;
    contact_monitor_ready = false;
    _cached_game_object = nullptr;
    set_brick_type(TYPE_LISTENER);
}

namespace {
// As LogicBrick::get_property: a missing key reads as null.
Variant collision_prop(const Dictionary &p_props, const char *p_key) {
    return p_props.has(p_key) ? p_props[p_key] : Variant();
}
}  // namespace

void CollisionConfig::parse(const Dictionary &p_props) {
    collision_type = collision_prop(p_props, "collision_type").operator String();
    if (collision_type.is_empty()) collision_type = "Any";
    filter = collision_type == "Any"                                         ? ANY
            : collision_type == "Object Name"                                ? OBJECT_NAME
            : collision_type == "Group"                                      ? GROUP
            : (collision_type == "Property" || collision_type == "Variable") ? PROPERTY
                                                                             : OTHER;
    target = collision_prop(p_props, "target").operator String();
    target_name = StringName(target);
    target_prefix = target.ends_with("*");
    target_prefix_text = target_prefix ? target.trim_suffix("*") : String();
    property_value = collision_prop(p_props, "property_value").operator String();
    invert = collision_prop(p_props, "invert").operator bool();
    pulse = collision_prop(p_props, "pulse").operator bool();
    expose_collision_data = collision_prop(p_props, "expose_collision_data").operator bool();
    expose_global = collision_prop(p_props, "expose_scope").operator String() == "Global";
}

// The filter of FilterUtils (matches_filter) with the names made once; "Any" counts every collider, as the loops
// below always did.
bool CollisionConfig::matches(Node *p_body) const {
    switch (filter) {
        case ANY: return p_body != nullptr;
        case OBJECT_NAME:
            if (!p_body || target.is_empty()) return false;
            if (target_prefix) return String(p_body->get_name()).begins_with(target_prefix_text);
            return p_body->get_name() == target_name;
        case GROUP:
            if (!p_body || target.is_empty()) return false;
            return p_body->is_in_group(target_name);
        case PROPERTY: return p_body && FilterUtils::check_property(p_body, target, property_value);
        default: return false;
    }
}

bool CollisionListener::evaluate(Node *parent_node) {
    if (!parent_node) return false;

    const CollisionConfig &c = _config.get(this);
    const String &target = c.target;
    const bool invert = c.invert;
    const bool pulse = c.pulse;

    // Which of the six physics kinds the object is: looked up once per object.
    if (_kind_of != (uint64_t)parent_node->get_instance_id()) {
        _kind_of = (uint64_t)parent_node->get_instance_id();
        _kind = Object::cast_to<RigidBody3D>(parent_node)       ? KIND_RIGID_3D
                : Object::cast_to<RigidBody2D>(parent_node)     ? KIND_RIGID_2D
                : Object::cast_to<Area3D>(parent_node)          ? KIND_AREA_3D
                : Object::cast_to<Area2D>(parent_node)          ? KIND_AREA_2D
                : Object::cast_to<CharacterBody3D>(parent_node) ? KIND_CHARACTER_3D
                : Object::cast_to<CharacterBody2D>(parent_node) ? KIND_CHARACTER_2D
                                                                : KIND_NONE;
    }

    bool is_colliding = false;
    int match_count = 0;
    Node *first_match = nullptr;
    Variant payload_position = Vector3();
    Variant payload_normal = Vector3();
    bool position_is_2d = false;

    // 1. RigidBody3D
    RigidBody3D *rb3d = _kind == KIND_RIGID_3D ? Object::cast_to<RigidBody3D>(parent_node) : nullptr;
    if (rb3d) {
        TypedArray<Node3D> bodies = rb3d->get_colliding_bodies();
        for (int i = 0; i < bodies.size(); i++) {
            Node *body = Object::cast_to<Node>(bodies[i]);
            bool match = c.matches(body);
            if (match) {
                is_colliding = true;
                match_count++;
                if (!first_match) {
                    first_match = body;
                    Node3D *n3 = Object::cast_to<Node3D>(body);
                    if (n3) payload_position = n3->get_global_position();
                }
            }
        }
    }

    // 2. RigidBody2D
    RigidBody2D *rb2d = _kind == KIND_RIGID_2D ? Object::cast_to<RigidBody2D>(parent_node) : nullptr;
    if (rb2d && rb2d->is_contact_monitor_enabled()) {
        TypedArray<Node2D> bodies = rb2d->get_colliding_bodies();
        for (int i = 0; i < bodies.size(); i++) {
            Node *body = Object::cast_to<Node>(bodies[i]);
            bool match = c.matches(body);
            if (match) {
                is_colliding = true;
                match_count++;
                if (!first_match) {
                    first_match = body;
                    Node2D *n2 = Object::cast_to<Node2D>(body);
                    if (n2) {
                        payload_position = n2->get_global_position();
                        payload_normal = Vector2();
                        position_is_2d = true;
                    }
                }
            }
        }
    }

    // 3. Area3D
    Area3D *area3d = _kind == KIND_AREA_3D ? Object::cast_to<Area3D>(parent_node) : nullptr;
    if (area3d) {
        TypedArray<Node3D> bodies = area3d->get_overlapping_bodies();
        for (int i = 0; i < bodies.size(); i++) {
            Node *body = Object::cast_to<Node>(bodies[i]);
            bool match = c.matches(body);
            if (match) {
                is_colliding = true;
                match_count++;
                if (!first_match) {
                    first_match = body;
                    Node3D *n3 = Object::cast_to<Node3D>(body);
                    if (n3) payload_position = n3->get_global_position();
                }
            }
        }
    }

    // 4. Area2D
    Area2D *area2d = _kind == KIND_AREA_2D ? Object::cast_to<Area2D>(parent_node) : nullptr;
    if (area2d) {
        TypedArray<Node2D> bodies = area2d->get_overlapping_bodies();
        for (int i = 0; i < bodies.size(); i++) {
            Node *body = Object::cast_to<Node>(bodies[i]);
            bool match = c.matches(body);
            if (match) {
                is_colliding = true;
                match_count++;
                if (!first_match) {
                    first_match = body;
                    Node2D *n2 = Object::cast_to<Node2D>(body);
                    if (n2) {
                        payload_position = n2->get_global_position();
                        payload_normal = Vector2();
                        position_is_2d = true;
                    }
                }
            }
        }
    }

    // 5. CharacterBody3D
    CharacterBody3D *cb3d = _kind == KIND_CHARACTER_3D ? Object::cast_to<CharacterBody3D>(parent_node) : nullptr;
    if (cb3d) {
        int count = cb3d->get_slide_collision_count();
        for (int i = 0; i < count; i++) {
            Ref<KinematicCollision3D> collision = cb3d->get_slide_collision(i);
            if (!collision.is_valid()) continue;
            Node *collider = Object::cast_to<Node>(collision->get_collider());
            bool match = c.matches(collider);
            if (match) {
                is_colliding = true;
                match_count++;
                if (!first_match) {
                    first_match = collider;
                    payload_position = collision->get_position();
                    payload_normal = collision->get_normal();
                }
            }
        }
    }

    // 6. CharacterBody2D
    CharacterBody2D *cb2d = _kind == KIND_CHARACTER_2D ? Object::cast_to<CharacterBody2D>(parent_node) : nullptr;
    if (cb2d) {
        int count = cb2d->get_slide_collision_count();
        for (int i = 0; i < count; i++) {
            Ref<KinematicCollision2D> collision = cb2d->get_slide_collision(i);
            if (!collision.is_valid()) continue;
            Node *collider = Object::cast_to<Node>(collision->get_collider());
            bool match = c.matches(collider);
            if (match) {
                is_colliding = true;
                match_count++;
                if (!first_match) {
                    first_match = collider;
                    payload_position = collision->get_position();
                    payload_normal = collision->get_normal();
                    position_is_2d = true;
                }
            }
        }
    }

    // Pulse mode: only trigger on collision start
    bool result = is_colliding;
    if (pulse) { result = is_colliding && !was_colliding; }

    was_colliding = is_colliding;

    bool final_result = invert ? !result : result;

    // Variable exposure
    if (final_result && c.expose_collision_data) {
        const bool expose_global = c.expose_global;

        String target_name = first_match ? String(first_match->get_name()) : String();
        String target_group = first_matching_group(first_match, target);
        expose_collision_payload(_cached_runtime_node, _cached_game_object, expose_global, get_properties(),
                target_name, target_group, payload_position, payload_normal, match_count, is_colliding);
    }
    (void)position_is_2d;

    return final_result;
}

void CollisionListener::reset_state() { was_colliding = false; }

void CollisionListener::ensure_contact_monitor(Node *parent_node) {
    if (contact_monitor_ready || !parent_node) { return; }

    const int64_t MIN_CONTACTS = 8;
    bool handled = false;

    if (RigidBody3D *rb3d = Object::cast_to<RigidBody3D>(parent_node)) {
        handled = true;
        if (!rb3d->is_contact_monitor_enabled()) { rb3d->set_contact_monitor(true); }
        int64_t current = rb3d->get_max_contacts_reported();
        if (current < MIN_CONTACTS) { rb3d->set_max_contacts_reported(MIN_CONTACTS); }
    } else if (RigidBody2D *rb2d = Object::cast_to<RigidBody2D>(parent_node)) {
        handled = true;
        if (!rb2d->is_contact_monitor_enabled()) { rb2d->set_contact_monitor(true); }
        int64_t current = rb2d->get_max_contacts_reported();
        if (current < MIN_CONTACTS) { rb2d->set_max_contacts_reported(MIN_CONTACTS); }
    }

    if (handled) { contact_monitor_ready = true; }
}

void CollisionListener::_on_tick() {
    // Cache the game object (manager → runtime → game object)
    if (!_cached_game_object) {
        Node *cpp_mgr = Object::cast_to<Node>(get_parent());
        if (cpp_mgr) {
            Node *runtime = cpp_mgr->get_parent();
            if (runtime) {
                _cached_runtime_node = runtime;
                _cached_game_object = runtime->get_parent();
            }
        }
    }

    if (_cached_game_object) {
        ensure_contact_monitor(_cached_game_object);
        if (evaluate(_cached_game_object)) {
            set_state(STATE_ACTIVE);
        } else {
            set_state(STATE_INACTIVE);
        }
    } else {
        set_state(STATE_INACTIVE);
    }
}

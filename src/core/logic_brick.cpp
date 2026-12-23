#include "logic_brick.h"
#include "brick_registry.h"
#include "runtime_tick.h"

#include <algorithm>
#include <unordered_map>
#include <string>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/node_path.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace {

bool is_numeric_type(Variant::Type type) { return type == Variant::FLOAT || type == Variant::INT; }

double variant_to_double(const Variant &value) {
    Variant::Type type = value.get_type();
    if (type == Variant::FLOAT) { return value.operator double(); }
    if (type == Variant::INT) { return static_cast<double>(value.operator int64_t()); }
    if (type == Variant::BOOL) { return value.operator bool() ? 1.0 : 0.0; }
    return 0.0;
}

String sanitize_variable_reference_name(const String &raw_name) {
    String name = raw_name.strip_edges();
    if (name.begins_with("[Missing] ")) { name = name.trim_prefix("[Missing] ").strip_edges(); }
    if (name.begins_with("(Select variable)") || name.begins_with("(No ")) { return String(); }
    return name;
}

bool is_binding_compatible(const Variant &base_value, const Variant &candidate) {
    Variant::Type expected = base_value.get_type();
    Variant::Type actual = candidate.get_type();

    if (expected == Variant::NIL) { return true; }
    if (expected == actual) { return true; }
    if (expected == Variant::STRING) {
        // Any type can be coerced to a string representation for inspector display.
        return true;
    }
    if (is_numeric_type(expected) && (is_numeric_type(actual) || actual == Variant::BOOL)) { return true; }
    if (expected == Variant::BOOL && (actual == Variant::BOOL || is_numeric_type(actual))) { return true; }
    if (expected == Variant::COLOR && actual == Variant::DICTIONARY) { return true; }
    // 2D games keep positions in Vector2 variables; a Vector3 field takes them with z = 0.
    if (expected == Variant::VECTOR3 && actual == Variant::VECTOR2) { return true; }
    return false;
}

Color dictionary_to_color(const Dictionary &dict) {
    Color color(1, 1, 1, 1);
    if (dict.has("r")) { color.r = dict.get("r", color.r).operator double(); }
    if (dict.has("g")) { color.g = dict.get("g", color.g).operator double(); }
    if (dict.has("b")) { color.b = dict.get("b", color.b).operator double(); }
    if (dict.has("a")) { color.a = dict.get("a", color.a).operator double(); }
    return color;
}

Variant coerce_binding_value(const Variant &value, Variant::Type expected) {
    switch (expected) {
        case Variant::FLOAT:
            if (value.get_type() == Variant::BOOL || value.get_type() == Variant::INT) {
                return variant_to_double(value);
            }
            break;
        case Variant::INT:
            if (value.get_type() == Variant::BOOL) { return static_cast<int64_t>(value.operator bool() ? 1 : 0); }
            if (value.get_type() == Variant::FLOAT) { return static_cast<int64_t>(value.operator double()); }
            break;
        case Variant::BOOL:
            if (is_numeric_type(value.get_type())) { return variant_to_double(value) != 0.0; }
            break;
        case Variant::COLOR:
            if (value.get_type() == Variant::DICTIONARY) {
                Dictionary dict = value;
                return dictionary_to_color(dict);
            }
            break;
        case Variant::VECTOR3:
            if (value.get_type() == Variant::VECTOR2) {
                Vector2 v = value;
                return Vector3(v.x, v.y, 0.0);
            }
            break;
        case Variant::STRING:
            if (value.get_type() == Variant::NIL) { return String(""); }
            if (value.get_type() != Variant::STRING) { return UtilityFunctions::str(value); }
            break;
        default: break;
    }
    return value;
}

void warn_incompatible_binding(Node *warn_target, const String &property_name, const String &var_name,
        Variant::Type expected, Variant::Type actual) {
    LogicBrick::warn_once(warn_target, String("binding_") + property_name + "_" + var_name,
            vformat("GDLink: variable '%s' (%s) cannot drive '%s' (expects %s); the binding is ignored.", var_name,
                    Variant::get_type_name(actual), property_name, Variant::get_type_name(expected)));
}

// Verbose log that skips a line identical to the previous one for this key within a second.
void log_unless_repeated(Node *runtime_node, const String &meta_key, const String &label, const String &message) {
    const String tick_key = meta_key + String("_tick");
    String last_message = runtime_node->has_meta(meta_key) ? String(runtime_node->get_meta(meta_key)) : String();
    uint64_t last_tick = runtime_node->has_meta(tick_key) ? (uint64_t)runtime_node->get_meta(tick_key) : 0;
    Time *time_singleton = Time::get_singleton();
    uint64_t now = time_singleton ? time_singleton->get_ticks_msec() : 0;

    if (message == last_message && now != 0 && last_tick != 0 && now - last_tick < 1000) { return; }

    runtime_node->set_meta(meta_key, message);
    runtime_node->set_meta(tick_key, now);
    LogicBrick::verbose_log(runtime_node, label, message);
}

bool apply_vector_component(Dictionary &resolved, const String &base_key, const Variant &value) {
    static const char *suffixes[] = { "_x", "_y", "_z" };
    const String &base(base_key);
    for (const char *suffix_cstr : suffixes) {
        String suffix = suffix_cstr;
        if (!base.ends_with(suffix)) { continue; }
        String vector_key = base.substr(0, base.length() - suffix.length());
        if (!resolved.has(vector_key)) { continue; }
        Variant vector_var = resolved.get(vector_key, Variant());
        double component_value = value.operator double();
        if (vector_var.get_type() == Variant::VECTOR2) {
            Vector2 vec = vector_var;
            if (suffix == "_x") {
                vec.x = component_value;
            } else if (suffix == "_y") {
                vec.y = component_value;
            } else {
                continue;
            }
            resolved[vector_key] = vec;
            return true;
        } else if (vector_var.get_type() == Variant::VECTOR3) {
            Vector3 vec = vector_var;
            if (suffix == "_x") {
                vec.x = component_value;
            } else if (suffix == "_y") {
                vec.y = component_value;
            } else if (suffix == "_z") {
                vec.z = component_value;
            } else {
                continue;
            }
            resolved[vector_key] = vec;
            return true;
        }
    }
    return false;
}

void log_binding_debug(Node *runtime_node, Node *brick_node, const String &base_key, const String &scope_label,
        const String &var_name, const Variant &value, bool missing) {
    if (!runtime_node) { return; }

    String brick_label = brick_node ? String(brick_node->get_name()) : String("Binding");
    String message = missing
            ? vformat("[VarBind] %s | %s <= %s:%s (missing)", brick_label, base_key, scope_label, var_name)
            : vformat("[VarBind] %s | %s <= %s:%s = %s", brick_label, base_key, scope_label, var_name,
                      UtilityFunctions::str(value));

    log_unless_repeated(runtime_node,
            "_gdlink_varbind_debug_" + brick_label + "_" + base_key + "_" + scope_label + "_" + var_name, brick_label,
            message);
}

} // namespace

void LogicBrick::_bind_methods() {
    // Enum Constants
    BIND_ENUM_CONSTANT(TYPE_LISTENER);
    BIND_ENUM_CONSTANT(TYPE_GATE);
    BIND_ENUM_CONSTANT(TYPE_EXECUTOR);
    BIND_ENUM_CONSTANT(STATE_INACTIVE);
    BIND_ENUM_CONSTANT(STATE_ACTIVE);
    BIND_ENUM_CONSTANT(STATE_PULSE_POSITIVE);
    BIND_ENUM_CONSTANT(STATE_PULSE_NEGATIVE);

    // Type Management
    ClassDB::bind_method(D_METHOD("set_brick_type", "type"), &LogicBrick::set_brick_type);
    ClassDB::bind_method(D_METHOD("get_brick_type"), &LogicBrick::get_brick_type);

    // State Management
    ClassDB::bind_method(D_METHOD("set_state", "state"), &LogicBrick::set_state);
    ClassDB::bind_method(D_METHOD("get_state"), &LogicBrick::get_state);
    ClassDB::bind_method(D_METHOD("get_previous_state"), &LogicBrick::get_previous_state);

    // Pulse Detection
    ClassDB::bind_method(D_METHOD("has_positive_pulse"), &LogicBrick::has_positive_pulse);
    ClassDB::bind_method(D_METHOD("has_negative_pulse"), &LogicBrick::has_negative_pulse);
    ClassDB::bind_method(D_METHOD("clear_pulses"), &LogicBrick::clear_pulses);

    // Properties (Brick configuration Dictionary)
    ClassDB::bind_method(D_METHOD("set_property", "name", "value"), &LogicBrick::set_property);
    ClassDB::bind_method(D_METHOD("get_property", "name"), &LogicBrick::get_property);
    ClassDB::bind_method(D_METHOD("get_properties"), &LogicBrick::get_properties);
    ClassDB::bind_method(D_METHOD("apply_schema_defaults"), &LogicBrick::apply_schema_defaults);

    // State Mask (30-bit bitmask filtering)
    ClassDB::bind_method(D_METHOD("set_state_mask", "mask"), &LogicBrick::set_state_mask);
    ClassDB::bind_method(D_METHOD("get_state_mask"), &LogicBrick::get_state_mask);

    // Connection System
    ClassDB::bind_method(
            D_METHOD("add_input_connection", "brick", "output_index"), &LogicBrick::add_input_connection, DEFVAL(0));
    ClassDB::bind_method(
            D_METHOD("add_output_connection", "brick", "input_index"), &LogicBrick::add_output_connection, DEFVAL(0));
    ClassDB::bind_method(D_METHOD("remove_input_connection", "brick", "output_index"),
            &LogicBrick::remove_input_connection, DEFVAL(0));
    ClassDB::bind_method(D_METHOD("remove_output_connection", "brick", "input_index"),
            &LogicBrick::remove_output_connection, DEFVAL(0));
    ClassDB::bind_method(D_METHOD("get_input_connections"), &LogicBrick::get_input_connections);
    ClassDB::bind_method(D_METHOD("get_output_connections"), &LogicBrick::get_output_connections);

    // Tick Processing
    ClassDB::bind_method(D_METHOD("process_tick"), &LogicBrick::process_tick);
}

LogicBrick::LogicBrick() {
    brick_type = TYPE_LISTENER;
    current_state = STATE_INACTIVE;
    previous_state = STATE_INACTIVE;
    is_positive_pulse = false;
    is_negative_pulse = false;
    state_mask = 0;
    is_visible = true;
    is_initial = false;
    properties_overridden = false;
    // Disable Godot's automatic _physics_process on LogicBrick nodes.
    // Bricks are children of LogicBrickManager, so Godot would call _physics_process
    // on every brick every frame. The manager already calls process_tick() explicitly
    // via process_all_bricks(). The double evaluation destroyed edge detection —
    // Press/Release events were consumed by the spurious first eval before the
    // LGE pipeline could see them.
    set_physics_process(false);
}

void LogicBrick::_physics_process(double p_delta) {
    // Intentionally empty — tick processing is managed exclusively by
    // LogicBrickManager::process_all_bricks(). This override exists only as
    // a safety net; set_physics_process(false) in the constructor prevents
    // Godot from calling it. See constructor comment for full explanation.
}

void LogicBrick::_notification(int p_what) {
    if (p_what == NOTIFICATION_EXIT_TREE) {
        // Prevent dangling raw pointers in LogicBrickManager caches.
        // When a game object is queue_free()'d (e.g. Edit Object "End Object"),
        // its bricks are freed too. The manager's std::vector<LogicBrick*> caches
        // would hold stale pointers. Unregister on tree exit while everything is
        // still valid (children exit before parents in Godot's teardown order).
        Node *parent = get_parent();
        if (parent && parent->has_method("unregister_brick")) { parent->call("unregister_brick", this); }
    }
}

namespace {
// Brick class name -> it overrides _on_tick. Plain std types: nothing of the engine's outlives it.
std::unordered_map<std::string, bool> &tick_work_by_class() {
    static std::unordered_map<std::string, bool> map;
    return map;
}
} // namespace

void LogicBrick::record_tick_work(const char *p_class_name, bool p_overrides_on_tick) {
    tick_work_by_class()[p_class_name] = p_overrides_on_tick;
}

bool LogicBrick::has_tick_work() {
    if (tick_work < 0) {
        const auto &map = tick_work_by_class();
        const auto it = map.find(String(get_class()).utf8().get_data());
        tick_work = (it == map.end() || it->second) ? 1 : 0;  // unknown class: resolve, as before
    }
    return tick_work == 1;
}

void LogicBrick::process_tick() {
    BrickState saved_previous = current_state;
    is_positive_pulse = false;
    is_negative_pulse = false;

    Node *runtime_node = nullptr;
    Node *manager = get_parent();
    if (manager) { runtime_node = manager->get_parent(); }

    // Variable bindings are resolved for _on_tick; a class without one has nothing to resolve them for.
    const bool resolve = runtime_node && has_tick_work();
    if (resolve) { push_execution_properties(runtime_node); }

    _on_tick();

    if (resolve) { pop_execution_properties(); }

    // Positive pulse: fire EVERY tick the listener is active (continuous).
    // Continuous re-trigger: active
    // listeners propagate to executors on every frame, not just on state change.
    // Edge-triggered listeners (e.g. Keyboard "On Press") self-deactivate after
    // one tick via their _on_tick(), so this is still correct for them.
    is_positive_pulse = (current_state == STATE_ACTIVE) || (current_state == STATE_PULSE_POSITIVE);

    // Negative pulse: only on state CHANGE to inactive (edge detection).
    // Continuous negative pulses (for NAND/NOR) are not supported yet.
    if (current_state != saved_previous) {
        is_negative_pulse = (current_state == STATE_INACTIVE) || (current_state == STATE_PULSE_NEGATIVE);
        previous_state = saved_previous;
        _on_state_changed(saved_previous, current_state);
    }
}

void LogicBrick::update_state() {
    // Placeholder for subclasses to compute state before pulses
}

void LogicBrick::set_state(BrickState p_state) {
    if (current_state == p_state) { return; }
    previous_state = current_state;
    current_state = p_state;
}

LogicBrick::BrickState LogicBrick::get_state() const { return current_state; }
LogicBrick::BrickState LogicBrick::get_previous_state() const { return previous_state; }

bool LogicBrick::has_positive_pulse() const { return is_positive_pulse; }
bool LogicBrick::has_negative_pulse() const { return is_negative_pulse; }
void LogicBrick::clear_pulses() {
    is_positive_pulse = false;
    is_negative_pulse = false;
}

void LogicBrick::set_brick_type(BrickType p_type) { brick_type = p_type; }
LogicBrick::BrickType LogicBrick::get_brick_type() const { return brick_type; }

void LogicBrick::add_input_connection(LogicBrick *p_brick, int p_output_index) {
    Array item;
    item.push_back(Variant(p_brick));
    item.push_back(p_output_index);
    input_connections.push_back(item);
}

void LogicBrick::add_output_connection(LogicBrick *p_brick, int p_input_index) {
    Array item;
    item.push_back(Variant(p_brick));
    item.push_back(p_input_index);
    output_connections.push_back(item);
}

void LogicBrick::remove_input_connection(LogicBrick *p_brick, int p_output_index) {
    for (int i = 0; i < input_connections.size(); i++) {
        Array it = input_connections[i];
        if (Object::cast_to<LogicBrick>(it[0]) == p_brick && int(it[1]) == p_output_index) {
            input_connections.remove_at(i);
            return;
        }
    }
}

void LogicBrick::remove_output_connection(LogicBrick *p_brick, int p_input_index) {
    for (int i = 0; i < output_connections.size(); i++) {
        Array it = output_connections[i];
        if (Object::cast_to<LogicBrick>(it[0]) == p_brick && int(it[1]) == p_input_index) {
            output_connections.remove_at(i);
            return;
        }
    }
}

Array LogicBrick::get_input_connections() const { return input_connections; }
Array LogicBrick::get_output_connections() const { return output_connections; }

void LogicBrick::set_property(const String &p_name, const Variant &p_value) {
    Variant old_val;
    if (properties.has(p_name)) { old_val = properties[p_name]; }
    properties[p_name] = p_value;
    has_bindings_cache = -1;
    properties_revision++;
    base_revision++;

    // Sync well-known properties to their dedicated member variables.
    // set_property("state_mask", value) must update the member too, not only the dictionary.
    if (p_name == "state_mask") { state_mask = static_cast<uint32_t>(p_value.operator int64_t()); }

    _on_property_changed(p_name, old_val, p_value);
}

Variant LogicBrick::get_property(const String &p_name) const {
    if (properties.has(p_name)) { return properties[p_name]; }
    return Variant();
}

Dictionary LogicBrick::get_properties() const { return properties; }

int LogicBrick::apply_schema_defaults() {
    const GDLinkBrickSchema *schema = GDLinkBrickRegistry::find_for_native_class(get_class());
    if (!schema) { return 0; }
    int added = 0;
    for (const GDLinkPropSpec &p : schema->props) {
        if (!properties.has(p.key)) {
            properties[p.key] = p.default_value.duplicate(true);
            added++;
        }
    }
    if (added > 0) {
        has_bindings_cache = -1;
        properties_revision++;
        base_revision++;
    }
    return added;
}

void LogicBrick::push_execution_properties(Node *runtime_node) {
    if (properties_overridden) { return; }
    if (!has_variable_bindings()) {
        return;   // nothing to resolve: run on the brick's own properties (pop is then a no-op too)
    }
    properties_backup = properties;
    properties = resolve_variable_bindings(runtime_node, properties_backup, this);
    properties_overridden = true;
    properties_revision++;
}

bool LogicBrick::has_variable_bindings() {
    if (has_bindings_cache < 0 || has_bindings_size != properties.size()) {
        has_bindings_cache = 0;
        has_bindings_size = properties.size();
        Array keys = properties.keys();
        for (int i = 0; i < keys.size(); i++) {
            String key = keys[i];
            if (key.ends_with("_var_mode") && properties[keys[i]].operator bool()) {
                has_bindings_cache = 1;
                break;
            }
        }
    }
    return has_bindings_cache == 1;
}

void LogicBrick::pop_execution_properties() {
    if (!properties_overridden) { return; }
    properties = properties_backup;  // properties_backup keeps the same reference (read only while overridden):
    properties_overridden = false;   // no new empty Dictionary per run
    properties_revision++;
}

// Which properties of `props` take a variable's value, and from where: everything resolve_variable_bindings reads from
// the properties themselves, in the order it applies them (whole values first, then vector components, each in key
// order). Depends only on the properties (and the brick's schema), not on any variable.
GDLinkBindingPlan LogicBrick::build_binding_plan(const Dictionary &props, Node *brick_node) {
    GDLinkBindingPlan plan;
    // Properties the schema marks no_vl (code, script paths) never take a variable's value, even if a scene says so:
    // a variable can hold text a player typed.
    const GDLinkBrickSchema *schema =
            brick_node ? GDLinkBrickRegistry::find_for_native_class(brick_node->get_class()) : nullptr;
    auto binding_allowed = [&](const String &p_key) {
        const GDLinkPropSpec *spec = schema ? schema->find_prop(p_key) : nullptr;
        return !(spec && spec->extras.get("no_vl", false).operator bool());
    };

    Array keys = props.keys();
    for (int pass = 0; pass < 2; pass++) {
        const bool p_component_pass = pass == 1;
        for (int i = 0; i < keys.size(); i++) {
            String key = keys[i];
            Variant mode_variant = props.get(key, Variant());
            if (!key.ends_with("_var_mode") || !mode_variant.operator bool()) { continue; }

            String base_key = key.substr(0, key.length() - 9);
            if (!binding_allowed(base_key)) { continue; }
            bool is_component_binding =
                    base_key.ends_with("_x") || base_key.ends_with("_y") || base_key.ends_with("_z");
            if (is_component_binding != p_component_pass) { continue; }

            GDLinkBindingPlan::Entry e;
            e.var_name =
                    sanitize_variable_reference_name(props.get(base_key + "_var_name", String()).operator String());
            e.is_global = props.get(base_key + "_var_scope", false).operator bool();
            e.debug = props.get(base_key + "_var_debug", false).operator bool();
            e.scope_label = e.is_global ? String("Global") : String("Local");
            if (e.var_name.is_empty()) { continue; }
            e.base_key = base_key;
            e.component = is_component_binding;
            e.has_index = props.has(base_key + "_var_index");
            if (e.has_index) {
                e.index = props.get(base_key + "_var_index", 0).operator int64_t();
                e.index_bound = props.get(base_key + "_var_index_var_mode", false).operator bool();
                if (e.index_bound) {
                    e.index_var_name = sanitize_variable_reference_name(
                            props.get(base_key + "_var_index_var_name", String()).operator String());
                    e.index_is_global = props.get(base_key + "_var_index_var_scope", false).operator bool();
                }
            }
            plan.entries.push_back(e);
        }
    }
    return plan;
}

const GDLinkBindingPlan &LogicBrick::binding_plan_for(const Dictionary &props) {
    if (binding_plan_base_revision != base_revision || binding_plan_size != props.size() ||
            !UtilityFunctions::is_same(binding_plan_source, props)) {
        binding_plan = build_binding_plan(props, this);
        binding_plan_source = props;
        binding_plan_size = props.size();
        binding_plan_base_revision = base_revision;
    }
    return binding_plan;
}

Dictionary LogicBrick::resolve_variable_bindings(Node *runtime_node, const Dictionary &props, Node *brick_node) {
    LogicBrick *brick = Object::cast_to<LogicBrick>(brick_node);
    // This tick's properties of a brick, already resolved by push_execution_properties (an executor resolving again
    // inside its run): resolving them again gives the same values.
    if (brick && brick->properties_overridden && UtilityFunctions::is_same(props, brick->properties)) {
        return props.duplicate();
    }

    Dictionary resolved = props.duplicate();
    if (!runtime_node) { return resolved; }

    // A brick's own saved properties use the plan it keeps until they change; any other Dictionary is planned now.
    GDLinkBindingPlan local_plan;
    const GDLinkBindingPlan *plan = nullptr;
    if (brick &&
            UtilityFunctions::is_same(
                    props, brick->properties_overridden ? brick->properties_backup : brick->properties)) {
        plan = &brick->binding_plan_for(props);
    } else {
        local_plan = build_binding_plan(props, brick_node);
        plan = &local_plan;
    }
    if (plan->entries.empty()) { return resolved; }

    Node *parent = runtime_node->get_parent();
    const GDLinkTickKeys &k = GDLinkRuntimeTick::keys();
    Node *globals = runtime_node->get_node_or_null(k.globals_path);

    auto resolve_named_variable = [&](const String &p_var_name, bool p_is_global, Variant &r_value) -> bool {
        if (p_var_name.is_empty()) { return false; }
        if (p_is_global && globals && globals->has_method(k.has_variable)) {
            Variant has = globals->call(k.has_variable, p_var_name);
            if (has.operator bool() && globals->has_method(k.get_variable)) {
                r_value = globals->call(k.get_variable, p_var_name);
                return r_value.get_type() != Variant::NIL;
            }
        } else if (!p_is_global && parent && parent->has_meta(k.local_variables)) {
            Dictionary locals = parent->get_meta(k.local_variables, Dictionary()).operator Dictionary();
            if (locals.has(p_var_name)) {
                r_value = locals[p_var_name];
                return r_value.get_type() != Variant::NIL;
            }
        }
        return false;
    };

    for (const GDLinkBindingPlan::Entry &e : plan->entries) {
        const String &base_key = e.base_key;
        const String &var_name = e.var_name;
        const String &scope_label = e.scope_label;

        Variant value;
        bool found = resolve_named_variable(var_name, e.is_global, value);

        if (!found) {
            if (e.debug) {
                log_binding_debug(runtime_node, brick_node, base_key, scope_label, var_name, Variant(), true);
            }
            continue;
        }

        if (value.get_type() == Variant::ARRAY && e.has_index) {
            Array array_value = value;
            int64_t index = e.index;
            if (e.index_bound) {
                Variant index_value;
                if (resolve_named_variable(e.index_var_name, e.index_is_global, index_value)) {
                    index = index_value.operator int64_t();
                }
            }
            if (index < 0 || index >= array_value.size()) {
                UtilityFunctions::push_warning(
                        vformat("[GDLink] Variable binding '%s' requested %s:%s[%d], but the array has %d elements.",
                                base_key, scope_label, var_name, index, array_value.size()));
                continue;
            }
            value = array_value[index];
        }

        if (e.component && apply_vector_component(resolved, base_key, value)) { continue; }

        Variant base_value = resolved.get(base_key, Variant());
        if (!is_binding_compatible(base_value, value)) {
            warn_incompatible_binding(
                    parent ? parent : runtime_node, base_key, var_name, base_value.get_type(), value.get_type());
            continue;
        }

        Variant coerced = value;
        Variant::Type expected_type = base_value.get_type();
        // Array literals in the Variable executor are stored as editable text. A bound
        // Array already has the correct runtime type and must bypass that text format.
        const bool bound_array_literal = base_key == "array_value" && value.get_type() == Variant::ARRAY;
        if (!bound_array_literal && expected_type != Variant::NIL) {
            coerced = coerce_binding_value(value, expected_type);
        }
        resolved[base_key] = coerced;
        if (e.debug) { log_binding_debug(runtime_node, brick_node, base_key, scope_label, var_name, coerced, false); }
    }

    return resolved;
}

Variant LogicBrick::clamp_local_value(Node *host, const String &var_name, const Variant &value) {
    if (!host || (value.get_type() != Variant::INT && value.get_type() != Variant::FLOAT)) { return value; }
    Variant meta = host->get_meta("local_var_constraints", Dictionary());
    if (meta.get_type() != Variant::DICTIONARY) { return value; }
    Dictionary constraints = meta.operator Dictionary();
    if (!constraints.has(var_name) || constraints[var_name].get_type() != Variant::DICTIONARY) { return value; }
    Dictionary c = constraints[var_name].operator Dictionary();
    double result = value.operator double();
    if (c.has("min") && (c["min"].get_type() == Variant::INT || c["min"].get_type() == Variant::FLOAT)) {
        result = std::max(result, c["min"].operator double());
    }
    if (c.has("max") && (c["max"].get_type() == Variant::INT || c["max"].get_type() == Variant::FLOAT)) {
        result = std::min(result, c["max"].operator double());
    }
    if (value.get_type() == Variant::INT) { return (int64_t)result; }
    return result;
}

void LogicBrick::log_variable_debug(Node *runtime_node, Node *brick_node, const String &property_name,
        const String &scope_label, const String &var_name, const Variant &value, bool missing, const String &mode) {
    if (!runtime_node || var_name.is_empty()) { return; }

    String brick_label = brick_node ? String(brick_node->get_name()) : String("Variable");
    String message = missing
            ? vformat("[VarUse] %s | %s %s <= %s:%s (missing)", brick_label, mode, property_name, scope_label, var_name)
            : vformat("[VarUse] %s | %s %s <= %s:%s = %s", brick_label, mode, property_name, scope_label, var_name,
                      UtilityFunctions::str(value));

    log_unless_repeated(runtime_node,
            "_gdlink_varuse_debug_" + brick_label + "_" + mode + "_" + property_name + "_" + scope_label + "_" +
                    var_name,
            brick_label, message);
}

double LogicBrick::logic_tick_delta(Node *runtime_node) {
    if (runtime_node) {
        const Variant tick = runtime_node->get("_tick_delta");
        if (tick.get_type() == Variant::FLOAT && (double)tick > 0.0) return (double)tick;
    }
    // No runtime (a direct call outside a tick): one tick at the default logic rate.
    return 1.0 / 60.0;
}

double LogicBrick::logic_tick_delta_from_parent() const {
    Node *manager = get_parent();
    return logic_tick_delta(manager ? manager->get_parent() : nullptr);
}

void LogicBrick::verbose_log(Node *runtime_node, const String &label, const String &message) {
    UtilityFunctions::print(message);
    if (runtime_node && runtime_node->has_method("_visual_debug_log")) {
        runtime_node->call("_visual_debug_log", label, message);
    }
}

void LogicBrick::warn_once(Node *target, const String &key, const String &message) {
    if (!target || !OS::get_singleton()->is_debug_build()) { return; }
    const String meta_key = String("_gdlink_warned_") + key;
    if (target->has_meta(meta_key)) { return; }
    target->set_meta(meta_key, true);
    UtilityFunctions::push_warning(message);
}

void LogicBrick::set_state_mask(uint32_t p_mask) { state_mask = p_mask; }
uint32_t LogicBrick::get_state_mask() const { return state_mask; }
void LogicBrick::set_visible(bool p_visible) { is_visible = p_visible; }
bool LogicBrick::get_visible() const { return is_visible; }
void LogicBrick::set_initial(bool p_initial) { is_initial = p_initial; }
bool LogicBrick::get_initial() const { return is_initial; }

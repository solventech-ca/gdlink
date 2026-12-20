/**
 * Per-brick schemas.
 *
 * Each brick declares its own schema next to its code, in its .cpp:
 *
 *     GDLINK_BRICK_SCHEMA(DelayListener) {
 *         s.id("delay").name("Delay").category(LogicBrick::TYPE_LISTENER).menu("Triggers").icon("Time");
 *         s.prop_int("delay", 60).label("Delay").tooltip("...").pack_group("del");
 *     }
 *
 * The macro adds the schema to GDLinkBrickRegistry when the library loads. A brick whose .cpp is not compiled (an
 * internal-only brick in the public build) therefore has no schema, and the editor does not offer it.
 */

#ifndef GDLINK_BRICK_SCHEMA_H
#define GDLINK_BRICK_SCHEMA_H

#include "logic_brick.h"

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <initializer_list>
#include <utility>
#include <vector>

namespace godot {

struct GDLinkPropSpec {
    String key;
    String type;  // the editor widget type: int, float, bool, string, option, variable_name, vector3, color, ...
    Variant default_value;
    String label;
    String tooltip;
    Array options;
    Variant min, max, step;  // nil when not set; int or float as declared
    Dictionary visible_if;
    bool hidden = false;  // never shown in the editor (e.g. Verbose, switched by the brick's debug button)
    String pack_group;
    String variable_scope_property;
    Dictionary extras;  // other editor hints (pack_group_max_items, whole_vector_binding, option_aliases, ...)
};

struct GDLinkBrickSchema {
    String id;           // stable snake_case id, stored in graphs
    String name;         // display name, may change
    LogicBrick::BrickType category = LogicBrick::TYPE_EXECUTOR;
    String native_class;
    String menu;
    String icon;
    // Where the brick may sit and how menus show it.
    String dimension = "Universal";  // "2D", "3D", "Shared" (2D and 3D, host-specific) or "Universal"
    Array hosts;                      // allowed host contexts; empty = derived from dimension (see the registry)
    bool hidden_on_node2d = false;    // not offered on 2D hosts at all
    bool host_labelled = false;       // menu label names the host flavour: "Gravity (2D)"
    bool remote_target = false;       // Control-only, but may run elsewhere when target_ui names a Control
    bool unavailable = false;         // stub: hidden from menus, skipped at runtime
    bool experimental = false;        // listed, labelled "(Experimental)"
    Dictionary menu_icons;            // {"2D": icon, "3D": icon} per selected dimension
    String menu_tooltip;
    int menu_slot = 0;                // menu order: group rank * 100 + position in the group (0 = not in a menu)
    bool menu_separator = false;      // a separator line before this entry in its group
    // Key prefixes (e.g. "sim_") under which the brick accepts extra keys as-is: optional data the native code reads
    // only when present (simulation samples). Never default-filled, so "absent" keeps its meaning.
    PackedStringArray open_prefixes;
    std::vector<GDLinkPropSpec> props;

    const GDLinkPropSpec *find_prop(const String &p_key) const {
        for (const GDLinkPropSpec &p : props) {
            if (p.key == p_key) { return &p; }
        }
        return nullptr;
    }
};

// Literal helpers for schema bodies: gdl_array({ "a", "b" }), gdl_dict({ { "k", 1.0 } }).
inline Array gdl_array(std::initializer_list<Variant> p_items) {
    Array a;
    for (const Variant &v : p_items) { a.push_back(v); }
    return a;
}

inline Dictionary gdl_dict(std::initializer_list<std::pair<const char *, Variant>> p_items) {
    Dictionary d;
    for (const auto &kv : p_items) { d[String(kv.first)] = kv.second; }
    return d;
}

// Fluent builder used inside GDLINK_BRICK_SCHEMA bodies. Property setters apply to the most recently added property.
// Text arguments are String so non-ASCII text can be passed as String::utf8("...").
class GDLinkSchemaBuilder {
    GDLinkBrickSchema &s;
    GDLinkPropSpec &last() { return s.props.back(); }

public:
    explicit GDLinkSchemaBuilder(GDLinkBrickSchema &p_schema) : s(p_schema) {}

    GDLinkSchemaBuilder &id(const String &p) {
        s.id = p;
        return *this;
    }
    GDLinkSchemaBuilder &name(const String &p) {
        s.name = p;
        return *this;
    }
    GDLinkSchemaBuilder &category(LogicBrick::BrickType p) {
        s.category = p;
        return *this;
    }
    GDLinkSchemaBuilder &menu(const String &p) {
        s.menu = p;
        return *this;
    }
    GDLinkSchemaBuilder &icon(const String &p) {
        s.icon = p;
        return *this;
    }
    GDLinkSchemaBuilder &dimension(const String &p) {
        s.dimension = p;
        return *this;
    }
    GDLinkSchemaBuilder &hosts(std::initializer_list<Variant> p) {
        s.hosts = gdl_array(p);
        return *this;
    }
    GDLinkSchemaBuilder &hidden_on_node2d() {
        s.hidden_on_node2d = true;
        return *this;
    }
    GDLinkSchemaBuilder &host_labelled() {
        s.host_labelled = true;
        return *this;
    }
    GDLinkSchemaBuilder &remote_target() {
        s.remote_target = true;
        return *this;
    }
    GDLinkSchemaBuilder &unavailable() {
        s.unavailable = true;
        return *this;
    }
    GDLinkSchemaBuilder &experimental() {
        s.experimental = true;
        return *this;
    }
    GDLinkSchemaBuilder &menu_icons(const String &p_2d, const String &p_3d) {
        s.menu_icons["2D"] = p_2d;
        s.menu_icons["3D"] = p_3d;
        return *this;
    }
    GDLinkSchemaBuilder &menu_tooltip(const String &p) {
        s.menu_tooltip = p;
        return *this;
    }
    GDLinkSchemaBuilder &menu_slot(int p) {
        s.menu_slot = p;
        return *this;
    }
    GDLinkSchemaBuilder &menu_separator() {
        s.menu_separator = true;
        return *this;
    }
    GDLinkSchemaBuilder &open_prefix(const String &p) {
        s.open_prefixes.push_back(p);
        return *this;
    }

    GDLinkSchemaBuilder &prop(const String &p_key, const String &p_type, const Variant &p_default) {
        GDLinkPropSpec p;
        p.key = p_key;
        p.type = p_type;
        p.default_value = p_default;
        s.props.push_back(p);
        return *this;
    }
    GDLinkSchemaBuilder &prop_int(const String &k, int64_t d) { return prop(k, "int", d); }
    GDLinkSchemaBuilder &prop_float(const String &k, double d) { return prop(k, "float", d); }
    GDLinkSchemaBuilder &prop_bool(const String &k, bool d) { return prop(k, "bool", d); }
    GDLinkSchemaBuilder &prop_string(const String &k, const String &d) { return prop(k, "string", d); }
    GDLinkSchemaBuilder &prop_variable(const String &k, const String &d) { return prop(k, "variable_name", d); }
    GDLinkSchemaBuilder &prop_option(const String &k, const String &d, std::initializer_list<Variant> p_options) {
        prop(k, "option", d);
        last().options = gdl_array(p_options);
        return *this;
    }

    GDLinkSchemaBuilder &label(const String &p) {
        last().label = p;
        return *this;
    }
    GDLinkSchemaBuilder &tooltip(const String &p) {
        last().tooltip = p;
        return *this;
    }
    GDLinkSchemaBuilder &options(std::initializer_list<Variant> p) {
        last().options = gdl_array(p);
        return *this;
    }
    GDLinkSchemaBuilder &min(const Variant &p) {
        last().min = p;
        return *this;
    }
    GDLinkSchemaBuilder &max(const Variant &p) {
        last().max = p;
        return *this;
    }
    GDLinkSchemaBuilder &step(const Variant &p) {
        last().step = p;
        return *this;
    }
    GDLinkSchemaBuilder &visible_if(const String &p_key, const Variant &p_value) {
        last().visible_if[p_key] = p_value;
        return *this;
    }
    GDLinkSchemaBuilder &hidden() {
        last().hidden = true;
        return *this;
    }
    GDLinkSchemaBuilder &pack_group(const String &p) {
        last().pack_group = p;
        return *this;
    }
    GDLinkSchemaBuilder &variable_scope_property(const String &p) {
        last().variable_scope_property = p;
        return *this;
    }
    GDLinkSchemaBuilder &hint(const String &p_field, const Variant &p_value) {
        last().extras[p_field] = p_value;
        return *this;
    }
};

using GDLinkSchemaFn = void (*)(GDLinkSchemaBuilder &);

struct GDLinkSchemaEntry {
    GDLinkSchemaFn fn;
    const char *native_class;
};

// Function-local static, so registration from any translation unit's static initialiser is order-safe.
inline std::vector<GDLinkSchemaEntry> &gdlink_schema_entries() {
    static std::vector<GDLinkSchemaEntry> entries;
    return entries;
}

struct GDLinkSchemaRegistrar {
    GDLinkSchemaRegistrar(GDLinkSchemaFn p_fn, const char *p_native_class) {
        gdlink_schema_entries().push_back({ p_fn, p_native_class });
    }
};

}  // namespace godot

#define GDLINK_BRICK_SCHEMA(m_class) \
    static void _gdlink_schema_##m_class(::godot::GDLinkSchemaBuilder &s); \
    static ::godot::GDLinkSchemaRegistrar _gdlink_schema_registrar_##m_class(&_gdlink_schema_##m_class, #m_class); \
    static void _gdlink_schema_##m_class(::godot::GDLinkSchemaBuilder &s)

#endif  // GDLINK_BRICK_SCHEMA_H

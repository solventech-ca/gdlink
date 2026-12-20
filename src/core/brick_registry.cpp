#include "brick_registry.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>

#include <algorithm>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>

using namespace godot;

namespace {

constexpr int MAX_ERRORS = 32;

struct RegistryData {
    std::vector<GDLinkBrickSchema> schemas;
    std::map<std::string, size_t> by_id;
    std::map<std::string, size_t> by_native_class;  // SIZE_MAX when two schemas share a class
    PackedStringArray errors;
};

std::string key_of(const String &p) { return std::string(p.utf8().get_data()); }

bool is_snake_case_id(const String &p) {
    if (p.is_empty() || !(p[0] >= 'a' && p[0] <= 'z')) { return false; }
    for (int i = 0; i < p.length(); i++) {
        char32_t c = p[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) { return false; }
    }
    return true;
}

const char *category_name(LogicBrick::BrickType p) {
    switch (p) {
        case LogicBrick::TYPE_LISTENER: return "Listener";
        case LogicBrick::TYPE_GATE: return "Gate";
        default: return "Executor";
    }
}

RegistryData build() {
    RegistryData d;
    // Static-initialiser order depends on link order; sort so ids, errors and menus come out the same every build.
    std::vector<GDLinkBrickSchema> declared;
    for (const GDLinkSchemaEntry &entry : gdlink_schema_entries()) {
        GDLinkBrickSchema schema;
        schema.native_class = entry.native_class;
        GDLinkSchemaBuilder builder(schema);
        entry.fn(builder);
        declared.push_back(schema);
    }
    std::sort(declared.begin(), declared.end(), [](const GDLinkBrickSchema &a, const GDLinkBrickSchema &b) {
        return a.id == b.id ? a.native_class < b.native_class : a.id < b.id;
    });
    for (GDLinkBrickSchema &schema : declared) {
        const String where = schema.id.is_empty() ? schema.native_class : schema.id;
        if (!is_snake_case_id(schema.id)) {
            d.errors.push_back(vformat("%s: id '%s' is not snake_case", where, schema.id));
            continue;
        }
        if (d.by_id.count(key_of(schema.id))) {
            d.errors.push_back(vformat("%s: duplicate id", where));
            continue;
        }
        if (schema.name.is_empty()) { d.errors.push_back(vformat("%s: missing display name", where)); }
        std::map<std::string, bool> seen;
        for (const GDLinkPropSpec &p : schema.props) {
            if (seen.count(key_of(p.key))) { d.errors.push_back(vformat("%s: duplicate property '%s'", where, p.key)); }
            seen[key_of(p.key)] = true;
            if (p.type == "option" && !p.options.is_empty() && !p.options.has(p.default_value)) {
                d.errors.push_back(
                        vformat("%s.%s: default '%s' is not one of the options", where, p.key, p.default_value));
            }
        }
        const size_t index = d.schemas.size();
        d.by_id[key_of(schema.id)] = index;
        const std::string cls = key_of(schema.native_class);
        d.by_native_class[cls] = d.by_native_class.count(cls) ? SIZE_MAX : index;
        d.schemas.push_back(schema);
    }
    // Name-level metadata must not depend on which same-named brick answers.
    for (size_t i = 0; i < d.schemas.size(); i++) {
        for (size_t j = i + 1; j < d.schemas.size(); j++) {
            const GDLinkBrickSchema &a = d.schemas[i];
            const GDLinkBrickSchema &b = d.schemas[j];
            if (a.name != b.name) { continue; }
            if (a.dimension != b.dimension || GDLinkBrickRegistry::hosts_of(a) != GDLinkBrickRegistry::hosts_of(b) ||
                    a.hidden_on_node2d != b.hidden_on_node2d || a.host_labelled != b.host_labelled ||
                    a.remote_target != b.remote_target || a.unavailable != b.unavailable ||
                    a.experimental != b.experimental || a.menu_icons != b.menu_icons || a.icon != b.icon) {
                d.errors.push_back(vformat(
                        "%s and %s share the name '%s' but disagree on host/menu metadata", a.id, b.id, a.name));
            }
        }
    }
    return d;
}

const RegistryData &data() {
    static RegistryData d;
    static std::once_flag once;
    std::call_once(once, []() { d = build(); });
    return d;
}

Dictionary prop_config(const GDLinkPropSpec &p) {
    Dictionary c;
    c["type"] = p.type;
    c["default"] = p.default_value.duplicate(true);
    c["label"] = p.label;
    if (!p.tooltip.is_empty()) c["tooltip"] = p.tooltip;
    if (!p.options.is_empty()) c["options"] = p.options.duplicate(true);
    if (p.min.get_type() != Variant::NIL) c["min"] = p.min;
    if (p.max.get_type() != Variant::NIL) c["max"] = p.max;
    if (p.step.get_type() != Variant::NIL) c["step"] = p.step;
    if (!p.visible_if.is_empty()) c["visible_if"] = p.visible_if.duplicate(true);
    if (p.hidden) c["hidden"] = true;
    if (!p.pack_group.is_empty()) c["pack_group"] = p.pack_group;
    if (!p.variable_scope_property.is_empty()) c["variable_scope_property"] = p.variable_scope_property;
    const Array extra_keys = p.extras.keys();
    for (int i = 0; i < extra_keys.size(); i++) { c[extra_keys[i]] = p.extras[extra_keys[i]].duplicate(true); }
    return c;
}

bool is_string_like(const Variant &v) {
    return v.get_type() == Variant::STRING || v.get_type() == Variant::STRING_NAME;
}

// Coerce a saved value to the property's type. Returns false (and leaves r_value at the default) when it cannot be
// done without losing information.
bool coerce(const GDLinkPropSpec &p, const Variant &v, Variant &r_value) {
    r_value = p.default_value;
    const Variant::Type t = v.get_type();
    if (p.type == "int") {
        if (t == Variant::INT) {
            r_value = v;
            return true;
        }
        if (t == Variant::FLOAT) {
            const double f = v;
            if (f == (double)(int64_t)f) {
                r_value = (int64_t)f;
                return true;
            }
        }
        return false;
    }
    if (p.type == "float") {
        if (t == Variant::FLOAT || t == Variant::INT) {
            r_value = v.operator double();
            return true;
        }
        return false;
    }
    if (p.type == "bool") {
        if (t == Variant::BOOL) {
            r_value = v;
            return true;
        }
        return false;
    }
    if (p.type == "option" && !p.options.is_empty()) {  // options filled at edit time (e.g. state names) have no list
        if (is_string_like(v) && p.options.has(v.operator String())) {
            r_value = v.operator String();
            return true;
        }
        if (p.options.has(v)) {
            r_value = v;
            return true;
        }
        return false;
    }
    if (p.default_value.get_type() == Variant::STRING) {
        if (is_string_like(v)) {
            r_value = v.operator String();
            return true;
        }
        return false;
    }
    if (p.default_value.get_type() != Variant::NIL && t != p.default_value.get_type()) {
        return false;  // e.g. a Vector3 property saved as a String
    }
    r_value = v;
    return true;
}

// "<prop>_var_mode", "<prop>_var_name", "<prop>_x_var_mode", ...: variable bindings of a known property.
bool is_binding_key(const GDLinkBrickSchema &s, const String &p_key) {
    const int at = p_key.find("_var_");
    if (at <= 0) { return false; }
    String base = p_key.substr(0, at);
    if (s.find_prop(base)) { return true; }
    if (base.ends_with("_x") || base.ends_with("_y") || base.ends_with("_z")) {
        return s.find_prop(base.substr(0, base.length() - 2)) != nullptr;
    }
    return false;
}

void add_error(Array &r_errors, const String &p_error) {
    if (r_errors.size() < MAX_ERRORS) {
        r_errors.push_back(p_error);
    } else if (r_errors.size() == MAX_ERRORS) {
        r_errors.push_back("further problems are not listed");
    }
}

}  // namespace

const GDLinkBrickSchema *GDLinkBrickRegistry::find(const String &p_id) {
    const RegistryData &d = data();
    auto it = d.by_id.find(key_of(p_id));
    return it == d.by_id.end() ? nullptr : &d.schemas[it->second];
}

const GDLinkBrickSchema *GDLinkBrickRegistry::find_for_native_class(const String &p_native_class) {
    const RegistryData &d = data();
    auto it = d.by_native_class.find(key_of(p_native_class));
    if (it == d.by_native_class.end() || it->second == SIZE_MAX) { return nullptr; }
    return &d.schemas[it->second];
}

const GDLinkBrickSchema *GDLinkBrickRegistry::find_by_name(const String &p_display_name, const String &p_category) {
    for (const GDLinkBrickSchema &s : data().schemas) {
        if (s.name == p_display_name && (p_category.is_empty() || p_category == category_name(s.category))) {
            return &s;
        }
    }
    return nullptr;
}

bool GDLinkBrickRegistry::is_ambiguous_name(const String &p_display_name) {
    int matches = 0;
    for (const GDLinkBrickSchema &s : data().schemas) {
        if (s.name == p_display_name) { matches++; }
    }
    return matches > 1;
}

Array GDLinkBrickRegistry::hosts_of(const GDLinkBrickSchema &p_schema) {
    if (!p_schema.hosts.is_empty()) { return p_schema.hosts.duplicate(); }
    Array hosts;
    if (p_schema.dimension == "2D") {
        hosts.push_back("Node2D");
    } else if (p_schema.dimension == "3D") {
        hosts.push_back("Node3D");
    } else if (p_schema.dimension == "Shared") {
        hosts.push_back("Node2D");
        hosts.push_back("Node3D");
    } else {
        hosts.push_back("Node2D");
        hosts.push_back("Node3D");
        hosts.push_back("Control");
    }
    return hosts;
}

Dictionary GDLinkBrickRegistry::get_brick_info(const String &p_display_name, const String &p_category) {
    Dictionary out;
    const GDLinkBrickSchema *s = find_by_name(p_display_name, p_category);
    if (!s) { return out; }
    if (!p_category.is_empty() || !is_ambiguous_name(p_display_name)) {
        out["id"] = s->id;
        out["category"] = category_name(s->category);
        out["menu"] = s->menu;
    }
    out["icon"] = s->icon;
    out["dimension"] = s->dimension;
    out["hosts"] = hosts_of(*s);
    out["hidden_on_node2d"] = s->hidden_on_node2d;
    out["host_labelled"] = s->host_labelled;
    out["remote_target"] = s->remote_target;
    out["unavailable"] = s->unavailable;
    out["experimental"] = s->experimental;
    out["menu_icons"] = s->menu_icons.duplicate();
    out["menu_tooltip"] = s->menu_tooltip;
    return out;
}

namespace {
std::vector<const GDLinkBrickSchema *> menu_entries(LogicBrick::BrickType p_category) {
    std::vector<const GDLinkBrickSchema *> out;
    for (const GDLinkBrickSchema &s : data().schemas) {
        if (s.category == p_category && s.menu_slot > 0 && !s.menu.is_empty() && !s.unavailable) { out.push_back(&s); }
    }
    std::sort(out.begin(), out.end(), [](const GDLinkBrickSchema *a, const GDLinkBrickSchema *b) {
        return a->menu_slot == b->menu_slot ? a->id < b->id : a->menu_slot < b->menu_slot;
    });
    return out;
}
}  // namespace

Dictionary GDLinkBrickRegistry::get_menu_layout() {
    Dictionary out;
    const LogicBrick::BrickType categories[] = { LogicBrick::TYPE_LISTENER, LogicBrick::TYPE_GATE,
        LogicBrick::TYPE_EXECUTOR };
    for (LogicBrick::BrickType category : categories) {
        Dictionary groups;
        for (const GDLinkBrickSchema *s : menu_entries(category)) {
            if (!groups.has(s->menu)) { groups[s->menu] = Array(); }
            Array items = groups[s->menu];
            if (s->menu_separator && !items.is_empty()) { items.push_back("---"); }
            items.push_back(s->name);
        }
        out[category_name(category)] = groups;
    }
    return out;
}

Dictionary GDLinkBrickRegistry::get_flat_menu() {
    Dictionary out;
    const Dictionary layout = get_menu_layout();
    const Array categories = layout.keys();
    for (int c = 0; c < categories.size(); c++) {
        Array flat;
        const Dictionary groups = layout[categories[c]];
        const Array names = groups.keys();
        for (int g = 0; g < names.size(); g++) {
            if (!flat.is_empty()) { flat.push_back("---"); }
            flat.append_array(groups[names[g]]);
        }
        out[categories[c]] = flat;
    }
    return out;
}

PackedStringArray GDLinkBrickRegistry::get_brick_ids() {
    PackedStringArray ids;
    for (const GDLinkBrickSchema &s : data().schemas) { ids.push_back(s.id); }
    return ids;
}

bool GDLinkBrickRegistry::has_brick(const String &p_id) { return find(p_id) != nullptr; }

Dictionary GDLinkBrickRegistry::get_schema(const String &p_id) {
    Dictionary out;
    const GDLinkBrickSchema *s = find(p_id);
    if (!s) { return out; }
    out["id"] = s->id;
    out["name"] = s->name;
    out["category"] = category_name(s->category);
    out["native_class"] = s->native_class;
    out["menu"] = s->menu;
    out["icon"] = s->icon;
    out["dimension"] = s->dimension;
    out["hosts"] = hosts_of(*s);
    out["hidden_on_node2d"] = s->hidden_on_node2d;
    out["host_labelled"] = s->host_labelled;
    out["remote_target"] = s->remote_target;
    out["unavailable"] = s->unavailable;
    out["experimental"] = s->experimental;
    out["menu_icons"] = s->menu_icons.duplicate();
    out["menu_tooltip"] = s->menu_tooltip;
    Array props;
    for (const GDLinkPropSpec &p : s->props) {
        Dictionary c = prop_config(p);
        c["key"] = p.key;
        props.push_back(c);
    }
    out["properties"] = props;
    return out;
}

Dictionary GDLinkBrickRegistry::get_property_configs(const String &p_id) {
    Dictionary out;
    if (const GDLinkBrickSchema *s = find(p_id)) {
        for (const GDLinkPropSpec &p : s->props) { out[p.key] = prop_config(p); }
    }
    return out;
}

Dictionary GDLinkBrickRegistry::get_defaults(const String &p_id) {
    Dictionary out;
    if (const GDLinkBrickSchema *s = find(p_id)) {
        for (const GDLinkPropSpec &p : s->props) { out[p.key] = p.default_value.duplicate(true); }
    }
    return out;
}

String GDLinkBrickRegistry::get_native_class(const String &p_id) {
    const GDLinkBrickSchema *s = find(p_id);
    return s ? s->native_class : String();
}

String GDLinkBrickRegistry::find_id_by_name(const String &p_display_name, const String &p_category) {
    String found;
    for (const GDLinkBrickSchema &s : data().schemas) {
        if (s.name != p_display_name || (!p_category.is_empty() && p_category != category_name(s.category))) {
            continue;
        }
        if (!found.is_empty()) {
            return String();  // ambiguous without a category
        }
        found = s.id;
    }
    return found;
}

Dictionary GDLinkBrickRegistry::validate_properties(const String &p_id, const Dictionary &p_properties) {
    Dictionary out;
    Array errors;
    const GDLinkBrickSchema *s = find(p_id);
    if (!s) {
        add_error(errors, vformat("unknown brick '%s'", p_id));
        out["ok"] = false;
        out["properties"] = Dictionary();
        out["errors"] = errors;
        return out;
    }
    Dictionary props = get_defaults(p_id);
    const Array keys = p_properties.keys();
    for (int i = 0; i < keys.size(); i++) {
        const String key = keys[i];
        const Variant &value = p_properties[keys[i]];
        if (key == "state_mask" || is_binding_key(*s, key)) {
            props[key] = value;
            continue;
        }
        const GDLinkPropSpec *p = s->find_prop(key);
        if (!p) {
            add_error(errors, vformat("%s: unknown property '%s' dropped", s->id, key));
            continue;
        }
        Variant coerced;
        if (!coerce(*p, value, coerced)) {
            add_error(errors,
                    vformat("%s.%s: value %s (%s) does not fit type %s; default used", s->id, key, value,
                            Variant::get_type_name(value.get_type()), p->type));
        }
        props[key] = coerced;
    }
    out["ok"] = errors.is_empty();
    out["properties"] = props;
    out["errors"] = errors;
    return out;
}

PackedStringArray GDLinkBrickRegistry::get_registry_errors() { return data().errors; }

void GDLinkBrickRegistry::_bind_methods() {
    const char *cls = "GDLinkBrickRegistry";
    ClassDB::bind_static_method(cls, D_METHOD("get_brick_ids"), &GDLinkBrickRegistry::get_brick_ids);
    ClassDB::bind_static_method(cls, D_METHOD("has_brick", "id"), &GDLinkBrickRegistry::has_brick);
    ClassDB::bind_static_method(cls, D_METHOD("get_schema", "id"), &GDLinkBrickRegistry::get_schema);
    ClassDB::bind_static_method(
            cls, D_METHOD("get_property_configs", "id"), &GDLinkBrickRegistry::get_property_configs);
    ClassDB::bind_static_method(cls, D_METHOD("get_defaults", "id"), &GDLinkBrickRegistry::get_defaults);
    ClassDB::bind_static_method(cls, D_METHOD("get_native_class", "id"), &GDLinkBrickRegistry::get_native_class);
    ClassDB::bind_static_method(cls, D_METHOD("find_id_by_name", "display_name", "category"),
            &GDLinkBrickRegistry::find_id_by_name, DEFVAL(String()));
    ClassDB::bind_static_method(cls, D_METHOD("get_brick_info", "display_name", "category"),
            &GDLinkBrickRegistry::get_brick_info, DEFVAL(String()));
    ClassDB::bind_static_method(cls, D_METHOD("get_menu_layout"), &GDLinkBrickRegistry::get_menu_layout);
    ClassDB::bind_static_method(cls, D_METHOD("export_schema_json"), &GDLinkBrickRegistry::export_schema_json);
    ClassDB::bind_static_method(cls, D_METHOD("get_flat_menu"), &GDLinkBrickRegistry::get_flat_menu);
    ClassDB::bind_static_method(
            cls, D_METHOD("validate_properties", "id", "properties"), &GDLinkBrickRegistry::validate_properties);
    ClassDB::bind_static_method(cls, D_METHOD("get_registry_errors"), &GDLinkBrickRegistry::get_registry_errors);
}

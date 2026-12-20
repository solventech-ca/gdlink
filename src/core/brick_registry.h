/**
 * GDLinkBrickRegistry: the one place that knows which bricks exist and what properties they
 * take. Built from the GDLINK_BRICK_SCHEMA declarations in each brick's .cpp. Static methods, callable from GDScript as
 * GDLinkBrickRegistry.get_schema("delay") and so on.
 */

#ifndef GDLINK_BRICK_REGISTRY_H
#define GDLINK_BRICK_REGISTRY_H

#include "brick_schema.h"

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

namespace godot {

class GDLinkBrickRegistry : public Object {
    GDCLASS(GDLinkBrickRegistry, Object)

protected:
    static void _bind_methods();

public:
    // Native lookups (no Dictionary copies).
    static const GDLinkBrickSchema *find(const String &p_id);
    static const GDLinkBrickSchema *find_for_native_class(const String &p_native_class);  // null if none or ambiguous
    // By display name, optionally limited to a category. Same-named bricks in different categories (Mouse listener and
    // executor) must agree on the name-level host/menu fields (dimension, hosts, flags, icon, menu icons; a
    // registry error otherwise), so for those fields any match answers. Identity fields (id, category, menu group) are
    // only meaningful with a category when the name is ambiguous.
    static const GDLinkBrickSchema *find_by_name(const String &p_display_name, const String &p_category = String());
    static bool is_ambiguous_name(const String &p_display_name);
    static Array hosts_of(const GDLinkBrickSchema &p_schema);  // explicit hosts, or derived from the dimension

    // Bound API.
    static PackedStringArray get_brick_ids();
    static bool has_brick(const String &p_id);
    static Dictionary get_schema(const String &p_id);
    static Dictionary get_property_configs(
            const String &p_id);  // same shape as BrickFactory.get_brick_property_configs
    static Dictionary get_defaults(const String &p_id);
    static String get_native_class(const String &p_id);
    // Display names repeat across categories (Mouse listener and Mouse executor); pass the category to disambiguate.
    // Without it, a name that exists in more than one category returns "".
    static String find_id_by_name(const String &p_display_name, const String &p_category = String());
    // Host and menu metadata for a display name: {icon, dimension, hosts, hidden_on_node2d, host_labelled,
    // remote_target, unavailable, experimental, menu_icons, menu_tooltip}, plus {id, category, menu} when the name is
    // unambiguous or a category is given. {} if unknown.
    static Dictionary get_brick_info(const String &p_display_name, const String &p_category = String());
    // Menus, built from each schema's menu group, slot and separator (bricks with no menu, and unavailable ones, are
    // left out). get_menu_layout(): {category: {group: [names and "---"]}} in menu order; get_flat_menu(): {category:
    // [names, "---" between groups and at separators]}.
    static Dictionary get_menu_layout();
    static Dictionary get_flat_menu();
    // brick_schema.json for builders: {ok, json, schema_sha256, errors}. See brick_schema_dump.cpp.
    static Dictionary export_schema_json();
    static Dictionary validate_properties(const String &p_id, const Dictionary &p_properties);
    static PackedStringArray get_registry_errors();
};

}  // namespace godot

#endif  // GDLINK_BRICK_REGISTRY_H

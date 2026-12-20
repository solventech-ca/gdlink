#ifndef EDITOR_METADATA_H
#define EDITOR_METADATA_H

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace godot {

class GDLinkEditorMetadata : public RefCounted {
    GDCLASS(GDLinkEditorMetadata, RefCounted)

protected:
    static void _bind_methods();

public:
    static constexpr const char *HOST_NODE2D = "Node2D";
    static constexpr const char *HOST_NODE3D = "Node3D";
    static constexpr const char *HOST_CONTROL = "Control";
    static constexpr const char *HOST_CAMERA2D = "Camera2D";
    static constexpr const char *HOST_CAMERA3D = "Camera3D";
    static constexpr const char *HOST_UNKNOWN = "Unknown";

    String get_dimension_classification(const String &p_brick_type) const;
    Array get_allowed_host_contexts(const String &p_brick_type) const;
    bool is_compatible_with_host_context(const String &p_brick_type, const String &p_host_context) const;
    bool is_visible_for_dimension(
            const String &p_brick_type, const String &p_selected_dimension, const String &p_host_context = "") const;
    bool evaluate_visible_if(const Dictionary &p_conditions, const Dictionary &p_current_props) const;
    Array get_supported_host_contexts() const;
    Array filter_menu_item_names(
            const Array &p_items, const String &p_selected_dimension, const String &p_host_context = "") const;
    Array get_allowed_connection_targets(const String &p_from_category) const;
    bool is_category_edge_allowed(const String &p_from_category, const String &p_to_category) const;
    Array validate_property_schema(const Dictionary &p_property_schema) const;
    Dictionary audit_saved_property_keys(
            const Dictionary &p_saved_properties, const Dictionary &p_property_schema) const;
    Dictionary get_runtime_state_contract() const;
    Dictionary plan_graph_load(const Array &p_bricks, const Array &p_connections) const;
    bool states_equal(const Dictionary &p_a, const Dictionary &p_b) const;
    Dictionary diff_graph_state(const Dictionary &p_a, const Dictionary &p_b) const;

private:
    bool _has(const char *const *p_values, int p_count, const String &p_value) const;
    String _host_context_for_dimension(const String &p_selected_dimension) const;
    bool _is_valid_property_type(const String &p_type) const;
    bool _is_allowed_saved_property_key(const String &p_key, const Dictionary &p_property_schema) const;
    String _normalize_graph_node_name(const Variant &p_value) const;
    bool _variants_equal(const Variant &p_a, const Variant &p_b) const;
    bool _arrays_equal(const Array &p_a, const Array &p_b) const;
};

} // namespace godot

#endif // EDITOR_METADATA_H

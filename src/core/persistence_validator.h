#ifndef PERSISTENCE_VALIDATOR_H
#define PERSISTENCE_VALIDATOR_H

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace godot {

class GDLinkPersistenceValidator : public RefCounted {
    GDCLASS(GDLinkPersistenceValidator, RefCounted)

protected:
    static void _bind_methods();

public:
    int64_t compute_state_hash(const Array &p_bricks, const Array &p_connections) const;
    Dictionary sanitize_connections(const Array &p_bricks, const Array &p_connections) const;

private:
    bool _is_category_edge_allowed(const String &p_from_category, const String &p_to_category) const;
    String _variant_to_string(const Variant &p_value) const;
};

} // namespace godot

#endif // PERSISTENCE_VALIDATOR_H

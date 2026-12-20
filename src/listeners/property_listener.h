/**
 * PropertyListener
 *
 * Variable/Property listeners check node properties, metadata,
 * local/global variables and compare against a test value.
 */

#ifndef PROPERTY_LISTENER_H
#define PROPERTY_LISTENER_H

#include "../core/logic_brick.h"
#include "../core/brick_config.h"

namespace godot {

// The Variable listener's properties parsed once (core/brick_config.h); same defaults as the per-tick reads before.
struct VariableListenerConfig {
    enum Comparison {
        EQUAL,
        NOT_EQUAL,
        GREATER,
        LESS,
        GREATER_OR_EQUAL,
        LESS_OR_EQUAL,
        IN_RANGE,
        IS_EMPTY,
        IS_NOT_EMPTY,
        OTHER
    };
    String scope;
    bool global = false;          // scope == "Global"
    String property_name;
    StringName property_meta;     // property_name as a metadata name
    bool nested = false;          // property_name contains "."
    NodePath property_path;       // property_name as a property path, when nested
    Variant test_value;
    Comparison comparison = EQUAL;
    bool invert = false;
    bool variable_debug = false;
    String timer_field;
    double range_min = 0.0;
    double range_max = 0.0;
    bool consume = false;
    // test_value converted to the type of the value last compared (convert_value is a pure function of both).
    Variant::Type typed_for = Variant::VARIANT_MAX;
    Variant typed_test;

    void parse(const Dictionary &p_props);
};

class PropertyListener : public LogicBrick {
    GDCLASS(PropertyListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    Node *_cached_runtime_node;
    Node *_cached_game_object;
    // Consume: the listener fired last tick and the variable is to be cleared before this
    // tick's evaluation, so one write is matched exactly once and executors in the firing
    // tick still saw the value.
    bool _consume_pending = false;
    gdlink::BrickConfigCache<VariableListenerConfig> _config;
    void _clear_variable(const String &scope, const String &property_name);

    static Variant convert_value(const Variant &value_input, Variant::Type target_type);

public:
    PropertyListener();
    ~PropertyListener() override;

    bool evaluate();
    void _on_tick() override;
};

} // namespace godot

#endif // PROPERTY_LISTENER_H

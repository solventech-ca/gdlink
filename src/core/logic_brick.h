#ifndef LOGIC_BRICK_H
#define LOGIC_BRICK_H

#include <vector>

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector3.hpp>

namespace godot {

// The variable bindings of a properties Dictionary, in the order they are applied (see resolve_variable_bindings).
struct GDLinkBindingPlan {
    struct Entry {
        String base_key;
        String var_name;
        String scope_label;  // "Global" / "Local", for warnings and debug lines
        bool is_global = false;
        bool debug = false;
        bool component = false;  // base_key ends in _x / _y / _z
        bool has_index = false;  // "<base>_var_index" is set: an Array variable gives its element
        int64_t index = 0;
        bool index_bound = false;
        String index_var_name;
        bool index_is_global = false;
    };
    std::vector<Entry> entries;
};

class LogicBrick : public Node {
    GDCLASS(LogicBrick, Node)

public:
    enum BrickType { TYPE_LISTENER, TYPE_GATE, TYPE_EXECUTOR };

    enum BrickState { STATE_INACTIVE, STATE_ACTIVE, STATE_PULSE_POSITIVE, STATE_PULSE_NEGATIVE };

protected:
    static void _bind_methods();

private:
    BrickType brick_type;
    BrickState current_state;
    BrickState previous_state;
    bool is_positive_pulse;
    bool is_negative_pulse;

    // Connection system
    Array input_connections;
    Array output_connections;

    // Properties
    Dictionary properties;
    Dictionary properties_backup;
    bool properties_overridden;
    // Whether any "<prop>_var_mode" binding is on (-1 = not scanned yet). Most bricks have none, and copying and
    // scanning every brick's properties every tick was a large share of a busy scene's frame.
    int8_t has_bindings_cache = -1;
    int64_t has_bindings_size = -1;
    // Bumped whenever `properties` changes: set_property, schema defaults, variable bindings pushed or popped.
    uint64_t properties_revision = 0;
    // Bumped only when the saved properties change (set_property, schema defaults), not by bindings pushed or popped.
    uint64_t base_revision = 0;
    // The binding plan of the saved properties (resolve_variable_bindings), kept until they change.
    GDLinkBindingPlan binding_plan;
    Dictionary binding_plan_source;
    int64_t binding_plan_size = -1;
    uint64_t binding_plan_base_revision = UINT64_MAX;
    const GDLinkBindingPlan &binding_plan_for(const Dictionary &props);
    // Whether this brick's class has an _on_tick of its own (-1 = not looked up yet). Without one the tick hook does
    // nothing, so process_tick does not resolve variable bindings for it.
    int8_t tick_work = -1;
    static GDLinkBindingPlan build_binding_plan(const Dictionary &props, Node *brick_node);

    // State management
    uint32_t state_mask;
    bool is_visible;
    bool is_initial;

public:
    LogicBrick();

    // Core functionality
    void _physics_process(double delta) override;
    virtual void _notification(int p_what);
    virtual void process_tick();
    virtual void update_state();

    // State management
    void set_state(BrickState p_state);
    BrickState get_state() const;
    BrickState get_previous_state() const;

    // Pulse detection
    bool has_positive_pulse() const;
    bool has_negative_pulse() const;
    void clear_pulses();

    // Type management
    void set_brick_type(BrickType p_type);
    BrickType get_brick_type() const;

    // Connection system
    void add_input_connection(LogicBrick *p_brick, int p_output_index = 0);
    void add_output_connection(LogicBrick *p_brick, int p_input_index = 0);
    void remove_input_connection(LogicBrick *p_brick, int p_output_index = 0);
    void remove_output_connection(LogicBrick *p_brick, int p_input_index = 0);
    Array get_input_connections() const;
    Array get_output_connections() const;

    // Properties
    void set_property(const String &p_name, const Variant &p_value);
    Variant get_property(const String &p_name) const;
    Dictionary get_properties() const;
    // Changes whenever the properties change (see gdlink::BrickConfigCache, which re-parses a typed config only then).
    uint64_t get_properties_revision() const { return properties_revision; }
    // Whether any "<prop>_var_mode" binding is on.
    bool has_variable_bindings();
    // Fill every property this brick's registry schema declares and that is not set yet with its default; returns how
    // many were added. Not automatic: several bricks still give a missing key a meaning of its own (legacy layout
    // inference, "no index means the whole array"), so only the graph 2.0 loader calls this, after converting those
    // cases to explicit values.
    int apply_schema_defaults();
    void push_execution_properties(Node *runtime_node);
    void pop_execution_properties();
    static Dictionary resolve_variable_bindings(
            Node *runtime_node, const Dictionary &props, Node *brick_node = nullptr);
    // Registration (register_types.cpp): whether a brick class overrides _on_tick, found at compile time.
    static void record_tick_work(const char *p_class_name, bool p_overrides_on_tick);
    bool has_tick_work();
    // Apply a local variable's Min/Max (node meta "local_var_constraints") to a numeric
    // write, matching LocalVariablesManager.set_variable and GDLinkGlobals for globals.
    static Variant clamp_local_value(Node *host, const String &var_name, const Variant &value);
    static void log_variable_debug(Node *runtime_node, Node *brick_node, const String &property_name,
            const String &scope_label, const String &var_name, const Variant &value, bool missing,
            const String &mode = "read");
    // A brick's Verbose output: printed, and shown in the in-game Visual Debug console under `label`.
    // Callers decide when to log (Verbose on, throttling); this only delivers the line.
    static void verbose_log(Node *runtime_node, const String &label, const String &message);
    // Length of the current GDLink logic tick in seconds (1 / gdlink/runtime/logic_tick_rate). Bricks run once per
    // logic tick, so rates, smoothing and speeds measured from movement use this, not Godot's physics step: the two
    // differ whenever the logic rate differs from the physics rate (e.g. 60 Hz logic with 120 Hz physics).
    static double logic_tick_delta(Node *runtime_node);
    // The same, for a brick that finds its runtime through its parent (listeners: brick -> manager -> runtime).
    double logic_tick_delta_from_parent() const;
    // A setup problem the user should fix (wrong node type, unsupported material, ...): reported once per node and
    // `key`, as a warning, in the editor and debug exports only. Release exports stay silent.
    static void warn_once(Node *target, const String &key, const String &message);

    // State mask (30-slot bitset)
    void set_state_mask(uint32_t p_mask);
    uint32_t get_state_mask() const;
    void set_visible(bool p_visible);
    bool get_visible() const;
    void set_initial(bool p_initial);
    bool get_initial() const;

    // Virtual methods for subclasses
    virtual void _on_tick() {}
    virtual void _on_state_changed(BrickState p_old_state, BrickState p_new_state) {}
    virtual void _on_property_changed(const String &p_name, const Variant &p_old_value, const Variant &p_new_value) {}

    // Native execution dispatch (overridden by executor subclasses)
    virtual void execute_action(Node *context) { (void)context; }
    // Gates: whether the gate passes for the states of its active inputs (true = active).
    virtual bool evaluate(const Array &p_input_states) {
        (void)p_input_states;
        return false;
    }
};

}  // namespace godot

VARIANT_ENUM_CAST(LogicBrick::BrickType);
VARIANT_ENUM_CAST(LogicBrick::BrickState);

#endif  // LOGIC_BRICK_H

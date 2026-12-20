/**
 * PropertyExecutor (Variable Executor)
 *
 * Operations: Assign, Add, Subtract, Multiply, Divide, Toggle, Copy
 * Scopes: Local (node metadata) or Global (/root/GDLinkGlobals)
 */

#ifndef PROPERTY_EXECUTOR_H
#define PROPERTY_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class PropertyExecutor : public LogicBrick {
    GDCLASS(PropertyExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    static Variant convert_smart_value(const String &val_str);
    static Variant safe_add(const Variant &a, const Variant &b);
    static Variant safe_arithmetic(const Variant &a, const Variant &b, Variant::Operator op);
    static bool is_truthy(const Variant &value);
    static String apply_text_mask(const String &raw_value, const String &mask);
    static int count_text_mask_slots(const String &mask);

public:
    PropertyExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // PROPERTY_EXECUTOR_H

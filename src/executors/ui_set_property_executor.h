#ifndef UI_SET_PROPERTY_EXECUTOR_H
#define UI_SET_PROPERTY_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class Control;

/**
 * UISetPropertyExecutor — "UI Parameters" brick
 *
 * Get mode: reads a value from a UI Control and writes it to a variable.
 * Set mode: writes a value (literal or variable-bound) to a UI Control.
 *
 * Supports typed control access:
 *   Slider (get-only), ProgressBar, Label (set-only), LineEdit,
 *   Button (get-only), CheckBox, CheckButton, SpinBox,
 *   OptionButton (get-only), ColorPickerButton, TextureRect (set-only), Theme (set-only)
 *
 * Percentage mode: scales raw values using max_value and the target Range.
 * ProgressBar/Slider can also read raw value, ratio (0..1), or percent (0..100).
 */
class UISetPropertyExecutor : public LogicBrick {
    GDCLASS(UISetPropertyExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    UISetPropertyExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }

private:
    void execute_get(Control *ctrl, Node *context, Node *runtime_node, const Dictionary &props, bool verbose);
    void execute_set(Control *ctrl, const Dictionary &props, bool verbose, Node *runtime_node);
    Variant read_control_value(Control *ctrl, const String &control_type, const String &sub_property);
    void write_control_value(Control *ctrl, const String &control_type, const Variant &value);
    void store_variable(
            Node *context, Node *runtime_node, const String &var_name, const String &scope, const Variant &value);
};

} // namespace godot

#endif // UI_SET_PROPERTY_EXECUTOR_H

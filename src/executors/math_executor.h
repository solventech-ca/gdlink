/**
 * MathExecutor
 *
 * Performs math operations on Global/Local variables:
 *   Add, Subtract, Multiply, Divide, Modulo, Set,
 *   Clamp, Sin, Cos, Tan, Sqrt, Abs, Floor, Ceil, Round
 *
 * Supports scalar (int/float) and Vector2/3/4 operations.
 */

#ifndef MATH_EXECUTOR_H
#define MATH_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class MathExecutor : public LogicBrick {
    GDCLASS(MathExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    static Variant coerce_value(const Variant &raw);

public:
    MathExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // MATH_EXECUTOR_H

/**
 * PrintExecutor
 *
 * Writes a message, and optionally a variable's value, to the console.
 */

#ifndef PRINT_EXECUTOR_H
#define PRINT_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class PrintExecutor : public LogicBrick {
    GDCLASS(PrintExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    PrintExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // PRINT_EXECUTOR_H

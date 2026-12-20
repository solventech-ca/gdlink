#ifndef INVENTORY_EXECUTOR_H
#define INVENTORY_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class InventoryExecutor : public LogicBrick {
    GDCLASS(InventoryExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    InventoryExecutor();

    void execute(Node *runtime_node);
    void _on_tick() override;
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // INVENTORY_EXECUTOR_H

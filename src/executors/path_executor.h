#ifndef PATH_EXECUTOR_H
#define PATH_EXECUTOR_H

#include "../core/brick_config.h"
#include "../core/logic_brick.h"
#include "path_config.h"

namespace godot {

class PathExecutor : public LogicBrick {
    GDCLASS(PathExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    gdlink::BrickConfigCache<gdlink::PathConfig> config_cache;

public:
    PathExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // PATH_EXECUTOR_H

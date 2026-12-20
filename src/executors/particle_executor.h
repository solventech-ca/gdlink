#ifndef PARTICLE_EXECUTOR_H
#define PARTICLE_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class ParticleExecutor : public LogicBrick {
    GDCLASS(ParticleExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    Array burst_instances; // ObjectIDs of live Burst instances (oldest first), capped by max_alive
    void burst(Node *runtime_node, Node *context, Node *emitter, const Dictionary &props, bool verbose);

public:
    ParticleExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // PARTICLE_EXECUTOR_H

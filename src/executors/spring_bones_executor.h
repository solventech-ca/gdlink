#ifndef SPRING_BONES_EXECUTOR_H
#define SPRING_BONES_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

// Spring Bones executor: runtime controls for Godot's SpringBoneSimulator3D (antennae, eyes on stalks, tails, hair,
// ropes). Lives on the creature's controller and reaches the simulator under its Skeleton3D; the chains themselves
// are authored in Godot's inspector.
class SpringBonesExecutor : public LogicBrick {
    GDCLASS(SpringBonesExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    String warned;
    bool has_last_pos = false;
    Vector3 last_pos;

public:
    SpringBonesExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // SPRING_BONES_EXECUTOR_H

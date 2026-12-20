#ifndef SPRING_PIVOT_EXECUTOR_H
#define SPRING_PIVOT_EXECUTOR_H

#include "../core/logic_brick.h"

#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/transform3d.hpp>

namespace godot {

// Spring Pivot executor: a leaf, petal or twig hinged at its stem that bends under what
// stands on it, dips and wobbles when something lands on it, and lifts out of the way of something crawling
// underneath - no rig: the whole body (mesh and collision) turns about its pivot, so what stands on it rides along.
// Lives on the bending body (ideally an AnimatableBody3D); its origin is the pivot.
class SpringPivotExecutor : public LogicBrick {
    GDCLASS(SpringPivotExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    SpringPivotExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // SPRING_PIVOT_EXECUTOR_H

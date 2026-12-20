/**
 * LightExecutor
 *
 * Convenience runtime controls for Light2D and Light3D nodes:
 *   - State (visible + shadows)
 *   - Intensity (energy)
 *   - Color / Temperature
 *   - Reach (range, attenuation, cone)
 *   - Atmosphere (indirect + volumetric fog energy)
 */

#ifndef LIGHT_EXECUTOR_H
#define LIGHT_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class LightExecutor : public LogicBrick {
    GDCLASS(LightExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    static Node *resolve_target_light(const String &identifier, Node *context);

public:
    LightExecutor();

    void execute(Node *runtime_node);
    void _on_tick() override;
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // LIGHT_EXECUTOR_H

/**
 * ShaderExecutor
 *
 * Generic runtime interface to ShaderMaterial uniforms:
 *   - Set Parameter: set any uniform by name (scalar, vector, color)
 *   - Tween Parameter: animate uniform over duration
 *   - Set Texture: assign Texture2D to sampler uniform
 *   - Set Instance: per-instance shader parameter (no material duplication)
 *   - Set Global: project-wide global shader parameter
 */

#ifndef SHADER_EXECUTOR_H
#define SHADER_EXECUTOR_H

#include "../core/logic_brick.h"
#include <cstdint>

namespace godot {

class ShaderMaterial;
class GeometryInstance3D;

class ShaderExecutor : public LogicBrick {
    GDCLASS(ShaderExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    uint64_t last_verbose_ticks = 0;
    String last_verbose_signature;

public:
    ShaderExecutor();

    void execute(Node *runtime_node);
    void _shader_param_setter(const Variant &interpolated_value, Object *material_obj, const String &param_name);
    void _on_tick() override;
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // SHADER_EXECUTOR_H

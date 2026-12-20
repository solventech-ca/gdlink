/**
 * MaterialExecutor
 *
 * Material/shader property manipulation executor. Handles:
 *   - 2D/UI: CanvasItem modulate/self_modulate with optional tween
 *   - 3D: MeshInstance3D / CSGShape3D material property manipulation
 *   - Property types: Albedo Color, Metallic, Roughness, Emission, Emission Energy
 *   - Animation: Tween-based transitions with debounce (prevents restart on continuous signals)
 *   - Material preservation: Duplicates existing materials to preserve textures
 *   - Type safety: Handles color_value serialization edge cases (Dict, bool, null)
 */

#ifndef MATERIAL_EXECUTOR_H
#define MATERIAL_EXECUTOR_H

#include "../core/logic_brick.h"
#include <cstdint>

namespace godot {

class CanvasItem;
class MeshInstance3D;
class GeometryInstance3D;
class StandardMaterial3D;

class MaterialExecutor : public LogicBrick {
    GDCLASS(MaterialExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    static bool resolve_color_variant(
            const Variant &value, Color &out_color, Node *warn_target, const String &property_name);
    static void warn_invalid_color(Node *warn_target, const Variant &value, const String &property_name);
    uint64_t last_verbose_ticks = 0;
    String last_verbose_signature;

public:
    MaterialExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // MATERIAL_EXECUTOR_H

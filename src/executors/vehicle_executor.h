/**
 * Vehicle3DExecutor
 *
 * Arcade-style vehicle physics for land, air, and water locomotion.
 * Land mode uses Godot's built-in VehicleBody3D/VehicleWheel3D stack.
 * Air and Water remain custom RigidBody3D modes.
 *
 * Modes:
 *   Land  - VehicleBody3D drive/brake/steer over VehicleWheel3D children.
 *   Air   - Forward thrust + lift proportional to v^2 + yaw/roll torque.
 *   Water - Buoyancy + heavy drag + forward thrust + yaw torque.
 *
 * Required parent node:
 *   Land      - VehicleBody3D
 *   Air/Water - RigidBody3D
 */

#ifndef VEHICLE_EXECUTOR_H
#define VEHICLE_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class RigidBody3D;
class VehicleBody3D;

class Vehicle3DExecutor : public LogicBrick {
    GDCLASS(Vehicle3DExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    enum VehicleMode { LAND = 0, AIR = 1, WATER = 2 };

    static void execute_land(VehicleBody3D *body, const Dictionary &props, double delta, bool verbose,
            const String &brick_label, Node *runtime_node);

    static void execute_air(RigidBody3D *body, const Dictionary &props, double delta, bool verbose,
            const String &brick_label, Node *runtime_node);

    static void execute_water(RigidBody3D *body, const Dictionary &props, double delta, bool verbose,
            const String &brick_label, Node *runtime_node);

public:
    Vehicle3DExecutor();

    void execute(Node *runtime_node);
    void _on_tick() override;
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // VEHICLE_EXECUTOR_H

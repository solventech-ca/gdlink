/**
 * Vehicle3DExecutor
 *
 * Land mode drives Godot's VehicleBody3D / VehicleWheel3D stack.
 * Air and Water use GDLink's own RigidBody3D models.
 */

#include "vehicle_executor.h"
#include "../core/brick_schema.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/classes/vehicle_body3d.hpp>
#include <godot_cpp/classes/vehicle_wheel3d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(Vehicle3DExecutor) {
    s.id("vehicle_3d")
            .name("Vehicle3D")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Movement")
            .menu_slot(105)
            .icon("VehicleBody3D");
    s.menu_tooltip(
            "Controls a 3D vehicle in Land, Air, or Water mode. Each mode uses different movement and physics controls.");
    s.dimension("3D").hidden_on_node2d();
    s.prop_option("vehicle_mode", "Land", { "Land", "Air", "Water" })
            .label("Mode")
            .tooltip(
                    "Vehicle type. Land uses VehicleBody3D + VehicleWheel3D, Air uses lift/thrust on RigidBody3D, Water uses buoyancy on RigidBody3D.")
            .pack_group("veh_core");
    s.prop_float("engine_power", 20.0)
            .label("Power")
            .tooltip("Base drive force multiplier. Land uses it for engine force; Air and Water use it as thrust.")
            .min(0.0)
            .max(10000.0)
            .pack_group("veh_core");
    s.prop_float("throttle_input", 0.0)
            .label("Throttle")
            .tooltip(
                    "Drive input from -1.0 to 1.0. Bind to a variable for analog acceleration or reverse. Default is idle/coast.")
            .min(-1.0)
            .max(1.0)
            .step(0.01)
            .pack_group("veh_input_throttle")
            .hint("pack_label_width", 54);
    s.prop_float("steer_input", 0.0)
            .label("Steer")
            .tooltip(
                    "Directional input from -1.0 to 1.0. Land steers wheels; Air and Water use it for turning/banking.")
            .min(-1.0)
            .max(1.0)
            .step(0.01)
            .pack_group("veh_sbd")
            .hint("pack_label_width", 28);
    s.prop_float("brake_input", 0.0)
            .label("Brake")
            .tooltip(
                    "Land only. 0 = no explicit brake; passive coast braking may still apply from drag/profile. 1 = full explicit braking.")
            .min(0.0)
            .max(1.0)
            .step(0.01)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_sbd")
            .hint("pack_label_width", 28);
    s.prop_float("drag_coefficient", 0.3)
            .label("Drag")
            .tooltip("Passive damping applied every tick. Lower values suit land/air; higher values suit water.")
            .min(0.0)
            .max(1.0)
            .step(0.01)
            .pack_group("veh_sbd")
            .hint("pack_label_width", 28);
    s.prop_option("friction_model", "Arcade", { "Arcade", "Realistic" })
            .label("Handling")
            .tooltip(
                    "Land only. Full baseline handling profile. Arcade stays lighter and more forgiving; Realistic increases coast brake, lowers grip, and raises roll response.")
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_profile");
    s.prop_option("drivetrain_mode", "Auto", { "Auto", "FWD", "RWD", "AWD", "Custom" })
            .label("Drive")
            .tooltip(
                    "Land only. Auto uses layout-based defaults. FWD/RWD/AWD override drive wheels by axle. Custom unlocks explicit per-slot steer/drive/brake roles.")
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_profile");
    s.prop_float("steering_limit", 0.0)
            .label("Steer Max")
            .tooltip(
                    "Land only. Maximum steering angle in radians. Leave at 0 to inherit the selected handling profile.")
            .min(0.0)
            .max(1.57)
            .step(0.01)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_trim");
    s.prop_float("coast_brake", -1.0)
            .label("Coast")
            .tooltip(
                    "Land only. Passive brake multiplier used when throttle is near zero and Brake=0. Leave at -1 to use the selected profile.")
            .min(-1.0)
            .max(5.0)
            .step(0.01)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_trim");
    s.prop_bool("advanced_tuning", false)
            .label("Advanced")
            .tooltip(
                    "Land only. Reveal layout, body overrides, easy global tuning, and compact runtime wheel overrides.")
            .visible_if("vehicle_mode", "Land")
            .hint("force_new_row", true);
    s.prop_option("wheel_layout", "Quad", { "Bike", "Trike Delta", "Trike Tadpole", "Quad" })
            .label("Layout")
            .tooltip(
                    "Land only. Slot layout used for drive roles and optional per-wheel runtime overrides. VehicleWheel3D child order must match the selected layout.")
            .visible_if("advanced_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_adv_a");
    s.prop_float("min_speed", 0.0)
            .label("Min Spd")
            .tooltip(
                    "Land only. Optional horizontal speed floor in km/h while throttle input is active. 0 disables the assist.")
            .min(0.0)
            .max(500.0)
            .step(0.1)
            .visible_if("advanced_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_adv_speed");
    s.prop_float("max_speed", 0.0)
            .label("Max Spd")
            .tooltip(
                    "Land only. Optional horizontal speed ceiling in km/h. 0 disables the cap. A value of 100 holds the vehicle at about 100 km/h.")
            .min(0.0)
            .max(500.0)
            .step(0.1)
            .visible_if("advanced_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_adv_speed");
    s.prop_float("suspension_rest", 0.0)
            .label("Rest Len")
            .tooltip("Land only. Target spring length at rest. Leave at 0 to inherit the selected handling profile.")
            .min(0.0)
            .max(5.0)
            .step(0.05)
            .visible_if("advanced_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_adv_b");
    s.prop_float("suspension_travel", 0.0)
            .label("Travel")
            .tooltip(
                    "Land only. Extra suspension travel before bottoming out. Leave at 0 to keep the automatic value derived from rest length.")
            .min(0.0)
            .max(2.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_adv_b");
    s.prop_float("stiffness", 0.0)
            .label("Stiffness")
            .tooltip("Land only. Spring rate. Leave at 0 to inherit the selected handling profile.")
            .min(0.0)
            .max(50.0)
            .step(0.1)
            .visible_if("advanced_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_adv_c");
    s.prop_float("suspension_max_force", 0.0)
            .label("Max Frc")
            .tooltip("Land only. Per-wheel spring force cap. Leave at 0 to use max(6000, mass * 9.8 * 1.25).")
            .min(0.0)
            .max(200000.0)
            .step(10.0)
            .visible_if("advanced_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_adv_c");
    s.prop_float("damping_compression", 0.0)
            .label("Damp In")
            .tooltip(
                    "Land only. Resistance while the suspension compresses. Leave at 0 to inherit the selected handling profile.")
            .min(0.0)
            .max(20.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_adv_d");
    s.prop_float("damping_relaxation", 0.0)
            .label("Damp Out")
            .tooltip(
                    "Land only. Resistance while the suspension extends again. Leave at 0 to inherit the selected handling profile.")
            .min(0.0)
            .max(20.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_adv_d");
    s.prop_float("friction_slip", 0.0)
            .label("Grip")
            .tooltip(
                    "Land only. Global grip override. Leave at 0 to use the selected handling profile. Per-wheel Grip only changes runtime wheel bite; wheel geometry stays on VehicleWheel3D.")
            .min(0.0)
            .max(10.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_adv_e");
    s.prop_float("roll_influence", -1.0)
            .label("Roll")
            .tooltip(
                    "Land only. Global roll influence override. Leave at -1 to use the selected handling profile. Per-wheel Roll only changes runtime body response.")
            .min(-1.0)
            .max(5.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_adv_e");
    s.prop_bool("override_mass", false)
            .label("Mass Ovr")
            .tooltip(
                    "Land only. When enabled, Vehicle Mass overwrites the VehicleBody3D mass at runtime. When disabled, the authored node mass is restored.")
            .visible_if("advanced_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_adv_f");
    s.prop_float("vehicle_mass", 1200.0)
            .label("Mass")
            .tooltip("Land only. Runtime mass override. Active only when Mass Ovr is enabled.")
            .min(0.01)
            .max(50000.0)
            .step(1.0)
            .visible_if("advanced_tuning", true)
            .visible_if("override_mass", true)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_adv_f");
    s.prop_bool("override_center_of_mass", false)
            .label("COM Ovr")
            .tooltip(
                    "Land only. When enabled, Center of Mass overwrites the VehicleBody3D custom center of mass at runtime. When disabled, the authored node COM is restored.")
            .visible_if("advanced_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_adv_g");
    s.prop("center_of_mass", "vector3", Variant(Vector3(0.0, -0.25, 0.0)))
            .label("COM")
            .tooltip("Land only. Runtime custom center of mass. Active only when COM Ovr is enabled.")
            .visible_if("advanced_tuning", true)
            .visible_if("override_center_of_mass", true)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_adv_g")
            .hint("no_vl", true);
    s.prop_bool("per_wheel_tuning", false)
            .label("Per-Wheel")
            .tooltip(
                    "Land only. Reveal compact per-slot runtime overrides. Use this for drive roles, wheel grip, and wheel roll response; keep wheel radius and detailed suspension geometry on the native VehicleWheel3D nodes.")
            .visible_if("advanced_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .pack_group("veh_land_adv_h");
    s.prop_float("lift_coefficient", 0.2)
            .label("Lift")
            .tooltip(String::utf8(
                    "Upward force proportional to v\xc3\x82\xc2\xb2 (L = lift_coeff * speed\xc3\x82\xc2\xb2). Higher = more lift at speed."))
            .min(0.0)
            .max(5.0)
            .step(0.01)
            .visible_if("vehicle_mode", "Air")
            .pack_group("veh_air");
    s.prop_float("banking_amount", 1.0)
            .label("Banking")
            .tooltip(
                    "Roll torque applied during turns. Only active when steer_input != 0. Requires RigidBody3D axis_lock_angular_z = OFF. 0 = no roll, 1 = natural bank, 2+ = exaggerated.")
            .min(0.0)
            .max(5.0)
            .step(0.1)
            .visible_if("vehicle_mode", "Air")
            .pack_group("veh_air");
    s.prop_bool("altitude_lock", false)
            .label("Alt Lock")
            .tooltip("Reserved for a future altitude hold; no effect yet.")
            .hidden();
    s.prop_float("buoyancy_stiffness", 1.5)
            .label("Buoyancy")
            .tooltip("Upward force when submerged: F = buoyancy * submersion_depth * mass * 9.8.")
            .min(0.0)
            .max(20.0)
            .step(0.1)
            .visible_if("vehicle_mode", "Water")
            .pack_group("veh_water");
    s.prop_float("surface_offset", 0.2)
            .label("Surface Y")
            .tooltip("World Y height of the water surface. Vehicle floats to this height.")
            .min(-10.0)
            .max(10.0)
            .step(0.05)
            .visible_if("vehicle_mode", "Water");
    s.prop_bool("verbose", false).label("Verbose").tooltip("Log vehicle state (controlled by ladybug button)").hidden();
    s.prop_bool("front_steer", false)
            .label("F Steer")
            .tooltip("Land only. [Custom drivetrain] Allow Front to steer.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Bike", "Trike Delta" }))
            .pack_group("veh_slot_front_role");
    s.prop_bool("front_drive", false)
            .label("F Drive")
            .tooltip("Land only. [Custom drivetrain] Allow Front to receive engine force.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Bike", "Trike Delta" }))
            .pack_group("veh_slot_front_role");
    s.prop_bool("front_brake", true)
            .label("F Brake")
            .tooltip("Land only. [Custom drivetrain] Allow Front to receive brake force.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Bike", "Trike Delta" }))
            .pack_group("veh_slot_front_role");
    s.prop_float("front_radius", -1.0)
            .label("F Rad")
            .tooltip("Land only. Per-wheel radius override for Front. Leave at -1 to keep the authored wheel radius.")
            .min(-1.0)
            .max(5.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_front_hidden");
    s.prop_float("front_suspension_rest", -1.0)
            .label("F Rest")
            .tooltip(
                    "Land only. Per-wheel suspension rest override for Front. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(5.0)
            .step(0.05)
            .hidden()
            .pack_group("veh_slot_front_hidden");
    s.prop_float("front_suspension_travel", -1.0)
            .label("F Travel")
            .tooltip(
                    "Land only. Per-wheel suspension travel override for Front. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(2.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_front_hidden");
    s.prop_float("front_stiffness", -1.0)
            .label("F Stiff")
            .tooltip(
                    "Land only. Per-wheel stiffness override for Front. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(50.0)
            .step(0.1)
            .hidden()
            .pack_group("veh_slot_front_hidden");
    s.prop_float("front_suspension_max_force", -1.0)
            .label("F MaxF")
            .tooltip(
                    "Land only. Per-wheel suspension max force override for Front. Leave at -1 to inherit the global/auto value.")
            .min(-1.0)
            .max(200000.0)
            .step(10.0)
            .hidden()
            .pack_group("veh_slot_front_hidden");
    s.prop_float("front_damping_compression", -1.0)
            .label("F Damp In")
            .tooltip(
                    "Land only. Per-wheel compression damping override for Front. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(20.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_front_hidden");
    s.prop_float("front_damping_relaxation", -1.0)
            .label("F Damp Out")
            .tooltip(
                    "Land only. Per-wheel rebound damping override for Front. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(20.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_front_hidden");
    s.prop_float("front_friction_slip", -1.0)
            .label("F Grip")
            .tooltip(
                    "Land only. Per-wheel runtime grip override for Front. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(10.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Bike", "Trike Delta" }))
            .pack_group("veh_slot_front_grip");
    s.prop_float("front_roll_influence", -1.0)
            .label("F Roll")
            .tooltip(
                    "Land only. Per-wheel runtime roll override for Front. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(5.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Bike", "Trike Delta" }))
            .pack_group("veh_slot_front_grip");
    s.prop_bool("rear_steer", false)
            .label("R Steer")
            .tooltip("Land only. [Custom drivetrain] Allow Rear to steer.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Bike", "Trike Tadpole" }))
            .pack_group("veh_slot_rear_role");
    s.prop_bool("rear_drive", false)
            .label("R Drive")
            .tooltip("Land only. [Custom drivetrain] Allow Rear to receive engine force.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Bike", "Trike Tadpole" }))
            .pack_group("veh_slot_rear_role");
    s.prop_bool("rear_brake", true)
            .label("R Brake")
            .tooltip("Land only. [Custom drivetrain] Allow Rear to receive brake force.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Bike", "Trike Tadpole" }))
            .pack_group("veh_slot_rear_role");
    s.prop_float("rear_radius", -1.0)
            .label("R Rad")
            .tooltip("Land only. Per-wheel radius override for Rear. Leave at -1 to keep the authored wheel radius.")
            .min(-1.0)
            .max(5.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_rear_hidden");
    s.prop_float("rear_suspension_rest", -1.0)
            .label("R Rest")
            .tooltip(
                    "Land only. Per-wheel suspension rest override for Rear. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(5.0)
            .step(0.05)
            .hidden()
            .pack_group("veh_slot_rear_hidden");
    s.prop_float("rear_suspension_travel", -1.0)
            .label("R Travel")
            .tooltip(
                    "Land only. Per-wheel suspension travel override for Rear. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(2.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_rear_hidden");
    s.prop_float("rear_stiffness", -1.0)
            .label("R Stiff")
            .tooltip(
                    "Land only. Per-wheel stiffness override for Rear. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(50.0)
            .step(0.1)
            .hidden()
            .pack_group("veh_slot_rear_hidden");
    s.prop_float("rear_suspension_max_force", -1.0)
            .label("R MaxF")
            .tooltip(
                    "Land only. Per-wheel suspension max force override for Rear. Leave at -1 to inherit the global/auto value.")
            .min(-1.0)
            .max(200000.0)
            .step(10.0)
            .hidden()
            .pack_group("veh_slot_rear_hidden");
    s.prop_float("rear_damping_compression", -1.0)
            .label("R Damp In")
            .tooltip(
                    "Land only. Per-wheel compression damping override for Rear. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(20.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_rear_hidden");
    s.prop_float("rear_damping_relaxation", -1.0)
            .label("R Damp Out")
            .tooltip(
                    "Land only. Per-wheel rebound damping override for Rear. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(20.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_rear_hidden");
    s.prop_float("rear_friction_slip", -1.0)
            .label("R Grip")
            .tooltip(
                    "Land only. Per-wheel runtime grip override for Rear. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(10.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Bike", "Trike Tadpole" }))
            .pack_group("veh_slot_rear_grip");
    s.prop_float("rear_roll_influence", -1.0)
            .label("R Roll")
            .tooltip(
                    "Land only. Per-wheel runtime roll override for Rear. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(5.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Bike", "Trike Tadpole" }))
            .pack_group("veh_slot_rear_grip");
    s.prop_bool("front_left_steer", false)
            .label("FL Steer")
            .tooltip("Land only. [Custom drivetrain] Allow Front Left to steer.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Tadpole", "Quad" }))
            .pack_group("veh_slot_front_left_role");
    s.prop_bool("front_left_drive", false)
            .label("FL Drive")
            .tooltip("Land only. [Custom drivetrain] Allow Front Left to receive engine force.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Tadpole", "Quad" }))
            .pack_group("veh_slot_front_left_role");
    s.prop_bool("front_left_brake", true)
            .label("FL Brake")
            .tooltip("Land only. [Custom drivetrain] Allow Front Left to receive brake force.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Tadpole", "Quad" }))
            .pack_group("veh_slot_front_left_role");
    s.prop_float("front_left_radius", -1.0)
            .label("FL Rad")
            .tooltip(
                    "Land only. Per-wheel radius override for Front Left. Leave at -1 to keep the authored wheel radius.")
            .min(-1.0)
            .max(5.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_front_left_hidden");
    s.prop_float("front_left_suspension_rest", -1.0)
            .label("FL Rest")
            .tooltip(
                    "Land only. Per-wheel suspension rest override for Front Left. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(5.0)
            .step(0.05)
            .hidden()
            .pack_group("veh_slot_front_left_hidden");
    s.prop_float("front_left_suspension_travel", -1.0)
            .label("FL Travel")
            .tooltip(
                    "Land only. Per-wheel suspension travel override for Front Left. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(2.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_front_left_hidden");
    s.prop_float("front_left_stiffness", -1.0)
            .label("FL Stiff")
            .tooltip(
                    "Land only. Per-wheel stiffness override for Front Left. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(50.0)
            .step(0.1)
            .hidden()
            .pack_group("veh_slot_front_left_hidden");
    s.prop_float("front_left_suspension_max_force", -1.0)
            .label("FL MaxF")
            .tooltip(
                    "Land only. Per-wheel suspension max force override for Front Left. Leave at -1 to inherit the global/auto value.")
            .min(-1.0)
            .max(200000.0)
            .step(10.0)
            .hidden()
            .pack_group("veh_slot_front_left_hidden");
    s.prop_float("front_left_damping_compression", -1.0)
            .label("FL Damp In")
            .tooltip(
                    "Land only. Per-wheel compression damping override for Front Left. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(20.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_front_left_hidden");
    s.prop_float("front_left_damping_relaxation", -1.0)
            .label("FL Damp Out")
            .tooltip(
                    "Land only. Per-wheel rebound damping override for Front Left. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(20.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_front_left_hidden");
    s.prop_float("front_left_friction_slip", -1.0)
            .label("FL Grip")
            .tooltip(
                    "Land only. Per-wheel runtime grip override for Front Left. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(10.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Tadpole", "Quad" }))
            .pack_group("veh_slot_front_left_grip");
    s.prop_float("front_left_roll_influence", -1.0)
            .label("FL Roll")
            .tooltip(
                    "Land only. Per-wheel runtime roll override for Front Left. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(5.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Tadpole", "Quad" }))
            .pack_group("veh_slot_front_left_grip");
    s.prop_bool("front_right_steer", false)
            .label("FR Steer")
            .tooltip("Land only. [Custom drivetrain] Allow Front Right to steer.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Tadpole", "Quad" }))
            .pack_group("veh_slot_front_right_role");
    s.prop_bool("front_right_drive", false)
            .label("FR Drive")
            .tooltip("Land only. [Custom drivetrain] Allow Front Right to receive engine force.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Tadpole", "Quad" }))
            .pack_group("veh_slot_front_right_role");
    s.prop_bool("front_right_brake", true)
            .label("FR Brake")
            .tooltip("Land only. [Custom drivetrain] Allow Front Right to receive brake force.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Tadpole", "Quad" }))
            .pack_group("veh_slot_front_right_role");
    s.prop_float("front_right_radius", -1.0)
            .label("FR Rad")
            .tooltip(
                    "Land only. Per-wheel radius override for Front Right. Leave at -1 to keep the authored wheel radius.")
            .min(-1.0)
            .max(5.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_front_right_hidden");
    s.prop_float("front_right_suspension_rest", -1.0)
            .label("FR Rest")
            .tooltip(
                    "Land only. Per-wheel suspension rest override for Front Right. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(5.0)
            .step(0.05)
            .hidden()
            .pack_group("veh_slot_front_right_hidden");
    s.prop_float("front_right_suspension_travel", -1.0)
            .label("FR Travel")
            .tooltip(
                    "Land only. Per-wheel suspension travel override for Front Right. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(2.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_front_right_hidden");
    s.prop_float("front_right_stiffness", -1.0)
            .label("FR Stiff")
            .tooltip(
                    "Land only. Per-wheel stiffness override for Front Right. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(50.0)
            .step(0.1)
            .hidden()
            .pack_group("veh_slot_front_right_hidden");
    s.prop_float("front_right_suspension_max_force", -1.0)
            .label("FR MaxF")
            .tooltip(
                    "Land only. Per-wheel suspension max force override for Front Right. Leave at -1 to inherit the global/auto value.")
            .min(-1.0)
            .max(200000.0)
            .step(10.0)
            .hidden()
            .pack_group("veh_slot_front_right_hidden");
    s.prop_float("front_right_damping_compression", -1.0)
            .label("FR Damp In")
            .tooltip(
                    "Land only. Per-wheel compression damping override for Front Right. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(20.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_front_right_hidden");
    s.prop_float("front_right_damping_relaxation", -1.0)
            .label("FR Damp Out")
            .tooltip(
                    "Land only. Per-wheel rebound damping override for Front Right. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(20.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_front_right_hidden");
    s.prop_float("front_right_friction_slip", -1.0)
            .label("FR Grip")
            .tooltip(
                    "Land only. Per-wheel runtime grip override for Front Right. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(10.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Tadpole", "Quad" }))
            .pack_group("veh_slot_front_right_grip");
    s.prop_float("front_right_roll_influence", -1.0)
            .label("FR Roll")
            .tooltip(
                    "Land only. Per-wheel runtime roll override for Front Right. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(5.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Tadpole", "Quad" }))
            .pack_group("veh_slot_front_right_grip");
    s.prop_bool("rear_left_steer", false)
            .label("RL Steer")
            .tooltip("Land only. [Custom drivetrain] Allow Rear Left to steer.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Delta", "Quad" }))
            .pack_group("veh_slot_rear_left_role");
    s.prop_bool("rear_left_drive", false)
            .label("RL Drive")
            .tooltip("Land only. [Custom drivetrain] Allow Rear Left to receive engine force.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Delta", "Quad" }))
            .pack_group("veh_slot_rear_left_role");
    s.prop_bool("rear_left_brake", true)
            .label("RL Brake")
            .tooltip("Land only. [Custom drivetrain] Allow Rear Left to receive brake force.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Delta", "Quad" }))
            .pack_group("veh_slot_rear_left_role");
    s.prop_float("rear_left_radius", -1.0)
            .label("RL Rad")
            .tooltip(
                    "Land only. Per-wheel radius override for Rear Left. Leave at -1 to keep the authored wheel radius.")
            .min(-1.0)
            .max(5.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_rear_left_hidden");
    s.prop_float("rear_left_suspension_rest", -1.0)
            .label("RL Rest")
            .tooltip(
                    "Land only. Per-wheel suspension rest override for Rear Left. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(5.0)
            .step(0.05)
            .hidden()
            .pack_group("veh_slot_rear_left_hidden");
    s.prop_float("rear_left_suspension_travel", -1.0)
            .label("RL Travel")
            .tooltip(
                    "Land only. Per-wheel suspension travel override for Rear Left. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(2.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_rear_left_hidden");
    s.prop_float("rear_left_stiffness", -1.0)
            .label("RL Stiff")
            .tooltip(
                    "Land only. Per-wheel stiffness override for Rear Left. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(50.0)
            .step(0.1)
            .hidden()
            .pack_group("veh_slot_rear_left_hidden");
    s.prop_float("rear_left_suspension_max_force", -1.0)
            .label("RL MaxF")
            .tooltip(
                    "Land only. Per-wheel suspension max force override for Rear Left. Leave at -1 to inherit the global/auto value.")
            .min(-1.0)
            .max(200000.0)
            .step(10.0)
            .hidden()
            .pack_group("veh_slot_rear_left_hidden");
    s.prop_float("rear_left_damping_compression", -1.0)
            .label("RL Damp In")
            .tooltip(
                    "Land only. Per-wheel compression damping override for Rear Left. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(20.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_rear_left_hidden");
    s.prop_float("rear_left_damping_relaxation", -1.0)
            .label("RL Damp Out")
            .tooltip(
                    "Land only. Per-wheel rebound damping override for Rear Left. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(20.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_rear_left_hidden");
    s.prop_float("rear_left_friction_slip", -1.0)
            .label("RL Grip")
            .tooltip(
                    "Land only. Per-wheel runtime grip override for Rear Left. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(10.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Delta", "Quad" }))
            .pack_group("veh_slot_rear_left_grip");
    s.prop_float("rear_left_roll_influence", -1.0)
            .label("RL Roll")
            .tooltip(
                    "Land only. Per-wheel runtime roll override for Rear Left. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(5.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Delta", "Quad" }))
            .pack_group("veh_slot_rear_left_grip");
    s.prop_bool("rear_right_steer", false)
            .label("RR Steer")
            .tooltip("Land only. [Custom drivetrain] Allow Rear Right to steer.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Delta", "Quad" }))
            .pack_group("veh_slot_rear_right_role");
    s.prop_bool("rear_right_drive", false)
            .label("RR Drive")
            .tooltip("Land only. [Custom drivetrain] Allow Rear Right to receive engine force.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Delta", "Quad" }))
            .pack_group("veh_slot_rear_right_role");
    s.prop_bool("rear_right_brake", true)
            .label("RR Brake")
            .tooltip("Land only. [Custom drivetrain] Allow Rear Right to receive brake force.")
            .visible_if("advanced_tuning", true)
            .visible_if("drivetrain_mode", "Custom")
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Delta", "Quad" }))
            .pack_group("veh_slot_rear_right_role");
    s.prop_float("rear_right_radius", -1.0)
            .label("RR Rad")
            .tooltip(
                    "Land only. Per-wheel radius override for Rear Right. Leave at -1 to keep the authored wheel radius.")
            .min(-1.0)
            .max(5.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_rear_right_hidden");
    s.prop_float("rear_right_suspension_rest", -1.0)
            .label("RR Rest")
            .tooltip(
                    "Land only. Per-wheel suspension rest override for Rear Right. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(5.0)
            .step(0.05)
            .hidden()
            .pack_group("veh_slot_rear_right_hidden");
    s.prop_float("rear_right_suspension_travel", -1.0)
            .label("RR Travel")
            .tooltip(
                    "Land only. Per-wheel suspension travel override for Rear Right. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(2.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_rear_right_hidden");
    s.prop_float("rear_right_stiffness", -1.0)
            .label("RR Stiff")
            .tooltip(
                    "Land only. Per-wheel stiffness override for Rear Right. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(50.0)
            .step(0.1)
            .hidden()
            .pack_group("veh_slot_rear_right_hidden");
    s.prop_float("rear_right_suspension_max_force", -1.0)
            .label("RR MaxF")
            .tooltip(
                    "Land only. Per-wheel suspension max force override for Rear Right. Leave at -1 to inherit the global/auto value.")
            .min(-1.0)
            .max(200000.0)
            .step(10.0)
            .hidden()
            .pack_group("veh_slot_rear_right_hidden");
    s.prop_float("rear_right_damping_compression", -1.0)
            .label("RR Damp In")
            .tooltip(
                    "Land only. Per-wheel compression damping override for Rear Right. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(20.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_rear_right_hidden");
    s.prop_float("rear_right_damping_relaxation", -1.0)
            .label("RR Damp Out")
            .tooltip(
                    "Land only. Per-wheel rebound damping override for Rear Right. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(20.0)
            .step(0.01)
            .hidden()
            .pack_group("veh_slot_rear_right_hidden");
    s.prop_float("rear_right_friction_slip", -1.0)
            .label("RR Grip")
            .tooltip(
                    "Land only. Per-wheel runtime grip override for Rear Right. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(10.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Delta", "Quad" }))
            .pack_group("veh_slot_rear_right_grip");
    s.prop_float("rear_right_roll_influence", -1.0)
            .label("RR Roll")
            .tooltip(
                    "Land only. Per-wheel runtime roll override for Rear Right. Leave at -1 to inherit the global/profile value.")
            .min(-1.0)
            .max(5.0)
            .step(0.01)
            .visible_if("advanced_tuning", true)
            .visible_if("per_wheel_tuning", true)
            .visible_if("vehicle_mode", "Land")
            .visible_if("wheel_layout", gdl_array({ "Trike Delta", "Quad" }))
            .pack_group("veh_slot_rear_right_grip");
}

static const double DRAG_SCALE = 10.0;
static const double LAND_WHEEL_RADIUS = 0.42;
static const double LAND_AUTO_MAX_FORCE_SCALE = 1.25;

namespace {

struct LandProfile {
    float friction_slip = 3.0f;
    float roll_influence = 0.08f;
    float steering_limit = 0.5f;
    float coast_brake = 0.25f;
    float suspension_rest = 0.5f;
    float stiffness = 2.0f;
    float damping_compression = 0.35f;
    float damping_relaxation = 0.55f;
};

struct WheelRole {
    bool active = false;
    bool steer = false;
    bool drive = false;
    bool brake = false;
};

static const char *META_BODY_MASS = "_gdlink_land_orig_mass";
static const char *META_BODY_COM = "_gdlink_land_orig_com";
static const char *META_BODY_COM_MODE = "_gdlink_land_orig_com_mode";
static const char *META_WHEEL_RADIUS = "_gdlink_land_orig_radius";

static LandProfile get_land_profile(const String &friction_model) {
    LandProfile profile;
    if (friction_model == "Realistic") {
        profile.friction_slip = 1.6f;
        profile.roll_influence = 0.20f;
        profile.steering_limit = 0.38f;
        profile.coast_brake = 0.60f;
        profile.suspension_rest = 0.45f;
        profile.stiffness = 2.6f;
        profile.damping_compression = 0.45f;
        profile.damping_relaxation = 0.70f;
    }
    return profile;
}

static String resolve_wheel_layout(const Dictionary &props) {
    String layout = (String)props.get("wheel_layout", String());
    if (layout == "Bike" || layout == "Trike Delta" || layout == "Trike Tadpole" || layout == "Quad") { return layout; }
    return "Quad";
}

static int get_layout_slot_count(const String &layout) {
    if (layout == "Bike") { return 2; }
    if (layout == "Trike Delta" || layout == "Trike Tadpole") { return 3; }
    return 4;
}

static String get_slot_key(const String &layout, int index) {
    if (layout == "Bike") {
        static const char *bike_slots[] = { "front", "rear" };
        return bike_slots[index];
    }
    if (layout == "Trike Delta") {
        static const char *delta_slots[] = { "front", "rear_left", "rear_right" };
        return delta_slots[index];
    }
    if (layout == "Trike Tadpole") {
        static const char *tadpole_slots[] = { "front_left", "front_right", "rear" };
        return tadpole_slots[index];
    }

    static const char *quad_slots[] = { "front_left", "front_right", "rear_left", "rear_right" };
    return quad_slots[index];
}

static String get_slot_label(const String &slot_key) {
    if (slot_key == "front") { return "F"; }
    if (slot_key == "rear") { return "R"; }
    if (slot_key == "front_left") { return "FL"; }
    if (slot_key == "front_right") { return "FR"; }
    if (slot_key == "rear_left") { return "RL"; }
    if (slot_key == "rear_right") { return "RR"; }
    return slot_key;
}

static String get_drivetrain_mode(const Dictionary &props) {
    String drivetrain = (String)props.get("drivetrain_mode", String("Auto"));
    if (drivetrain == "FWD" || drivetrain == "RWD" || drivetrain == "AWD" || drivetrain == "Custom") {
        return drivetrain;
    }
    return "Auto";
}

static bool get_bool_prop(const Dictionary &props, const String &key, bool fallback) {
    return (bool)props.get(key, fallback);
}

static Vector3 get_vector3_prop(const Dictionary &props, const String &key, const Vector3 &fallback) {
    Variant value = props.get(key, fallback);
    if (value.get_type() == Variant::VECTOR3) { return value; }
    if (value.get_type() == Variant::DICTIONARY) {
        Dictionary dict = value;
        return Vector3((double)dict.get("x", fallback.x), (double)dict.get("y", fallback.y),
                (double)dict.get("z", fallback.z));
    }
    return fallback;
}

static float get_optional_float_override(
        const Dictionary &props, const String &key, float fallback, bool allow_zero = true) {
    const double value = (double)props.get(key, -1.0);
    if (value < 0.0) { return fallback; }
    if (!allow_zero && value <= 0.0) { return fallback; }
    return (float)value;
}

static void cache_land_body_defaults(VehicleBody3D *body) {
    if (!body->has_meta(META_BODY_MASS)) { body->set_meta(META_BODY_MASS, body->get_mass()); }
    if (!body->has_meta(META_BODY_COM_MODE)) { body->set_meta(META_BODY_COM_MODE, body->get("center_of_mass_mode")); }
    if (!body->has_meta(META_BODY_COM)) { body->set_meta(META_BODY_COM, body->get("center_of_mass")); }
}

static void apply_land_body_overrides(VehicleBody3D *body, const Dictionary &props) {
    cache_land_body_defaults(body);

    const bool override_mass = (bool)props.get("override_mass", false);
    const double original_mass = (double)body->get_meta(META_BODY_MASS, body->get_mass());
    const double vehicle_mass = MAX((double)props.get("vehicle_mass", original_mass), 0.01);
    body->set_mass((real_t)(override_mass ? vehicle_mass : original_mass));

    const bool override_com = (bool)props.get("override_center_of_mass", false);
    if (override_com) {
        body->set("center_of_mass_mode", 1);
        body->set("center_of_mass", get_vector3_prop(props, "center_of_mass", Vector3(0.0, -0.25, 0.0)));
    } else {
        const int64_t original_mode = (int64_t)body->get_meta(META_BODY_COM_MODE, body->get("center_of_mass_mode"));
        const Variant original_com = body->get_meta(META_BODY_COM, body->get("center_of_mass"));
        body->set("center_of_mass_mode", 1);
        body->set("center_of_mass", original_com);
        body->set("center_of_mass_mode", original_mode);
    }
}

static WheelRole get_wheel_role(
        const String &layout, const String &drivetrain_mode, int slot_index, const Dictionary &props) {
    WheelRole role;
    const String slot_key = get_slot_key(layout, slot_index);
    role.active = true;
    role.brake = true;

    if (drivetrain_mode == "Custom") {
        role.steer = get_bool_prop(props, slot_key + String("_steer"), false);
        role.drive = get_bool_prop(props, slot_key + String("_drive"), false);
        role.brake = get_bool_prop(props, slot_key + String("_brake"), true);
        return role;
    }

    if (layout == "Bike") {
        role.steer = slot_index == 0;
        if (drivetrain_mode == "FWD") {
            role.drive = slot_index == 0;
        } else if (drivetrain_mode == "RWD" || drivetrain_mode == "Auto") {
            role.drive = slot_index == 1;
        } else {
            role.drive = true;
        }
        return role;
    }

    if (layout == "Trike Delta") {
        role.steer = slot_index == 0;
        if (drivetrain_mode == "FWD") {
            role.drive = slot_index == 0;
        } else if (drivetrain_mode == "RWD" || drivetrain_mode == "Auto") {
            role.drive = slot_index > 0;
        } else {
            role.drive = true;
        }
        return role;
    }

    if (layout == "Trike Tadpole") {
        role.steer = slot_index < 2;
        if (drivetrain_mode == "FWD") {
            role.drive = slot_index < 2;
        } else if (drivetrain_mode == "RWD" || drivetrain_mode == "Auto") {
            role.drive = slot_index == 2;
        } else {
            role.drive = true;
        }
        return role;
    }

    role.steer = slot_index < 2;
    if (drivetrain_mode == "FWD") {
        role.drive = slot_index < 2;
    } else if (drivetrain_mode == "RWD") {
        role.drive = slot_index >= 2;
    } else {
        role.drive = true;
    }
    return role;
}

static Vector3 get_flat_forward_direction(const Transform3D &xform) {
    Vector3 flat_forward = -xform.basis.get_column(2);
    flat_forward.y = 0.0;
    if (flat_forward.length_squared() <= 0.000001) { return Vector3(0.0, 0.0, -1.0); }
    return flat_forward.normalized();
}

static constexpr double LAND_SPEED_KMH_TO_MS = 1.0 / 3.6;

static void apply_land_speed_assist(
        VehicleBody3D *body, double throttle, double min_speed_prop, double max_speed_prop) {
    const double min_speed_kmh = MAX(min_speed_prop, 0.0);
    const double max_speed_kmh = MAX(max_speed_prop, 0.0);
    if (min_speed_kmh <= 0.0 && max_speed_kmh <= 0.0) { return; }

    const double min_speed_ms = min_speed_kmh * LAND_SPEED_KMH_TO_MS;
    const double max_speed_ms = max_speed_kmh * LAND_SPEED_KMH_TO_MS;

    Vector3 velocity = body->get_linear_velocity();
    Vector3 horizontal_velocity = velocity;
    horizontal_velocity.y = 0.0;
    double horizontal_speed = horizontal_velocity.length();
    bool velocity_changed = false;

    if (max_speed_ms > 0.0 && horizontal_speed > max_speed_ms) {
        if (horizontal_speed > 0.0001) {
            horizontal_velocity = horizontal_velocity.normalized() * max_speed_ms;
            horizontal_speed = max_speed_ms;
            velocity_changed = true;
        }
    }

    if (min_speed_ms > 0.0 && Math::abs(throttle) > 0.01 && horizontal_speed < min_speed_ms) {
        Vector3 assist_direction;
        if (horizontal_speed > 0.1) {
            assist_direction = horizontal_velocity.normalized();
        } else {
            assist_direction = get_flat_forward_direction(body->get_global_transform()) * (throttle < 0.0 ? -1.0 : 1.0);
        }
        horizontal_velocity = assist_direction * min_speed_ms;
        velocity_changed = true;
    }

    if (!velocity_changed) { return; }

    body->set_linear_velocity(Vector3(horizontal_velocity.x, velocity.y, horizontal_velocity.z));
}

} // namespace

static bool should_log_vehicle(Node *node, const StringName &meta_key, int64_t cadence_frames) {
    int64_t cur_frame = Engine::get_singleton()->get_physics_frames();
    int64_t last_frame = (int64_t)node->get_meta(meta_key, (int64_t)-999);
    if (cur_frame - last_frame < cadence_frames) { return false; }
    node->set_meta(meta_key, cur_frame);
    return true;
}

void Vehicle3DExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &Vehicle3DExecutor::execute);
}

Vehicle3DExecutor::Vehicle3DExecutor() { set_brick_type(TYPE_EXECUTOR); }

void Vehicle3DExecutor::execute_land(VehicleBody3D *body, const Dictionary &props, double delta, bool verbose,
        const String &brick_label, Node *runtime_node) {
    apply_land_body_overrides(body, props);

    const double engine_power = (double)props.get("engine_power", 20.0);
    const double throttle = (double)props.get("throttle_input", 0.0);
    const double steer = (double)props.get("steer_input", 0.0);
    const double brake_input = CLAMP((double)props.get("brake_input", 0.0), 0.0, 1.0);
    const double drag_coeff = CLAMP((double)props.get("drag_coefficient", 0.3), 0.0, 1.0);
    const String friction_model = (String)props.get("friction_model", String("Arcade"));
    const LandProfile profile = get_land_profile(friction_model);
    const String layout = resolve_wheel_layout(props);
    const String drivetrain_mode = get_drivetrain_mode(props);
    const int slot_count = get_layout_slot_count(layout);
    const bool per_wheel_tuning = (bool)props.get("per_wheel_tuning", false);
    const double steering_limit_prop = (double)props.get("steering_limit", 0.0);
    const double steering_limit =
            CLAMP(steering_limit_prop > 0.0 ? steering_limit_prop : (double)profile.steering_limit, 0.0, Math::PI);
    const double suspension_rest_prop = (double)props.get("suspension_rest", 0.0);
    const double suspension_rest = suspension_rest_prop > 0.0 ? suspension_rest_prop : (double)profile.suspension_rest;
    const double suspension_travel_prop = (double)props.get("suspension_travel", 0.0);
    const double stiffness_prop = (double)props.get("stiffness", 0.0);
    const double stiffness = stiffness_prop > 0.0 ? stiffness_prop : (double)profile.stiffness;
    const double suspension_max_force_prop = (double)props.get("suspension_max_force", 0.0);
    const double damping_compression_prop = (double)props.get("damping_compression", 0.0);
    const double damping_relaxation_prop = (double)props.get("damping_relaxation", 0.0);
    const double damping_compression =
            MAX(damping_compression_prop > 0.0 ? damping_compression_prop : (double)profile.damping_compression, 0.0);
    const double damping_relaxation =
            MAX(damping_relaxation_prop > 0.0 ? damping_relaxation_prop : (double)profile.damping_relaxation, 0.0);
    const double friction_slip_prop = (double)props.get("friction_slip", 0.0);
    const double coast_brake_prop = (double)props.get("coast_brake", -1.0);
    const double roll_influence_prop = (double)props.get("roll_influence", -1.0);
    const double min_speed_prop = (double)props.get("min_speed", 0.0);
    const double max_speed_prop = (double)props.get("max_speed", 0.0);

    const float engine_force = (float)(engine_power * throttle);
    const float steering = (float)(steer * steering_limit);
    body->set_engine_force(engine_force);
    body->set_steering(steering);

    double brake = 0.0;
    if (brake_input > 0.0) {
        brake = brake_input * (engine_power * 0.5);
    } else if (Math::abs(throttle) < 0.01) {
        const double coast_brake = coast_brake_prop >= 0.0 ? coast_brake_prop : (double)profile.coast_brake;
        brake = engine_power * drag_coeff * coast_brake;
    }
    body->set_brake((float)brake);

    const float friction_slip = friction_slip_prop > 0.0 ? (float)friction_slip_prop : profile.friction_slip;
    const float roll_influence = roll_influence_prop >= 0.0 ? (float)roll_influence_prop : profile.roll_influence;
    const float suspension_travel =
            (float)(suspension_travel_prop > 0.0 ? suspension_travel_prop : CLAMP(suspension_rest * 0.6, 0.1, 0.35));
    const float suspension_max_force =
            (float)(suspension_max_force_prop > 0.0 ? suspension_max_force_prop
                                                    : MAX(6000.0, body->get_mass() * 9.8 * LAND_AUTO_MAX_FORCE_SCALE));

    int configured_wheels = 0;
    int contact_wheels = 0;
    double rpm_sum = 0.0;
    int rpm_wheels = 0;
    String role_summary;
    String first_slot_label = "";
    float first_slot_grip = friction_slip;
    float first_slot_roll = roll_influence;
    float first_slot_radius = 0.0f;

    for (int i = 0; i < body->get_child_count(); i++) {
        VehicleWheel3D *wheel = Object::cast_to<VehicleWheel3D>(body->get_child(i));
        if (!wheel) { continue; }

        if (!wheel->has_meta(META_WHEEL_RADIUS)) { wheel->set_meta(META_WHEEL_RADIUS, wheel->get_radius()); }

        const bool use_wheel = configured_wheels < slot_count;
        WheelRole role;
        String slot_key;
        if (use_wheel) {
            slot_key = get_slot_key(layout, configured_wheels);
            role = get_wheel_role(layout, drivetrain_mode, configured_wheels, props);
        }

        const bool use_as_steering = use_wheel && role.steer;
        const bool use_as_traction = use_wheel && role.drive;
        const bool use_as_brake = use_wheel && role.brake;
        wheel->set_use_as_steering(use_as_steering);
        wheel->set_use_as_traction(use_as_traction);
        wheel->set_engine_force(use_as_traction ? engine_force : 0.0f);
        wheel->set_steering(use_as_steering ? steering : 0.0f);

        const float wheel_rest = per_wheel_tuning
                ? get_optional_float_override(props, slot_key + String("_suspension_rest"), (float)suspension_rest)
                : (float)suspension_rest;
        const float wheel_travel = per_wheel_tuning
                ? get_optional_float_override(props, slot_key + String("_suspension_travel"), suspension_travel)
                : suspension_travel;
        const float wheel_stiffness = per_wheel_tuning
                ? get_optional_float_override(props, slot_key + String("_stiffness"), (float)stiffness)
                : (float)stiffness;
        const float wheel_max_force = per_wheel_tuning
                ? get_optional_float_override(props, slot_key + String("_suspension_max_force"), suspension_max_force)
                : suspension_max_force;
        const float wheel_damping_compression = per_wheel_tuning
                ? get_optional_float_override(
                          props, slot_key + String("_damping_compression"), (float)damping_compression)
                : (float)damping_compression;
        const float wheel_damping_relaxation = per_wheel_tuning
                ? get_optional_float_override(
                          props, slot_key + String("_damping_relaxation"), (float)damping_relaxation)
                : (float)damping_relaxation;
        const float wheel_friction_slip = per_wheel_tuning
                ? get_optional_float_override(props, slot_key + String("_friction_slip"), friction_slip)
                : friction_slip;
        const float wheel_roll_influence = per_wheel_tuning
                ? get_optional_float_override(props, slot_key + String("_roll_influence"), roll_influence)
                : roll_influence;
        const float wheel_radius_override = per_wheel_tuning
                ? get_optional_float_override(props, slot_key + String("_radius"), -1.0f, false)
                : -1.0f;
        const float original_radius = (float)wheel->get_meta(META_WHEEL_RADIUS, wheel->get_radius());

        bool suspension_changed = false;
        if (Math::abs(wheel->get_suspension_rest_length() - wheel_rest) > 0.0001f) { suspension_changed = true; }
        if (Math::abs(wheel->get_suspension_travel() - wheel_travel) > 0.0001f) { suspension_changed = true; }
        if (Math::abs(wheel->get_suspension_stiffness() - wheel_stiffness) > 0.0001f) { suspension_changed = true; }
        if (Math::abs(wheel->get_suspension_max_force() - wheel_max_force) > 0.01f) { suspension_changed = true; }
        if (Math::abs(wheel->get_damping_compression() - wheel_damping_compression) > 0.0001f) {
            suspension_changed = true;
        }
        if (Math::abs(wheel->get_damping_relaxation() - wheel_damping_relaxation) > 0.0001f) {
            suspension_changed = true;
        }

        wheel->set_suspension_rest_length(wheel_rest);
        wheel->set_suspension_travel(wheel_travel);
        wheel->set_suspension_stiffness(wheel_stiffness);
        wheel->set_suspension_max_force(wheel_max_force);
        wheel->set_damping_compression(wheel_damping_compression);
        wheel->set_damping_relaxation(wheel_damping_relaxation);
        wheel->set_friction_slip(wheel_friction_slip);
        wheel->set_roll_influence(wheel_roll_influence);
        wheel->set_brake(use_as_brake ? (float)brake : 0.0f);

        if (wheel_radius_override > 0.0f) {
            wheel->set_radius(wheel_radius_override);
        } else if (original_radius > 0.01f) {
            wheel->set_radius(original_radius);
        } else if (wheel->get_radius() <= 0.01f) {
            wheel->set_radius((float)LAND_WHEEL_RADIUS);
        }
        if (suspension_changed) { wheel->call("force_raycast_update"); }

        if (use_wheel) {
            if (!role_summary.is_empty()) { role_summary += ","; }
            role_summary += vformat("%s:%s%s%s", get_slot_label(slot_key), role.steer ? "S" : "-",
                    role.drive ? "D" : "-", role.brake ? "B" : "-");
            if (configured_wheels == 0) {
                first_slot_label = get_slot_label(slot_key);
                first_slot_grip = wheel_friction_slip;
                first_slot_roll = wheel_roll_influence;
                first_slot_radius = wheel->get_radius();
            }
        }

        if (use_wheel && wheel->is_in_contact()) { contact_wheels++; }
        if (use_wheel && use_as_traction) {
            rpm_sum += wheel->get_rpm();
            rpm_wheels++;
        }

        configured_wheels++;
    }

    apply_land_speed_assist(body, throttle, min_speed_prop, max_speed_prop);

    if (verbose && configured_wheels == 0 && should_log_vehicle(body, StringName("_gdlink_vehicle_warn"), 60)) {
        const String msg = vformat("[Vehicle3D] %s | Land | no VehicleWheel3D children found", brick_label);
        LogicBrick::verbose_log(runtime_node, brick_label, msg);
    }

    if (verbose && should_log_vehicle(body, StringName("_gdlink_vehicle_vframe"), 60)) {
        const double speed = body->get_linear_velocity().length();
        const double rpm = rpm_wheels > 0 ? rpm_sum / rpm_wheels : 0.0;
        const double pos_z = body->get_global_position().z;
        const Vector3 com = (Vector3)body->get("center_of_mass");
        const double coast_brake = coast_brake_prop >= 0.0 ? coast_brake_prop : (double)profile.coast_brake;
        const double min_speed = MAX(min_speed_prop, 0.0);
        const double max_speed = MAX(max_speed_prop, 0.0);
        const bool override_mass = (bool)props.get("override_mass", false);
        const bool override_com = (bool)props.get("override_center_of_mass", false);
        const String msg = vformat(
                "[Vehicle3D] %s | Land | spd=%.2f z=%.2f wheels=%d contact=%d rpm=%.2f throt=%.2f steer=%.2f brake=%.2f limit=%.2f rest=%.2f stiff=%.2f maxf=%.1f damp=%.2f/%.2f slip=%.2f profile=%s layout=%s drive=%s coast=%.2f roll=%.2f speedcap=%.2f/%.2f mass=%.1f com=%.2f/%.2f/%.2f ovr=%d/%d/%d roles=%s slot0=%s grip0=%.2f roll0=%.2f rad0=%.2f",
                brick_label, speed, pos_z, MIN(configured_wheels, slot_count), contact_wheels, rpm, throttle, steer,
                brake_input, steering_limit, suspension_rest, stiffness, suspension_max_force, damping_compression,
                damping_relaxation, friction_slip, friction_model, layout, drivetrain_mode, coast_brake, roll_influence,
                min_speed, max_speed, body->get_mass(), com.x, com.y, com.z, override_mass ? 1 : 0,
                override_com ? 1 : 0, per_wheel_tuning ? 1 : 0, role_summary, first_slot_label, first_slot_grip,
                first_slot_roll, first_slot_radius);
        LogicBrick::verbose_log(runtime_node, brick_label, msg);
    }
}

void Vehicle3DExecutor::execute_air(RigidBody3D *body, const Dictionary &props, double delta, bool verbose,
        const String &brick_label, Node *runtime_node) {
    const double engine_power = (double)props.get("engine_power", 20.0);
    const double throttle = (double)props.get("throttle_input", 0.0);
    const double steer = (double)props.get("steer_input", 0.0);
    const double drag_coeff = CLAMP((double)props.get("drag_coefficient", 0.03), 0.0, 1.0);
    const double lift_coeff = (double)props.get("lift_coefficient", 0.2);
    const double banking = (double)props.get("banking_amount", 1.0);

    double drag_factor = 1.0 - drag_coeff * DRAG_SCALE * delta;
    if (drag_factor < 0.0) { drag_factor = 0.0; }
    body->set_linear_velocity(body->get_linear_velocity() * drag_factor);
    body->set_angular_velocity(body->get_angular_velocity() * drag_factor);

    Transform3D xform = body->get_global_transform();
    Vector3 forward = -xform.basis.get_column(2);
    Vector3 up = xform.basis.get_column(1);

    if (Math::abs(throttle) > 0.001) {
        body->apply_central_force(forward * engine_power * throttle * body->get_mass());
    }

    Vector3 vel = body->get_linear_velocity();
    double fwd_spd = vel.dot(forward);
    if (fwd_spd < 0.0) { fwd_spd = 0.0; }
    body->apply_central_force(up * lift_coeff * fwd_spd * fwd_spd);

    if (Math::abs(steer) > 0.001) {
        const double steer_scale = engine_power * 0.1 * body->get_mass();
        Vector3 fwd_global = -xform.basis.get_column(2);
        body->apply_torque(up * steer * steer_scale);
        body->apply_torque(fwd_global * -steer * banking * steer_scale * 0.5);
    }

    if (verbose && should_log_vehicle(body, StringName("_gdlink_vehicle_vframe"), 60)) {
        const double speed = body->get_linear_velocity().length();
        const double alt = body->get_global_position().y;
        const String msg = vformat("[Vehicle3D] %s | Air | spd=%.2f alt=%.2f throt=%.2f steer=%.2f", brick_label, speed,
                alt, throttle, steer);
        LogicBrick::verbose_log(runtime_node, brick_label, msg);
    }
}

void Vehicle3DExecutor::execute_water(RigidBody3D *body, const Dictionary &props, double delta, bool verbose,
        const String &brick_label, Node *runtime_node) {
    const double engine_power = (double)props.get("engine_power", 20.0);
    const double throttle = (double)props.get("throttle_input", 0.0);
    const double steer = (double)props.get("steer_input", 0.0);
    const double drag_coeff = CLAMP((double)props.get("drag_coefficient", 0.6), 0.0, 1.0);
    const double buoyancy_stiffness = (double)props.get("buoyancy_stiffness", 1.5);
    const double surface_offset = (double)props.get("surface_offset", 0.2);

    double drag_factor = 1.0 - drag_coeff * DRAG_SCALE * delta;
    if (drag_factor < 0.0) { drag_factor = 0.0; }
    body->set_linear_velocity(body->get_linear_velocity() * drag_factor);
    body->set_angular_velocity(body->get_angular_velocity() * (drag_factor * drag_factor));

    const double y_pos = body->get_global_position().y;
    const double submerge = surface_offset - y_pos;
    if (submerge > 0.0) {
        const double buoy = buoyancy_stiffness * submerge * body->get_mass() * 9.8;
        body->apply_central_force(Vector3(0.0, buoy, 0.0));
    }

    Transform3D xform = body->get_global_transform();
    Vector3 forward = -xform.basis.get_column(2);
    if (Math::abs(throttle) > 0.001) {
        body->apply_central_force(forward * engine_power * throttle * body->get_mass());
    }
    if (Math::abs(steer) > 0.001) {
        Vector3 world_up = xform.basis.get_column(1);
        const double steer_torque = steer * engine_power * 0.15 * body->get_mass();
        body->apply_torque(world_up * steer_torque);
    }

    if (verbose && should_log_vehicle(body, StringName("_gdlink_vehicle_vframe"), 60)) {
        const double speed = body->get_linear_velocity().length();
        const String msg = vformat("[Vehicle3D] %s | Water | spd=%.2f depth=%.2f throt=%.2f steer=%.2f", brick_label,
                speed, surface_offset - y_pos, throttle, steer);
        LogicBrick::verbose_log(runtime_node, brick_label, msg);
    }
}

void Vehicle3DExecutor::execute(Node *runtime_node) {
    if (!runtime_node) { return; }

    Node *parent = runtime_node->get_parent();
    if (!parent) { return; }

    Dictionary props = get_properties();
    Dictionary resolved_props = LogicBrick::resolve_variable_bindings(runtime_node, props, this);

    String mode_str = resolved_props.get("vehicle_mode", String("Land")).operator String();
    int mode = LAND;
    if (mode_str == "Air") {
        mode = AIR;
    } else if (mode_str == "Water") {
        mode = WATER;
    }

    // One shared logic tick (GDLinkScheduler): the runtime holds this tick's delta.
    const Variant tick_delta = runtime_node->get("_tick_delta");
    const double delta =
            tick_delta.get_type() == Variant::FLOAT && (double)tick_delta > 0.0 ? (double)tick_delta : 1.0 / 60.0;

    const bool verbose = (bool)resolved_props.get("verbose", false);
    const String brick_label = String(get_name());

    if (mode == LAND) {
        VehicleBody3D *vehicle = Object::cast_to<VehicleBody3D>(parent);
        if (!vehicle) {
            if (verbose && should_log_vehicle(parent, StringName("_gdlink_vehicle_parent_warn"), 60)) {
                const String msg = vformat("[Vehicle3D] %s | Land | parent is not VehicleBody3D", brick_label);
                LogicBrick::verbose_log(runtime_node, brick_label, msg);
            }
            return;
        }
        execute_land(vehicle, resolved_props, delta, verbose, brick_label, runtime_node);
        return;
    }

    RigidBody3D *body = Object::cast_to<RigidBody3D>(parent);
    if (!body) {
        if (verbose && should_log_vehicle(parent, StringName("_gdlink_vehicle_parent_warn"), 60)) {
            const String msg = vformat("[Vehicle3D] %s | %s | parent is not RigidBody3D", brick_label, mode_str);
            LogicBrick::verbose_log(runtime_node, brick_label, msg);
        }
        return;
    }

    switch (mode) {
        case AIR: execute_air(body, resolved_props, delta, verbose, brick_label, runtime_node); break;
        case WATER: execute_water(body, resolved_props, delta, verbose, brick_label, runtime_node); break;
        default: break;
    }
}

void Vehicle3DExecutor::_on_tick() {
    // Executor activation handled by runtime LGE pipeline.
}

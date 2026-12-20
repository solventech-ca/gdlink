/**
 * GDLink GDExtension Registration
 *
 * This file registers all C++ classes with Godot's ClassDB.
 * When adding new brick types, register them here.
 */

#include "register_types.h"

#include <gdextension_interface.h>
#include <type_traits>
#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>

// Core classes
#include "core/logic_brick.h"
#include "core/logic_brick_manager.h"
#include "core/editor_metadata.h"
#include "core/persistence_validator.h"
#include "core/path_policy.h"
#include "core/brick_registry.h"
#include "core/graph.h"
#include "core/scheduler.h"
#include "core/runtime_tick.h"
#include "core/runtime_input.h"
#include "core/runtime_look.h"
#include "core/editor_graph.h"
#include "core/runtime_debug.h"
#include "core/runtime_node.h"

// Listener classes
#include "listeners/always_listener.h"
#include "listeners/keyboard_listener.h"
#include "listeners/input_action_listener.h"
#include "listeners/collision_listener.h"
#include "listeners/delay_listener.h"
#include "listeners/mouse_listener.h"
#include "listeners/cursor_listener.h"
#include "listeners/audio_value_listener.h"
#include "listeners/message_listener.h"
#include "listeners/random_listener.h"
#include "listeners/ray_listener.h"
#include "listeners/gamepad_listener.h"
#include "listeners/near_listener.h"
#include "listeners/property_listener.h"
#include "listeners/transform_listener.h"
#include "listeners/signal_listener.h"
#include "listeners/touch_listener.h"
#include "listeners/radar_listener.h"
#include "listeners/movement_listener.h"
#include "listeners/gravity_listener.h"
#include "listeners/ui_hover_listener.h"
#include "listeners/ui_click_listener.h"
#include "listeners/inventory_listener.h"

// Gate classes
#include "gates/and_gate.h"
#include "gates/or_gate.h"
#include "gates/xor_gate.h"
#include "gates/nand_gate.h"
#include "gates/nor_gate.h"
#include "gates/state_gate.h"
#include "gates/gdscript_gate.h"

// Executor classes
#include "executors/print_executor.h"
#include "executors/scene_executor.h"
#include "executors/visibility_executor.h"
#include "executors/particle_executor.h"
#include "executors/state_executor.h"
#include "executors/motion2d_executor.h"
#include "executors/motion3d_executor.h"
#include "executors/gravity_executor.h"
#include "executors/mouse_executor.h"
#include "executors/cursor_executor.h"
#include "executors/camera_executor.h"
#include "executors/transform3d_executor.h"
#include "executors/math_executor.h"
#include "executors/material_executor.h"
#include "executors/light_executor.h"
#include "executors/sound_executor.h"
#include "executors/animation_executor.h"
#include "executors/property_executor.h"
#include "executors/edit_object_executor.h"
#include "executors/label_executor.h"
#include "executors/random_executor.h"
#include "executors/sprite_executor.h"
#include "executors/game_executor.h"
#include "executors/inventory_executor.h"
#include "executors/message_executor.h"
#include "executors/parent_executor.h"
#include "executors/servo_executor.h"
#include "executors/procedural_motion_executor.h"
#include "executors/spring_bones_executor.h"
#include "executors/spring_pivot_executor.h"
#include "executors/dynabones_executor.h"
#include "executors/track_to_executor.h"
#include "executors/shader_executor.h"
#include "executors/vibration_executor.h"
#include "executors/group_executor.h"
#include "executors/path_executor.h"
#include "executors/ui_set_property_executor.h"
#include "executors/ui_visibility_executor.h"
#include "executors/window_executor.h"
#include "executors/timer_executor.h"
#include "executors/signal_executor.h"
#include "executors/transform2d_executor.h"
#include "executors/vehicle_executor.h"
#include "executors/springarm3d_executor.h"

using namespace godot;

namespace {
// ClassDB::register_class, and for a brick class whether it has an _on_tick of its own: &T::_on_tick names
// LogicBrick's (empty) hook exactly when T and its bases above LogicBrick do not override it.
template <typename T> void gdlink_register_class() {
    ClassDB::register_class<T>();
    if constexpr (std::is_base_of_v<LogicBrick, T> && !std::is_same_v<LogicBrick, T>) {
        LogicBrick::record_tick_work(String(T::get_class_static()).utf8().get_data(),
                !std::is_same_v<decltype(&T::_on_tick), void (LogicBrick::*)()>);
    }
}
} // namespace

extern "C" {

/**
 * GDExtension entry point
 * Called by Godot when loading the extension
 */
GDExtensionBool GDE_EXPORT gdlink_library_init(GDExtensionInterfaceGetProcAddress p_get_proc_address,
        GDExtensionClassLibraryPtr p_library, GDExtensionInitialization *r_initialization) {
    godot::GDExtensionBinding::InitObject init_obj(p_get_proc_address, p_library, r_initialization);

    init_obj.register_initializer(initialize_gdlink_module);
    init_obj.register_terminator(uninitialize_gdlink_module);
    init_obj.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);

    return init_obj.init();
}

} // extern "C"

/**
 * Module initialization
 * Register all GDLink classes with Godot's ClassDB
 */
void initialize_gdlink_module(ModuleInitializationLevel p_level) {
    if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) { return; }

    // Core Classes
    gdlink_register_class<LogicBrick>();
    gdlink_register_class<LogicBrickManager>();
    gdlink_register_class<GDLinkEditorMetadata>();
    gdlink_register_class<GDLinkPersistenceValidator>();
    gdlink_register_class<GDLinkPathPolicy>();
    gdlink_register_class<GDLinkBrickRegistry>();
    gdlink_register_class<GDLinkGraph>();
    gdlink_register_class<GDLinkScheduler>();
    gdlink_register_class<GDLinkMotionState>();
    gdlink_register_class<GDLinkRuntimeTick>();
    gdlink_register_class<GDLinkRuntimeInput>();
    gdlink_register_class<GDLinkRuntimeLook>();
    gdlink_register_class<GDLinkEditorGraph>();
    gdlink_register_class<GDLinkRuntimeDebug>();
    gdlink_register_class<GDLinkRuntime>();

    // Listener Classes
    gdlink_register_class<AlwaysListener>();
    gdlink_register_class<KeyboardListener>();
    gdlink_register_class<InputActionListener>();
    gdlink_register_class<CollisionListener>();
    gdlink_register_class<DelayListener>();
    gdlink_register_class<MouseListener>();
    gdlink_register_class<CursorListener>();
    gdlink_register_class<AudioValueListener>();
    gdlink_register_class<MessageListener>();
    gdlink_register_class<RandomListener>();
    gdlink_register_class<RayListener>();
    gdlink_register_class<GamepadListener>();
    gdlink_register_class<NearListener>();
    gdlink_register_class<PropertyListener>();
    gdlink_register_class<TransformListener>();
    gdlink_register_class<SignalListener>();
    gdlink_register_class<TouchListener>();
    gdlink_register_class<RadarListener>();
    gdlink_register_class<MovementListener>();
    gdlink_register_class<GravityListener>();
    gdlink_register_class<UIHoverListener>();
    gdlink_register_class<UIClickListener>();
    gdlink_register_class<InventoryListener>();

    // Gate Classes
    gdlink_register_class<AndGate>();
    gdlink_register_class<OrGate>();
    gdlink_register_class<XorGate>();
    gdlink_register_class<NandGate>();
    gdlink_register_class<NorGate>();
    gdlink_register_class<StateGate>();
    gdlink_register_class<GDScriptGate>();

    // Executor Classes
    gdlink_register_class<PrintExecutor>();
    gdlink_register_class<SceneExecutor>();
    gdlink_register_class<StateExecutor>();
    gdlink_register_class<VisibilityExecutor>();
    gdlink_register_class<ParticleExecutor>();
    gdlink_register_class<Motion2DExecutor>();
    gdlink_register_class<Motion3DExecutor>();
    gdlink_register_class<GravityExecutor>();
    gdlink_register_class<MouseExecutor>();
    gdlink_register_class<CursorExecutor>();
    gdlink_register_class<CameraExecutor>();
    gdlink_register_class<Transform3DExecutor>();
    gdlink_register_class<MathExecutor>();
    gdlink_register_class<MaterialExecutor>();
    gdlink_register_class<LightExecutor>();
    gdlink_register_class<SoundExecutor>();
    gdlink_register_class<AnimationExecutor>();
    gdlink_register_class<PropertyExecutor>();
    gdlink_register_class<EditObjectExecutor>();
    gdlink_register_class<LabelExecutor>();
    gdlink_register_class<RandomExecutor>();
    gdlink_register_class<SpriteExecutor>();
    gdlink_register_class<GameExecutor>();
    gdlink_register_class<InventoryExecutor>();
    gdlink_register_class<MessageExecutor>();
    gdlink_register_class<ParentExecutor>();
    gdlink_register_class<ServoExecutor>();
    ClassDB::register_internal_class<ProceduralMotionRig>();
    ClassDB::register_internal_class<ProceduralMotionCollide>();
    gdlink_register_class<ProceduralMotionExecutor>();
    gdlink_register_class<SpringBonesExecutor>();
    gdlink_register_class<SpringPivotExecutor>();
    ClassDB::register_internal_class<DynaBonesRig>();
    gdlink_register_class<DynaBonesExecutor>();
    gdlink_register_class<TrackToExecutor>();
    gdlink_register_class<ShaderExecutor>();
    gdlink_register_class<VibrationExecutor>();
    gdlink_register_class<GroupExecutor>();
    gdlink_register_class<PathExecutor>();
    gdlink_register_class<UISetPropertyExecutor>();
    gdlink_register_class<UIVisibilityExecutor>();
    gdlink_register_class<WindowExecutor>();
    gdlink_register_class<TimerExecutor>();
    gdlink_register_class<SignalExecutor>();
    gdlink_register_class<Transform2DExecutor>();
    gdlink_register_class<Vehicle3DExecutor>();
    gdlink_register_class<SpringArm3DExecutor>();
}

/**
 * Module termination
 * Cleanup when extension is unloaded
 */
void uninitialize_gdlink_module(ModuleInitializationLevel p_level) {
    if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) { return; }
    // Classes are automatically unregistered by Godot
    GDLinkRuntimeLook::release_statics();  // capture owner and the Escape registry
    GDLinkRuntime::release_statics();  // cached script / metadata references and the audio caches
    GDLinkRuntimeTick::release_statics();  // the tick's cached names and keys, the test motion hook
}

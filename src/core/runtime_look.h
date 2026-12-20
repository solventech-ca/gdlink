/**
 * The runtime's FPS / Mouse Look path, native.
 *
 * Static functions run on a runtime node (the native GDLinkRuntime node, which owns mouse_state):
 *
 *   on_input(rt, event)           per mouse-motion event: turn the look's parent (yaw) and pivot (pitch, clamped) by
 *                                 every registered axis profile, while the look is active and its activation holds
 *                                 (a mouse this look captured, or nobody known did, always looks; another
 *                                 controller's capture does not); Escape: release a captured mouse and every
 *                                 runtime's look. Mouse look stays paused in that scene until the next button
 *                                 press. Escape with a visible mouse can quit a demo / example / test scene.
 *   pre_init_for_state(rt, mask)  once per activation: configure the look from the state's Mouse Look / FPS Look
 *                                 executors (no listener chain needed), stopping once both axes are covered.
 *   execute_look(rt, brick)       one Mouse Look executor record: initialise if inactive, register its axis profiles
 *                                 (key "<brick id>:<axis>"), and capture / release the mouse per activation (hold modes
 *                                 set a 2-tick grace after capturing); a capture makes this runtime its owner.
 *   check_release(rt)             end of tick: a captured hold-mode look whose button is up releases (after the grace),
 *                                 if it owns the capture (or nobody does).
 *   deactivate(rt)                look off, axis cache and pivot cleared.
 *
 * The native Mouse executor's own look (Own Up / Follow Node Up yaw axes, gamepad look) is separate; it
 * sets mouse_state.fps_look_native so this path leaves that runtime's mouse alone.
 */

#ifndef GDLINK_RUNTIME_LOOK_H
#define GDLINK_RUNTIME_LOOK_H

#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/templates/vector.hpp>
#include <godot_cpp/variant/dictionary.hpp>

namespace godot {

class GDLinkRuntimeLook : public Object {
    GDCLASS(GDLinkRuntimeLook, Object)

    static Callable *quit_hook;
    static ObjectID mouse_mode_hook;
    static ObjectID paused_scene;
    static Vector<ObjectID> look_runtimes;  // runtimes whose look has initialised (Escape deactivates them all)

protected:
    static void _bind_methods();

public:
    static void on_input(Node *p_runtime, const Ref<InputEvent> &p_event);
    static void pre_init_for_state(Node *p_runtime, int64_t p_mask);
    // A Mouse executor in FPS Look or Mouse Look mode (the bricks pre_init_for_state starts).
    static bool is_look_executor(const Dictionary &p_brick);
    static void execute_look(Node *p_runtime, const Dictionary &p_executor);
    static void check_release(Node *p_runtime);
    static void deactivate(Node *p_runtime);
    static bool is_mouse_look_paused(Node *p_runtime);

    // Capture ownership: the runtime whose look captured the one mouse. Only it releases a hold capture and
    // only its look turns from the capture alone; other looks follow their own activation. No live owner (game code
    // captured, or the owner was freed): every active look treats the capture as its own.
    static ObjectID capture_owner;
    static bool may_drive_capture(Node *p_runtime);
    static void capture_mouse(Node *p_runtime);
    static void release_mouse(Node *p_runtime);
    static void register_look_runtime(Node *p_runtime);
    static int64_t get_capture_owner_id();  // 0 when none; tests and diagnostics
    static void release_statics();

    // Tests only: replaces the Escape-in-a-demo SceneTree.quit() (an invalid Callable restores it).
    static void set_quit_hook(const Callable &p_hook);
    // Tests only: an object with _mm_get() / _mm_set(mode) stands in for Input's mouse mode (null restores Input).
    // Headless Godot always reports a visible mouse; real OS capture is a GUI check.
    static void set_mouse_mode_hook(Object *p_hook);
    static int64_t get_mouse_mode();
    static Object *mouse_mode_hook_object() {
        return mouse_mode_hook.is_valid() ? ObjectDB::get_instance(mouse_mode_hook) : nullptr;
    }
};

}  // namespace godot

#endif  // GDLINK_RUNTIME_LOOK_H

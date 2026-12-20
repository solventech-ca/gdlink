/**
 * AnimationExecutor
 *
 * Controls AnimationPlayer nodes (keyframe animation).
 * Modes: Play, Play Backwards, Stop, Pause, Resume
 *
 * Finds AnimationPlayer via: named child > self > child search.
 * Configures loop mode on Animation resource before playback.
 */

#include "animation_executor.h"
#include "../core/brick_schema.h"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/animation_player.hpp>
#include <godot_cpp/classes/animation.hpp>
#include <godot_cpp/classes/animated_sprite2d.hpp>
#include <godot_cpp/classes/animated_sprite3d.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(AnimationExecutor) {
    s.id("animation")
            .name("Animation")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Visuals")
            .menu_slot(210)
            .icon("Animation");
    s.menu_tooltip("Plays, pauses, or stops an animation on an AnimationPlayer or AnimatedSprite2D.");
    s.prop_option("mode", "Play", { "Play", "Stop", "Pause", "Resume", "Play Backwards" })
            .label("Mode")
            .tooltip("Animation control operation");
    s.prop_string("animation_name", "")
            .label("Anim Name")
            .tooltip("Name of animation to play (e.g. 'walk', 'idle', 'jump')")
            .visible_if("mode", gdl_array({ "Play", "Play Backwards" }));
    s.prop_float("speed", 1.0)
            .label("Speed")
            .tooltip("Playback speed multiplier (0.5 = half speed, 2.0 = double speed)")
            .min(0.0)
            .max(10.0)
            .visible_if("mode", gdl_array({ "Play", "Play Backwards" }))
            .pack_group("spd");
    s.prop_float("blend_time", 0.1)
            .label("Blend (s)")
            .tooltip("Transition blend duration in seconds")
            .min(0.0)
            .max(2.0)
            .visible_if("mode", gdl_array({ "Play", "Play Backwards" }))
            .pack_group("spd");
    s.prop_bool("loop", false).label("Loop").tooltip("Loop animation indefinitely").visible_if("mode", "Play");
    s.prop_option("loop_mode", "Normal", { "Normal", "Ping-Pong" })
            .label("Loop Mode")
            .tooltip("Normal: Loop from start. Ping-Pong: Play forward then backward")
            .visible_if("loop", true)
            .visible_if("mode", "Play");
    s.prop_bool("from_end", false)
            .label("Reverse")
            .tooltip("Start playing from the end (for reverse animations)")
            .visible_if("mode", "Play");
    s.prop_bool("verbose", false).label("Verbose").tooltip("Log animation operation to console for debugging").hidden();
}

void AnimationExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &AnimationExecutor::execute);
}

AnimationExecutor::AnimationExecutor() { set_brick_type(TYPE_EXECUTOR); }

static AnimationPlayer *find_animation_player(Node *target) {
    // Priority 1: Direct named child "AnimationPlayer"
    Node *n = target->get_node_or_null(NodePath("AnimationPlayer"));
    if (n) {
        AnimationPlayer *ap = Object::cast_to<AnimationPlayer>(n);
        if (ap) return ap;
    }

    // Priority 2: Target itself is AnimationPlayer
    AnimationPlayer *self_ap = Object::cast_to<AnimationPlayer>(target);
    if (self_ap) return self_ap;

    // Priority 3: Search children
    for (int i = 0; i < target->get_child_count(); i++) {
        AnimationPlayer *ap = Object::cast_to<AnimationPlayer>(target->get_child(i));
        if (ap) return ap;
    }
    return nullptr;
}

void AnimationExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *target = runtime_node->get_parent();
    if (!target) return;

    Dictionary props = get_properties();
    String animation_name = props.get("animation_name", "").operator String();
    String mode = props.get("mode", "Play").operator String();
    double speed = (double)props.get("speed", 1.0);
    double blend_time = (double)props.get("blend_time", 0.1);
    bool loop = props.get("loop", false).operator bool();
    String loop_mode_str = props.get("loop_mode", "Normal").operator String();
    bool from_end = props.get("from_end", false).operator bool();
    bool verbose = props.get("verbose", false).operator bool();

    AnimationPlayer *anim_player = find_animation_player(target);

    // If target is AnimatedSprite, still try to find AnimationPlayer on its children
    if (!anim_player) {
        AnimatedSprite2D *as2d = Object::cast_to<AnimatedSprite2D>(target);
        AnimatedSprite3D *as3d = Object::cast_to<AnimatedSprite3D>(target);
        if (as2d || as3d) {
            for (int i = 0; i < target->get_child_count(); i++) {
                AnimationPlayer *ap = Object::cast_to<AnimationPlayer>(target->get_child(i));
                if (ap) {
                    anim_player = ap;
                    break;
                }
            }
        }
    }

    if (!anim_player) return;

    String label = String(get_name());

    if (mode == "Play") {
        if (animation_name.is_empty()) return;
        if (!anim_player->has_animation(animation_name)) return;

        // Configure loop mode on Animation resource
        Ref<Animation> anim = anim_player->get_animation(animation_name);
        if (anim.is_valid()) {
            if (loop_mode_str == "Ping-Pong") {
                anim->set_loop_mode(loop ? Animation::LOOP_PINGPONG : Animation::LOOP_NONE);
            } else {
                anim->set_loop_mode(loop ? Animation::LOOP_LINEAR : Animation::LOOP_NONE);
            }
        }

        if (from_end) {
            anim_player->play_backwards(animation_name, blend_time);
        } else {
            anim_player->play(animation_name, blend_time, speed);
        }

        if (verbose) {
            String loop_str = loop ? "true" : "false";
            UtilityFunctions::print(vformat(
                    "[Animation] %s | Play | anim=%s loop=%s spd=%.1f", label, animation_name, loop_str, speed));
        }
    } else if (mode == "Play Backwards") {
        if (animation_name.is_empty()) return;
        if (!anim_player->has_animation(animation_name)) return;
        anim_player->play_backwards(animation_name, blend_time);

        if (verbose) {
            UtilityFunctions::print(
                    vformat("[Animation] %s | Play Backwards | anim=%s spd=%.1f", label, animation_name, speed));
        }
    } else if (mode == "Stop") {
        anim_player->stop();
        if (verbose) { UtilityFunctions::print(vformat("[Animation] %s | Stop", label)); }
    } else if (mode == "Pause") {
        anim_player->pause();
        if (verbose) { UtilityFunctions::print(vformat("[Animation] %s | Pause", label)); }
    } else if (mode == "Resume") {
        // Resume playback from current position
        anim_player->play(StringName(), -1.0, 1.0, false);
        if (verbose) { UtilityFunctions::print(vformat("[Animation] %s | Resume", label)); }
    }
}

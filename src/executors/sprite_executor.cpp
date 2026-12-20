/**
 * SpriteExecutor
 *
 * Supports Sprite2D, AnimatedSprite2D, AnimatedSprite3D, and any CanvasItem.
 * Actions: Play Animation, Stop Animation, Pause, Resume,
 *          Set Frame, Next Frame, Previous Frame, Set Speed, Set Texture,
 *          Set Color, Blend Color, Set Alpha, Blend Alpha
 */

#include "sprite_executor.h"
#include "../core/brick_schema.h"
#include "../core/node_lookup.h"
#include "../core/path_policy.h"
#include "../core/runtime_tick.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/sprite2d.hpp>
#include <godot_cpp/classes/animated_sprite2d.hpp>
#include <godot_cpp/classes/animated_sprite3d.hpp>
#include <godot_cpp/classes/sprite_frames.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/classes/property_tweener.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include "executor_helpers.h"

using namespace godot;

GDLINK_BRICK_SCHEMA(SpriteExecutor) {
    s.id("sprite").name("Sprite").category(LogicBrick::TYPE_EXECUTOR).menu("Visuals").menu_slot(209).icon("Sprite2D");
    s.menu_tooltip("Changes a 2D sprite's texture, frame, tint, or opacity.");
    s.dimension("2D");
    s.prop_string("target_node", "")
            .label("Target Node")
            .tooltip("Name or path of Sprite node to control (empty = self)");
    s.prop_option("action", "Play Animation",
             { "Play Animation", "Stop Animation", "Pause", "Resume", "Set Frame", "Next Frame", "Previous Frame",
                     "Set Texture", "Set Speed", "Set Color", "Blend Color", "Set Alpha", "Blend Alpha" })
            .label("Action")
            .tooltip("Sprite operation to perform");
    s.prop_string("animation", "default")
            .label("Animation")
            .tooltip("[Play Animation] Animation name from SpriteFrames")
            .visible_if("action", "Play Animation");
    s.prop_bool("loop", true)
            .label("Loop")
            .tooltip("[Play Animation] Loop the animation")
            .visible_if("action", "Play Animation");
    s.prop_bool("autoplay", true)
            .label("Autoplay")
            .tooltip("[Play Animation] Start playing immediately")
            .visible_if("action", "Play Animation");
    s.prop_float("speed_scale", 1.0)
            .label("Speed")
            .tooltip("[Play Animation/Set Speed] Playback speed multiplier")
            .min(0.1)
            .max(10.0)
            .visible_if("action", gdl_array({ "Play Animation", "Set Speed" }))
            .pack_group("spd");
    s.prop_int("from_frame", 0)
            .label("From Frame")
            .tooltip("[Play Animation] Start from this frame index")
            .min(0)
            .max(100)
            .visible_if("action", "Play Animation")
            .pack_group("spd");
    s.prop_int("frame", 0).label("Frame").tooltip("[Set Frame] Target frame index").visible_if("action", "Set Frame");
    s.prop_string("texture_path", "")
            .label("Texture Path")
            .tooltip("[Set Texture] Path to texture resource (e.g., res://path/to/texture.png)")
            .visible_if("action", "Set Texture");
    s.prop("color_target", "color", Variant(Color(1.0, 1.0, 1.0, 1.0)))
            .label("Color")
            .tooltip("[Set/Blend Color] Target modulate color")
            .visible_if("action", gdl_array({ "Set Color", "Blend Color" }));
    s.prop_float("alpha_value", 1.0)
            .label("Alpha")
            .tooltip("[Set/Blend Alpha] Target alpha (0=transparent, 1=opaque)")
            .min(0.0)
            .max(1.0)
            .step(0.01)
            .visible_if("action", gdl_array({ "Set Alpha", "Blend Alpha" }));
    s.prop_float("blend_duration", 1.0)
            .label("Duration (s)")
            .tooltip("[Blend Color/Alpha] Tween duration in seconds")
            .min(0.01)
            .max(30.0)
            .step(0.05)
            .visible_if("action", gdl_array({ "Blend Color", "Blend Alpha" }));
    s.prop_option("trans_type", "Linear",
             { "Linear", "Sine", "Cubic", "Quad", "Quart", "Quint", "Expo", "Circ", "Bounce", "Back", "Spring",
                     "Elastic" })
            .label("Transition")
            .tooltip("[Blend Color/Alpha] Tween transition curve")
            .visible_if("action", gdl_array({ "Blend Color", "Blend Alpha" }))
            .pack_group("blend_ease");
    s.prop_option("tween_ease", "InOut", { "In", "Out", "InOut", "OutIn" })
            .label("Ease")
            .tooltip("[Blend Color/Alpha] Tween easing mode")
            .visible_if("action", gdl_array({ "Blend Color", "Blend Alpha" }))
            .pack_group("blend_ease");
    s.prop_bool("flip_h", false)
            .label("Flip H")
            .tooltip("Flip sprite horizontally. Can be bound to a Local/Global bool variable for facing logic.")
            .pack_group("flip")
            .hint("allow_vl", true);
    s.prop_bool("flip_v", false)
            .label("Flip V")
            .tooltip("Flip sprite vertically. Can be bound to a Local/Global bool variable for facing logic.")
            .pack_group("flip")
            .hint("allow_vl", true);
    s.prop("modulate", "color", Variant(Color(1.0, 1.0, 1.0, 1.0)))
            .label("Modulate")
            .tooltip("Tint applied on every run (prefer Set Color / Blend Color)")
            .hidden();
    s.prop_bool("verbose", false).label("Verbose").tooltip("Log color/blend operations for debugging").hidden();
    s.prop_bool("apply_flip_h", true)
            .label("Set Flip H")
            .tooltip("Write Flip H (off = keep the sprite's own setting)")
            .hidden();
    s.prop_bool("apply_flip_v", true)
            .label("Set Flip V")
            .tooltip("Write Flip V (off = keep the sprite's own setting)")
            .hidden();
}

void SpriteExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &SpriteExecutor::execute);
}

SpriteExecutor::SpriteExecutor() { set_brick_type(TYPE_EXECUTOR); }

SpriteExecutor::Action SpriteExecutor::action_of(const String &p_text) {
    if (action_known && p_text == action_text) return action_kind;
    const String &a = p_text;
    action_kind = a == "Play Animation" ? PLAY
            : a == "Stop Animation"     ? STOP
            : a == "Pause"              ? PAUSE
            : a == "Resume"             ? RESUME
            : a == "Set Frame"          ? SET_FRAME
            : a == "Next Frame"         ? NEXT_FRAME
            : a == "Previous Frame"     ? PREVIOUS_FRAME
            : a == "Set Texture"        ? SET_TEXTURE
            : a == "Set Speed"          ? SET_SPEED
            : a == "Set Color"          ? SET_COLOR
            : a == "Blend Color"        ? BLEND_COLOR
            : a == "Set Alpha"          ? SET_ALPHA
            : a == "Blend Alpha"        ? BLEND_ALPHA
            : a == "Loop"               ? LOOP
                                        : OTHER;
    action_text = p_text;
    action_known = true;
    return action_kind;
}

void SpriteExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *target = runtime_node->get_parent();
    if (!target) return;

    Dictionary props = LogicBrick::resolve_variable_bindings(runtime_node, get_properties(), this);
    const GDLinkTickKeys &k = GDLinkRuntimeTick::keys();

    String action_name = props.get(k.sp_action, "").operator String();
    if (action_name.is_empty()) { action_name = props.get(k.sp_mode, "Play Animation").operator String(); }
    Action action = action_of(action_name);

    // Backward compat: "Loop" → "Play Animation" with loop
    bool loop = props.get(k.sp_loop, true).operator bool();
    if (action == LOOP) {
        action = PLAY;
        loop = true;
    }

    String target_node_name = props.get(k.sp_target_node, "").operator String();

    // Resolve sprite node
    Node *sprite_node = target;
    if (!target_node_name.is_empty()) { sprite_node = NodeLookup::find_host_first(target_node_name, target); }
    if (!sprite_node) return;

    bool verbose = props.get(k.sp_verbose, false).operator bool();

    // ---- Color / Alpha blend actions (work on any CanvasItem) ----
    // These are handled before the Sprite2D type check because modulate
    // is a CanvasItem property available on Node2D, Control, Sprite2D, etc.
    if (action == SET_COLOR) {
        // Kill any in-flight Blend Color/Alpha tween so Set wins.
        const String meta_kill = "_sprite_color_tween";
        if (sprite_node->has_meta(meta_kill)) {
            Variant old_v = sprite_node->get_meta(meta_kill);
            if (old_v.get_type() == Variant::OBJECT) {
                Ref<Tween> old_tween = old_v;
                if (old_tween.is_valid()) old_tween->kill();
            }
            sprite_node->remove_meta(meta_kill);
        }
        Color c = props.get("color_target", Color(1, 1, 1, 1)).operator Color();
        sprite_node->set("modulate", c);
        if (verbose) { UtilityFunctions::print(vformat("[Sprite] %s | Set Color | color=%s", get_name(), c)); }
        return;
    } else if (action == BLEND_COLOR) {
        Color to_color = props.get("color_target", Color(1, 1, 1, 1)).operator Color();
        double duration = (double)props.get("blend_duration", 1.0);
        // Kill any active color tween on this node
        const String meta_key = "_sprite_color_tween";
        if (sprite_node->has_meta(meta_key)) {
            Variant old_v = sprite_node->get_meta(meta_key);
            if (old_v.get_type() == Variant::OBJECT) {
                Ref<Tween> old_tween = old_v;
                if (old_tween.is_valid()) old_tween->kill();
            }
            sprite_node->remove_meta(meta_key);
        }
        Ref<Tween> tween = runtime_node->create_tween();
        sprite_node->set_meta(meta_key, tween);
        tween->connect("finished", Callable(sprite_node, "remove_meta").bind(meta_key));
        const String trans_name = props.get("trans_type", "Linear").operator String();
        const String ease_name = props.get("tween_ease", "InOut").operator String();
        const Tween::TransitionType trans_type = gdlink::tween_transition_from_name(trans_name);
        const Tween::EaseType ease_type = gdlink::tween_ease_from_name(ease_name);
        tween->tween_property(sprite_node, NodePath("modulate"), to_color, duration)
                ->set_trans(trans_type)
                ->set_ease(ease_type);
        if (verbose) {
            UtilityFunctions::print(vformat("[Sprite] %s | Blend Color | to=%s dur=%.2fs trans=%s ease=%s", get_name(),
                    to_color, duration, trans_name, ease_name));
        }
        return;
    } else if (action == SET_ALPHA) {
        // Kill any in-flight Blend Color/Alpha tween so Set wins.
        const String meta_kill = "_sprite_color_tween";
        if (sprite_node->has_meta(meta_kill)) {
            Variant old_v = sprite_node->get_meta(meta_kill);
            if (old_v.get_type() == Variant::OBJECT) {
                Ref<Tween> old_tween = old_v;
                if (old_tween.is_valid()) old_tween->kill();
            }
            sprite_node->remove_meta(meta_kill);
        }
        double alpha = (double)props.get("alpha_value", 1.0);
        Color current_color = sprite_node->get("modulate").operator Color();
        current_color.a = (float)alpha;
        sprite_node->set("modulate", current_color);
        if (verbose) { UtilityFunctions::print(vformat("[Sprite] %s | Set Alpha | alpha=%.2f", get_name(), alpha)); }
        return;
    } else if (action == BLEND_ALPHA) {
        double alpha = (double)props.get("alpha_value", 1.0);
        Color current_color = sprite_node->get("modulate").operator Color();
        Color target_color = current_color;
        target_color.a = (float)alpha;
        double duration = (double)props.get("blend_duration", 1.0);
        const String meta_key = "_sprite_color_tween";
        if (sprite_node->has_meta(meta_key)) {
            Variant old_v = sprite_node->get_meta(meta_key);
            if (old_v.get_type() == Variant::OBJECT) {
                Ref<Tween> old_tween = old_v;
                if (old_tween.is_valid()) old_tween->kill();
            }
            sprite_node->remove_meta(meta_key);
        }
        Ref<Tween> tween = runtime_node->create_tween();
        sprite_node->set_meta(meta_key, tween);
        tween->connect("finished", Callable(sprite_node, "remove_meta").bind(meta_key));
        const String trans_name = props.get("trans_type", "Linear").operator String();
        const String ease_name = props.get("tween_ease", "InOut").operator String();
        const Tween::TransitionType trans_type = gdlink::tween_transition_from_name(trans_name);
        const Tween::EaseType ease_type = gdlink::tween_ease_from_name(ease_name);
        tween->tween_property(sprite_node, NodePath("modulate"), target_color, duration)
                ->set_trans(trans_type)
                ->set_ease(ease_type);
        if (verbose) {
            UtilityFunctions::print(vformat("[Sprite] %s | Blend Alpha | from=%.2f to=%.2f dur=%.2fs trans=%s",
                    get_name(), current_color.a, alpha, duration, trans_name));
        }
        return;
    }

    // Always-on tint.
    // The hidden field defaults to white and tools/older saves persist that default, so a
    // white value is "not set": applying it would undo an earlier Set Color / Set Alpha whenever a
    // later Set Frame / Set Texture runs on the same sprite. Only a real (non-white) tint applies.
    Variant modulate_val = props.get(k.sp_modulate, Variant());
    if (modulate_val.get_type() == Variant::COLOR && modulate_val.operator Color() != Color(1, 1, 1, 1)) {
        sprite_node->set(k.modulate_name, modulate_val);
    }

    // Apply flip properties
    // apply_flip_* off keeps the sprite's own flip.
    if (props.get(k.sp_apply_flip_h, true).operator bool())
        sprite_node->set(k.flip_h_name, props.get(k.sp_flip_h, false));
    if (props.get(k.sp_apply_flip_v, true).operator bool())
        sprite_node->set(k.flip_v_name, props.get(k.sp_flip_v, false));

    // Determine sprite type
    Sprite2D *sprite2d = Object::cast_to<Sprite2D>(sprite_node);
    AnimatedSprite2D *anim2d = Object::cast_to<AnimatedSprite2D>(sprite_node);
    AnimatedSprite3D *anim3d = Object::cast_to<AnimatedSprite3D>(sprite_node);

    // ---- Sprite2D actions ----
    if (sprite2d) {
        if (action == SET_FRAME) {
            int frame = (int)props.get("frame", 0);
            sprite2d->set_frame(frame);
        } else if (action == NEXT_FRAME) {
            int max_frames = sprite2d->get_hframes() * sprite2d->get_vframes();
            if (max_frames > 0) { sprite2d->set_frame((sprite2d->get_frame() + 1) % max_frames); }
        } else if (action == PREVIOUS_FRAME) {
            int max_frames = sprite2d->get_hframes() * sprite2d->get_vframes();
            if (max_frames > 0) { sprite2d->set_frame((sprite2d->get_frame() - 1 + max_frames) % max_frames); }
        } else if (action == SET_TEXTURE) {
            String tex_path = props.get("texture_path", "").operator String();
            if (!tex_path.is_empty()) {
                Ref<Texture2D> tex = GDLinkPathPolicy::load_resource(tex_path, "Sprite", "Texture2D");
                if (tex.is_valid()) { sprite2d->set_texture(tex); }
            }
        }
        return;
    }

    // ---- AnimatedSprite2D / AnimatedSprite3D actions ----
    // Use generic property access for shared API
    if (!anim2d && !anim3d) return;

    String anim_name = props.get(k.sp_animation, "default").operator String();
    if (anim_name.is_empty()) { anim_name = "default"; }
    double speed_scale = (double)props.get(k.sp_speed_scale, 1.0);

    // Get sprite_frames
    Ref<SpriteFrames> frames;
    if (anim2d) frames = anim2d->get_sprite_frames();
    if (anim3d) frames = anim3d->get_sprite_frames();

    if (action == PLAY) {
        if (frames.is_null()) return;

        // Set loop on the animation
        if (frames->has_animation(anim_name)) { frames->set_animation_loop(anim_name, loop); }

        // Set speed scale
        if (anim2d) anim2d->set_speed_scale(speed_scale);
        if (anim3d) anim3d->set_speed_scale(speed_scale);

        // Only restart if animation changed or not playing
        String current_anim;
        bool is_playing = false;
        if (anim2d) {
            current_anim = anim2d->get_animation();
            is_playing = anim2d->is_playing();
        }
        if (anim3d) {
            current_anim = anim3d->get_animation();
            is_playing = anim3d->is_playing();
        }

        if (current_anim != anim_name || !is_playing) {
            if (anim2d) anim2d->play(anim_name);
            if (anim3d) anim3d->play(anim_name);
        }
    } else if (action == STOP) {
        if (anim2d) anim2d->stop();
        if (anim3d) anim3d->stop();
    } else if (action == PAUSE) {
        // Store original speed, set to 0
        if (anim2d) {
            sprite_node->set_meta("_original_speed", anim2d->get_speed_scale());
            anim2d->set_speed_scale(0.0);
        }
        if (anim3d) {
            sprite_node->set_meta("_original_speed", anim3d->get_speed_scale());
            anim3d->set_speed_scale(0.0);
        }
    } else if (action == RESUME) {
        double orig = (double)sprite_node->get_meta("_original_speed", 1.0);
        if (anim2d) anim2d->set_speed_scale(orig);
        if (anim3d) anim3d->set_speed_scale(orig);
    } else if (action == SET_FRAME) {
        int frame = (int)props.get("frame", 0);
        if (anim2d) anim2d->set_frame(frame);
        if (anim3d) anim3d->set_frame(frame);
    } else if (action == NEXT_FRAME) {
        if (frames.is_valid()) {
            String cur_anim;
            int cur_frame = 0;
            if (anim2d) {
                cur_anim = anim2d->get_animation();
                cur_frame = anim2d->get_frame();
            }
            if (anim3d) {
                cur_anim = anim3d->get_animation();
                cur_frame = anim3d->get_frame();
            }
            int max_frames = frames->get_frame_count(cur_anim);
            if (max_frames > 0) {
                int next = (cur_frame + 1) % max_frames;
                if (anim2d) anim2d->set_frame(next);
                if (anim3d) anim3d->set_frame(next);
            }
        }
    } else if (action == PREVIOUS_FRAME) {
        if (frames.is_valid()) {
            String cur_anim;
            int cur_frame = 0;
            if (anim2d) {
                cur_anim = anim2d->get_animation();
                cur_frame = anim2d->get_frame();
            }
            if (anim3d) {
                cur_anim = anim3d->get_animation();
                cur_frame = anim3d->get_frame();
            }
            int max_frames = frames->get_frame_count(cur_anim);
            if (max_frames > 0) {
                int prev = (cur_frame - 1 + max_frames) % max_frames;
                if (anim2d) anim2d->set_frame(prev);
                if (anim3d) anim3d->set_frame(prev);
            }
        }
    } else if (action == SET_SPEED) {
        if (anim2d) anim2d->set_speed_scale(speed_scale);
        if (anim3d) anim3d->set_speed_scale(speed_scale);
    }
}

// Small helpers shared by several executors.

#ifndef GDLINK_EXECUTOR_HELPERS_H
#define GDLINK_EXECUTOR_HELPERS_H

#include "../core/node_lookup.h"

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/property_tweener.hpp>
#include <godot_cpp/classes/skeleton3d.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/node_path.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector3.hpp>

namespace godot {
namespace gdlink {

// A Vector3 from a saved value: Vector3, Vector2 (z = 0) or {x, y, z}; anything else is zero.
inline Vector3 vector3_from_value(const Variant &p_value) {
    switch (p_value.get_type()) {
        case Variant::VECTOR3: return p_value;
        case Variant::VECTOR2: {
            const Vector2 v = p_value;
            return Vector3(v.x, v.y, 0.0);
        }
        case Variant::DICTIONARY: {
            const Dictionary d = p_value;
            return Vector3((double)d.get("x", 0.0), (double)d.get("y", 0.0), (double)d.get("z", 0.0));
        }
        default: return Vector3();
    }
}

// The first Skeleton3D at or below p_node (depth first), or nullptr.
inline Skeleton3D *find_first_skeleton(Node *p_node) {
    if (!p_node) return nullptr;
    if (Skeleton3D *s = Object::cast_to<Skeleton3D>(p_node)) return s;
    for (int i = 0; i < p_node->get_child_count(false); i++) {
        if (Skeleton3D *s = find_first_skeleton(p_node->get_child(i, false))) return s;
    }
    return nullptr;
}

// One transform tween per node and meta key. The same brick re-triggering keeps its running tween (Animate wants
// single-tick triggers); a different brick takes over a finite running tween from where the node is now, so a quick
// key release levels a lean that is still tilting. Endless tweens (continuous spin, Ping-Pong) keep running.
// Returns whether p_owner_id may start a tween now.
inline bool claim_tween_slot(Node *p_node, const String &p_meta_key, int64_t p_owner_id) {
    if (!(p_node->has_meta(p_meta_key) && p_node->get_meta(p_meta_key).operator bool())) return true;
    Tween *running =
            Object::cast_to<Tween>(p_node->get_meta(p_meta_key + String("_ref"), Variant()).operator Object *());
    if (!running || !running->is_valid()) return true;  // stale guard: the tween is gone
    const int64_t running_owner = p_node->get_meta(p_meta_key + String("_owner"), 0).operator int64_t();
    if (running_owner == p_owner_id || running->get_loops_left() < 0) return false;
    running->kill();
    return true;
}

// Records p_tween as the node's running tween for p_meta_key. The guard clears when the tween finishes; the _ref and
// _owner entries may stay, and a finished tween is no longer valid, which claim_tween_slot treats as free.
inline void hold_tween_slot(Node *p_node, const String &p_meta_key, const Ref<Tween> &p_tween, int64_t p_owner_id) {
    p_node->set_meta(p_meta_key, true);
    p_node->set_meta(p_meta_key + String("_ref"), p_tween);
    p_node->set_meta(p_meta_key + String("_owner"), p_owner_id);
    p_tween->connect("finished", Callable(p_node, "remove_meta").bind(p_meta_key));
}

// Whether an axis option ("All", "X", "XY", ...) includes p_axis ("X", "Y" or "Z").
inline bool axes_include(const String &p_axes, const String &p_axis) {
    return p_axes == "All" || p_axes.contains(p_axis);
}

// The node a brick's "Acts On" field names. "" or "self" = the host; otherwise a path below the host ("Model",
// "Model/Head"), then a child with that name anywhere below the host, then the scene-wide lookup. nullptr if none.
inline Node *find_brick_target(Node *p_host, const String &p_id) {
    if (!p_host || p_id.is_empty() || p_id == "self") return p_host;
    Node *found = p_host->get_node_or_null(NodePath(p_id));
    if (!found) found = p_host->find_child(p_id, true, false);
    if (!found) found = NodeLookup::find_scene_first(p_id, p_host);
    return found;
}

// The tween transition and ease named by a brick's "Trans" and "Ease" options (Linear and InOut otherwise).
inline Tween::TransitionType tween_transition_from_name(const String &p_name) {
    static const struct {
        const char *name;
        Tween::TransitionType type;
    } names[] = {
        { "Sine", Tween::TRANS_SINE },
        { "Quint", Tween::TRANS_QUINT },
        { "Quart", Tween::TRANS_QUART },
        { "Quad", Tween::TRANS_QUAD },
        { "Expo", Tween::TRANS_EXPO },
        { "Elastic", Tween::TRANS_ELASTIC },
        { "Cubic", Tween::TRANS_CUBIC },
        { "Circ", Tween::TRANS_CIRC },
        { "Bounce", Tween::TRANS_BOUNCE },
        { "Back", Tween::TRANS_BACK },
        { "Spring", Tween::TRANS_SPRING },
    };
    for (const auto &n : names) {
        if (p_name == n.name) return n.type;
    }
    return Tween::TRANS_LINEAR;
}

inline Tween::EaseType tween_ease_from_name(const String &p_name) {
    if (p_name == "In") return Tween::EASE_IN;
    if (p_name == "Out") return Tween::EASE_OUT;
    if (p_name == "OutIn") return Tween::EASE_OUT_IN;
    return Tween::EASE_IN_OUT;
}

// One animated transform channel (location, rotation or scale): the property and its value now and at the end.
struct TweenChannel {
    bool enabled = false;
    NodePath property;
    Variant start;
    Variant end;
};

// Animate or Ping-Pong a node's transform channels in parallel. Ping-Pong returns to the start values and loops.
// p_spin_step: when not nil, the rotation channel turns by this much every cycle, forever (a continuous spin).
inline void tween_transform(const Ref<Tween> &p_tween, Node *p_target, bool p_ping_pong, double p_duration,
        Tween::TransitionType p_trans, Tween::EaseType p_ease, const TweenChannel &p_loc, const TweenChannel &p_rot,
        const TweenChannel &p_scale, const Variant &p_spin_step = Variant()) {
    const TweenChannel *channels[] = { &p_loc, &p_rot, &p_scale };
    p_tween->set_parallel(true);
    for (const TweenChannel *c : channels) {
        if (!c->enabled) continue;
        if (c == &p_rot && p_spin_step.get_type() != Variant::NIL) {
            // Relative per-cycle turn, so every loop adds another turn. Tweening to the absolute end value would
            // turn once: on the next loop the tweener re-reads the start (already at the end).
            p_tween->tween_property(p_target, c->property, p_spin_step, p_duration)
                    ->as_relative()
                    ->set_trans(p_trans)
                    ->set_ease(p_ease);
            p_tween->set_loops(0);
        } else {
            p_tween->tween_property(p_target, c->property, c->end, p_duration)->set_trans(p_trans)->set_ease(p_ease);
        }
    }
    if (!p_ping_pong) return;
    p_tween->chain()->set_parallel(true);
    for (const TweenChannel *c : channels) {
        if (c->enabled)
            p_tween->tween_property(p_target, c->property, c->start, p_duration)->set_trans(p_trans)->set_ease(p_ease);
    }
    p_tween->set_loops(0);
}

}  // namespace gdlink
}  // namespace godot

#endif  // GDLINK_EXECUTOR_HELPERS_H

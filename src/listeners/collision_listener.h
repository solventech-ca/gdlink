/**
 * CollisionListener
 *
 * Detects physics collisions with support for:
 * - RigidBody3D/2D (with contact monitor)
 * - Area3D/2D (overlapping bodies)
 * - CharacterBody3D/2D (slide collisions)
 * - Collision filtering: Any, Named, Group, Property
 * - Pulse mode (trigger on collision start only)
 *
 */

#ifndef COLLISION_LISTENER_H
#define COLLISION_LISTENER_H

#include "../core/logic_brick.h"
#include "../core/brick_config.h"

namespace godot {

// The Collision listener's properties parsed once (core/brick_config.h): it runs every tick on most physics objects.
struct CollisionConfig {
    enum Filter { ANY, OBJECT_NAME, GROUP, PROPERTY, OTHER };  // as FilterUtils::matches_filter reads collision_type
    String collision_type;  // as saved; "Any" when empty
    Filter filter = ANY;
    String target;
    StringName target_name;  // target as a node / group name
    bool target_prefix = false;  // Object Name ending in "*": names starting with the rest
    String target_prefix_text;
    String property_value;
    bool invert = false;
    bool pulse = false;
    bool expose_collision_data = false;
    bool expose_global = false;

    void parse(const Dictionary &p_props);
    bool matches(Node *p_body) const;
};

class CollisionListener : public LogicBrick {
    GDCLASS(CollisionListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    // State tracking
    bool was_colliding;
    bool contact_monitor_ready;
    // Cached game object (parent of runtime = grandparent of manager)
    Node *_cached_game_object;
    Node *_cached_runtime_node = nullptr;
    void ensure_contact_monitor(Node *parent_node);
    gdlink::BrickConfigCache<CollisionConfig> _config;
    // The kind of physics object evaluate() last looked at (the six kinds are separate classes), and which object.
    enum BodyKind {
        KIND_NONE,
        KIND_RIGID_3D,
        KIND_RIGID_2D,
        KIND_AREA_3D,
        KIND_AREA_2D,
        KIND_CHARACTER_3D,
        KIND_CHARACTER_2D
    };
    BodyKind _kind = KIND_NONE;
    uint64_t _kind_of = 0;

public:
    CollisionListener();

    // Core evaluation - takes the parent node to check collisions on
    bool evaluate(Node *parent_node);
    void reset_state();

    // Override from LogicBrick
    void _on_tick() override;
};

} // namespace godot

#endif // COLLISION_LISTENER_H

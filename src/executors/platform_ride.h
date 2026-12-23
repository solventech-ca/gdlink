// The moving platform under (or beside) a character, for logic ticks that are not one physics step long.
//
// Godot's move_and_slide() remembers which body it touched and, on the next move, carries the character with that
// body's velocity of that moment for one physics step. It keeps the body private. platform_after_move() finds the same
// contact right after the move, when nothing has moved since; ride_since_last_tick() then measures how far that body
// has really moved by the character's next tick, whatever moves it and in whatever order. Godot's rules hold: Platform
// Floor/Wall Layers, nothing once the platform is gone. A platform that cannot be told apart from another contact is
// not used at all.

#ifndef GDLINK_PLATFORM_RIDE_H
#define GDLINK_PLATFORM_RIDE_H

#include <godot_cpp/classes/character_body2d.hpp>
#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/kinematic_collision2d.hpp>
#include <godot_cpp/classes/kinematic_collision3d.hpp>
#include <godot_cpp/classes/physics_direct_body_state2d.hpp>
#include <godot_cpp/classes/physics_direct_body_state3d.hpp>
#include <godot_cpp/classes/physics_server2d.hpp>
#include <godot_cpp/classes/physics_server3d.hpp>
#include <godot_cpp/classes/physics_test_motion_parameters2d.hpp>
#include <godot_cpp/classes/physics_test_motion_parameters3d.hpp>
#include <godot_cpp/classes/physics_test_motion_result2d.hpp>
#include <godot_cpp/classes/physics_test_motion_result3d.hpp>
#include <godot_cpp/classes/static_body2d.hpp>
#include <godot_cpp/classes/static_body3d.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <unordered_map>

namespace godot {
namespace gdlink {

struct Ride2D {
    using Body = CharacterBody2D;
    using Vec = Vector2;
    using Server = PhysicsServer2D;
    using Parameters = PhysicsTestMotionParameters2D;
    using Result = PhysicsTestMotionResult2D;
    static constexpr int MAX_CONTACTS = 1;

    static int contacts(const Ref<KinematicCollision2D> &) { return 1; }
    static Vec normal(const Ref<KinematicCollision2D> &p_hit, int) { return p_hit->get_normal(); }
    static Vec velocity(const Ref<KinematicCollision2D> &p_hit, int) { return p_hit->get_collider_velocity(); }
    static RID rid(const Ref<KinematicCollision2D> &p_hit, int) { return p_hit->get_collider_rid(); }
    static uint64_t id(const Ref<KinematicCollision2D> &p_hit, int) { return p_hit->get_collider_id(); }

    static int contacts(const Ref<Result> &) { return 1; }
    static Vec normal(const Ref<Result> &p_hit, int) { return p_hit->get_collision_normal(); }
    static Vec velocity(const Ref<Result> &p_hit, int) { return p_hit->get_collider_velocity(); }
    static RID rid(const Ref<Result> &p_hit, int) { return p_hit->get_collider_rid(); }
    static uint64_t id(const Ref<Result> &p_hit, int) { return p_hit->get_collider_id(); }

    static Transform2D transform(const Transform3D &p_t) {
        const Vector3 x = p_t.basis.get_column(0);
        const Vector3 y = p_t.basis.get_column(1);
        return Transform2D(x.x, x.y, y.x, y.y, p_t.origin.x, p_t.origin.y);
    }
    static Transform3D stored(const Transform2D &p_t) {
        return Transform3D(Basis(Vector3(p_t[0].x, p_t[0].y, 0), Vector3(p_t[1].x, p_t[1].y, 0), Vector3(0, 0, 1)),
                Vector3(p_t[2].x, p_t[2].y, 0));
    }
    static Vec from_vector3(const Vector3 &p_v) { return Vec(p_v.x, p_v.y); }
    // The conveyor-belt velocity set on a moving body, at p_place from its origin.
    static Vec belt_velocity(uint64_t p_collider, const Vec &p_place) {
        const StaticBody2D *body = Object::cast_to<StaticBody2D>(ObjectDB::get_instance(p_collider));
        if (!body) return Vec();
        const double turn = body->get_constant_angular_velocity();
        return body->get_constant_linear_velocity() + Vec(-p_place.y, p_place.x) * turn;
    }

    static void allow_contacts(const Ref<Parameters> &) {}
    static Vec unlocked(const Body *, const Vec &p_travel) { return p_travel; }
};

struct Ride3D {
    using Body = CharacterBody3D;
    using Vec = Vector3;
    using Server = PhysicsServer3D;
    using Parameters = PhysicsTestMotionParameters3D;
    using Result = PhysicsTestMotionResult3D;
    static constexpr int MAX_CONTACTS = 6;

    static int contacts(const Ref<KinematicCollision3D> &p_hit) { return p_hit->get_collision_count(); }
    static Vec normal(const Ref<KinematicCollision3D> &p_hit, int p_i) { return p_hit->get_normal(p_i); }
    static Vec velocity(const Ref<KinematicCollision3D> &p_hit, int p_i) { return p_hit->get_collider_velocity(p_i); }
    static RID rid(const Ref<KinematicCollision3D> &p_hit, int p_i) { return p_hit->get_collider_rid(p_i); }
    static uint64_t id(const Ref<KinematicCollision3D> &p_hit, int p_i) { return p_hit->get_collider_id(p_i); }

    static int contacts(const Ref<Result> &p_hit) { return p_hit->get_collision_count(); }
    static Vec normal(const Ref<Result> &p_hit, int p_i) { return p_hit->get_collision_normal(p_i); }
    static Vec velocity(const Ref<Result> &p_hit, int p_i) { return p_hit->get_collider_velocity(p_i); }
    static RID rid(const Ref<Result> &p_hit, int p_i) { return p_hit->get_collider_rid(p_i); }
    static uint64_t id(const Ref<Result> &p_hit, int p_i) { return p_hit->get_collider_id(p_i); }

    static Transform3D transform(const Transform3D &p_t) { return p_t; }
    static Transform3D stored(const Transform3D &p_t) { return p_t; }
    static Vec from_vector3(const Vector3 &p_v) { return p_v; }
    static Vec belt_velocity(uint64_t p_collider, const Vec &p_place) {
        const StaticBody3D *body = Object::cast_to<StaticBody3D>(ObjectDB::get_instance(p_collider));
        if (!body) return Vec();
        return body->get_constant_linear_velocity() + body->get_constant_angular_velocity().cross(p_place);
    }

    static void allow_contacts(const Ref<Parameters> &p_parameters) { p_parameters->set_max_collisions(MAX_CONTACTS); }
    static Vec unlocked(const Body *p_body, Vec p_travel) {
        for (int i = 0; i < 3; i++) {
            if (p_body->get_axis_lock((PhysicsServer3D::BodyAxis)(1 << i))) p_travel[i] = 0.0;
        }
        return p_travel;
    }
};

inline Ride2D ride_traits(const CharacterBody2D *) { return Ride2D(); }
inline Ride3D ride_traits(const CharacterBody3D *) { return Ride3D(); }

struct Platform {
    RID rid;
    uint64_t collider_id = 0;
    bool carries = false;  // its layer is one of the character's Platform Floor/Wall Layers
    // What the character reported when the platform was found: another move since then makes this record worthless.
    Vector3 seen_velocity;
    Vector3 seen_normal;
    // Where it was then, and how it moved between the character's last two ticks.
    Transform3D seen_transform;
    int64_t seen_frame = -1;
    Vector3 moved;
    Vector3 velocity;
    int64_t steps = 0;
};

inline Vector3 as_vector3(const Vector2 &p_v) { return Vector3(p_v.x, p_v.y, 0.0); }
inline Vector3 as_vector3(const Vector3 &p_v) { return p_v; }

template <typename Body> inline auto support_normal(const Body *p_body) {
    return p_body->is_on_floor() ? p_body->get_floor_normal() : p_body->get_wall_normal();
}

// The contact Godot's last move_and_slide() took as the platform: same surface normal, same collider velocity.
template <typename Body> inline Platform platform_after_move(Body *p_body) {
    using Traits = decltype(ride_traits(p_body));
    using Vec = typename Traits::Vec;
    Platform found;
    if (!p_body->is_on_floor() && !p_body->is_on_wall()) return found;
    const Vec normal = support_normal(p_body);
    const Vec velocity = p_body->get_platform_velocity();
    const uint32_t layers =
            p_body->is_on_floor() ? p_body->get_platform_floor_layers() : p_body->get_platform_wall_layers();
    bool ambiguous = false;

    const auto consider = [&](const auto &p_hit) {
        for (int i = 0; i < Traits::contacts(p_hit); i++) {
            const RID rid = Traits::rid(p_hit, i);
            if (!rid.is_valid() || (found.rid.is_valid() && rid == found.rid)) continue;
            if (!Traits::normal(p_hit, i).is_equal_approx(normal)) continue;
            if (!Traits::velocity(p_hit, i).is_equal_approx(velocity)) continue;
            const bool carries = (Traits::Server::get_singleton()->body_get_collision_layer(rid) & layers) != 0;
            if (found.rid.is_valid()) {
                ambiguous = ambiguous || carries != found.carries;
                continue;
            }
            found.rid = rid;
            found.collider_id = Traits::id(p_hit, i);
            found.carries = carries;
        }
    };

    // The last contact wins in Godot, so look backwards.
    for (int i = p_body->get_slide_collision_count() - 1; i >= 0; i--) {
        const auto hit = p_body->get_slide_collision(i);
        if (hit.is_valid()) consider(hit);
    }
    if (!found.rid.is_valid()) {
        // Floor snapping sets the platform without reporting a slide collision: repeat its short test.
        Ref<typename Traits::Parameters> parameters;
        parameters.instantiate();
        parameters->set_from(p_body->get_global_transform());
        parameters->set_motion(
                -normal * MAX((double)p_body->get_floor_snap_length(), (double)p_body->get_safe_margin()));
        parameters->set_margin(p_body->get_safe_margin());
        parameters->set_recovery_as_collision_enabled(true);
        parameters->set_collide_separation_ray_enabled(true);
        Traits::allow_contacts(parameters);
        Ref<typename Traits::Result> result;
        result.instantiate();
        if (Traits::Server::get_singleton()->body_test_motion(p_body->get_rid(), parameters, result)) consider(result);
    }
    if (ambiguous) return Platform();
    found.seen_velocity = as_vector3(velocity);
    found.seen_normal = as_vector3(normal);
    return found;
}

// One record per character that moves with ticks of another length than a physics step (main thread only).
inline std::unordered_map<uint64_t, Platform> &ridden_platforms() {
    static std::unordered_map<uint64_t, Platform> platforms;
    return platforms;
}

// After the move. p_before: the platform before it.
template <typename Body> inline void remember_platform(Body *p_body, const Platform &p_before) {
    using Traits = decltype(ride_traits(p_body));
    auto &platforms = ridden_platforms();
    const uint64_t key = p_body->get_instance_id();
    if (platforms.size() >= 256 && platforms.find(key) == platforms.end()) {
        for (auto it = platforms.begin(); it != platforms.end();) {
            it = ObjectDB::get_instance(it->first) ? std::next(it) : platforms.erase(it);
        }
    }
    Platform now = platform_after_move(p_body);
    if (now.rid.is_valid()) {
        if (auto *state = Traits::Server::get_singleton()->body_get_direct_state(now.rid)) {
            now.seen_transform = Traits::stored(state->get_transform());
            now.seen_frame = (int64_t)Engine::get_singleton()->get_physics_frames();
        }
        if (now.rid == p_before.rid) {
            now.moved = p_before.moved;
            now.velocity = p_before.velocity;
            now.steps = p_before.steps;
        }
    }
    platforms[key] = now;
}

// The platform the next move_and_slide() will carry this body with.
template <typename Body> inline Platform current_platform(Body *p_body) {
    if (!p_body->is_on_floor() && !p_body->is_on_wall()) return Platform();
    const auto &platforms = ridden_platforms();
    const auto known = platforms.find(p_body->get_instance_id());
    if (known != platforms.end() && known->second.seen_velocity == as_vector3(p_body->get_platform_velocity()) &&
            known->second.seen_normal == as_vector3(support_normal(p_body))) {
        return known->second;
    }
    return platform_after_move(p_body);  // first move of this kind, or something else moved the body since
}

inline bool platform_carries_now(const Platform &p_platform) {
    return p_platform.rid.is_valid() && p_platform.carries &&
            (p_platform.collider_id == 0 || ObjectDB::get_instance(p_platform.collider_id));
}

// Its velocity at the body's place, as Godot reads it at the start of move_and_slide().
template <typename Body> inline auto platform_velocity_now(Body *p_body, const Platform &p_platform) {
    using Traits = decltype(ride_traits(p_body));
    using Vec = typename Traits::Vec;
    if (!platform_carries_now(p_platform)) return Vec();
    auto *state = Traits::Server::get_singleton()->body_get_direct_state(p_platform.rid);
    if (!state) return Vec();
    return state->get_velocity_at_local_position(p_body->get_global_position() - state->get_transform().get_origin());
}

// Where the platform took the body since the character's last tick, and its speed there. The platform's own movement is
// compared, not its velocity: GDLink's Path and Motion bricks move a platform once per logic tick, so with two physics
// steps per tick Godot reports twice the speed in one step and none in the next.
template <typename Body> struct Ride {
    using Vec = typename decltype(ride_traits((Body *)nullptr))::Vec;
    Vec travel;  // over the whole tick
    Vec velocity;  // given to a character that leaves
};

template <typename Body>
inline Ride<Body> ride_since_last_tick(Body *p_body, Platform &r_platform, double p_tick_delta) {
    using Traits = decltype(ride_traits(p_body));
    using Vec = typename Traits::Vec;
    Ride<Body> ride;
    const Vec live = platform_velocity_now(p_body, r_platform);
    ride.travel = live * p_tick_delta;
    ride.velocity = live;
    if (!platform_carries_now(r_platform)) return ride;
    auto *server = Traits::Server::get_singleton();
    // A body that does not move by itself (a conveyor belt) only has the velocity it reports.
    if (server->body_get_mode(r_platform.rid) == Traits::Server::BODY_MODE_STATIC) return ride;
    auto *state = server->body_get_direct_state(r_platform.rid);
    if (!state) return ride;

    const double step = MAX(p_body->get_physics_process_delta_time(), 1e-6);
    const int64_t frame = (int64_t)Engine::get_singleton()->get_physics_frames();
    const int64_t steps = frame - r_platform.seen_frame;
    // Not seen on the last tick: it has only just been touched, or the character's logic was paused.
    if (r_platform.seen_frame < 0 || steps > (int64_t)Math::ceil(p_tick_delta / step - 1e-3) + 1) return ride;

    const Vec place = p_body->get_global_position();
    const Vec belt = Traits::belt_velocity(r_platform.collider_id, place - state->get_transform().get_origin());
    const Vec moved =
            state->get_transform().xform(Traits::transform(r_platform.seen_transform).affine_inverse().xform(place)) -
            place;
    ride.travel = moved + belt * p_tick_delta;
    if (steps > 0) {
        // The gaps between ticks alternate when a tick is not a whole number of steps: average over two of them.
        const double ratio = p_tick_delta / step;
        const bool uneven = ratio > 1.0 && Math::abs(ratio - Math::round(ratio)) > 1e-3 && r_platform.steps > 0;
        const Vec distance = uneven ? moved + Traits::from_vector3(r_platform.moved) : moved;
        r_platform.velocity = as_vector3(distance / ((steps + (uneven ? r_platform.steps : 0)) * step));
        r_platform.moved = as_vector3(moved);
        r_platform.steps = steps;
    }
    ride.velocity = Traits::from_vector3(r_platform.velocity) + belt;
    return ride;
}

// Moves the body by p_travel, stopped by everything but the platform.
template <typename Body, typename Vec>
inline void ride_platform(Body *p_body, const Platform &p_platform, const Vec &p_travel) {
    using Traits = decltype(ride_traits(p_body));
    if (p_travel.is_zero_approx()) return;
    Ref<typename Traits::Parameters> parameters;
    parameters.instantiate();
    parameters->set_from(p_body->get_global_transform());
    parameters->set_motion(p_travel);
    parameters->set_margin(p_body->get_safe_margin());
    parameters->set_recovery_as_collision_enabled(true);
    TypedArray<RID> bodies;
    bodies.push_back(p_platform.rid);
    parameters->set_exclude_bodies(bodies);
    if (p_platform.collider_id != 0) {
        TypedArray<int> objects;
        objects.push_back(p_platform.collider_id);
        parameters->set_exclude_objects(objects);
    }
    Ref<typename Traits::Result> result;
    result.instantiate();
    Traits::Server::get_singleton()->body_test_motion(p_body->get_rid(), parameters, result);
    p_body->set_global_position(p_body->get_global_position() + Traits::unlocked(p_body, result->get_travel()));
}

}  // namespace gdlink
}  // namespace godot

#endif  // GDLINK_PLATFORM_RIDE_H

#ifndef DYNABONES_EXECUTOR_H
#define DYNABONES_EXECUTOR_H

#include "../core/logic_brick.h"

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/skeleton3d.hpp>
#include <godot_cpp/classes/skeleton_modifier3d.hpp>
#include <godot_cpp/classes/sphere_shape3d.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <vector>

namespace godot {

// DynaBone(s) (wiggle/spring bones, single or chains, with collisions): GDLink's own
// secondary-motion simulation. One brick = one chain (root bone .. end bone, or a single bone); every chain on a
// skeleton is simulated by one internal DynaBonesRig that runs after animation, IK and ProcMo, and
// collides with the physics world.
class DynaBonesRig : public SkeletonModifier3D {
    GDCLASS(DynaBonesRig, SkeletonModifier3D)

protected:
    static void _bind_methods() {}

public:
    struct Chain {
        String key;                     // owning brick's name
        Node3D *host = nullptr;
        Dictionary settings;
        std::vector<int> bones;         // root .. end
        double tip_local = 0.1;         // last segment, skeleton units along the end bone's +Y
        std::vector<Vector3> pos, prev; // particles (world): joints then the tip
        std::vector<double> seg;        // world segment lengths
        bool enabled = true;
        bool valid = false;             // particles initialised
        Vector3 last_root;
        Vector3 pending_dv;             // impulse waiting for the next pass (m/s)
        Vector3 wind;
        double wind_until = -1.0;
        double clock = 0.0;
        double time_debt = 0.0;         // frame time not yet simulated (fixed internal step)
        int touching = 0;
        double tip_speed = 0.0;
        Ref<SphereShape3D> shape;
    };
    std::vector<Chain> chains;

    Chain *find_chain(const String &p_key);
    void reset_chain(Chain &c);
    void _process_modification_with_delta(double p_delta) override;

private:
    void animated_positions(Skeleton3D *sk, const Chain &c, std::vector<Vector3> &r_out) const;
    void step_chain(Chain &c, const std::vector<Vector3> &anim, double h, const Vector3 &root_now);
    bool collide(Chain &c, int k, const Vector3 &from, double radius, double frames = 1.0);
    void collide_segments(Chain &c, const std::vector<Vector3> &start, double radius);
    Vector3 game_gravity(const Chain &c) const;
    void write_bones(Skeleton3D *sk, Chain &c);
    void expose(Chain &c);
};

// The brick: sets up / tunes its chain and fires Impulse, Wind, Enable, Disable, Reset.
class DynaBonesExecutor : public LogicBrick {
    GDCLASS(DynaBonesExecutor, LogicBrick)

protected:
    static void _bind_methods();

private:
    String warned;

public:
    DynaBonesExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // DYNABONES_EXECUTOR_H

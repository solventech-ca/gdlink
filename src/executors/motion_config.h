// Motion2D / Motion3D typed config: the brick's properties parsed once (see core/brick_config.h).

#ifndef GDLINK_MOTION_CONFIG_H
#define GDLINK_MOTION_CONFIG_H

#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector3.hpp>

namespace godot {
namespace gdlink {

// "Physics Mode". Read from "mode" (older name) or "physics_mode"; any text containing Force / Velocity / Character
// picks that mode, anything else is Simple.
enum MotionPhysics { MOTION_SIMPLE = 0, MOTION_FORCE = 1, MOTION_VELOCITY = 2, MOTION_CHARACTER = 3 };
// "Mode" / "Type". The values are stored in the 2D character accumulator ("motion_type"), so they stay fixed.
enum MotionKind { MOTION_MOVE = 0, MOTION_ROTATE = 1, MOTION_TOP_DOWN = 2 };

// A direction from a saved value: Vector3, Vector2 (z = 0), {x, y, z}, or text "Vector3(1, 2, 3)" / "1, 2".
// Returns false for anything else.
inline bool parse_motion_vector(const Variant &p_value, Vector3 &r_vector) {
    switch (p_value.get_type()) {
        case Variant::VECTOR3: r_vector = p_value; return true;
        case Variant::VECTOR2: {
            const Vector2 v = p_value;
            r_vector = Vector3(v.x, v.y, 0.0);
            return true;
        }
        case Variant::DICTIONARY: {
            const Dictionary d = p_value;
            r_vector = Vector3((double)d.get("x", 0.0), (double)d.get("y", 0.0), (double)d.get("z", 0.0));
            return true;
        }
        case Variant::STRING: {
            String s = p_value.operator String();
            s = s.replace("Vector3", "").replace("Vector2", "").replace("(", "").replace(")", "");
            const PackedStringArray p = s.split(",");
            if (p.size() >= 3) {
                r_vector = Vector3(p[0].to_float(), p[1].to_float(), p[2].to_float());
                return true;
            }
            if (p.size() >= 2) {
                r_vector = Vector3(p[0].to_float(), p[1].to_float(), 0.0);
                return true;
            }
            return false;
        }
        default: return false;
    }
}

// The defaults that differ between the 2D and 3D brick.
struct MotionDefaults {
    double speed;
    bool use_local_space;
    double jump_force;
    bool is_3d;  // 3D: a missing direction is forward (move) or up (rotate); 2D: zero
};

inline constexpr MotionDefaults MOTION_2D_DEFAULTS = { 100.0, false, 400.0, false };
inline constexpr MotionDefaults MOTION_3D_DEFAULTS = { 1.0, true, 6.0, true };

struct MotionConfig {
    MotionPhysics physics = MOTION_SIMPLE;
    MotionKind kind = MOTION_MOVE;

    Vector3 vector;
    double speed = 0.0;
    bool use_local = false;

    bool clamp_input = true;
    bool normalize_diagonal = true;
    double diagonal_factor = 1.0;  // clamped to 0..1

    Vector3 force;   // Force mode: an explicit force (zero = vector * speed * mass)
    Vector3 torque;  // Force mode, rotate: an explicit torque (2D uses z)

    int max_jumps = 1;  // at least 1
    int64_t max_jumps_saved = 1;  // as saved (the verbose log shows it)
    double jump_force = 0.0;
    double jump_cooldown = 0.05;
    bool character_add = false;
    bool character_jump = false;

    // 3D Character: "Gravity Relative" surface mode.
    bool surface_relative = false;
    bool align_to_surface = true;
    double align_time = 0.15;

    bool verbose = false;

    // Physics Mode and Mode.
    void parse_modes(const Dictionary &p_props) {
        const String mode = p_props.get("mode", p_props.get("physics_mode", String("Simple Move"))).operator String();
        if (mode.contains("Force"))
            physics = MOTION_FORCE;
        else if (mode.contains("Velocity"))
            physics = MOTION_VELOCITY;
        else if (mode.contains("Character"))
            physics = MOTION_CHARACTER;
        else
            physics = MOTION_SIMPLE;

        const String type = p_props.get("motion_type", String("move")).operator String();
        if (type == "rotate")
            kind = MOTION_ROTATE;
        else if (type == "Top-Down")
            kind = MOTION_TOP_DOWN;
        else
            kind = MOTION_MOVE;
    }

    // Every other field (after parse_modes: the 3D default direction depends on the Mode).
    void parse_values(const Dictionary &p_props, const MotionDefaults &p_defaults) {
        if (!parse_motion_vector(p_props.get("vector", Variant()), vector)) {
            vector = !p_defaults.is_3d ? Vector3() : (kind == MOTION_MOVE ? Vector3(0, 0, -1) : Vector3(0, 1, 0));
        }
        speed = (double)p_props.get("speed", p_defaults.speed);
        use_local = (bool)p_props.get("use_local_space", p_defaults.use_local_space);

        clamp_input = (bool)p_props.get("clamp_input", true);
        normalize_diagonal = (bool)p_props.get("normalize_diagonal_speed", true);
        diagonal_factor = CLAMP((double)p_props.get("diagonal_speed_factor", 1.0), 0.0, 1.0);

        force = p_props.get("force", Vector3()).operator Vector3();
        torque = p_props.get("torque", Vector3()).operator Vector3();

        max_jumps_saved = (int64_t)p_props.get("max_jumps", 1);
        max_jumps = MAX((int)max_jumps_saved, 1);
        jump_force = (double)p_props.get("jump_force", p_defaults.jump_force);
        jump_cooldown = (double)p_props.get("jump_cooldown", 0.05);
        character_add = (bool)p_props.get("character_add", false);
        character_jump = (bool)p_props.get("character_jump", false);

        surface_relative = p_props.get("surface_mode", "World").operator String() == "Gravity Relative";
        align_to_surface = (bool)p_props.get("align_to_surface", true);
        align_time = (double)p_props.get("align_time", 0.15);

        verbose = (bool)p_props.get("verbose", false);
    }
};

struct Motion2DConfig : MotionConfig {
    void parse(const Dictionary &p_props) {
        parse_modes(p_props);
        parse_values(p_props, MOTION_2D_DEFAULTS);
    }
};

struct Motion3DConfig : MotionConfig {
    void parse(const Dictionary &p_props) {
        parse_modes(p_props);
        parse_values(p_props, MOTION_3D_DEFAULTS);
    }
};

} // namespace gdlink
} // namespace godot

#endif // GDLINK_MOTION_CONFIG_H

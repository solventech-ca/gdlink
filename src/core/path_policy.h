#ifndef GDLINK_PATH_POLICY_H
#define GDLINK_PATH_POLICY_H

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

namespace godot {

/**
 * GDLinkPathPolicy - the one place that decides which file paths bricks may use.
 *
 * Saves (Game executor save/load/delete): only inside user://. A relative path resolves under user://.
 *   Refused: res://, any other scheme, absolute OS paths (C:/..., /..., //server/...), ':' inside a segment,
 *   and any path whose ".." segments climb above user://.
 * Scripts (GDScript gate, Script Path mode): only project files res://**.gd.
 *   Refused: user://, any other scheme, absolute OS paths, other extensions, ".." escaping res://.
 * Resources a brick loads by path (scenes, sounds, textures, meshes, shaders, icons, cursors): only project files,
 *   res://... or a uid:// that names one. user:// is refused: a scene or resource there can carry a script, and a
 *   path can reach a brick from a variable, which a save file or a player may have set.
 *
 * Both normalise first: backslashes become '/', empty and "." segments are dropped, ".." is resolved, then the
 * containment check runs on the result. This is a path rule, not a sandbox: a project script that is allowed to run
 * still has full Godot capabilities, and symbolic links inside user:// or the project are not resolved here.
 *
 * Static methods are bound for tests: normalize_save_path() / normalize_script_path() return
 * {"ok": bool, "path": String, "error": String}.
 */
class GDLinkPathPolicy : public Object {
    GDCLASS(GDLinkPathPolicy, Object)

protected:
    static void _bind_methods();

public:
    // Returns true and the normalised path, or false and a short reason.
    static bool resolve_save_path(const String &p_raw, String &r_path, String &r_error);
    static bool resolve_script_path(const String &p_raw, String &r_path, String &r_error);
    static bool resolve_resource_path(const String &p_raw, String &r_path, String &r_error);

    // Load a resource a brick names by path, applying the resource rule. Refused or missing paths return null; a
    // refusal is reported through warn_once under `p_context` (e.g. "Sound").
    static Ref<Resource> load_resource(
            const String &p_raw, const String &p_context, const String &p_type_hint = String());

    // Push one warning per distinct (context, path) pair, at most 32 distinct pairs per run, then stay quiet.
    static void warn_once(const String &p_context, const String &p_path, const String &p_error);

    static Dictionary normalize_save_path(const String &p_raw);
    static Dictionary normalize_script_path(const String &p_raw);
    static Dictionary normalize_resource_path(const String &p_raw);
};

} // namespace godot

#endif // GDLINK_PATH_POLICY_H

#include "path_policy.h"

#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/resource_uid.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <set>
#include <string>

using namespace godot;

namespace {

constexpr const char *USER_PREFIX = "user://";
constexpr const char *RES_PREFIX = "res://";
constexpr size_t MAX_WARNED = 32;

bool has_scheme(const String &p) {
    // "<letters>://" anywhere at the start, e.g. res://, user://, file://, http://.
    int sep = p.find("://");
    if (sep <= 0) { return false; }
    for (int i = 0; i < sep; i++) {
        char32_t c = p[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) { return false; }
    }
    return true;
}

bool is_os_absolute(const String &p) {
    if (p.begins_with("/")) {
        return true;  // POSIX absolute, and "//server/share" (UNC after backslash conversion)
    }
    if (p.length() >= 2 && p[1] == ':') {
        return true;  // "C:", "C:/..." and drive-relative "C:foo"
    }
    return false;
}

// Normalise the part after the scheme. Returns false if ".." climbs above the root or a segment holds ':'.
bool normalise_segments(const String &p_rest, String &r_out, String &r_error) {
    PackedStringArray parts = p_rest.split("/", false);
    PackedStringArray kept;
    for (int i = 0; i < parts.size(); i++) {
        const String &seg = parts[i];
        if (seg.is_empty() || seg == ".") { continue; }
        if (seg == "..") {
            if (kept.is_empty()) {
                r_error = "path climbs above its root";
                return false;
            }
            kept.remove_at(kept.size() - 1);
            continue;
        }
        if (seg.contains(":")) {
            r_error = "':' is not allowed in a path segment";
            return false;
        }
        kept.push_back(seg);
    }
    r_out = String("/").join(kept);
    return true;
}

} // namespace

void GDLinkPathPolicy::_bind_methods() {
    ClassDB::bind_static_method(
            "GDLinkPathPolicy", D_METHOD("normalize_save_path", "path"), &GDLinkPathPolicy::normalize_save_path);
    ClassDB::bind_static_method(
            "GDLinkPathPolicy", D_METHOD("normalize_script_path", "path"), &GDLinkPathPolicy::normalize_script_path);
    ClassDB::bind_static_method("GDLinkPathPolicy", D_METHOD("normalize_resource_path", "path"),
            &GDLinkPathPolicy::normalize_resource_path);
}

bool GDLinkPathPolicy::resolve_save_path(const String &p_raw, String &r_path, String &r_error) {
    String p = p_raw.strip_edges().replace("\\", "/");
    if (p.is_empty()) {
        r_error = "empty path";
        return false;
    }
    String rest;
    if (p.begins_with(USER_PREFIX)) {
        rest = p.substr(String(USER_PREFIX).length());
    } else if (has_scheme(p)) {
        r_error = "saves must be inside user:// (other locations such as res:// are refused)";
        return false;
    } else if (is_os_absolute(p)) {
        r_error = "absolute paths are refused; use a path inside user://";
        return false;
    } else {
        rest = p;  // relative: resolves under user://
    }
    String norm;
    if (!normalise_segments(rest, norm, r_error)) { return false; }
    if (norm.is_empty()) {
        r_error = "path names no file or folder inside user://";
        return false;
    }
    r_path = String(USER_PREFIX) + norm;
    return true;
}

bool GDLinkPathPolicy::resolve_script_path(const String &p_raw, String &r_path, String &r_error) {
    String p = p_raw.strip_edges().replace("\\", "/");
    if (p.is_empty()) {
        r_error = "empty path";
        return false;
    }
    if (!p.begins_with(RES_PREFIX)) {
        r_error = "scripts must be project files under res:// (user://, other schemes and absolute paths are refused)";
        return false;
    }
    String norm;
    if (!normalise_segments(p.substr(String(RES_PREFIX).length()), norm, r_error)) { return false; }
    if (norm.get_extension() != "gd") {
        r_error = "only .gd scripts are allowed";
        return false;
    }
    r_path = String(RES_PREFIX) + norm;
    return true;
}

bool GDLinkPathPolicy::resolve_resource_path(const String &p_raw, String &r_path, String &r_error) {
    String p = p_raw.strip_edges().replace("\\", "/");
    if (p.is_empty()) {
        r_error = "empty path";
        return false;
    }
    if (p.begins_with("uid://")) {
        ResourceUID *uids = ResourceUID::get_singleton();
        const int64_t id = uids->text_to_id(p);
        if (id == ResourceUID::INVALID_ID || !uids->has_id(id)) {
            r_error = "unknown uid";
            return false;
        }
        p = uids->get_id_path(id);
    }
    if (!p.begins_with(RES_PREFIX)) {
        r_error =
                "resources must be project files under res:// (user://, other schemes and absolute paths are refused)";
        return false;
    }
    String norm;
    if (!normalise_segments(p.substr(String(RES_PREFIX).length()), norm, r_error)) { return false; }
    if (norm.is_empty()) {
        r_error = "path names no file";
        return false;
    }
    r_path = String(RES_PREFIX) + norm;
    return true;
}

Ref<Resource> GDLinkPathPolicy::load_resource(const String &p_raw, const String &p_context, const String &p_type_hint) {
    String path, error;
    if (!resolve_resource_path(p_raw, path, error)) {
        warn_once(p_context, p_raw, error);
        return Ref<Resource>();
    }
    ResourceLoader *loader = ResourceLoader::get_singleton();
    if (!loader->exists(path, p_type_hint)) { return Ref<Resource>(); }
    return loader->load(path, p_type_hint);
}

void GDLinkPathPolicy::warn_once(const String &p_context, const String &p_path, const String &p_error) {
    static std::set<std::string> warned;
    if (warned.size() >= MAX_WARNED) { return; }
    const std::string key = (p_context + String("|") + p_path).utf8().get_data();
    if (!warned.insert(key).second) { return; }
    UtilityFunctions::push_warning(vformat("%s: refused path '%s': %s.%s", p_context, p_path, p_error,
            warned.size() == MAX_WARNED ? " Further refused paths are not reported." : ""));
}

Dictionary GDLinkPathPolicy::normalize_save_path(const String &p_raw) {
    Dictionary d;
    String path, error;
    d["ok"] = resolve_save_path(p_raw, path, error);
    d["path"] = path;
    d["error"] = error;
    return d;
}

Dictionary GDLinkPathPolicy::normalize_resource_path(const String &p_raw) {
    Dictionary d;
    String path, error;
    d["ok"] = resolve_resource_path(p_raw, path, error);
    d["path"] = path;
    d["error"] = error;
    return d;
}

Dictionary GDLinkPathPolicy::normalize_script_path(const String &p_raw) {
    Dictionary d;
    String path, error;
    d["ok"] = resolve_script_path(p_raw, path, error);
    d["path"] = path;
    d["error"] = error;
    return d;
}

/**
 * GameExecutor
 *
 * Modes: Quit Game, Restart Game, Pause Game, Resume Game, Time Scale
 */

#include "game_executor.h"
#include "../core/brick_schema.h"
#include "core/path_policy.h"
#include "../core/value_parse.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(GameExecutor) {
    s.id("game").name("Game").category(LogicBrick::TYPE_EXECUTOR).menu("System").menu_slot(312).icon("MainPlay");
    s.dimension("Shared")
            .hosts({ "Node2D", "Node3D", "Control" })
            .menu_tooltip(
                    "Saves or loads Global Variables and controls the running game, including pause, time scale, restart, and quit.");
    s.prop_option("mode", "Save Game",
             { "Save Game", "Load Game", "Delete Save", "Pause Game", "Resume Game", "Restart Game", "Quit Game",
                     "Time Scale", "Toggle Fullscreen" })
            .label("Mode")
            .tooltip(
                    "Game operation. Toggle Fullscreen on web must be triggered from a UI Click / Touch listener (browser requires user-gesture).");
    s.prop_int("save_slot", 0)
            .label("Save Slot")
            .tooltip("Global Variables save slot number")
            .visible_if("mode", gdl_array({ "Save Game", "Load Game", "Delete Save" }));
    s.prop_string("save_path", "")
            .label("Save Path")
            .tooltip(
                    "[Optional] Folder or .gdvar file inside user:// for Global Variables saves, e.g. user://saves/ or saves/slot.gdvar (relative paths go under user://). res:// and absolute paths are refused. Blank uses user://gdlink_saves/global_slot_<slot>.gdvar.")
            .visible_if("mode", gdl_array({ "Save Game", "Load Game", "Delete Save" }));
    s.prop_float("time_scale", 1.0)
            .label("Time Scale")
            .tooltip("Game speed multiplier (0.01-10.0)")
            .visible_if("mode", "Time Scale");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log each save, load and delete to the console (controlled by ladybug button)")
            .hidden();
}

namespace {

constexpr const char *SAVE_DIR = "user://gdlink_saves";

String default_save_path_for_slot(int64_t slot) {
    slot = Math::clamp<int64_t>(slot, 0, 999);
    return vformat("%s/global_slot_%d.gdvar", SAVE_DIR, slot);
}

// Save/load/delete all resolve through GDLinkPathPolicy: user:// only (GDLink 2.0 path rule). Returns "" when the
// path is refused; the caller then does nothing (one warning per distinct refused path).
String save_path_for_slot(const Dictionary &props, int64_t slot) {
    const String raw = props.get("save_path", "").operator String().strip_edges().replace("\\", "/");
    if (raw.is_empty()) { return default_save_path_for_slot(slot); }
    String path, error;
    if (!GDLinkPathPolicy::resolve_save_path(raw, path, error)) {
        GDLinkPathPolicy::warn_once("Game Executor save path", raw, error);
        return "";
    }
    if (raw.ends_with("/") || path.get_extension().is_empty()) {
        return path.path_join(vformat("global_slot_%d.gdvar", Math::clamp<int64_t>(slot, 0, 999)));
    }
    return path;
}

String absolute_path_for_report(const String &path) {
    ProjectSettings *settings = ProjectSettings::get_singleton();
    if (!settings) { return path; }
    return settings->globalize_path(path);
}

bool ensure_save_parent_dir(const String &path) {
    String dir = path.get_base_dir();
    if (dir.is_empty()) { return true; }
    Error dir_err = DirAccess::make_dir_recursive_absolute(absolute_path_for_report(dir));
    if (dir_err != OK) {
        UtilityFunctions::push_warning(
                vformat("Game Executor: failed to create save directory %s (error %d)", dir, (int64_t)dir_err));
        return false;
    }
    return true;
}

Dictionary collect_user_globals(Node *runtime_node, bool &out_available) {
    Dictionary out;
    out_available = false;
    if (!runtime_node) { return out; }
    Node *globals = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
    if (!globals || !globals->has_method("get_all_variables")) { return out; }
    out_available = true;
    Variant all_value = globals->call("get_all_variables");
    if (all_value.get_type() != Variant::DICTIONARY) { return out; }
    Dictionary all_vars = all_value.operator Dictionary();
    Array keys = all_vars.keys();
    for (int i = 0; i < keys.size(); i++) {
        String key = keys[i].operator String();
        if (key.begins_with("_")) { continue; }
        out[key] = all_vars[key];
    }
    return out;
}

void save_global_slot(Node *runtime_node, const Dictionary &props) {
    int64_t slot = props.get("save_slot", 0).operator int64_t();
    String path = save_path_for_slot(props, slot);
    if (path.is_empty()) return;
    String absolute_path = absolute_path_for_report(path);
    if (!ensure_save_parent_dir(path)) return;

    bool globals_available = false;
    Dictionary globals_payload = collect_user_globals(runtime_node, globals_available);
    if (!globals_available) {
        UtilityFunctions::push_warning(
                "Game Executor: /root/GDLinkGlobals is unavailable; Global Variables save was not written");
        return;
    }

    Dictionary payload;
    payload["version"] = "1.0";
    payload["kind"] = "gdlink_global_variables";
    payload["slot"] = slot;
    payload["timestamp"] = Time::get_singleton()->get_unix_time_from_system();
    payload["global_variables"] = globals_payload;

    // Write the new save next to the old one, check it, then swap it in: a crash or a full disk mid-write leaves
    // the previous save as it was.
    const String text = UtilityFunctions::var_to_str(payload);
    const String temp_path = path + ".tmp";
    {
        Ref<FileAccess> file = FileAccess::open(temp_path, FileAccess::WRITE);
        if (file.is_null()) {
            UtilityFunctions::push_warning(vformat("Game Executor: failed to open save slot %d at %s", slot, path));
            return;
        }
        file->store_string(text);
        file->flush();
        const bool write_failed = file->get_error() != OK;
        file->close();
        if (write_failed || FileAccess::get_file_as_string(temp_path) != text) {
            DirAccess::remove_absolute(absolute_path_for_report(temp_path));
            UtilityFunctions::push_warning(vformat(
                    "Game Executor: save slot %d was not written (write failed); the previous save is kept", slot));
            return;
        }
    }
    const Error swap_err = DirAccess::rename_absolute(absolute_path_for_report(temp_path), absolute_path);
    if (swap_err != OK) {
        DirAccess::remove_absolute(absolute_path_for_report(temp_path));
        UtilityFunctions::push_warning(
                vformat("Game Executor: save slot %d was not replaced (error %d); the previous save is kept", slot,
                        (int64_t)swap_err));
        return;
    }
    if (props.get("verbose", false).operator bool()) {
        LogicBrick::verbose_log(runtime_node, "Game",
                vformat("[Game] Save Game | slot=%d | path=%s | absolute=%s | globals=%d", slot, path, absolute_path,
                        globals_payload.size()));
    }
}

void load_global_slot(Node *runtime_node, const Dictionary &props) {
    if (!runtime_node) { return; }
    int64_t slot = props.get("save_slot", 0).operator int64_t();
    String path = save_path_for_slot(props, slot);
    if (path.is_empty()) return;
    String absolute_path = absolute_path_for_report(path);
    if (!FileAccess::file_exists(path)) {
        // No save yet is the normal first run (a menu loading its settings at start):
        // nothing to load, current Global Variables stay. Unreadable or broken slots still warn below.
        return;
    }
    Ref<FileAccess> file = FileAccess::open(path, FileAccess::READ);
    if (file.is_null()) {
        UtilityFunctions::push_warning(vformat("Game Executor: failed to read save slot %d at %s", slot, path));
        return;
    }
    String text = file->get_as_text();
    if (ValueParse::names_object(text)) {
        UtilityFunctions::push_warning(vformat(
                "Game Executor: save slot %d was refused: it describes objects, which a save file never holds", slot));
        return;
    }
    bool parsed_ok = false;
    Variant parsed = ValueParse::parse(text, parsed_ok);
    if (!parsed_ok || parsed.get_type() != Variant::DICTIONARY) {
        UtilityFunctions::push_warning(vformat("Game Executor: save slot %d is invalid", slot));
        return;
    }
    // Check the whole file before touching anything live: a file that is not a Global Variables save, or has no
    // variables section, leaves the current Global Variables as they are (it must not empty them).
    Dictionary payload = parsed.operator Dictionary();
    if (payload.get("kind", Variant()) != Variant("gdlink_global_variables")) {
        UtilityFunctions::push_warning(
                vformat("Game Executor: save slot %d is not a Global Variables save; nothing was loaded", slot));
        return;
    }
    Variant globals_value = payload.get("global_variables", Variant());
    if (globals_value.get_type() != Variant::DICTIONARY) {
        UtilityFunctions::push_warning(
                vformat("Game Executor: save slot %d has no global variables; nothing was loaded", slot));
        return;
    }

    Node *globals = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
    if (!globals) {
        UtilityFunctions::push_warning("Game Executor: /root/GDLinkGlobals is unavailable; save slot was not loaded");
        return;
    }
    Dictionary restored = globals_value.operator Dictionary();
    // Older saves omit globals added to the project later. Restore those declared
    // defaults without keeping transient variables from the currently running game.
    const Variant defaults_value =
            ProjectSettings::get_singleton()->get_setting("gdlink/global_variables", Dictionary());
    if (defaults_value.get_type() == Variant::DICTIONARY) {
        const Dictionary defaults = Dictionary(defaults_value).duplicate(true);
        const Array keys = defaults.keys();
        for (int i = 0; i < keys.size(); i++) {
            const String key = keys[i].operator String();
            if (!key.begins_with("_") && !restored.has(key)) { restored[key] = defaults[key]; }
        }
    }
    Variant current_value = globals->get("global_variables");
    if (current_value.get_type() == Variant::DICTIONARY) {
        Dictionary current = current_value.operator Dictionary();
        Array current_keys = current.keys();
        for (int i = 0; i < current_keys.size(); i++) {
            String key = current_keys[i].operator String();
            if (key.begins_with("_")) { restored[key] = current[key]; }
        }
    }
    globals->set("global_variables", restored);
    if (props.get("verbose", false).operator bool()) {
        LogicBrick::verbose_log(runtime_node, "Game",
                vformat("[Game] Load Game | slot=%d | path=%s | absolute=%s | globals=%d", slot, path, absolute_path,
                        restored.size()));
    }
}

void delete_global_slot(const Dictionary &props) {
    int64_t slot = props.get("save_slot", 0).operator int64_t();
    String path = save_path_for_slot(props, slot);
    if (path.is_empty()) return;
    String absolute_path = absolute_path_for_report(path);
    if (FileAccess::file_exists(path + ".tmp")) {
        DirAccess::remove_absolute(absolute_path + ".tmp");  // left by an interrupted save
    }
    if (FileAccess::file_exists(path)) {
        Error err = DirAccess::remove_absolute(absolute_path);
        if (err != OK) {
            UtilityFunctions::push_warning(
                    vformat("Game Executor: failed to delete save slot %d at %s (error %d)", slot, path, (int64_t)err));
            return;
        }
        if (props.get("verbose", false).operator bool()) {
            LogicBrick::verbose_log(nullptr, "Game",
                    vformat("[Game] Delete Save | slot=%d | path=%s | absolute=%s", slot, path, absolute_path));
        }
    } else {
        UtilityFunctions::push_warning(vformat("Game Executor: save slot %d does not exist at %s", slot, path));
    }
}

} // namespace

void GameExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &GameExecutor::execute);
}

GameExecutor::GameExecutor() { set_brick_type(TYPE_EXECUTOR); }

void GameExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    SceneTree *tree = runtime_node->get_tree();
    if (!tree) return;

    Dictionary props = get_properties();
    String mode = props.get("mode", "Quit Game").operator String();

    if (mode == "Quit Game") {
        tree->quit();
    } else if (mode == "Restart Game") {
        tree->call_deferred("reload_current_scene");
    } else if (mode == "Pause Game") {
        tree->set_pause(true);
    } else if (mode == "Resume Game") {
        tree->set_pause(false);
    } else if (mode == "Time Scale") {
        double scale = (double)props.get("time_scale", 1.0);
        scale = Math::clamp(scale, 0.01, 10.0);
        Engine::get_singleton()->set_time_scale(scale);
    } else if (mode == "Save Game") {
        save_global_slot(runtime_node, props);
    } else if (mode == "Load Game") {
        load_global_slot(runtime_node, props);
    } else if (mode == "Delete Save") {
        delete_global_slot(props);
    } else if (mode == "Toggle Fullscreen") {
        // Desktop: flips DisplayServer window mode. Web: Godot routes
        // FULLSCREEN to navigator.requestFullscreen, which browsers REQUIRE
        // be invoked from a user-gesture handler (touch / click). Wire this
        // brick directly downstream of a UI Click / Touch listener.
        DisplayServer *ds = DisplayServer::get_singleton();
        if (ds) {
            DisplayServer::WindowMode current = ds->window_get_mode();
            bool is_fullscreen = (current == DisplayServer::WINDOW_MODE_FULLSCREEN ||
                    current == DisplayServer::WINDOW_MODE_EXCLUSIVE_FULLSCREEN);
            ds->window_set_mode(
                    is_fullscreen ? DisplayServer::WINDOW_MODE_WINDOWED : DisplayServer::WINDOW_MODE_FULLSCREEN);
        }
    }
}

// GDLinkRuntime native node. See runtime_node.h.
#include "runtime_node.h"

#include "brick_registry.h"
#include "editor_metadata.h"
#include "graph.h"
#include "logic_brick.h"
#include "runtime_debug.h"
#include "runtime_input.h"
#include "runtime_look.h"
#include "scheduler.h"
#include "path_policy.h"

#include <godot_cpp/classes/audio_stream.hpp>
#include <godot_cpp/classes/audio_stream_player.hpp>
#include <godot_cpp/classes/box_shape3d.hpp>
#include <godot_cpp/classes/camera2d.hpp>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/collision_object2d.hpp>
#include <godot_cpp/classes/collision_object3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/area3d.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/csg_shape3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/input_event_joypad_button.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/input_event_screen_touch.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/timer.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace {

const char *VISUAL_DEBUG_SCRIPT_PATH = "res://addons/gdlink/editor/runtime/visual_debug.gd";

Ref<Resource> *visual_debug_script_cache = nullptr;
Ref<GDLinkEditorMetadata> *editor_metadata_cache = nullptr;

GDLinkEditorMetadata *editor_metadata() {
    if (!editor_metadata_cache) {
        editor_metadata_cache = memnew(Ref<GDLinkEditorMetadata>);
        editor_metadata_cache->instantiate();
    }
    return editor_metadata_cache->ptr();
}

bool brick_info_flag(const String &p_type, const char *p_flag) {
    const Dictionary info = GDLinkBrickRegistry::get_brick_info(p_type);
    return (bool)info.get(p_flag, false);
}

String join_strings(const Array &p_values, const String &p_sep) {
    PackedStringArray parts;
    for (int i = 0; i < p_values.size(); i++) parts.append(String(p_values[i]));
    return p_sep.join(parts);
}

void collect_quoted(const String &p_text, const String &p_prefix, PackedStringArray &r_out) {
    int64_t offset = 0;
    while (true) {
        int64_t start = p_text.find(p_prefix, offset);
        if (start < 0) break;
        start += p_prefix.length();
        const int64_t end = p_text.find("\"", start);
        if (end < 0) break;
        r_out.append(p_text.substr(start, end - start));
        offset = end + 1;
    }
}

Variant global_var_value(const Dictionary &p_globals, const String &p_name) {
    Variant entry = p_globals.get(p_name, Variant());
    if (entry.get_type() == Variant::DICTIONARY) return Dictionary(entry).get("value", Variant());
    return entry;
}

void append_unique(PackedStringArray &r_paths, Dictionary &r_seen, const String &p_path) {
    if (r_seen.has(p_path)) return;
    r_seen[p_path] = true;
    r_paths.append(p_path);
}

void append_paths_from_value(PackedStringArray &r_paths, Dictionary &r_seen, const Variant &p_value) {
    if (p_value.get_type() == Variant::STRING) {
        if (GDLinkRuntime::is_audio_resource_path(p_value)) append_unique(r_paths, r_seen, p_value);
    } else if (p_value.get_type() == Variant::ARRAY) {
        const Array arr = p_value;
        for (int i = 0; i < arr.size(); i++) append_paths_from_value(r_paths, r_seen, arr[i]);
    } else if (p_value.get_type() == Variant::DICTIONARY) {
        const Dictionary dict = p_value;
        const Array keys = dict.keys();
        for (int i = 0; i < keys.size(); i++) append_paths_from_value(r_paths, r_seen, dict[keys[i]]);
    }
}

String read_text(const String &p_path) {
    if (p_path.is_empty() || !FileAccess::file_exists(p_path)) return String();
    Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::READ);
    if (file.is_null()) return String();
    const String text = file->get_as_text();
    file->close();
    return text;
}

} // namespace

GDLinkRuntime::AudioStatics *GDLinkRuntime::audio = nullptr;

void GDLinkRuntime::release_statics() {
    if (visual_debug_script_cache) {
        memdelete(visual_debug_script_cache);
        visual_debug_script_cache = nullptr;
    }
    if (editor_metadata_cache) {
        memdelete(editor_metadata_cache);
        editor_metadata_cache = nullptr;
    }
    if (audio) {
        memdelete(audio);
        audio = nullptr;
    }
}

GDLinkRuntime::AudioStatics &GDLinkRuntime::audio_statics() {
    if (!audio) audio = memnew(AudioStatics);
    return *audio;
}

GDLinkRuntime::GDLinkRuntime() {
    mouse_state["buttons_pressed"] = Dictionary();
    mouse_state["buttons_just_pressed"] = Dictionary();
    mouse_state["buttons_pressed_last_frame"] = Dictionary();
    mouse_state["mouse_delta"] = Vector2();
    mouse_state["wheel_delta"] = 0.0;
    mouse_state["mouse_position"] = Vector2();
    mouse_state["mouse_position_world_2d"] = Vector2();

    touch_state["active_touches"] = Dictionary();
    touch_state["just_pressed"] = Dictionary();
    touch_state["just_released"] = Dictionary();
    touch_state["just_tapped"] = Dictionary();
    touch_state["just_swiped"] = Dictionary();
    touch_state["touch_count"] = (int64_t)0;
    touch_state["pinch_delta"] = 0.0;

    _motion_state_2d.instantiate();
    _motion_state_3d.instantiate();
}

Node *GDLinkRuntime::object_or_null(const Variant &p_value) const {
    if (p_value.get_type() != Variant::OBJECT) return nullptr;
    const ObjectID id = p_value.operator ObjectID();
    if (!id.is_valid()) return nullptr;
    return Object::cast_to<Node>(ObjectDB::get_instance(id));
}

Variant GDLinkRuntime::get_runtime_timer() const {
    Node *timer = object_or_null(runtime_timer);
    return timer ? Variant(timer) : Variant();
}

Variant GDLinkRuntime::get_cpp_manager() const {
    Node *manager = object_or_null(cpp_manager);
    return manager ? Variant(manager) : Variant();
}

// ---- Retained GDScript boundary: runtime/visual_debug.gd ----

Ref<Resource> GDLinkRuntime::visual_debug_script() {
    if (!visual_debug_script_cache) visual_debug_script_cache = memnew(Ref<Resource>);
    if (visual_debug_script_cache->is_null()) {
        *visual_debug_script_cache = ResourceLoader::get_singleton()->load(VISUAL_DEBUG_SCRIPT_PATH);
    }
    return *visual_debug_script_cache;
}

void GDLinkRuntime::visual_debug_set_visible(bool p_visible) {
    Ref<Resource> script = visual_debug_script();
    if (script.is_valid()) script->set("visible_to_human", p_visible);
}

// ---- Engine callbacks ----

void GDLinkRuntime::_ready() {
    // Never set up or run logic in the editor (keeps the scene clean); the editor's Test run is start_runtime_editor.
    if (Engine::get_singleton()->is_editor_hint()) {
        set_process(false);
        return;
    }
    Node *parent = get_parent();
    if (parent && parent->has_meta("local_variables")) {
        const Variant locals = parent->get_meta("local_variables");
        if (locals.get_type() == Variant::DICTIONARY) {
            parent->set_meta("local_variables", Dictionary(locals).duplicate(true));
        }
    }
    set_process(false);  // until the FPS overlay or watched variables need it
    call("load_brick_data");
    call("_setup_cpp_runtime");

    received_messages = Array();
    _incoming_messages = Array();
    signal_triggers.clear();

    int64_t initial_state_index = 0;
    if (parent && parent->has_meta("initial_state"))
        initial_state_index = (int64_t)parent->get_meta("initial_state", 0);
    if (initial_state_index < 0 || initial_state_index > 29)
        initial_state_index = 0;  // States are 0..29; never shift out of range
    state_mask = (int64_t)1 << initial_state_index;
    _pending_state_mask = state_mask;
    // Seed the native manager's mask, or initial_state is ignored.
    Object *manager = object_or_null(cpp_manager);
    if (manager && manager->has_method("set_global_state")) manager->call("set_global_state", state_mask);

    if (parent && parent->has_meta("properties")) {
        const Variant props = parent->get_meta("properties");
        if (props.get_type() == Variant::DICTIONARY) {
            _runtime_node_state_mask = (int64_t)Dictionary(props).get("state_mask", 1);
        }
    }

    _motion_state_2d.instantiate();
    _motion_state_3d.instantiate();
    _motion_state_3d->set_gravity(20.0);  // 3D default gravity
    initialize_motion_states();

    if (parent) {
        static const char *parent_keys[] = { "_jump_count", "_jump_triggered_this_frame", "_last_move_frame_2d",
            "_last_move_frame_3d", "_state_mask", "_received_messages" };
        for (const char *key : parent_keys) {
            if (parent->has_meta(key)) parent->remove_meta(key);
        }
    }
    static const char *runtime_keys[] = { "_paused_speed", "_last_speed" };
    for (const char *key : runtime_keys) {
        if (has_meta(key)) remove_meta(key);
    }

    call("_initialize_listener_states");
    call("_setup_ui_listeners");

    call("_register_visual_debug_debugger_capture");
    start_audio_preload_queue();
    call("_sync_visual_debug_from_bricks");
    call("_update_runtime_process_state");
    bool show_fps = (bool)ProjectSettings::get_singleton()->get_setting("gdlink/debug/show_fps", false);
    if (parent && parent->has_meta("gdlink_show_fps")) show_fps = (bool)parent->get_meta("gdlink_show_fps", false);
    if (show_fps) call("set_fps_display", true);

    call("start_runtime");
    setup_mouse_over();
}

void GDLinkRuntime::_exit_tree() {
    GDLinkScheduler::unregister_runtime(this);
    for (int i = 0; i < _connected_signals.size(); i++) {
        const Dictionary conn = _connected_signals[i];
        Object *target = nullptr;
        const Variant target_var = conn.get("target", Variant());
        if (target_var.get_type() == Variant::OBJECT) {
            const ObjectID id = target_var.operator ObjectID();
            if (id.is_valid()) target = ObjectDB::get_instance(id);
        }
        const StringName signal_name = conn.get("signal_name", "");
        const Callable callable = conn.get("callable", Callable());
        if (target && target->is_connected(signal_name, callable)) target->disconnect(signal_name, callable);
    }
    _connected_signals.clear();
    GDLinkRuntimeDebug::release_capture(this);
}

void GDLinkRuntime::_input(const Ref<InputEvent> &p_event) {
    start_audio_player_warmup_from_input(p_event);
    GDLinkRuntimeInput::capture_input(this, p_event);
    GDLinkRuntimeLook::on_input(this, p_event);
}

void GDLinkRuntime::_process(double p_delta) {
    (void)p_delta;
    GDLinkRuntimeDebug::process(this);
}

// ---- Graph ----

void GDLinkRuntime::load_brick_data() {
    Node *parent = get_parent();
    if (!parent) return;
    Variant saved;
    if (parent->has_meta("logic_bricks_data"))
        saved = parent->get_meta("logic_bricks_data");
    else if (has_meta("logic_bricks_data"))
        saved = get_meta("logic_bricks_data");  // manual scenes keep it here
    if (saved.get_type() != Variant::DICTIONARY) return;
    const Variant records = records_from_saved_graph(saved, parent->get_name());
    if (records.get_type() != Variant::DICTIONARY) return;
    const Dictionary rec = records;
    const Array bricks = rec.get("bricks", Array());
    look_executors_source_size = -1;  // the same Dictionary is refilled
    for (int i = 0; i < bricks.size(); i++) {
        const Dictionary brick = bricks[i];
        const String brick_name = String(brick.get("name", ""));
        if (!brick_name.is_empty()) brick_data[brick_name] = brick;
    }
    connections = rec.get("connections", Array());
}

Array GDLinkRuntime::get_look_executors() {
    if (look_executors_source_size != brick_data.size() ||
            !UtilityFunctions::is_same(look_executors_source, brick_data)) {
        Array found;
        const Array ids = brick_data.keys();
        for (int64_t i = 0; i < ids.size(); i++) {
            const Dictionary brick = brick_data[ids[i]];
            if (GDLinkRuntimeLook::is_look_executor(brick)) found.push_back(brick);
        }
        look_executors = found;
        look_executors_source = brick_data;
        look_executors_source_size = brick_data.size();
    }
    return look_executors;
}

Variant GDLinkRuntime::records_from_saved_graph(const Dictionary &p_saved, const String &p_owner_name) {
    if (String(p_saved.get("format", "")) != "gdlink.graph") {
        UtilityFunctions::push_error(vformat(
                "GDLink: the logic on '%s' is not in the GDLink 2.0 format (version %s). Logic bricks will not load.",
                p_owner_name, p_saved.get("version", Variant())));
        return Variant();
    }
    const Dictionary loaded = GDLinkGraph::load(p_saved, Dictionary());
    if (String(loaded.get("status", "")) == "reject") {
        UtilityFunctions::push_error(vformat(
                "GDLink: the logic on '%s' could not be loaded: %s", p_owner_name, loaded.get("diagnostics", Array())));
        return Variant();
    }
    const Array diagnostics = loaded.get("diagnostics", Array());
    if (debug_mode && !diagnostics.is_empty()) {
        UtilityFunctions::print(vformat("GDLink: %s: %d logic diagnostic(s)", p_owner_name, diagnostics.size()));
    }
    // Global bricks run as one brick per group member (the editor's per-State copies joined).
    return GDLinkGraph::join_global(GDLinkGraph::to_records(loaded.get("graph", Dictionary())));
}

// ---- Lifecycle ----

void GDLinkRuntime::start_runtime() {
    if (Engine::get_singleton()->is_editor_hint() || is_running) return;
    call("_setup_signal_listeners");
    is_running = true;
    start_ticking();
    Node *manager = object_or_null(cpp_manager);
    if (manager && manager->has_method("start_execution")) {
        manager->set_physics_process(false);  // the shared scheduler drives ticks, not the manager's _physics_process
        manager->call("start_execution");
    }
    if (debug_mode && get_parent()) {
        UtilityFunctions::print("Runtime: Started Logic Bricks execution for ", get_parent()->get_name());
    }
}

void GDLinkRuntime::start_runtime_editor() {
    if (is_running) return;
    call("load_brick_data");  // reload in case it changed
    if (!object_or_null(cpp_manager)) call("_setup_cpp_runtime");
    Node *manager = object_or_null(cpp_manager);
    if (manager && manager->has_method("set_visual_debug_enabled"))
        manager->call("set_visual_debug_enabled", visual_debug_enabled);
    ensure_runtime_timer();
    received_messages = Array();
    _incoming_messages = Array();
    signal_triggers.clear();
    call("_initialize_listener_states");
    call("_setup_signal_listeners");
    is_running = true;
    if (Timer *timer = Object::cast_to<Timer>(object_or_null(runtime_timer))) timer->start();
}

void GDLinkRuntime::start_ticking() {
    // A running game: the shared scheduler ticks this runtime. The editor's Test run keeps a local physics timer.
    if (!Engine::get_singleton()->is_editor_hint()) {
        GDLinkScheduler::register_runtime(this);
        return;
    }
    ensure_runtime_timer();
    if (Timer *timer = Object::cast_to<Timer>(object_or_null(runtime_timer))) timer->start();
}

void GDLinkRuntime::ensure_runtime_timer() {
    if (object_or_null(runtime_timer)) return;
    Timer *timer = memnew(Timer);
    timer->set_name("RuntimeTimer");
    timer->set_wait_time(1.0 / logic_tick_rate);
    _tick_delta = timer->get_wait_time();
    timer->set_timer_process_callback(Timer::TIMER_PROCESS_PHYSICS);
    timer->set_physics_process_priority(-100);
    timer->connect("timeout", Callable(this, "_execute_bricks"));
    add_child(timer);
    move_child(timer, 0);
    if (Engine::get_singleton()->is_editor_hint()) timer->set_owner(nullptr);
    runtime_timer = timer;
}

void GDLinkRuntime::scheduled_tick(double p_delta) {
    _tick_delta = p_delta;
    GDLinkRuntimeTick::execute(this);
}

void GDLinkRuntime::execute_bricks() { GDLinkRuntimeTick::execute(this); }

void GDLinkRuntime::stop_runtime_editor() {
    if (!is_running) return;
    is_running = false;
    if (Timer *timer = Object::cast_to<Timer>(object_or_null(runtime_timer))) timer->stop();
    Node *manager = object_or_null(cpp_manager);
    if (manager && manager->has_method("stop_execution")) manager->call("stop_execution");
}

void GDLinkRuntime::stop_runtime() {
    is_running = false;
    if (Timer *timer = Object::cast_to<Timer>(object_or_null(runtime_timer))) timer->stop();
    GDLinkScheduler::unregister_runtime(this);
    Node *manager = object_or_null(cpp_manager);
    if (manager && manager->has_method("stop_execution")) manager->call("stop_execution");
    if (debug_mode && get_parent()) {
        UtilityFunctions::print("Runtime: Stopped Logic Bricks execution for ", get_parent()->get_name());
    }
    GDLinkRuntimeTick::reset_runtime_state(this);
}

String GDLinkRuntime::host_context_for_node(Node *p_node) {
    if (Object::cast_to<Camera2D>(p_node)) return "Camera2D";
    if (Object::cast_to<Camera3D>(p_node)) return "Camera3D";
    if (Object::cast_to<Control>(p_node)) return "Control";
    if (Object::cast_to<Node2D>(p_node)) return "Node2D";
    if (Object::cast_to<Node3D>(p_node)) return "Node3D";
    return "Unknown";
}

void GDLinkRuntime::setup_cpp_runtime() {
    ClassDBSingleton *cdb = ClassDBSingleton::get_singleton();
    if (!cdb->class_exists("LogicBrickManager")) return;
    Node *manager = Object::cast_to<Node>(cdb->instantiate("LogicBrickManager"));
    if (!manager) return;
    cpp_manager = manager;
    if (manager->has_method("set_tick_rate")) manager->call("set_tick_rate", logic_tick_rate);
    if (manager->has_method("set_visual_debug_enabled"))
        manager->call("set_visual_debug_enabled", visual_debug_enabled);
    add_child(manager);

    cpp_bricks_map.clear();
    incompatible_brick_diagnostics.clear();
    const String host_context = host_context_for_node(get_parent());

    // Pass 1: instantiate the native bricks.
    int64_t enabled_count = 0;
    const Array ids = brick_data.keys();
    for (int i = 0; i < ids.size(); i++) {
        const Variant &node_id = ids[i];
        const Dictionary b = brick_data[node_id];
        const String brick_type = b.get("brick_type", b.get("type", ""));
        const String cat = String(b.get("category", b.get("type", ""))).strip_edges();
        // Entries without a known category are skipped (never instantiate an engine class by accident).
        if (cat.is_empty() || (cat != "Listener" && cat != "Gate" && cat != "Executor")) { continue; }
        if (!(bool)b.get("enabled", true)) { continue; }
        if (brick_info_flag(brick_type, "unavailable") || brick_type.contains("(stub)")) {
            UtilityFunctions::push_warning(
                    vformat("[GDLink Availability] Skipping unavailable %s %s '%s'.", brick_type, cat, node_id));
            continue;
        }
        if (!editor_metadata()->is_compatible_with_host_context(brick_type, host_context)) {
            // Control-only bricks with an explicit target_ui may run from another host (they find the Control).
            const Dictionary props = b.get("properties", Dictionary());
            const bool explicit_target = !String(props.get("target_ui", "")).strip_edges().is_empty();
            if (brick_info_flag(brick_type, "remote_target") && explicit_target) {
                if (debug_mode) {
                    UtilityFunctions::print(vformat("[GDLink Host] Allowing %s '%s' on %s (explicit target_ui)",
                            brick_type, node_id, host_context));
                }
            } else {
                const Array allowed = editor_metadata()->get_allowed_host_contexts(brick_type);
                Dictionary info;
                info["id"] = String(node_id);
                info["brick_type"] = brick_type;
                info["category"] = cat;
                info["host_context"] = host_context;
                info["allowed_hosts"] = allowed;
                incompatible_brick_diagnostics.append(info);
                UtilityFunctions::push_warning(
                        vformat("[GDLink Host] Skipping incompatible %s %s '%s'. Host is %s; allowed hosts: %s.",
                                brick_type, cat, node_id, host_context, join_strings(allowed, ", ")));
                continue;
            }
        }
        enabled_count++;
        // The registry names each brick's native class (a display-name rename never changes which class runs).
        const GDLinkBrickSchema *schema = GDLinkBrickRegistry::find_by_name(brick_type, cat);
        if (!schema) continue;
        const String class_name = schema->native_class;
        if (!cdb->class_exists(class_name)) continue;
        Node *native_brick = Object::cast_to<Node>(cdb->instantiate(class_name));
        if (!native_brick) continue;
        native_brick->set_name(String(node_id));
        manager->add_child(native_brick);
        const Dictionary props = b.get("properties", Dictionary());
        const Array keys = props.keys();
        for (int k = 0; k < keys.size(); k++) native_brick->call("set_property", keys[k], props[keys[k]]);
        cpp_bricks_map[String(node_id)] = native_brick;
        if (manager->has_method("register_brick")) manager->call("register_brick", native_brick);
    }

    // Pass 2: connections.
    for (int i = 0; i < connections.size(); i++) {
        const Dictionary conn = connections[i];
        const String from_id = String(conn.get("from_brick", conn.get("from_node", "")));
        const String to_id = String(conn.get("to_brick", conn.get("to_node", "")));
        const int64_t out_idx = conn.get("output_index", 0);
        const int64_t in_idx = conn.get("input_index", 0);
        if (!cpp_bricks_map.has(from_id) || !cpp_bricks_map.has(to_id)) continue;
        Object *source = cpp_bricks_map[from_id];
        Object *target = cpp_bricks_map[to_id];
        if (source->has_method("add_output_connection")) source->call("add_output_connection", target, in_idx);
        if (target->has_method("add_input_connection")) target->call("add_input_connection", source, out_idx);
    }

    const int64_t mirrored = cpp_bricks_map.size();
    if (debug_mode)
        UtilityFunctions::print(vformat("GDLink: %d/%d bricks ready on '%s'.", mirrored, enabled_count,
                get_parent() ? String(get_parent()->get_name()) : String("?")));
    // Every brick runs natively; one without a native class means the library and the addon scripts do not match.
    if (mirrored < enabled_count) {
        UtilityFunctions::push_error(vformat(
                "GDLink: %d of %d bricks have no native class in this GDLink library, so this logic will not run. Reinstall GDLink so the library and the addon match.",
                enabled_count - mirrored, enabled_count));
        for (int i = 0; i < ids.size(); i++) {
            if (cpp_bricks_map.has(String(ids[i]))) continue;
            const Dictionary b = brick_data[ids[i]];
            UtilityFunctions::push_error(vformat("GDLink:   no native class for %s %s (id=%s)",
                    b.get("brick_type", b.get("type", "->")), String(b.get("category", b.get("type", "->"))), ids[i]));
        }
        manager->queue_free();
        cpp_manager = Variant();
        cpp_bricks_map.clear();
    }
}

void GDLinkRuntime::initialize_motion_states() {
    // Max Jumps capacity starts at 1; each Motion2D/3D brick raises it on its first tick.
    _motion_state_3d->set_jumps_remaining(_motion_state_3d->get_max_jumps_capacity());
    _motion_state_2d->set_jumps_remaining(_motion_state_2d->get_max_jumps_capacity());
}

void GDLinkRuntime::initialize_listener_states() {
    // Signal listener hookup, then Mouse listeners make their physics host pickable.
    call("_setup_signal_listeners");
    const Array ids = brick_data.keys();
    for (int i = 0; i < ids.size(); i++) {
        const Dictionary brick = brick_data[ids[i]];
        if (String(brick.get("category", brick.get("type", ""))) != "Listener") continue;
        if (String(brick.get("brick_type", brick.get("type", ""))) != "Mouse") continue;
        Node *parent = get_parent();
        if (CollisionObject2D *co2 = Object::cast_to<CollisionObject2D>(parent)) {
            if (!co2->is_pickable()) {
                co2->set_pickable(true);
                LogicBrick::warn_once(co2, "auto_pickable",
                        vformat("GDLink: turned on input_pickable on '%s' so its Mouse listener receives clicks.",
                                co2->get_name()));
            }
        } else if (CollisionObject3D *co3 = Object::cast_to<CollisionObject3D>(parent)) {
            if (!co3->is_ray_pickable()) {
                co3->set_ray_pickable(true);
                LogicBrick::warn_once(co3, "auto_pickable",
                        vformat("GDLink: turned on input_ray_pickable on '%s' so its Mouse listener receives clicks.",
                                co3->get_name()));
            }
        }
    }
}

void GDLinkRuntime::reset_listeners_for_new_states(int64_t p_old_mask, int64_t p_new_mask) {
    // The manager resets its native listeners itself.
    (void)p_old_mask;
    (void)p_new_mask;
}

void GDLinkRuntime::setup_mouse_over() {
    Node *parent = get_parent();
    if (!parent) return;
    const bool is_co = Object::cast_to<CollisionObject2D>(parent) || Object::cast_to<CollisionObject3D>(parent) ||
            Object::cast_to<Control>(parent);
    if (is_co) {
        if (CollisionObject3D *co3 = Object::cast_to<CollisionObject3D>(parent)) {
            if (!co3->is_ray_pickable()) co3->set_ray_pickable(true);
        }
        const Callable enter(this, "_on_mouse_entered_target");
        const Callable exit(this, "_on_mouse_exited_target");
        if (parent->has_signal("mouse_entered") && !parent->is_connected("mouse_entered", enter))
            parent->connect("mouse_entered", enter);
        if (parent->has_signal("mouse_exited") && !parent->is_connected("mouse_exited", exit))
            parent->connect("mouse_exited", exit);
    } else if (Object::cast_to<CSGShape3D>(parent)) {
        // CSG has no mouse signals: a deferred Area3D proxy matching the AABB.
        call_deferred("_setup_csg_mouse_proxy", parent);
    }
}

void GDLinkRuntime::setup_csg_mouse_proxy(Node *p_csg) {
    CSGShape3D *csg = Object::cast_to<CSGShape3D>(p_csg);
    if (!csg) return;
    const Callable enter(this, "_on_mouse_entered_target");
    const Callable exit(this, "_on_mouse_exited_target");
    if (csg->has_node("_GDLinkMouseProxy")) {
        Node *existing = csg->get_node<Node>("_GDLinkMouseProxy");
        if (!existing->is_connected("mouse_entered", enter)) existing->connect("mouse_entered", enter);
        if (!existing->is_connected("mouse_exited", exit)) existing->connect("mouse_exited", exit);
        return;
    }
    const AABB aabb = csg->get_aabb();
    if (aabb.size.is_zero_approx()) {
        UtilityFunctions::push_warning(
                vformat("GDLink: CSG node '%s' has zero AABB - mouse proxy skipped", csg->get_name()));
        return;
    }
    Area3D *area = memnew(Area3D);
    area->set_name("_GDLinkMouseProxy");
    area->set_ray_pickable(true);
    CollisionShape3D *shape = memnew(CollisionShape3D);
    Ref<BoxShape3D> box;
    box.instantiate();
    box->set_size(aabb.size);
    shape->set_shape(box);
    shape->set_position(aabb.get_center());
    area->add_child(shape);
    csg->add_child(area);
    area->connect("mouse_entered", enter);
    area->connect("mouse_exited", exit);
}

// ---- Debug ----

void GDLinkRuntime::set_debug_mode(bool p_enabled) {
    debug_mode = p_enabled;
    visual_debug_set_visible(p_enabled);  // in-game console + speech bubbles
    if (Node *globals = has_node("/root/GDLinkGlobals") ? get_node<Node>("/root/GDLinkGlobals") : nullptr) {
        if (globals->has_method("set_variable")) globals->call("set_variable", "_debug_console_visible", p_enabled);
    }
    const String parent_name = get_parent() ? String(get_parent()->get_name()) : String();
    if (p_enabled)
        UtilityFunctions::print("[", parent_name, "] Debug mode ENABLED - showing execution traces");
    else
        UtilityFunctions::print("[", parent_name, "] Debug mode DISABLED");
}

void GDLinkRuntime::visual_debug_log(const String &p_context, const String &p_message) {
    (void)p_context;
    Ref<Resource> script = visual_debug_script();
    if (script.is_valid()) script->call("add_log", this, p_message);
}

void GDLinkRuntime::sync_visual_debug_from_bricks() {
    // Show the in-game console when any brick is verbose / debug-bound or variables are watched. Only ever turns it on
    // (several runtimes share it).
    bool any_debug = (bool)call("_has_watched_variables");
    const Array ids = brick_data.keys();
    for (int i = 0; i < ids.size() && !any_debug; i++) {
        const Dictionary b = brick_data[ids[i]];
        const Dictionary props = b.get("properties", Dictionary());
        if ((bool)props.get("verbose", false)) {
            any_debug = true;
            break;
        }
        const Array keys = props.keys();
        for (int k = 0; k < keys.size(); k++) {
            if (String(keys[k]).ends_with("_var_debug") && (bool)props[keys[k]]) {
                any_debug = true;
                break;
            }
        }
    }
    if (any_debug) {
        visual_debug_set_visible(true);
        if (is_inside_tree() && get_parent()) {
            visual_debug_log("", String("[Debug] Verbose output enabled for ") + String(get_parent()->get_name()));
        }
    }
}

// ---- Audio preload / warm-up (web only) ----

bool GDLinkRuntime::is_audio_resource_path(const String &p_path) {
    const String lower = p_path.to_lower();
    return lower.begins_with("res://") &&
            (lower.ends_with(".ogg") || lower.ends_with(".mp3") || lower.ends_with(".wav"));
}

void GDLinkRuntime::collect_scene_file_audio_paths(
        const String &p_scene_path, PackedStringArray &r_paths, Dictionary &r_seen, Dictionary &r_visited) const {
    if (p_scene_path.is_empty() || r_visited.has(p_scene_path) || !FileAccess::file_exists(p_scene_path)) return;
    r_visited[p_scene_path] = true;
    const String text = read_text(p_scene_path);
    if (text.is_empty()) return;
    PackedStringArray sound_paths;
    collect_quoted(text, "\"sound_path\": \"", sound_paths);
    for (const String &path : sound_paths) {
        if (is_audio_resource_path(path)) append_unique(r_paths, r_seen, path);
    }
    PackedStringArray resource_paths;
    collect_quoted(text, "path=\"", resource_paths);
    for (const String &path : resource_paths) {
        if (is_audio_resource_path(path))
            append_unique(r_paths, r_seen, path);
        else if (path.ends_with(".tscn") || path.ends_with(".scn"))
            collect_scene_file_audio_paths(path, r_paths, r_seen, r_visited);
    }
}

Dictionary GDLinkRuntime::collect_current_scene_global_references() const {
    Dictionary refs;
    SceneTree *tree = get_tree();
    Node *scene = tree ? tree->get_current_scene() : nullptr;
    if (!scene) return refs;
    const String text = read_text(scene->get_scene_file_path());
    if (text.is_empty()) return refs;
    static const char *patterns[] = { "\"sound_path_var_name\": \"", "\"variable_name\": \"", "\"var_name\": \"",
        "\"target_variable\": \"", "\"source_variable\": \"" };
    for (const char *pattern : patterns) {
        PackedStringArray names;
        collect_quoted(text, pattern, names);
        for (const String &name : names) {
            if (!name.is_empty()) refs[name] = true;
        }
    }
    return refs;
}

PackedStringArray GDLinkRuntime::collect_audio_preload_paths(
        const Dictionary &p_global_vars, const Dictionary &p_referenced) const {
    PackedStringArray paths;
    Dictionary seen;
    const Variant playlist = p_referenced.has("playlist") ? global_var_value(p_global_vars, "playlist") : Variant();
    const Variant index_value =
            p_referenced.has("index") ? global_var_value(p_global_vars, "index") : Variant((int64_t)0);
    int64_t index = 0;
    if (index_value.get_type() == Variant::INT || index_value.get_type() == Variant::FLOAT)
        index = (int64_t)index_value;
    if (playlist.get_type() == Variant::ARRAY && !Array(playlist).is_empty()) {
        const Array list = playlist;
        index = CLAMP(index, (int64_t)0, (int64_t)list.size() - 1);
        const Variant &selected = list[index];
        if (selected.get_type() == Variant::STRING && is_audio_resource_path(selected))
            append_unique(paths, seen, selected);
    } else {
        const Array names = p_referenced.keys();
        for (int i = 0; i < names.size(); i++) {
            if (p_global_vars.has(names[i]))
                append_paths_from_value(paths, seen, global_var_value(p_global_vars, String(names[i])));
        }
    }
    return paths;
}

void GDLinkRuntime::start_audio_preload_queue() {
    AudioStatics &a = audio_statics();
    if (a.preload_started || !OS::get_singleton()->has_feature("web")) return;
    a.preload_started = true;
    const Variant globals = ProjectSettings::get_singleton()->get_setting("gdlink/global_variables", Dictionary());
    if (globals.get_type() != Variant::DICTIONARY) return;
    const Dictionary referenced = collect_current_scene_global_references();
    PackedStringArray queue;
    Dictionary seen;
    Dictionary visited;
    SceneTree *tree = get_tree();
    Node *scene = tree ? tree->get_current_scene() : nullptr;
    if (scene) collect_scene_file_audio_paths(scene->get_scene_file_path(), queue, seen, visited);
    queue.append_array(collect_audio_preload_paths(globals, referenced));
    a.preload_queue = queue;
    if (a.preload_queue.is_empty()) return;
    call_deferred("_process_audio_preload_queue");
}

void GDLinkRuntime::process_audio_preload_queue_step() {
    // One queue entry per frame.
    AudioStatics &a = audio_statics();
    if (a.preload_queue.is_empty()) return;
    const String path = a.preload_queue[0];
    a.preload_queue.remove_at(0);
    if (!a.preload_cache.has(path)) {
        Ref<Resource> stream = GDLinkPathPolicy::load_resource(path, "Sound", "AudioStream");
        if (stream.is_null()) {
            UtilityFunctions::push_warning(vformat("GDLink: audio resource not found: %s", path));
        } else {
            a.preload_cache[path] = stream;
            warm_audio_stream_playback(path, stream);
            if (a.player_warm_started) call_deferred("_warm_audio_stream_player", path, stream);
        }
    }
    if (!a.preload_queue.is_empty() && get_tree()) {
        get_tree()->connect("process_frame", Callable(this, "_process_audio_preload_queue"), Object::CONNECT_ONE_SHOT);
    }
}

void GDLinkRuntime::warm_audio_stream_playback(const String &p_path, const Ref<Resource> &p_stream) {
    AudioStatics &a = audio_statics();
    if (a.playback_warm_cache.has(p_path) || !p_stream->has_method("instantiate_playback")) return;
    const Variant playback = p_stream->call("instantiate_playback");
    Object *pb = playback.get_type() == Variant::OBJECT ? (Object *)playback : nullptr;
    if (!pb) return;
    a.playback_warm_cache[p_path] = playback;
    if (pb->has_method("start")) pb->call("start", 0.0);
    if (pb->has_method("mix_audio")) pb->call("mix_audio", 1.0, 1024);
    if (pb->has_method("stop")) pb->call("stop");
}

void GDLinkRuntime::start_audio_player_warmup_from_input(const Ref<InputEvent> &p_event) {
    AudioStatics &a = audio_statics();
    if (a.player_warm_started || !OS::get_singleton()->has_feature("web") || p_event.is_null()) return;
    if (Object::cast_to<InputEventMouseMotion>(p_event.ptr())) return;
    bool should_start = false;
    if (const InputEventMouseButton *mb = Object::cast_to<InputEventMouseButton>(p_event.ptr()))
        should_start = mb->is_pressed();
    else if (const InputEventKey *key = Object::cast_to<InputEventKey>(p_event.ptr()))
        should_start = key->is_pressed() && !key->is_echo();
    else if (const InputEventJoypadButton *jb = Object::cast_to<InputEventJoypadButton>(p_event.ptr()))
        should_start = jb->is_pressed();
    else if (const InputEventScreenTouch *st = Object::cast_to<InputEventScreenTouch>(p_event.ptr()))
        should_start = st->is_pressed();
    if (!should_start) return;
    a.player_warm_started = true;
    call_deferred("_warm_preloaded_audio_players", (int64_t)0);
}

void GDLinkRuntime::warm_preloaded_audio_players_step(int64_t p_index) {
    // One cached stream per frame.
    AudioStatics &a = audio_statics();
    const Array keys = a.preload_cache.keys();
    if (p_index >= keys.size()) return;
    warm_audio_stream_player(String(keys[p_index]), a.preload_cache[keys[p_index]]);
    if (p_index + 1 < keys.size() && get_tree()) {
        get_tree()->connect("process_frame", Callable(this, "_warm_preloaded_audio_players").bind(p_index + 1),
                Object::CONNECT_ONE_SHOT);
    }
}

void GDLinkRuntime::warm_audio_stream_player(const String &p_path, const Ref<Resource> &p_stream) {
    AudioStatics &a = audio_statics();
    if (a.player_warm_cache.has(p_path) || p_stream.is_null()) return;
    AudioStreamPlayer *player = memnew(AudioStreamPlayer);
    player->set_name("GDLinkAudioWarmup");
    player->set_stream(p_stream);
    player->set_volume_db(-80.0);
    player->set_bus("Master");
    add_child(player);
    a.player_warm_cache[p_path] = true;
    player->play();
    if (get_tree()) {
        get_tree()->connect("process_frame", Callable(this, "_finish_audio_warmup_player").bind(player, p_path),
                Object::CONNECT_ONE_SHOT);
    }
}

void GDLinkRuntime::finish_audio_warmup_player(Node *p_player, const String &p_path) {
    AudioStreamPlayer *player = Object::cast_to<AudioStreamPlayer>(p_player);
    if (!player) return;
    player->stop();
    player->queue_free();
}

// ---- Bindings ----

void GDLinkRuntime::_bind_methods() {
#define GDLINK_RUNTIME_BIND_FIELD(T, N, D, V) \
    ClassDB::bind_method(D_METHOD("_rt_get_" #N), &GDLinkRuntime::_rt_get_##N); \
    ClassDB::bind_method(D_METHOD("_rt_set_" #N, "value"), &GDLinkRuntime::_rt_set_##N); \
    ADD_PROPERTY( \
            PropertyInfo(Variant::V, #N, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "_rt_set_" #N, "_rt_get_" #N);

    GDLINK_RUNTIME_FIELDS(GDLINK_RUNTIME_BIND_FIELD)
#undef GDLINK_RUNTIME_BIND_FIELD

#define GDLINK_RUNTIME_BIND_OBJECT(N, CLS) \
    ClassDB::bind_method(D_METHOD("get_" #N), &GDLinkRuntime::get_##N); \
    ClassDB::bind_method(D_METHOD("set_" #N, "value"), &GDLinkRuntime::set_##N); \
    ADD_PROPERTY(PropertyInfo(Variant::OBJECT, #N, PROPERTY_HINT_NODE_TYPE, CLS, PROPERTY_USAGE_NONE), "set_" #N, \
            "get_" #N);

    GDLINK_RUNTIME_BIND_OBJECT(runtime_timer, "Timer")
    GDLINK_RUNTIME_BIND_OBJECT(cpp_manager, "Node")
    GDLINK_RUNTIME_BIND_OBJECT(_fps_canvas, "CanvasLayer")
    GDLINK_RUNTIME_BIND_OBJECT(_fps_label, "Label")
    GDLINK_RUNTIME_BIND_OBJECT(_xr_fps_label, "Label3D")
#undef GDLINK_RUNTIME_BIND_OBJECT
    ClassDB::bind_method(D_METHOD("get__motion_state_2d"), &GDLinkRuntime::get__motion_state_2d);
    ClassDB::bind_method(D_METHOD("set__motion_state_2d", "value"), &GDLinkRuntime::set__motion_state_2d);
    ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "_motion_state_2d", PROPERTY_HINT_RESOURCE_TYPE, "GDLinkMotionState",
                         PROPERTY_USAGE_NONE),
            "set__motion_state_2d", "get__motion_state_2d");
    ClassDB::bind_method(D_METHOD("get__motion_state_3d"), &GDLinkRuntime::get__motion_state_3d);
    ClassDB::bind_method(D_METHOD("set__motion_state_3d", "value"), &GDLinkRuntime::set__motion_state_3d);
    ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "_motion_state_3d", PROPERTY_HINT_RESOURCE_TYPE, "GDLinkMotionState",
                         PROPERTY_USAGE_NONE),
            "set__motion_state_3d", "get__motion_state_3d");

    // Graph and lifecycle (the editor, tests and native code call these by name).
    ClassDB::bind_method(D_METHOD("load_brick_data"), &GDLinkRuntime::load_brick_data);
    ClassDB::bind_method(D_METHOD("_records_from_saved_graph", "saved_data", "owner_name"),
            &GDLinkRuntime::records_from_saved_graph);
    ClassDB::bind_method(D_METHOD("start_runtime"), &GDLinkRuntime::start_runtime);
    ClassDB::bind_method(D_METHOD("start_runtime_editor"), &GDLinkRuntime::start_runtime_editor);
    ClassDB::bind_method(D_METHOD("stop_runtime"), &GDLinkRuntime::stop_runtime);
    ClassDB::bind_method(D_METHOD("stop_runtime_editor"), &GDLinkRuntime::stop_runtime_editor);
    ClassDB::bind_method(D_METHOD("_start_ticking"), &GDLinkRuntime::start_ticking);
    ClassDB::bind_method(D_METHOD("_ensure_runtime_timer"), &GDLinkRuntime::ensure_runtime_timer);
    ClassDB::bind_method(D_METHOD("_scheduled_tick", "delta"), &GDLinkRuntime::scheduled_tick);
    ClassDB::bind_method(D_METHOD("_execute_bricks"), &GDLinkRuntime::execute_bricks);
    ClassDB::bind_method(D_METHOD("_setup_cpp_runtime"), &GDLinkRuntime::setup_cpp_runtime);
    ClassDB::bind_method(D_METHOD("_initialize_listener_states"), &GDLinkRuntime::initialize_listener_states);
    ClassDB::bind_method(D_METHOD("_reset_listeners_for_new_states", "old_mask", "new_mask"),
            &GDLinkRuntime::reset_listeners_for_new_states);
    ClassDB::bind_method(D_METHOD("_setup_csg_mouse_proxy", "csg_node"), &GDLinkRuntime::setup_csg_mouse_proxy);
    ClassDB::bind_method(D_METHOD("set_debug_mode", "enabled"), &GDLinkRuntime::set_debug_mode);
    ClassDB::bind_method(D_METHOD("_visual_debug_log", "context_label", "message"), &GDLinkRuntime::visual_debug_log);
    ClassDB::bind_method(D_METHOD("_sync_visual_debug_from_bricks"), &GDLinkRuntime::sync_visual_debug_from_bricks);
    ClassDB::bind_method(D_METHOD("_process_audio_preload_queue"), &GDLinkRuntime::process_audio_preload_queue_step);
    ClassDB::bind_method(D_METHOD("_warm_preloaded_audio_players", "index"),
            &GDLinkRuntime::warm_preloaded_audio_players_step, DEFVAL(0));
    ClassDB::bind_method(
            D_METHOD("_warm_audio_stream_player", "path", "stream"), &GDLinkRuntime::warm_audio_stream_player);
    ClassDB::bind_method(
            D_METHOD("_finish_audio_warmup_player", "player", "path"), &GDLinkRuntime::finish_audio_warmup_player);
    ClassDB::bind_static_method(
            "GDLinkRuntime", D_METHOD("is_audio_resource_path", "path"), &GDLinkRuntime::is_audio_resource_path);

    // Entry points forwarding to the input, look and tick components.
    ClassDB::bind_method(D_METHOD("_on_ui_hover_entered", "target_id"), &GDLinkRuntime::ui_hover_entered);
    ClassDB::bind_method(D_METHOD("_on_ui_hover_exited", "target_id"), &GDLinkRuntime::ui_hover_exited);
    ClassDB::bind_method(D_METHOD("_on_ui_button_pressed", "target_id"), &GDLinkRuntime::ui_button_pressed);
    ClassDB::bind_method(D_METHOD("_on_ui_gui_input", "event", "target_id"), &GDLinkRuntime::ui_gui_input);
    ClassDB::bind_method(D_METHOD("_on_signal_triggered", "signal_key"), &GDLinkRuntime::signal_triggered);
    ClassDB::bind_method(D_METHOD("_setup_ui_listeners"), &GDLinkRuntime::setup_ui_listeners);
    ClassDB::bind_method(D_METHOD("_setup_signal_listeners"), &GDLinkRuntime::setup_signal_listeners);
    ClassDB::bind_method(D_METHOD("_refresh_mouse_position", "screen_position"), &GDLinkRuntime::refresh_mouse_position,
            DEFVAL(Variant()));
    ClassDB::bind_method(D_METHOD("_on_mouse_entered_target"), &GDLinkRuntime::mouse_entered_target);
    ClassDB::bind_method(D_METHOD("_on_mouse_exited_target"), &GDLinkRuntime::mouse_exited_target);
    ClassDB::bind_method(D_METHOD("set_visual_debug_enabled", "enabled"), &GDLinkRuntime::set_visual_debug_enabled);
    ClassDB::bind_method(D_METHOD("consume_visual_debug_events"), &GDLinkRuntime::consume_visual_debug_events);
    ClassDB::bind_method(D_METHOD("clear_visual_debug_events"), &GDLinkRuntime::clear_visual_debug_events);
    ClassDB::bind_method(D_METHOD("_append_visual_debug_events", "events"), &GDLinkRuntime::append_visual_debug_events);
    ClassDB::bind_method(
            D_METHOD("_drain_native_visual_debug_events"), &GDLinkRuntime::drain_native_visual_debug_events);
    ClassDB::bind_method(D_METHOD("_register_visual_debug_debugger_capture"),
            &GDLinkRuntime::register_visual_debug_debugger_capture);
    ClassDB::bind_method(D_METHOD("_on_debugger_message", "message", "data"), &GDLinkRuntime::on_debugger_message);
    ClassDB::bind_method(
            D_METHOD("_apply_visual_debug_focus", "focus_bricks"), &GDLinkRuntime::apply_visual_debug_focus);
    ClassDB::bind_method(
            D_METHOD("_forward_visual_debug_events_to_debugger"), &GDLinkRuntime::forward_visual_debug_events);
    ClassDB::bind_method(D_METHOD("set_fps_display", "enabled"), &GDLinkRuntime::set_fps_display);
    ClassDB::bind_method(D_METHOD("_update_runtime_process_state"), &GDLinkRuntime::update_runtime_process_state);
    ClassDB::bind_method(D_METHOD("_has_watched_variables"), &GDLinkRuntime::has_watched_variables);
    ClassDB::bind_method(D_METHOD("_update_fps_overlay_position"), &GDLinkRuntime::update_fps_overlay_position);
    ClassDB::bind_method(D_METHOD("_apply_character_physics"), &GDLinkRuntime::apply_character_physics);
    ClassDB::bind_method(D_METHOD("_apply_accumulated_simple_moves"), &GDLinkRuntime::apply_accumulated_simple_moves);
    ClassDB::bind_method(D_METHOD("_check_fps_look_mouse_release"), &GDLinkRuntime::check_fps_look_mouse_release);
    ClassDB::bind_method(D_METHOD("_pre_init_fps_look_for_state", "mask"), &GDLinkRuntime::pre_init_fps_look_for_state);
    ClassDB::bind_method(D_METHOD("_deactivate_fps_look_mode"), &GDLinkRuntime::deactivate_fps_look_mode);
    ClassDB::bind_method(
            D_METHOD("_store_received_message", "subject", "body", "sender"), &GDLinkRuntime::store_received_message);
    ClassDB::bind_method(D_METHOD("_get_received_messages"), &GDLinkRuntime::get_received_messages_copy);
}

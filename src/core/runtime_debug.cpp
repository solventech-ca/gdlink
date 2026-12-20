#include "runtime_debug.h"
#include "runtime_input.h"

#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/engine_debugger.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/performance.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

ObjectID GDLinkRuntimeDebug::debugger_hook = ObjectID();

namespace {
constexpr int64_t RING_LIMIT = 1000;
constexpr int64_t FORWARD_EVERY = 1;
constexpr int64_t WATCH_INTERVAL_MSEC = 1000;
const char *CAPTURE = "gdlink_debug";
const char *EVENTS_MESSAGE = "gdlink_debug:events";
const char *HELLO_MESSAGE = "gdlink_debug:hello";
const char *RUNTIME_GROUP = "gdlink_visual_debug_runtimes";
const char *OVERLAY_POSITION_METHOD = "_update_fps_overlay_position";

// A live Object held in a Variant (null, or freed, gives nullptr: GDScript's "if not x").
Object *live(const Variant &p_value) {
    if (p_value.get_type() != Variant::OBJECT) return nullptr;
    const ObjectID id = p_value.operator ObjectID();
    return id.is_valid() ? ObjectDB::get_instance(id) : nullptr;
}

Object *manager(Node *p_runtime) { return live(p_runtime->get("cpp_manager")); }

bool editor_hint() { return Engine::get_singleton()->is_editor_hint(); }

double monitor(Performance::Monitor p_monitor) { return Performance::get_singleton()->get_monitor(p_monitor); }
} // namespace

// EngineDebugger seam (tests replace it with a recorder)

namespace {
Object *hook(ObjectID p_id) { return p_id.is_valid() ? ObjectDB::get_instance(p_id) : nullptr; }
} // namespace

void GDLinkRuntimeDebug::set_debugger_hook(Object *p_hook) {
    debugger_hook = p_hook ? p_hook->get_instance_id() : ObjectID();
}

namespace {
bool dbg_is_active(ObjectID p_hook) {
    if (Object *h = hook(p_hook)) return h->call("_dbg_is_active");
    return EngineDebugger::get_singleton()->is_active();
}
bool dbg_has_capture(ObjectID p_hook, const StringName &p_name) {
    if (Object *h = hook(p_hook)) return h->call("_dbg_has_capture", p_name);
    return EngineDebugger::get_singleton()->has_capture(p_name);
}
void dbg_register_capture(ObjectID p_hook, const StringName &p_name, const Callable &p_callable) {
    if (Object *h = hook(p_hook)) {
        h->call("_dbg_register_capture", p_name, p_callable);
        return;
    }
    EngineDebugger::get_singleton()->register_message_capture(p_name, p_callable);
}
void dbg_unregister_capture(ObjectID p_hook, const StringName &p_name) {
    if (Object *h = hook(p_hook)) {
        h->call("_dbg_unregister_capture", p_name);
        return;
    }
    EngineDebugger::get_singleton()->unregister_message_capture(p_name);
}
void dbg_send(ObjectID p_hook, const String &p_message, const Array &p_data) {
    if (Object *h = hook(p_hook)) {
        h->call("_dbg_send", p_message, p_data);
        return;
    }
    EngineDebugger::get_singleton()->send_message(p_message, p_data);
}
} // namespace

// Visual debug events

void GDLinkRuntimeDebug::set_enabled(Node *p_runtime, bool p_enabled) {
    if (!p_runtime) return;
    p_runtime->set("visual_debug_enabled", p_enabled);
    // Native capture needs both: Visual Debug on and this runtime in the editor's focus.
    if (Object *m = manager(p_runtime); m && m->has_method("set_visual_debug_enabled")) {
        m->call("set_visual_debug_enabled", p_enabled && (bool)p_runtime->get("_visual_debug_should_emit"));
    }
    if (!p_enabled) clear_events(p_runtime);
}

Array GDLinkRuntimeDebug::consume_events(Node *p_runtime) {
    if (!p_runtime) return Array();
    Array events = p_runtime->get("_visual_debug_events");
    Array copy = events.duplicate(true);
    events.clear();
    return copy;
}

void GDLinkRuntimeDebug::clear_events(Node *p_runtime) {
    if (!p_runtime) return;
    Array events = p_runtime->get("_visual_debug_events");
    events.clear();
    if (Object *m = manager(p_runtime); m && m->has_method("clear_visual_debug_events")) {
        m->call("clear_visual_debug_events");
    }
}

void GDLinkRuntimeDebug::append_events(Node *p_runtime, const Array &p_events) {
    if (!p_runtime || p_events.is_empty()) return;
    const String runtime_path = p_runtime->is_inside_tree() ? String(p_runtime->get_path()) : String();
    Node *owner = p_runtime->get_parent();
    const String owner_path = owner && owner->is_inside_tree() ? String(owner->get_path()) : String();
    Array buffer = p_runtime->get("_visual_debug_events");
    for (int64_t i = 0; i < p_events.size(); i++) {
        if (p_events[i].get_type() != Variant::DICTIONARY) continue;
        const Dictionary event = p_events[i];
        // Drop the per-tick "listener evaluated" heartbeat: with many runtimes it floods the debugger channel.
        if (event.get("category", "").stringify() == "listener" && event.get("event", "").stringify() == "evaluated")
            continue;
        Dictionary normalized = event.duplicate(true);
        normalized["runtime_path"] = normalized.get("runtime_path", runtime_path);
        normalized["owner_path"] = normalized.get("owner_path", owner_path);
        buffer.append(normalized);
    }
    while (buffer.size() > RING_LIMIT) buffer.pop_front();
}

void GDLinkRuntimeDebug::drain_native(Node *p_runtime) {
    if (!p_runtime || !(bool)p_runtime->get("visual_debug_enabled")) return;
    Object *m = manager(p_runtime);
    if (!m || !m->has_method("get_visual_debug_events")) return;
    const Array native_events = m->call("get_visual_debug_events");
    if (!native_events.is_empty()) append_events(p_runtime, native_events);
    if (m->has_method("clear_visual_debug_events")) m->call("clear_visual_debug_events");
}

void GDLinkRuntimeDebug::forward(Node *p_runtime) {
    // Game -> editor, only with the editor's remote debugger attached: shipped games never pay for it.
    if (!p_runtime || editor_hint()) return;
    if (!(bool)p_runtime->get("visual_debug_enabled") || !dbg_is_active(debugger_hook)) return;
    if (!(bool)p_runtime->get("_visual_debug_should_emit")) {
        Array events = p_runtime->get("_visual_debug_events");
        events.clear();  // not the focused runtime: keep the buffer from growing
        return;
    }
    const int64_t count = (int64_t)p_runtime->get("_visual_debug_forward_count") + 1;
    p_runtime->set("_visual_debug_forward_count", count);
    if (count % FORWARD_EVERY != 0) return;
    if (Array(p_runtime->get("_visual_debug_events")).is_empty()) return;
    Array payload;
    payload.push_back(consume_events(p_runtime));
    dbg_send(debugger_hook, EVENTS_MESSAGE, payload);
}

void GDLinkRuntimeDebug::register_capture(Node *p_runtime) {
    if (!p_runtime || !dbg_is_active(debugger_hook)) return;
    // Every runtime joins the broadcast group; only the first registers the shared, process-wide capture.
    p_runtime->add_to_group(RUNTIME_GROUP);
    if (!dbg_has_capture(debugger_hook, CAPTURE)) {
        dbg_register_capture(debugger_hook, CAPTURE, Callable(p_runtime, "_on_debugger_message"));
        p_runtime->set("_visual_debug_debugger_capture_registered", true);
    }
    // Handshake: the editor answers "enable" if Visual Debug is armed (every runtime says hello: late siblings too).
    dbg_send(debugger_hook, HELLO_MESSAGE, Array());
}

void GDLinkRuntimeDebug::release_capture(Node *p_runtime) {
    if (!p_runtime) return;
    if ((bool)p_runtime->get("_visual_debug_debugger_capture_registered") && dbg_is_active(debugger_hook)) {
        if (dbg_has_capture(debugger_hook, CAPTURE)) dbg_unregister_capture(debugger_hook, CAPTURE);
        p_runtime->set("_visual_debug_debugger_capture_registered", false);
    }
}

bool GDLinkRuntimeDebug::on_debugger_message(Node *p_runtime, const String &p_message, const Array &p_data) {
    // Editor -> game ("gdlink_debug:" stripped), broadcast to every runtime, not only the capture's owner.
    if (!p_runtime) return false;
    SceneTree *tree = p_runtime->get_tree();
    if (p_message == "enable" || p_message == "disable") {
        if (tree) tree->call_group(RUNTIME_GROUP, "set_visual_debug_enabled", p_message == "enable");
        return true;
    }
    if (p_message == "focus") {
        const Array focus = p_data.size() > 0 && p_data[0].get_type() == Variant::ARRAY ? Array(p_data[0]) : Array();
        if (tree) tree->call_group(RUNTIME_GROUP, "_apply_visual_debug_focus", focus);
        return true;
    }
    return false;
}

void GDLinkRuntimeDebug::apply_focus(Node *p_runtime, const Array &p_focus_bricks) {
    if (!p_runtime) return;
    bool emit = p_focus_bricks.is_empty();
    if (!emit) {
        const Dictionary brick_data = p_runtime->get("brick_data");
        for (int64_t i = 0; i < p_focus_bricks.size() && !emit; i++) {
            emit = brick_data.has(p_focus_bricks[i].stringify());
        }
    }
    p_runtime->set("_visual_debug_should_emit", emit);
    // Only the focused runtime keeps native event capture on, and only while Visual Debug is on: a focus change while
    // it is off does not turn capture back on.
    if (Object *m = manager(p_runtime); m && m->has_method("set_visual_debug_enabled")) {
        m->call("set_visual_debug_enabled", emit && (bool)p_runtime->get("visual_debug_enabled"));
    }
}

// FPS overlay

namespace {
void connect_viewport_resize(Node *p_runtime) {
    if ((bool)p_runtime->get("_fps_viewport_connection_active")) return;
    Viewport *viewport = p_runtime->get_viewport();
    const Callable callback(p_runtime, OVERLAY_POSITION_METHOD);
    if (viewport && !viewport->is_connected("size_changed", callback)) {
        viewport->connect("size_changed", callback);
        p_runtime->set("_fps_viewport_connection_active", true);
    }
}

void disconnect_viewport_resize(Node *p_runtime) {
    if (!(bool)p_runtime->get("_fps_viewport_connection_active")) return;
    Viewport *viewport = p_runtime->get_viewport();
    const Callable callback(p_runtime, OVERLAY_POSITION_METHOD);
    if (viewport && viewport->is_connected("size_changed", callback)) viewport->disconnect("size_changed", callback);
    p_runtime->set("_fps_viewport_connection_active", false);
}

}  // namespace

void GDLinkRuntimeDebug::set_fps_display(Node *p_runtime, bool p_enabled) {
    if (!p_runtime) return;
    if (p_enabled) {
        if (!live(p_runtime->get("_fps_label"))) {
            CanvasLayer *canvas = memnew(CanvasLayer);
            canvas->set_layer(127);  // just below the VisualDebugConsole (128)
            canvas->set_name("FPSOverlay");
            p_runtime->set("_fps_canvas", canvas);
            p_runtime->add_child(canvas);
            if (editor_hint()) canvas->set_owner(nullptr);
            Label *label = memnew(Label);
            label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_LEFT);
            label->set_vertical_alignment(VERTICAL_ALIGNMENT_BOTTOM);
            label->add_theme_font_size_override("font_size", 16);
            label->add_theme_color_override("font_color", Color(0, 1, 0, 1));
            label->add_theme_color_override("font_shadow_color", Color(0, 0, 0, 0.8));
            label->add_theme_constant_override("shadow_offset_x", 1);
            label->add_theme_constant_override("shadow_offset_y", 1);
            p_runtime->set("_fps_label", label);
            canvas->add_child(label);
            connect_viewport_resize(p_runtime);
            update_overlay_position(p_runtime);
        }
        if (Object *canvas = live(p_runtime->get("_fps_canvas"))) canvas->set("visible", true);
        p_runtime->set_process(true);
    } else {
        if (Object *canvas = live(p_runtime->get("_fps_canvas"))) canvas->set("visible", false);
        disconnect_viewport_resize(p_runtime);
        update_process_state(p_runtime);
    }
}

void GDLinkRuntimeDebug::process(Node *p_runtime) {
    if (!p_runtime) return;
    Object *label = live(p_runtime->get("_fps_label"));
    Object *canvas = live(p_runtime->get("_fps_canvas"));
    if (label && canvas && (bool)canvas->get("visible")) {
        label->set("text", build_overlay_text());
        update_overlay_position(p_runtime);
    }
    log_watched_variables(p_runtime);
}

void GDLinkRuntimeDebug::update_overlay_position(Node *p_runtime) {
    if (!p_runtime) return;
    Control *label = Object::cast_to<Control>(live(p_runtime->get("_fps_label")));
    Object *canvas = live(p_runtime->get("_fps_canvas"));
    if (!label || !canvas || !(bool)canvas->get("visible")) return;
    Viewport *viewport = p_runtime->get_viewport();
    if (!viewport) return;
    double height = viewport->get_visible_rect().size.y;
    if (height == 0.0) height = (double)Vector2i(viewport->get("size")).y;
    const double y = height - label->get_combined_minimum_size().y - 10.0;
    label->set_position(Vector2(10.0, MAX(10.0, y)));
}

void GDLinkRuntimeDebug::update_process_state(Node *p_runtime) {
    if (!p_runtime) return;
    if (editor_hint()) {
        p_runtime->set_process(false);
        return;
    }
    Object *canvas = live(p_runtime->get("_fps_canvas"));
    const bool needs_fps = canvas && (bool)canvas->get("visible");
    p_runtime->set_process(needs_fps || has_watched_variables(p_runtime));
}

String GDLinkRuntimeDebug::build_overlay_text() {
    String text =
            vformat("FPS %.1f | frame %.2f ms | physics %.2f ms | draws %d | limit %s", monitor(Performance::TIME_FPS),
                    monitor(Performance::TIME_PROCESS) * 1000.0, monitor(Performance::TIME_PHYSICS_PROCESS) * 1000.0,
                    (int64_t)monitor(Performance::RENDER_TOTAL_DRAW_CALLS_IN_FRAME), describe_fps_limit());
    // Second line: memory (static memory is tracked in debug builds only, so it is left out when 0) and scene size.
    const double memory_mb = monitor(Performance::MEMORY_STATIC) / 1048576.0;
    const String memory_text = memory_mb > 0.0 ? vformat("memory %.0f MB | ", memory_mb) : String();
    return text +
            vformat("\n%snodes %d | objects %d", memory_text, (int64_t)monitor(Performance::OBJECT_NODE_COUNT),
                    (int64_t)monitor(Performance::OBJECT_COUNT));
}

String GDLinkRuntimeDebug::describe_fps_limit() {
    const int64_t cap = Engine::get_singleton()->get_max_fps();
    if (cap > 0) return String::num_int64(cap);
    switch ((int64_t)ProjectSettings::get_singleton()->get_setting("display/window/vsync/vsync_mode", 1)) {
        case 0: return "vsync off";
        case 1: return "vsync on";
        case 2: return "vsync adaptive";
        case 3: return "vsync mailbox";
        default: return "vsync?";
    }
}

// Watched variables

namespace {
Dictionary global_variables() {
    const Variant globals = ProjectSettings::get_singleton()->get_setting("gdlink/global_variables", Dictionary());
    return globals.get_type() == Variant::DICTIONARY ? Dictionary(globals) : Dictionary();
}

Variant read_global(Node *p_runtime, const String &p_name, const Variant &p_fallback) {
    if (p_runtime->has_node(NodePath("/root/GDLinkGlobals"))) {
        Node *globals = p_runtime->get_node<Node>(NodePath("/root/GDLinkGlobals"));
        if (globals && globals->has_method("get_variable")) return globals->call("get_variable", p_name);
    }
    return p_fallback;
}

void log_value(Node *p_runtime, const String &p_scope, const String &p_name, const Variant &p_value) {
    const String key = vformat("%s:%s", p_scope, p_name);
    const String signature = UtilityFunctions::var_to_str(p_value);
    Dictionary signatures = p_runtime->get("_watched_variable_signatures");
    if (signatures.get(key, "") == Variant(signature)) return;  // unchanged
    signatures[key] = signature;
    p_runtime->call("_visual_debug_log", "Variable", vformat("[VarWatch] %s:%s = %s", p_scope, p_name, signature));
}
}  // namespace

bool GDLinkRuntimeDebug::has_watched_variables(Node *p_runtime) {
    if (!p_runtime) return false;
    Node *parent = p_runtime->get_parent();
    if (parent && parent->has_meta("local_var_debug")) {
        const Dictionary local_debug = parent->get_meta("local_var_debug", Dictionary());
        const Array keys = local_debug.keys();
        for (int64_t i = 0; i < keys.size(); i++) {
            if ((bool)local_debug[keys[i]]) return true;
        }
    }
    const Dictionary globals = global_variables();
    const Array names = globals.keys();
    for (int64_t i = 0; i < names.size(); i++) {
        const Variant &data = globals[names[i]];
        if (data.get_type() == Variant::DICTIONARY && (bool)Dictionary(data).get("debug", false)) return true;
    }
    return false;
}

void GDLinkRuntimeDebug::log_watched_variables(Node *p_runtime) {
    if (!p_runtime) return;
    const int64_t now = GDLinkRuntimeInput::now_msec();
    if (now - (int64_t)p_runtime->get("_watched_variable_last_log_msec") < WATCH_INTERVAL_MSEC) return;
    p_runtime->set("_watched_variable_last_log_msec", now);
    Node *parent = p_runtime->get_parent();
    if (parent && parent->has_meta("local_var_debug")) {
        const Dictionary local_debug = parent->get_meta("local_var_debug", Dictionary());
        const Dictionary local_vars = parent->get_meta("local_variables", Dictionary());
        const Array names = local_debug.keys();
        for (int64_t i = 0; i < names.size(); i++) {
            if (!(bool)local_debug[names[i]]) continue;
            log_value(p_runtime, "Local", names[i].stringify(), local_vars.get(names[i], Variant()));
        }
    }
    const Dictionary globals = global_variables();
    const Array names = globals.keys();
    for (int64_t i = 0; i < names.size(); i++) {
        const Variant &data = globals[names[i]];
        if (data.get_type() != Variant::DICTIONARY || !(bool)Dictionary(data).get("debug", false)) continue;
        const String name = names[i].stringify();
        log_value(p_runtime, "Global", name, read_global(p_runtime, name, Dictionary(data).get("value", Variant())));
    }
}

// Bindings

void GDLinkRuntimeDebug::_bind_methods() {
    const StringName cls = "GDLinkRuntimeDebug";
    ClassDB::bind_static_method(cls, D_METHOD("set_enabled", "runtime", "enabled"), &GDLinkRuntimeDebug::set_enabled);
    ClassDB::bind_static_method(cls, D_METHOD("consume_events", "runtime"), &GDLinkRuntimeDebug::consume_events);
    ClassDB::bind_static_method(cls, D_METHOD("clear_events", "runtime"), &GDLinkRuntimeDebug::clear_events);
    ClassDB::bind_static_method(
            cls, D_METHOD("append_events", "runtime", "events"), &GDLinkRuntimeDebug::append_events);
    ClassDB::bind_static_method(cls, D_METHOD("drain_native", "runtime"), &GDLinkRuntimeDebug::drain_native);
    ClassDB::bind_static_method(cls, D_METHOD("forward", "runtime"), &GDLinkRuntimeDebug::forward);
    ClassDB::bind_static_method(cls, D_METHOD("register_capture", "runtime"), &GDLinkRuntimeDebug::register_capture);
    ClassDB::bind_static_method(cls, D_METHOD("release_capture", "runtime"), &GDLinkRuntimeDebug::release_capture);
    ClassDB::bind_static_method(cls, D_METHOD("on_debugger_message", "runtime", "message", "data"),
            &GDLinkRuntimeDebug::on_debugger_message);
    ClassDB::bind_static_method(
            cls, D_METHOD("apply_focus", "runtime", "focus_bricks"), &GDLinkRuntimeDebug::apply_focus);
    ClassDB::bind_static_method(
            cls, D_METHOD("set_fps_display", "runtime", "enabled"), &GDLinkRuntimeDebug::set_fps_display);
    ClassDB::bind_static_method(cls, D_METHOD("process", "runtime"), &GDLinkRuntimeDebug::process);
    ClassDB::bind_static_method(
            cls, D_METHOD("update_overlay_position", "runtime"), &GDLinkRuntimeDebug::update_overlay_position);
    ClassDB::bind_static_method(
            cls, D_METHOD("update_process_state", "runtime"), &GDLinkRuntimeDebug::update_process_state);
    ClassDB::bind_static_method(cls, D_METHOD("build_overlay_text"), &GDLinkRuntimeDebug::build_overlay_text);
    ClassDB::bind_static_method(cls, D_METHOD("describe_fps_limit"), &GDLinkRuntimeDebug::describe_fps_limit);
    ClassDB::bind_static_method(
            cls, D_METHOD("has_watched_variables", "runtime"), &GDLinkRuntimeDebug::has_watched_variables);
    ClassDB::bind_static_method(
            cls, D_METHOD("log_watched_variables", "runtime"), &GDLinkRuntimeDebug::log_watched_variables);
    ClassDB::bind_static_method(cls, D_METHOD("set_debugger_hook", "hook"), &GDLinkRuntimeDebug::set_debugger_hook);
}

#include "scheduler.h"
#include "runtime_node.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>
#include <unordered_map>

using namespace godot;

GDLinkScheduler *GDLinkScheduler::singleton = nullptr;

namespace {
Node *node_of(uint64_t p_id) { return Object::cast_to<Node>(ObjectDB::get_instance(ObjectID(p_id))); }
bool contains(const std::vector<uint64_t> &p_list, uint64_t p_id) {
    return std::find(p_list.begin(), p_list.end(), p_id) != p_list.end();
}
void erase_id(std::vector<uint64_t> &p_list, uint64_t p_id) {
    p_list.erase(std::remove(p_list.begin(), p_list.end(), p_id), p_list.end());
}
} // namespace

double GDLinkScheduler::validate_tick_rate(const Variant &p_value, bool *r_invalid) {
    double rate = DEFAULT_TICK_RATE;
    bool invalid = true;
    if (p_value.get_type() == Variant::INT || p_value.get_type() == Variant::FLOAT) {
        const double v = (double)p_value;
        if (std::isfinite(v) && v >= MIN_TICK_RATE && v <= MAX_TICK_RATE) {
            rate = v;
            invalid = false;
        }
    }
    if (r_invalid) *r_invalid = invalid;
    return rate;
}

GDLinkScheduler::GDLinkScheduler() {
    set_name("GDLinkScheduler");
    set_process_mode(PROCESS_MODE_ALWAYS);  // each runtime's own can_process() decides whether it ticks
    set_process_priority(-100);
    set_physics_process_priority(-100);  // before physics bodies
    ProjectSettings *ps = ProjectSettings::get_singleton();
    if (ps && ps->has_setting("gdlink/runtime/logic_tick_rate")) {
        const Variant setting = ps->get_setting("gdlink/runtime/logic_tick_rate");
        tick_rate = validate_tick_rate(setting, &tick_rate_invalid);
        if (tick_rate_invalid) {
            UtilityFunctions::push_warning(
                    vformat("GDLink: gdlink/runtime/logic_tick_rate must be a number from %d to %d; using %d.",
                            (int)MIN_TICK_RATE, (int)MAX_TICK_RATE, (int)DEFAULT_TICK_RATE));
        }
    }
}

GDLinkScheduler::~GDLinkScheduler() {
    if (singleton == this) { singleton = nullptr; }
}

void GDLinkScheduler::_notification(int p_what) {
    if (p_what == NOTIFICATION_READY) {
        set_physics_process(true);
    } else if (p_what == NOTIFICATION_PREDELETE && singleton == this) {
        singleton = nullptr;
    }
}

GDLinkScheduler *GDLinkScheduler::ensure(Node *p_node) {
    if (singleton) { return singleton; }
    if (!p_node || !p_node->is_inside_tree() || Engine::get_singleton()->is_editor_hint()) { return nullptr; }
    SceneTree *tree = p_node->get_tree();
    if (!tree || !tree->get_root()) { return nullptr; }
    singleton = memnew(GDLinkScheduler);
    tree->get_root()->call_deferred("add_child", singleton);  // the tree may be busy setting up the scene
    return singleton;
}

void GDLinkScheduler::register_runtime(Node *p_runtime) {
    GDLinkScheduler *s = ensure(p_runtime);
    if (!s || !p_runtime) { return; }
    const uint64_t id = (uint64_t)p_runtime->get_instance_id();
    if (s->ticking) {
        erase_id(s->pending_remove, id);
        if (!contains(s->runtimes, id) && !contains(s->pending_add, id)) s->pending_add.push_back(id);
    } else if (!contains(s->runtimes, id)) {
        s->runtimes.push_back(id);
    }
}

void GDLinkScheduler::unregister_runtime(Node *p_runtime) {
    GDLinkScheduler *s = singleton;
    if (!s || !p_runtime) { return; }
    const uint64_t id = (uint64_t)p_runtime->get_instance_id();
    if (s->ticking) {
        erase_id(s->pending_add, id);
        if (!contains(s->pending_remove, id)) s->pending_remove.push_back(id);
    } else {
        erase_id(s->runtimes, id);
        s->inbox_counts.erase(id);
    }
}

bool GDLinkScheduler::is_active() { return singleton != nullptr && singleton->is_inside_tree(); }

bool GDLinkScheduler::is_registered(uint64_t p_id) const {
    return contains(runtimes, p_id) && !contains(pending_remove, p_id);
}

void GDLinkScheduler::apply_pending() {
    for (uint64_t id : pending_remove) {
        erase_id(runtimes, id);
        inbox_counts.erase(id);
    }
    pending_remove.clear();
    for (uint64_t id : pending_add) {
        if (!contains(runtimes, id)) runtimes.push_back(id);
    }
    pending_add.clear();
}

void GDLinkScheduler::warn_limit(Warning p_which, const String &p_message) {
    // Real (monotonic) time, not game time: a paused or slowed game still gets at most one warning a second per limit.
    const uint64_t now = Time::get_singleton() ? Time::get_singleton()->get_ticks_msec() : 0;
    if (last_warning_ms[p_which] != 0 && now - last_warning_ms[p_which] < 1000) { return; }
    last_warning_ms[p_which] = now == 0 ? 1 : now;
    UtilityFunctions::push_warning(p_message);
}

bool GDLinkScheduler::queue_message(const std::vector<uint64_t> &p_runtimes, const std::vector<uint64_t> &p_hooks,
        const String &p_subject, const String &p_body, Object *p_sender) {
    if (p_body.length() > MAX_TEXT_CHARS || p_subject.length() > MAX_TEXT_CHARS) {
        dropped_size++;
        warn_limit(WARN_SIZE,
                vformat("GDLink: a message subject or body longer than %d characters was dropped (%d dropped in total).",
                        MAX_TEXT_CHARS, dropped_size));
        return false;
    }
    if ((int)outbox.size() >= MAX_QUEUE) {
        dropped_queue++;
        warn_limit(WARN_QUEUE,
                vformat("GDLink: more than %d messages in one tick; extra messages dropped (%d dropped in total).",
                        MAX_QUEUE, dropped_queue));
        return false;
    }
    Message m;
    m.runtimes = p_runtimes;
    m.hooks = p_hooks;
    m.subject = p_subject;
    m.body = p_body;
    m.sender = p_sender ? (uint64_t)p_sender->get_instance_id() : 0;
    outbox.push_back(m);
    sent++;
    return true;
}

void GDLinkScheduler::deliver() {
    std::vector<Message> batch;
    batch.swap(outbox);  // anything sent while delivering (a hook replying) goes to the next tick
    if (batch.empty()) { return; }
    std::unordered_map<uint64_t, size_t> position;  // registration order
    for (size_t i = 0; i < runtimes.size(); i++) { position[runtimes[i]] = i; }
    std::vector<uint64_t> ordered;
    for (const Message &m : batch) {
        Object *sender_obj = m.sender ? ObjectDB::get_instance(ObjectID(m.sender)) : nullptr;
        const Variant sender = sender_obj ? Variant(sender_obj) : Variant();  // a freed sender arrives as null

        // Runtime recipients: registered ones in registration order; the rest are dropped and counted.
        ordered.clear();
        for (uint64_t rid : m.runtimes) {
            if (position.count(rid)) {
                ordered.push_back(rid);
            } else if (node_of(rid)) {
                dropped_inactive++;  // alive but stopped / not registered
            } else {
                dropped_freed++;
            }
        }
        std::stable_sort(
                ordered.begin(), ordered.end(), [&](uint64_t a, uint64_t b) { return position[a] < position[b]; });
        for (uint64_t rid : ordered) {
            Node *rt = node_of(rid);
            if (!rt || !rt->is_inside_tree()) {
                dropped_freed++;  // freed, or left the tree since it was sent
                continue;
            }
            const int64_t count = inbox_counts.get(rid, 0);
            if (count >= MAX_INBOX) {
                dropped_inbox++;
                warn_limit(WARN_INBOX,
                        vformat("GDLink: '%s' has %d undelivered messages; extra messages dropped (%d dropped in total).",
                                rt->get_parent() ? String(rt->get_parent()->get_name()) : String(rt->get_name()),
                                MAX_INBOX, dropped_inbox));
                continue;
            }
            inbox_counts[rid] = count + 1;
            rt->call("_store_received_message", m.subject, m.body, sender);
            delivered++;
        }
        // Script hooks: after the runtimes, in the tree order captured at send time; called while paused too (like a
        // signal), but never on a freed node or one outside the tree.
        for (uint64_t hid : m.hooks) {
            Node *n = node_of(hid);
            if (!n || !n->is_inside_tree() || !n->has_method("on_message")) {
                dropped_hooks++;
                continue;
            }
            n->call("on_message", m.subject, m.body, sender);
            hook_calls++;
        }
    }
}

void GDLinkScheduler::run_tick(double p_delta) {
    ticking = true;
    apply_pending();
    deliver();
    if (is_inside_tree()) {
        // Global time advances once per tick, and only when the globals node itself can process: a paused tree
        // freezes global timers, even though this node keeps running.
        Node *globals = get_tree()->get_root()->get_node_or_null(NodePath("GDLinkGlobals"));
        if (globals && globals->can_process() && globals->has_method("advance_global_timers")) {
            globals->call("advance_global_timers", p_delta);
        }
    }
    // Membership is the set registered at the start of this tick: unregistering mid-tick takes effect next tick (a
    // stopped runtime returns at once from its own tick). Freed runtimes and ones out of the tree are skipped now.
    const std::vector<uint64_t> order = runtimes;
    for (uint64_t id : order) {
        Node *rt = node_of(id);
        if (!rt) {
            if (!contains(pending_remove, id)) pending_remove.push_back(id);  // freed: removed at the end of this tick
            continue;
        }
        if (!rt->is_inside_tree() || !rt->can_process()) {
            continue;  // paused (or not in the tree): its inbox keeps its messages, bounded
        }
        if (!inbox_counts.is_empty()) inbox_counts.erase(id);
        // A plain GDLinkRuntime is ticked directly; a scripted runtime node (which may define its own
        // _scheduled_tick, as the parity tests' runtimes do) is called by name.
        GDLinkRuntime *native = Object::cast_to<GDLinkRuntime>(rt);
        if (native && native->get_script().get_type() == Variant::NIL) {
            native->scheduled_tick(p_delta);
        } else {
            rt->call(GDLinkRuntimeTick::keys().scheduled_tick, p_delta);
        }
    }
    ticks++;
    ticking = false;
    apply_pending();
}

int GDLinkScheduler::advance_clock(double p_delta) {
    if (ticking || !std::isfinite(p_delta) || p_delta <= 0.0) { return 0; }
    const double period = 1.0 / tick_rate;
    accumulator += p_delta;
    int n = 0;
    while (accumulator + 1e-9 >= period && n < MAX_CATCH_UP_TICKS) {
        run_tick(period);
        accumulator -= period;
        n++;
    }
    if (accumulator + 1e-9 >= period) {
        dropped_time_ticks += (int64_t)((accumulator + 1e-9) / period);
        accumulator = std::fmod(accumulator + 1e-9, period);
    }
    if (accumulator < 0.0) accumulator = 0.0;
    return n;
}

void GDLinkScheduler::_physics_process(double p_delta) { advance_clock(p_delta); }

bool GDLinkScheduler::tick_now(double p_delta) {
    if (ticking) {
        rejected_reentrant++;
        warn_limit(WARN_REENTRANT, "GDLink: GDLinkScheduler.tick_now() was called during a tick and ignored.");
        return false;
    }
    run_tick(p_delta > 0.0 && std::isfinite(p_delta) ? p_delta : 1.0 / tick_rate);
    return true;
}

Dictionary GDLinkScheduler::get_stats() const {
    Dictionary d;
    d["ticks"] = ticks;
    d["runtimes"] = (int64_t)runtimes.size();
    d["tick_rate"] = tick_rate;
    d["tick_rate_invalid"] = tick_rate_invalid;
    d["dropped_time_ticks"] = dropped_time_ticks;
    d["sent"] = sent;  // messages accepted (envelopes)
    d["queued"] = (int64_t)outbox.size();  // envelopes waiting for the next tick
    d["delivered"] = delivered;  // runtime inbox deliveries (one per recipient)
    d["hook_calls"] = hook_calls;  // on_message calls (one per hook)
    d["dropped_size"] = dropped_size;  // envelopes
    d["dropped_queue"] = dropped_queue;  // envelopes
    d["dropped_inbox"] = dropped_inbox;  // runtime recipients
    d["dropped_freed"] = dropped_freed;  // runtime recipients
    d["dropped_inactive"] = dropped_inactive;  // runtime recipients
    d["dropped_hooks"] = dropped_hooks;  // hook recipients
    d["rejected_reentrant"] = rejected_reentrant;
    return d;
}

Array GDLinkScheduler::get_registered_runtimes() const {
    Array out;
    for (uint64_t id : runtimes) {
        Node *n = node_of(id);
        if (n) out.push_back(n);
    }
    return out;
}

void GDLinkScheduler::_bind_methods() {
    ClassDB::bind_static_method(
            "GDLinkScheduler", D_METHOD("register_runtime", "runtime"), &GDLinkScheduler::register_runtime);
    ClassDB::bind_static_method(
            "GDLinkScheduler", D_METHOD("unregister_runtime", "runtime"), &GDLinkScheduler::unregister_runtime);
    ClassDB::bind_static_method("GDLinkScheduler", D_METHOD("is_active"), &GDLinkScheduler::is_active);
    ClassDB::bind_static_method("GDLinkScheduler", D_METHOD("get_instance"), &GDLinkScheduler::get_singleton);
    ClassDB::bind_static_method(
            "GDLinkScheduler", D_METHOD("validate_tick_rate", "value"), &GDLinkScheduler::validate_tick_rate_bound);
    ClassDB::bind_method(D_METHOD("advance_clock", "delta"), &GDLinkScheduler::advance_clock);
    ClassDB::bind_method(D_METHOD("tick_now", "delta"), &GDLinkScheduler::tick_now, DEFVAL(0.0));
    ClassDB::bind_method(D_METHOD("get_stats"), &GDLinkScheduler::get_stats);
    ClassDB::bind_method(D_METHOD("get_registered_runtimes"), &GDLinkScheduler::get_registered_runtimes);
    ClassDB::bind_method(D_METHOD("get_tick_rate"), &GDLinkScheduler::get_tick_rate);
}

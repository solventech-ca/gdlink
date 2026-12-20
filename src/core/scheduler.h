/**
 * GDLinkScheduler: one shared logic clock and one message dispatcher for every GDLink runtime.
 *
 * One node under the SceneTree root runs in the physics step (priority -100). Each shared tick:
 *   1. registrations/removals made since the last tick take effect;
 *   2. every message queued during the previous tick is delivered (snapshot), so a message sent in tick N is seen
 *      in tick N+1 whatever the node order; runtime recipients in registration order, then script hooks;
 *   3. global Timer variables advance once (GDLinkGlobals.advance_global_timers, gated by that node's pause state);
 *   4. each runtime registered at the start of the tick runs its tick in registration order, if it is still alive,
 *      in the tree and can process.
 * Limits are counted separately for message count and size; overflow is dropped, counted (cumulative) and reported at
 * most once a second per limit.
 */

#ifndef GDLINK_SCHEDULER_H
#define GDLINK_SCHEDULER_H

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <vector>

namespace godot {

class GDLinkScheduler : public Node {
    GDCLASS(GDLinkScheduler, Node)

public:
    static constexpr int MAX_CATCH_UP_TICKS = 4;
    static constexpr int MAX_QUEUE = 4096;
    static constexpr int MAX_INBOX = 256;
    static constexpr int MAX_TEXT_CHARS = 4096;  // subject and body each, in Unicode code points (not bytes)
    static constexpr double MIN_TICK_RATE = 1.0;
    static constexpr double MAX_TICK_RATE = 1000.0;
    static constexpr double DEFAULT_TICK_RATE = 60.0;

private:
    struct Message {
        std::vector<uint64_t> runtimes;  // receiving GDLinkRuntime nodes (instance IDs)
        std::vector<uint64_t> hooks;     // other nodes with an on_message(subject, body, sender) script method
        String subject;
        String body;
        uint64_t sender = 0;
    };

    enum Warning { WARN_SIZE, WARN_QUEUE, WARN_INBOX, WARN_REENTRANT, WARN_COUNT };

    static GDLinkScheduler *singleton;

    std::vector<uint64_t> runtimes;      // registration order
    std::vector<uint64_t> pending_add;
    std::vector<uint64_t> pending_remove;
    std::vector<Message> outbox;         // queued this tick, delivered at the start of the next
    Dictionary inbox_counts;             // runtime id -> messages delivered since it last ran
    bool ticking = false;
    double accumulator = 0.0;
    double tick_rate = DEFAULT_TICK_RATE;
    bool tick_rate_invalid = false;

    // Stats (cumulative since the scheduler was created) and bounded reporting.
    int64_t ticks = 0, dropped_time_ticks = 0, sent = 0, delivered = 0, hook_calls = 0;
    int64_t dropped_queue = 0, dropped_size = 0;                       // per message (envelope)
    int64_t dropped_inbox = 0, dropped_freed = 0, dropped_inactive = 0;  // per runtime recipient
    int64_t dropped_hooks = 0;                                         // per hook recipient
    int64_t rejected_reentrant = 0;
    uint64_t last_warning_ms[WARN_COUNT] = { 0, 0, 0, 0 };
    void warn_limit(Warning p_which, const String &p_message);

    bool is_registered(uint64_t p_id) const;
    void apply_pending();
    void deliver();
    void run_tick(double p_delta);

protected:
    static void _bind_methods();
    void _notification(int p_what);

public:
    GDLinkScheduler();
    ~GDLinkScheduler() override;

    static GDLinkScheduler *get_singleton() { return singleton; }
    // The scheduler for the tree that `p_node` is in, created on first use.
    static GDLinkScheduler *ensure(Node *p_node);
    // A finite rate in [MIN_TICK_RATE, MAX_TICK_RATE] from the project setting; anything else gives DEFAULT_TICK_RATE.
    static double validate_tick_rate(const Variant &p_value, bool *r_invalid = nullptr);
    static double validate_tick_rate_bound(const Variant &p_value) { return validate_tick_rate(p_value); }

    static void register_runtime(Node *p_runtime);
    static void unregister_runtime(Node *p_runtime);
    // True once the scheduler is in the tree: from then on it, not GDLinkGlobals._process, advances global time.
    static bool is_active();

    // Dispatcher: queue a message for delivery at the start of the next tick. Returns false when dropped.
    bool queue_message(const std::vector<uint64_t> &p_runtimes, const std::vector<uint64_t> &p_hooks,
            const String &p_subject, const String &p_body, Object *p_sender);

    void _physics_process(double p_delta) override;
    // The physics clock: accumulate `p_delta` (already time-scaled) and run due ticks (at most MAX_CATCH_UP_TICKS).
    // Returns the number of ticks run. _physics_process calls this; tests may call it to drive the real accumulator.
    int advance_clock(double p_delta);

    // Test/diagnostic API. tick_now runs one tick at once (bypassing the clock); it is rejected during a tick.
    bool tick_now(double p_delta);
    Dictionary get_stats() const;
    Array get_registered_runtimes() const;
    double get_tick_rate() const { return tick_rate; }
};

}  // namespace godot

#endif  // GDLINK_SCHEDULER_H

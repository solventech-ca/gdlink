/**
 * MessageListener
 *
 * Listens for messages delivered by the GDLinkScheduler (the one message dispatcher).
 * Messages have a subject string and optional body data.
 *
 */

#ifndef MESSAGE_LISTENER_H
#define MESSAGE_LISTENER_H

#include "../core/logic_brick.h"

namespace godot {

class MessageListener : public LogicBrick {
    GDCLASS(MessageListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    // Cached runtime node (parent of manager)
    Node *_cached_runtime_node;

public:
    MessageListener();
    ~MessageListener() override;

    // Core evaluation - takes array of received messages
    bool evaluate(const Array &received_messages) override;

    // Override from LogicBrick
    void _on_tick() override;
};

} // namespace godot

#endif // MESSAGE_LISTENER_H

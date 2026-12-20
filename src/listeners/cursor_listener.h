/**
 * CursorListener
 *
 * Publishes current cursor position to Local or Global variables and fires
 * according to Always, Moved, or Inside Window modes.
 */

#ifndef CURSOR_LISTENER_H
#define CURSOR_LISTENER_H

#include "../core/logic_brick.h"

namespace godot {

class CursorListener : public LogicBrick {
    GDCLASS(CursorListener, LogicBrick)

protected:
    static void _bind_methods();

private:
    Node *_cached_runtime_node = nullptr;
    Node *_cached_game_object = nullptr;
    bool _verbose_hold_active = false;

public:
    CursorListener();
    ~CursorListener() override;

    bool evaluate();
    void reset_state();

    void _on_tick() override;
};

} // namespace godot

#endif // CURSOR_LISTENER_H

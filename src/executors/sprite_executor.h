#ifndef SPRITE_EXECUTOR_H
#define SPRITE_EXECUTOR_H

#include "../core/logic_brick.h"

namespace godot {

class SpriteExecutor : public LogicBrick {
    GDCLASS(SpriteExecutor, LogicBrick)

protected:
    static void _bind_methods();

public:
    enum Action {
        PLAY,
        STOP,
        PAUSE,
        RESUME,
        SET_FRAME,
        NEXT_FRAME,
        PREVIOUS_FRAME,
        SET_TEXTURE,
        SET_SPEED,
        SET_COLOR,
        BLEND_COLOR,
        SET_ALPHA,
        BLEND_ALPHA,
        LOOP,
        OTHER
    };

private:
    // The action text last seen and what it names (the text is compared once per run, not once per action).
    String action_text;
    Action action_kind = OTHER;
    bool action_known = false;
    Action action_of(const String &p_text);

public:
    SpriteExecutor();

    void execute(Node *runtime_node);
    void execute_action(Node *context) override { execute(context); }
};

} // namespace godot

#endif // SPRITE_EXECUTOR_H

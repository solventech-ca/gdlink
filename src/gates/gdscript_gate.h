/**
 * GDScriptGate - passes when a project GDScript says so.
 *
 * Loads script_path (project files only: res://**.gd, see core/path_policy.h), instantiates it as a RefCounted and
 * calls function_name() (default evaluate) with no arguments; the return value is read as a bool. The instance is
 * cached per script_path.
 *
 * GDLink 2.0 has no inline code: text in a graph never runs as code (a pasted or shared graph can only use scripts
 * that are already in the project). Scenes that still carry the 1.x "mode" / "inline_code" fields load with those
 * fields dropped.
 */

#ifndef GDSCRIPT_GATE_H
#define GDSCRIPT_GATE_H

#include "../core/logic_brick.h"
#include <godot_cpp/classes/ref_counted.hpp>

namespace godot {

class GDScriptGate : public LogicBrick {
    GDCLASS(GDScriptGate, LogicBrick)

private:
    // Script Path cache: avoids loading the script on every evaluation tick.
    String _cached_path;
    Ref<RefCounted> _script_instance;

    bool _evaluate_script_path(const String &p_path, const String &p_function);

protected:
    static void _bind_methods();

public:
    GDScriptGate();

    bool evaluate(const Array &input_states) override;
    void _on_tick() override;
};

} // namespace godot

#endif // GDSCRIPT_GATE_H

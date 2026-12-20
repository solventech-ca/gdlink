// Typed brick configs. An executor that runs every frame parses its properties Dictionary into a plain struct (fields
// and enums instead of keys and option strings) once, when the properties change, and its tick reads the fields.
// The saved data stays the Dictionary; a config only reads it, with the same defaults and fallbacks as before.

#ifndef GDLINK_BRICK_CONFIG_H
#define GDLINK_BRICK_CONFIG_H

#include "logic_brick.h"

#include <cstdint>

namespace godot {
namespace gdlink {

// Holds one brick's parsed Config. Config needs a default constructor and `void parse(const Dictionary &)`.
// The config is parsed again whenever the brick's properties revision changes: an edit (set_property), schema defaults,
// and variable bindings resolved for a tick (pushed and popped around the tick, so a bound brick still sees this
// tick's variable values).
template <typename Config> class BrickConfigCache {
public:
    const Config &get(const LogicBrick *p_brick) {
        const uint64_t revision = p_brick->get_properties_revision();
        if (!parsed || revision != parsed_revision) {
            config = Config();
            config.parse(p_brick->get_properties());
            parsed_revision = revision;
            parsed = true;
        }
        return config;
    }

private:
    Config config;
    uint64_t parsed_revision = 0;
    bool parsed = false;
};

}  // namespace gdlink
}  // namespace godot

#endif  // GDLINK_BRICK_CONFIG_H

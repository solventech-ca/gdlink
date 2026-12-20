/**
 * GDLinkGraph: the graph 2.0 format, validated natively.
 *
 *   {"format": "gdlink.graph", "version": 2,
 *    "bricks": [{"id", "type" (registry id), "enabled", "state_mask", "props" (non-default values), "editor" {...}}],
 *    "connections": [{"from", "to", "to_port"}], "states": {...}}
 *
 * load() never throws away a whole graph for a local problem: a bad brick, property, edge or port is skipped or
 * reset with a diagnostic and the rest loads ("partial"). Only a malformed root, an unsupported version or a hard
 * limit rejects the graph. Diagnostics are bounded.
 */

#ifndef GDLINK_GRAPH_H
#define GDLINK_GRAPH_H

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

namespace godot {

class GDLinkGraph : public Object {
    GDCLASS(GDLinkGraph, Object)

protected:
    static void _bind_methods();

public:
    static constexpr const char *FORMAT = "gdlink.graph";
    static constexpr int VERSION = 2;

    // options: {"host": "Node2D"|"Node3D"|"Control"|"Camera2D"|"Camera3D" (optional),
    //           "variant": "external" (optional: treat internal-only bricks as unknown, as the public build would),
    //           "limits": {"bricks", "connections", "diagnostics"} (optional)}
    // -> {"status": "valid"|"partial"|"reject", "graph": {...} (props with defaults filled), "diagnostics": [
    //     {"kind", "message", "brick"?, "key"?}], "truncated": bool}
    static Dictionary load(const Variant &p_graph, const Dictionary &p_options = Dictionary());

    // A loaded graph -> the in-memory brick records the editor uses
    // ({"name", "brick_type" (display name), "category", "enabled", "properties" (every value), editor fields}),
    // plus "connections" in their {"from", "to", "from_port", "to_port"} shape. -> {"bricks": [], "connections": [],
    // "states": {}}
    static Dictionary to_records(const Dictionary &p_loaded_graph);

    // Records (as above) -> a graph 2.0 dictionary: registry ids, only non-default props, editor layout under
    // "editor". Records naming an unknown brick are dropped with a diagnostic: {"graph", "diagnostics"}.
    static Dictionary from_records(const Array &p_bricks, const Array &p_connections, const Dictionary &p_states);

    // A loaded graph (defaults filled, values normalised) -> the stored form: props equal to their default and default
    // editor fields removed. Saving runs from_records -> load -> compact, so stored values are always normalised.
    static Dictionary compact(const Dictionary &p_loaded_graph);

    // Records (as to_records gives them) -> the records the runtime runs. The editor keeps one copy of a Global brick
    // per State (records with "global": {"group", "member"}), so no wire crosses a State; the runtime joins the copies
    // of each member into one brick: the copy in the lowest State is kept, holding every copy's States, every copy's
    // wires point at it (a wire repeated in each State is kept once), and a property that names a brick (an Executor
    // listener's executor_id) and names a joined copy names the kept brick; other text is left alone. A brick so keeps
    // its running values across a State switch, as any brick in several States does. Records without Global bricks come
    // back unchanged.
    static Dictionary join_global(const Dictionary &p_records);
};

}  // namespace godot

#endif  // GDLINK_GRAPH_H

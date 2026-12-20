/**
 * Native editor graph service (pure record transforms, no GraphNode / GraphEdit access).
 *
 * Used by the editor GDScript (LogicBricksEditor and its helpers):
 *
 *   connection_key(from, from_port, to, to_port)   "from:port->to:port" (ports as integers).
 *   merge_save_connections(visible, hidden, persisted, explicit_removals, brick_ids)
 *                         the connection list save_bricks writes, in STORED order: each persisted edge where it
 *                         was (the current edge when GraphEdit has it; otherwise carried forward as stored unless
 *                         explicitly removed or an endpoint is gone), then edges new since the last save in current
 *                         order (visible then hidden; GraphEdit from_node / to_node become from_brick / to_brick;
 *                         duplicates kept). The order is the saved order, not GraphEdit's connection list, because the
 * runtime fires outputs in saved order. snapshot_connections(visible, hidden) the undo snapshot's "_connections":
 * visible then hidden, deduplicated by key, as {from, from_port, to, to_port}. snapshot_brick(position_offset, metas)
 *                         one brick's undo snapshot from its GraphNode metadata (a Dictionary of the metas the node
 *                         has). Size is deliberately not included.
 *   snapshot_graph(nodes, visible, hidden, state_metadata)
 *                         the full undo snapshot: nodes is [{name, position_offset, metas}] for the GraphNodes in
 *                         order; StateHeader* nodes are skipped; "_state_metadata" only when not empty.
 *   partition_by_visibility(edges, node_visible)
 *                         state-lane projection: edges (visible + previously hidden, GraphEdit vocabulary),
 * node_visible {name: bool} for the GraphNodes. Deduplicated by the port-0 key; returns {connect: [{from_node,
 * from_port 0, to_node, to_port 0}], hidden: [original edges]}. partition_by_user_hidden(edges, user_hidden)
 *                         hide-bricks projection: active edges, user_hidden {name: bool} for existing GraphNodes;
 *                         returns {keep: [...], hide: [copies]} (an edge is hidden when either endpoint is).
 *
 *
 * State lanes and Flow Sweep:
 *   apply_state_mask(selected, operation, state_index)
 *                         Assign / Add / Remove the active edit state on the selected bricks: selected is
 *                         [{name, mask}] in GraphEdit order; returns {changes: [{name, mask}], cleared: [names whose
 *                         mask fell to 0 and was reset to State 1], count, description}.
 *   flow_sweep_design_path(edges, categories, selected, limit)
 *                         Flow Sweep design preview: visible edges, {name: category} of the GraphNodes, the selected
 *                         brick names; roots are the selected Listeners (else every Listener), sorted; depth-first
 *                         with path-local visited sets; at most `limit` steps (stops once full; same prefix as the
 *                         editor's build-then-truncate). Each queue entry is a one-step array, as in the editor.
 *   rename_variable_references(records, scope, old_name, new_name)
 *                         records [{category, brick_type, properties}]: registry variable_name properties in that
 *                         scope, and inline "<base>_var_name" bindings whose "<base>_var_scope" matches; returns
 *                         {changed: [{index, properties}], count} (copies; nothing written).
 *   collect_variable_references(bricks)
 *                         the variables a copy refers to: {local: {name: true}, global: {name: true}} (registry
 *                         variable_name properties present on the brick, "<base>_var_mode" bindings, index bindings).
 *   plan_clipboard_variables(payload, existing_local, existing_global)
 *                         which clipboard variables a paste creates (existing names are kept): {local: {name: {value,
 *                         type?, constraints?, debug?}}, global: {name: entry with decoded value}}.
 *   plan_paste(payload, new_ids, state_index, existing_names)
 *                         a paste into the active state without touching the payload: {bricks: copies with
 *                         state_mask = 1 << state_index, id_map: {old: new}, connections: [{from_node, 0, to_node, 0}]
 *                         remapped (an unmapped endpoint keeps its name, as the editor does) and kept only when both
 *                         ends exist among existing_names + new_ids, state_meta: the first states_data entry or {}}.
 *
 * Views stay in GDScript: this service never touches nodes.
 */

#ifndef GDLINK_EDITOR_GRAPH_H
#define GDLINK_EDITOR_GRAPH_H

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

namespace godot {

class GDLinkEditorGraph : public Object {
    GDCLASS(GDLinkEditorGraph, Object)

protected:
    static void _bind_methods();

public:
    static String connection_key(
            const Variant &p_from, const Variant &p_from_port, const Variant &p_to, const Variant &p_to_port);
    static Array merge_save_connections(const Array &p_visible, const Array &p_hidden, const Array &p_persisted,
            const Dictionary &p_explicit_removals, const Array &p_brick_ids);
    static Array snapshot_connections(const Array &p_visible, const Array &p_hidden);
    static Dictionary snapshot_brick(const Vector2 &p_position_offset, const Dictionary &p_metas);
    static Dictionary snapshot_graph(
            const Array &p_nodes, const Array &p_visible, const Array &p_hidden, const Dictionary &p_state_metadata);
    static Dictionary partition_by_visibility(const Array &p_edges, const Dictionary &p_node_visible);
    static Dictionary partition_by_user_hidden(const Array &p_edges, const Dictionary &p_user_hidden);

    static Dictionary apply_state_mask(const Array &p_selected, const String &p_operation, int64_t p_state_index);
    static Array flow_sweep_design_path(
            const Array &p_edges, const Dictionary &p_categories, const Array &p_selected, int64_t p_limit);
    static Dictionary rename_variable_references(
            const Array &p_records, const String &p_scope, const String &p_old_name, const String &p_new_name);
    static Dictionary collect_variable_references(const Array &p_bricks);
    static Dictionary plan_clipboard_variables(
            const Dictionary &p_payload, const Dictionary &p_existing_local, const Dictionary &p_existing_global);
    // Text typed into the editor's variable panels -> a plain value (ValueParse: never an object; NIL if refused).
    static Variant parse_value(const String &p_text);
    static Dictionary plan_paste(
            const Dictionary &p_payload, const Array &p_new_ids, int64_t p_state_index, const Array &p_existing_names);
};

} // namespace godot

#endif // GDLINK_EDITOR_GRAPH_H

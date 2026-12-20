#ifndef GDLINK_NODE_LOOKUP_H
#define GDLINK_NODE_LOOKUP_H

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/variant/string.hpp>

namespace godot {

/**
 * How bricks turn a node name or path typed in a field into a node. Two orders exist, and each brick keeps the one it
 * has always used, because games rely on which of two same-named nodes is found.
 *
 * find_scene_first (camera, gravity, light, path, servo, transform, track to, ...):
 *   "" or "self"        -> the host
 *   "/root/..."         -> absolute path
 *   "a/b", "..", "../x" -> path relative to the host
 *   "Name"              -> first match in the current scene, then under the host;
 *                          with search_whole_tree, last under the tree root (autoloads, nodes outside the scene).
 *
 * find_host_first (constraint, edit object, label, message, parent, sprite, ...):
 *   ""                  -> nothing
 *   "/root/..."         -> absolute path
 *   anything else       -> path relative to the host, then first match under the host, then in the current scene.
 */
namespace NodeLookup {

Node *find_scene_first(const String &p_identifier, Node *p_host, bool p_search_whole_tree = false);
Node *find_host_first(const String &p_identifier, Node *p_host);

} // namespace NodeLookup

} // namespace godot

#endif // GDLINK_NODE_LOOKUP_H

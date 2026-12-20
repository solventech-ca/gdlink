#include "node_lookup.h"

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/node_path.hpp>

namespace godot {
namespace NodeLookup {

Node *find_scene_first(const String &p_identifier, Node *p_host, bool p_search_whole_tree) {
    if (!p_host) { return nullptr; }
    if (p_identifier.is_empty() || p_identifier == "self") { return p_host; }
    SceneTree *tree = p_host->get_tree();
    if (!tree) { return nullptr; }
    if (p_identifier.begins_with("/")) { return tree->get_root()->get_node_or_null(NodePath(p_identifier)); }
    if (p_identifier.contains("/") || p_identifier.begins_with("..")) {
        return p_host->get_node_or_null(NodePath(p_identifier));
    }
    if (Node *scene = tree->get_current_scene()) {
        if (Node *found = scene->find_child(p_identifier, true, false)) { return found; }
    }
    if (Node *found = p_host->find_child(p_identifier, true, false)) { return found; }
    if (p_search_whole_tree) {
        if (Window *root = tree->get_root()) { return root->find_child(p_identifier, true, false); }
    }
    return nullptr;
}

Node *find_host_first(const String &p_identifier, Node *p_host) {
    if (p_identifier.is_empty() || !p_host) { return nullptr; }
    if (p_identifier.begins_with("/")) { return p_host->get_node_or_null(NodePath(p_identifier)); }
    if (Node *found = p_host->get_node_or_null(NodePath(p_identifier))) { return found; }
    if (Node *found = p_host->find_child(p_identifier, true, false)) { return found; }
    SceneTree *tree = p_host->get_tree();
    Node *scene = tree ? tree->get_current_scene() : nullptr;
    return scene ? scene->find_child(p_identifier, true, false) : nullptr;
}

} // namespace NodeLookup
} // namespace godot

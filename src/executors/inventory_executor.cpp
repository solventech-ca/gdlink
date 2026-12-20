/**
 * InventoryExecutor
 *
 * Session-local inventory operations backed by LogicBrickManager.
 */

#include "inventory_executor.h"
#include "../core/brick_schema.h"

#include "../core/logic_brick_manager.h"
#include "../core/path_policy.h"

#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/texture_rect.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(InventoryExecutor) {
    s.id("inventory_executor")
            .name("Inventory")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("UI")
            .menu_slot(401)
            .icon("GridContainer");
    s.menu_tooltip(
            "Changes an inventory when activated, such as adding or removing items, or moving them between slots.");
    s.prop_string("inventory_name", "inventory").label("Inventory").tooltip("Inventory key shared by Inventory bricks");
    s.prop_option("operation", "Init Inventory",
             { "Init Inventory", "Add Item", "Remove Item", "Set Slot", "Place Item", "Get Slot", "Clear Slot",
                     "Move Item", "Swap Slots", "Refresh UI" })
            .label("Operation")
            .tooltip(
                    "Choose what to do with the inventory, such as creating slots, adding or moving items, reading a slot, or refreshing its UI.");
    s.prop_int("slot_count", 6)
            .label("Slots")
            .tooltip("Number of slots to create/reset")
            .min(1)
            .max(256)
            .visible_if("operation", "Init Inventory");
    s.prop_int("slot_index", 0)
            .label("Slot")
            .tooltip("0-based slot index")
            .min(0)
            .max(255)
            .visible_if("operation", gdl_array({ "Get Slot", "Set Slot", "Place Item", "Clear Slot" }));
    s.prop_option("remove_by", "Item ID", { "Item ID", "Slot Index" })
            .label("Remove By")
            .tooltip("Remove the first matching item ID or clear a specific slot")
            .visible_if("operation", "Remove Item");
    s.prop_int("remove_slot_index", 0)
            .label("Remove Slot")
            .tooltip("0-based slot to clear")
            .min(0)
            .max(255)
            .visible_if("operation", "Remove Item")
            .visible_if("remove_by", "Slot Index");
    s.prop_int("slot_from", 0)
            .label("From")
            .tooltip("0-based source slot")
            .min(0)
            .max(255)
            .visible_if("operation", "Move Item");
    s.prop_int("slot_to", 1)
            .label("To")
            .tooltip("0-based destination slot")
            .min(0)
            .max(255)
            .visible_if("operation", "Move Item");
    s.prop_int("slot_a", 0)
            .label("Slot A")
            .tooltip("First 0-based slot")
            .min(0)
            .max(255)
            .visible_if("operation", "Swap Slots");
    s.prop_int("slot_b", 1)
            .label("Slot B")
            .tooltip("Second 0-based slot")
            .min(0)
            .max(255)
            .visible_if("operation", "Swap Slots");
    s.prop_string("item_id", "")
            .label("Item ID")
            .tooltip("Unique item ID. Empty clears the slot in Set Slot.")
            .visible_if("operation", gdl_array({ "Add Item", "Remove Item", "Set Slot", "Place Item" }));
    s.prop_string("item_name", "")
            .label("Item Name")
            .tooltip("Display name written to ItemLabel")
            .visible_if("operation", gdl_array({ "Add Item", "Set Slot", "Place Item" }));
    s.prop_int("count", 1)
            .label("Count")
            .tooltip("Stack count, clamped to Max Stack")
            .min(0)
            .max(999999)
            .visible_if("operation", gdl_array({ "Add Item", "Set Slot", "Place Item" }));
    s.prop_int("max_stack", 1)
            .label("Max Stack")
            .tooltip("Maximum stack size. 1 hides CountLabel in Refresh UI.")
            .min(1)
            .max(999999)
            .visible_if("operation", gdl_array({ "Add Item", "Set Slot", "Place Item" }));
    s.prop_string("icon_path", "")
            .label("Icon Path")
            .tooltip("Optional res:// Texture2D path for IconRect")
            .visible_if("operation", gdl_array({ "Add Item", "Set Slot", "Place Item" }));
    s.prop_string("output_prefix", "slot")
            .label("Output Prefix")
            .tooltip("[Get Slot] Local variable prefix for slot output fields")
            .visible_if("operation", "Get Slot");
    s.prop_string("grid_node", "")
            .label("Grid")
            .tooltip("[Refresh UI] Container path holding Slot{N} children, relative to the GDLinkRuntime host")
            .visible_if("operation", "Refresh UI");
    s.prop_string("slot_name_pattern", "Slot{N}")
            .label("Slot Pattern")
            .tooltip("[Refresh UI] Slot child naming pattern. {N} is 1-based.")
            .visible_if("operation", "Refresh UI");
    s.prop_string("item_name_label", "ItemLabel")
            .label("Item Label")
            .tooltip("Child Label name for item display")
            .visible_if("operation", "Refresh UI");
    s.prop_string("count_label", "CountLabel")
            .label("Count Label")
            .tooltip("Child Label name for count display")
            .visible_if("operation", "Refresh UI");
    s.prop_string("icon_node", "IconRect")
            .label("Icon Node")
            .tooltip("Child TextureRect name for item icon")
            .visible_if("operation", "Refresh UI");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log inventory operations (controlled by ladybug button)")
            .hidden();
}

namespace {

LogicBrickManager *get_inventory_manager(InventoryExecutor *executor) {
    return executor ? Object::cast_to<LogicBrickManager>(executor->get_parent()) : nullptr;
}

Node *get_runtime_target(Node *runtime_node) { return runtime_node ? runtime_node->get_parent() : nullptr; }

String prop_string(const Dictionary &props, const String &key, const String &fallback = "") {
    return props.get(key, fallback).operator String();
}

int prop_int(const Dictionary &props, const String &key, int fallback = 0) {
    return (int)props.get(key, fallback).operator int64_t();
}

InventorySlot slot_from_props(const Dictionary &props) {
    InventorySlot slot;
    slot.item_id = prop_string(props, "item_id");
    slot.item_name = prop_string(props, "item_name");
    slot.count = prop_int(props, "count", 1);
    slot.max_stack = prop_int(props, "max_stack", 1);
    slot.icon_path = prop_string(props, "icon_path");
    return slot;
}

void write_local_slot(Node *runtime_node, const String &prefix, const InventorySlot &slot) {
    Node *target = get_runtime_target(runtime_node);
    if (!target || prefix.is_empty()) { return; }
    Dictionary local_vars = target->get_meta("local_variables", Dictionary()).operator Dictionary();
    local_vars[prefix + String("_item_id")] = slot.item_id;
    local_vars[prefix + String("_item_name")] = slot.item_name;
    local_vars[prefix + String("_count")] = slot.count;
    local_vars[prefix + String("_max_stack")] = slot.max_stack;
    local_vars[prefix + String("_icon_path")] = slot.icon_path;
    local_vars[prefix + String("_empty")] = slot.is_empty();
    target->set_meta("local_variables", local_vars);
}

Node *find_child_by_name(Node *root, const String &name) {
    if (!root || name.is_empty()) { return nullptr; }
    return root->find_child(name, true, false);
}

void set_label_text(Node *root, const String &child_name, const String &text, bool visible = true) {
    Label *label = Object::cast_to<Label>(find_child_by_name(root, child_name));
    if (!label) { return; }
    label->set_text(text);
    label->set_visible(visible);
}

void set_icon_texture(Node *root, const String &child_name, const String &icon_path) {
    TextureRect *texture_rect = Object::cast_to<TextureRect>(find_child_by_name(root, child_name));
    if (!texture_rect) { return; }
    Ref<Texture2D> texture;
    if (!icon_path.is_empty()) {
        Ref<Resource> resource = GDLinkPathPolicy::load_resource(icon_path, "Inventory");
        texture = resource;
    }
    texture_rect->set_texture(texture);
}

void refresh_ui(Node *runtime_node, LogicBrickManager *manager, const Dictionary &props) {
    if (!runtime_node || !manager) { return; }
    String inventory_name = prop_string(props, "inventory_name", "inventory");
    String grid_node_path = prop_string(props, "grid_node");
    if (grid_node_path.is_empty()) { return; }
    Node *host = get_runtime_target(runtime_node);
    Node *grid = host ? host->get_node_or_null(NodePath(grid_node_path)) : nullptr;
    if (!grid) {
        LogicBrick::warn_once(runtime_node, "inventory_grid_" + grid_node_path,
                vformat("Inventory Executor: Refresh UI grid not found: %s", grid_node_path));
        return;
    }

    String slot_pattern = prop_string(props, "slot_name_pattern", "Slot{N}");
    String item_label_name = prop_string(props, "item_name_label", "ItemLabel");
    String count_label_name = prop_string(props, "count_label", "CountLabel");
    String icon_node_name = prop_string(props, "icon_node", "IconRect");
    int slot_count = manager->inventory_size(StringName(inventory_name));

    for (int i = 0; i < slot_count; i++) {
        String slot_name = slot_pattern.replace("{N}", String::num_int64(i + 1));
        Node *slot_node = grid->find_child(slot_name, false, false);
        if (!slot_node) { continue; }
        InventorySlot slot = manager->get_slot(StringName(inventory_name), i);
        const bool occupied = !slot.is_empty();
        set_label_text(slot_node, item_label_name, occupied ? slot.item_name : String("EMPTY"));
        set_label_text(slot_node, count_label_name, occupied ? String::num_int64(slot.count) : String(),
                occupied && slot.max_stack > 1);
        set_icon_texture(slot_node, icon_node_name, occupied ? slot.icon_path : String());
    }
}

void verbose_print(const Dictionary &props, Node *runtime_node, const String &label, const String &message) {
    if (props.get("verbose", false).operator bool()) { LogicBrick::verbose_log(runtime_node, label, message); }
}

} // namespace

void InventoryExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &InventoryExecutor::execute);
}

InventoryExecutor::InventoryExecutor() { set_brick_type(TYPE_EXECUTOR); }

void InventoryExecutor::execute(Node *runtime_node) {
    LogicBrickManager *manager = get_inventory_manager(this);
    if (!manager) { return; }

    Dictionary props = get_properties();
    String inventory_name = prop_string(props, "inventory_name", "inventory");
    String operation = prop_string(props, "operation", "Init Inventory");
    StringName inv_key(inventory_name);

    if (operation == "Init Inventory") {
        int slot_count = Math::clamp(prop_int(props, "slot_count", 6), 1, 256);
        manager->init_inventory(inv_key, slot_count);
        verbose_print(props, runtime_node, String(get_name()),
                vformat("[Inventory] %s | Init | slots=%d", inventory_name, slot_count));
    } else if (operation == "Add Item") {
        InventorySlot item = slot_from_props(props);
        int slot_index = manager->add_item(inv_key, item);
        if (slot_index >= 0) {
            InventorySlot stored = manager->get_slot(inv_key, slot_index);
            verbose_print(props, runtime_node, String(get_name()),
                    vformat("[Inventory] %s | Add Item | slot=%d | id=%s name=%s count=%d", inventory_name, slot_index,
                            stored.item_id, stored.item_name, stored.count));
        } else {
            verbose_print(props, runtime_node, String(get_name()),
                    vformat("[Inventory] %s | Add Item | FULL - no available slot", inventory_name));
        }
    } else if (operation == "Remove Item") {
        String remove_by = prop_string(props, "remove_by", "Item ID");
        if (remove_by == "Slot Index") {
            int slot_index = prop_int(props, "remove_slot_index", 0);
            InventorySlot slot = manager->get_slot(inv_key, slot_index);
            manager->remove_item_at(inv_key, slot_index);
            verbose_print(props, runtime_node, String(get_name()),
                    vformat("[Inventory] %s | Remove Item | slot=%d | id=%s", inventory_name, slot_index,
                            slot.item_id));
        } else {
            String item_id = prop_string(props, "item_id");
            int slot_index = manager->find_slot_by_id(inv_key, item_id);
            bool removed = manager->remove_item_by_id(inv_key, item_id);
            verbose_print(props, runtime_node, String(get_name()),
                    removed ? vformat("[Inventory] %s | Remove Item | slot=%d | id=%s", inventory_name, slot_index,
                                      item_id)
                            : vformat("[Inventory] %s | Remove Item | NOT FOUND | id=%s", inventory_name, item_id));
        }
    } else if (operation == "Set Slot") {
        int slot_index = prop_int(props, "slot_index", 0);
        manager->set_slot(inv_key, slot_index, slot_from_props(props));
        InventorySlot slot = manager->get_slot(inv_key, slot_index);
        verbose_print(props, runtime_node, String(get_name()),
                vformat("[Inventory] %s | Set Slot | slot=%d | id=%s count=%d", inventory_name, slot_index,
                        slot.item_id, slot.count));
    } else if (operation == "Place Item") {
        int slot_index = prop_int(props, "slot_index", 0);
        int placed_index = manager->place_item_at(inv_key, slot_index, slot_from_props(props));
        if (placed_index >= 0) {
            InventorySlot slot = manager->get_slot(inv_key, placed_index);
            verbose_print(props, runtime_node, String(get_name()),
                    vformat("[Inventory] %s | Place Item | slot=%d | id=%s count=%d", inventory_name, placed_index,
                            slot.item_id, slot.count));
        } else {
            verbose_print(props, runtime_node, String(get_name()),
                    vformat("[Inventory] %s | Place Item | REJECTED | slot=%d", inventory_name, slot_index));
        }
    } else if (operation == "Get Slot") {
        int slot_index = prop_int(props, "slot_index", 0);
        String output_prefix = prop_string(props, "output_prefix", "slot");
        InventorySlot slot = manager->get_slot(inv_key, slot_index);
        write_local_slot(runtime_node, output_prefix, slot);
        verbose_print(props, runtime_node, String(get_name()),
                vformat("[Inventory] %s | Get Slot | slot=%d | id=%s name=%s count=%d empty=%s -> prefix=%s",
                        inventory_name, slot_index, slot.item_id, slot.item_name, slot.count, slot.is_empty(),
                        output_prefix));
    } else if (operation == "Clear Slot") {
        int slot_index = prop_int(props, "slot_index", 0);
        manager->clear_slot(inv_key, slot_index);
        verbose_print(props, runtime_node, String(get_name()),
                vformat("[Inventory] %s | Clear Slot | slot=%d", inventory_name, slot_index));
    } else if (operation == "Move Item") {
        int from = prop_int(props, "slot_from", 0);
        int to = prop_int(props, "slot_to", 1);
        InventorySlot slot = manager->get_slot(inv_key, from);
        bool moved = manager->move_slot(inv_key, from, to);
        verbose_print(props, runtime_node, String(get_name()),
                moved ? vformat("[Inventory] %s | Move Item | from=%d to=%d | id=%s count=%d", inventory_name, from, to,
                                slot.item_id, slot.count)
                      : vformat("[Inventory] %s | Move Item | REJECTED | from=%d to=%d", inventory_name, from, to));
    } else if (operation == "Swap Slots") {
        int a = prop_int(props, "slot_a", 0);
        int b = prop_int(props, "slot_b", 1);
        bool swapped = manager->swap_slots(inv_key, a, b);
        verbose_print(props, runtime_node, String(get_name()),
                swapped ? vformat("[Inventory] %s | Swap Slots | a=%d b=%d", inventory_name, a, b)
                        : vformat("[Inventory] %s | Swap Slots | REJECTED | a=%d b=%d", inventory_name, a, b));
    } else if (operation == "Refresh UI") {
        refresh_ui(runtime_node, manager, props);
        verbose_print(props, runtime_node, String(get_name()),
                vformat("[Inventory] %s | Refresh UI | grid=%s slots=%d", inventory_name,
                        prop_string(props, "grid_node"), manager->inventory_size(inv_key)));
    }
}

void InventoryExecutor::_on_tick() {
    // Executor activation handled by runtime LGE pipeline.
}

/**
 * UISetPropertyExecutor - "UI Parameters" brick (native C++)
 *
 * Get mode: reads a value from a UI Control → writes to variable.
 * Set mode: reads from variable/literal → writes to UI Control.
 *
 * Percentage: use_percentage + max_value converts between raw and %.
 */

#include "ui_set_property_executor.h"
#include "../core/brick_schema.h"
#include "../core/path_policy.h"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/rich_text_label.hpp>
#include <godot_cpp/classes/line_edit.hpp>
#include <godot_cpp/classes/base_button.hpp>
#include <godot_cpp/classes/check_box.hpp>
#include <godot_cpp/classes/check_button.hpp>
#include <godot_cpp/classes/option_button.hpp>
#include <godot_cpp/classes/spin_box.hpp>
#include <godot_cpp/classes/range.hpp>
#include <godot_cpp/classes/progress_bar.hpp>
#include <godot_cpp/classes/color_picker_button.hpp>
#include <godot_cpp/classes/texture_rect.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/theme.hpp>
#include <godot_cpp/classes/texture2d.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(UISetPropertyExecutor) {
    s.id("ui_parameters")
            .name("UI Parameters")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("UI")
            .menu_slot(402)
            .menu_separator()
            .icon("Edit");
    s.hosts({ "Control" })
            .remote_target()
            .menu_tooltip("Reads a property from a Godot Control into a variable, or writes a value to that property.");
    s.prop_string("target_ui", "")
            .label("Target UI (Optional)")
            .tooltip(
                    "Leave empty to target the Control that owns this graph. Set a relative path only when intentionally driving a different Control.");
    s.prop_option("mode", "Get", { "Get", "Set" })
            .label("Mode")
            .tooltip(
                    "Get reads the selected UI property into a variable. Set writes a literal or a variable value to the UI.");
    s.prop_option("control_type", "Slider",
             { "Slider", "ProgressBar", "Label", "RichTextLabel", "LineEdit", "Button", "CheckBox", "CheckButton",
                     "SpinBox", "OptionButton", "ColorPickerButton", "TextureRect", "Theme" })
            .label("Control")
            .tooltip("Type of UI Control node");
    s.prop_option("value_property", "value", { "value", "ratio", "percent" })
            .label("Read")
            .tooltip("Read raw value, ratio (0.0-1.0), or percent (0-100) from a Range control")
            .visible_if("control_type", gdl_array({ "Slider", "ProgressBar" }))
            .visible_if("mode", "Get");
    s.prop_option("value_property_opt", "selected_index", { "selected_index", "selected_text" })
            .label("Read")
            .tooltip("Read selected index (int) or selected text (string)")
            .visible_if("control_type", "OptionButton")
            .visible_if("mode", "Get");
    s.prop_variable("variable_name", "")
            .label("Variable")
            .tooltip("Variable to store the read value")
            .visible_if("mode", "Get")
            .variable_scope_property("variable_scope");
    s.prop_option("variable_scope", "Local", { "Local", "Global" })
            .label("Scope")
            .tooltip("Where Get writes the result. Local writes to this object. Global writes to a shared variable.")
            .visible_if("mode", "Get");
    s.prop_string("string_value", "")
            .label("Text / Resource Path")
            .tooltip("Text value, texture path, or Theme resource path to set on the control")
            .visible_if("control_type", gdl_array({ "Label", "RichTextLabel", "LineEdit", "TextureRect", "Theme" }))
            .visible_if("mode", "Set");
    s.prop_float("float_value", 0.0)
            .label("Value")
            .tooltip("Numeric value to set on the control (raw source value when Use % is enabled)")
            .min(-999999.0)
            .max(999999.0)
            .visible_if("control_type", gdl_array({ "ProgressBar", "SpinBox" }))
            .visible_if("mode", "Set");
    s.prop_bool("bool_value", false)
            .label("Checked")
            .tooltip("Toggle state to set")
            .visible_if("control_type", gdl_array({ "CheckBox", "CheckButton" }))
            .visible_if("mode", "Set");
    s.prop("color_value", "color", Variant(Color(1.0, 1.0, 1.0, 1.0)))
            .label("Color")
            .tooltip("Color value to set")
            .visible_if("control_type", "ColorPickerButton")
            .visible_if("mode", "Set");
    s.prop_bool("use_percentage", false)
            .label("Use %")
            .tooltip(
                    "Scale raw values against Max Value. Get stores 0-100; Set writes a scaled percent into the control range.")
            .visible_if("control_type", gdl_array({ "Slider", "ProgressBar", "SpinBox" }));
    s.prop_float("max_value", 100.0)
            .label("Max Value")
            .tooltip("Reference max for percent conversion (for example: max health = 2500)")
            .min(0.001)
            .max(999999.0)
            .visible_if("control_type", gdl_array({ "Slider", "ProgressBar", "SpinBox" }))
            .visible_if("use_percentage", true);
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log UI Parameters operations (controlled by ladybug button)")
            .hidden();
}

namespace {

double _range_ratio(Range *range) {
    if (!range) { return 0.0; }
    const double span = range->get_max() - range->get_min();
    if (Math::abs(span) <= 0.0001) { return 0.0; }
    return (range->get_value() - range->get_min()) / span;
}

double _scale_raw_to_control_value(double raw_value, double max_value, Range *range) {
    if (max_value <= 0.0001) { return raw_value; }
    const double ratio = raw_value / max_value;
    if (!range) { return ratio * 100.0; }
    return range->get_min() + ((range->get_max() - range->get_min()) * ratio);
}

} // namespace

void UISetPropertyExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &UISetPropertyExecutor::execute);
}

UISetPropertyExecutor::UISetPropertyExecutor() { set_brick_type(TYPE_EXECUTOR); }

void UISetPropertyExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *context = runtime_node->get_parent();
    if (!context) return;

    Dictionary props = get_properties();
    String target_ui = props.get("target_ui", "").operator String();
    String mode = props.get("mode", "").operator String();

    // Resolve target Control
    Node *target = context;
    if (!target_ui.is_empty()) { target = context->get_node_or_null(NodePath(target_ui)); }
    if (!target) return;

    Control *ctrl = Object::cast_to<Control>(target);
    if (!ctrl) return;

    bool verbose = (bool)props.get("verbose", false);

    // Dispatch based on mode
    if (mode == "Get") {
        execute_get(ctrl, context, runtime_node, props, verbose);
    } else if (mode == "Set") {
        execute_set(ctrl, props, verbose, runtime_node);
    }
}

// GET mode: read value from Control → store in variable
void UISetPropertyExecutor::execute_get(
        Control *ctrl, Node *context, Node *runtime_node, const Dictionary &props, bool verbose) {
    String control_type = props.get("control_type", "Label").operator String();
    String sub_property = "value";
    if (control_type == "OptionButton") {
        sub_property = props.get("value_property_opt", "selected_index").operator String();
    } else if (control_type == "ProgressBar" || control_type == "Slider") {
        sub_property = props.get("value_property", "value").operator String();
    }
    String var_name = props.get("variable_name", "").operator String();
    String scope = props.get("variable_scope", "Local").operator String();
    bool use_pct = props.get("use_percentage", false).operator bool();
    double max_val = (double)props.get("max_value", 100.0);
    bool variable_debug = props.get("variable_name_var_debug", false).operator bool();

    if (var_name.is_empty()) return;

    Variant value = read_control_value(ctrl, control_type, sub_property);
    if (value.get_type() == Variant::NIL) return;

    // Percentage conversion for numeric values
    if (use_pct && max_val > 0.0001) {
        if (value.get_type() == Variant::FLOAT || value.get_type() == Variant::INT) {
            double raw = (double)value;
            value = (raw / max_val) * 100.0;
        }
    }

    store_variable(context, runtime_node, var_name, scope, value);
    if (variable_debug) {
        LogicBrick::log_variable_debug(runtime_node, this, "variable_name", scope, var_name, value, false, "write");
    }

    if (verbose) {
        String label = String(get_name());
        String msg = vformat("[UIParams] %s | Get %s.%s → %s=%s (%s)", label, control_type, sub_property, var_name,
                String(value), scope);
        LogicBrick::verbose_log(runtime_node, label, msg);
    }
}

// SET mode: read from props (literal or V/L-resolved) → write to Control
void UISetPropertyExecutor::execute_set(Control *ctrl, const Dictionary &props, bool verbose, Node *runtime_node) {
    String control_type = props.get("control_type", "Label").operator String();
    bool use_pct = props.get("use_percentage", false).operator bool();
    double max_val = (double)props.get("max_value", 100.0);
    Range *range_ctrl = Object::cast_to<Range>(ctrl);

    // Determine which typed value field to read based on control type
    Variant value;

    if (control_type == "Label" || control_type == "RichTextLabel" || control_type == "LineEdit") {
        value = props.get("string_value", "").operator String();
    } else if (control_type == "ProgressBar" || control_type == "SpinBox") {
        value = (double)props.get("float_value", 0.0);
    } else if (control_type == "CheckBox" || control_type == "CheckButton") {
        value = props.get("bool_value", false).operator bool();
    } else if (control_type == "ColorPickerButton") {
        value = props.get("color_value", Color(1, 1, 1, 1)).operator Color();
    } else if (control_type == "TextureRect") {
        String path = props.get("string_value", "").operator String();
        if (!path.is_empty()) {
            Ref<Resource> res = GDLinkPathPolicy::load_resource(path, "UI Parameters", "Texture2D");
            if (res.is_valid()) { ctrl->set("texture", res); }
        }
        return;
    } else if (control_type == "Theme") {
        String path = props.get("string_value", "").operator String();
        if (!path.is_empty()) {
            Ref<Resource> res = GDLinkPathPolicy::load_resource(path, "UI Parameters", "Theme");
            Ref<Theme> theme = res;
            if (theme.is_valid()) { ctrl->set_theme(theme); }
        }
        return;
    } else {
        // Slider, Button, OptionButton are get-only — silent no-op for set
        return;
    }

    // Percentage mode treats the input as an external raw value and scales it
    // into the target control's display range.
    if (use_pct && max_val > 0.0001) {
        if (value.get_type() == Variant::FLOAT || value.get_type() == Variant::INT) {
            value = _scale_raw_to_control_value((double)value, max_val, range_ctrl);
        }
    }

    write_control_value(ctrl, control_type, value);

    if (verbose) {
        String label = String(get_name());
        String msg = vformat("[UIParams] %s | Set %s → %s", label, control_type, String(value));
        LogicBrick::verbose_log(runtime_node, label, msg);
    }
}

// Read a value from a Control based on control_type
Variant UISetPropertyExecutor::read_control_value(
        Control *ctrl, const String &control_type, const String &sub_property) {
    if (control_type == "Slider") {
        Range *r = Object::cast_to<Range>(ctrl);
        if (!r) return Variant();
        if (sub_property == "ratio") { return _range_ratio(r); }
        if (sub_property == "percent") { return _range_ratio(r) * 100.0; }
        return r->get_value();
    }
    if (control_type == "ProgressBar") {
        Range *pb = Object::cast_to<Range>(ctrl);
        if (!pb) return Variant();
        if (sub_property == "ratio") { return _range_ratio(pb); }
        if (sub_property == "percent") { return _range_ratio(pb) * 100.0; }
        return pb->get_value();
    }
    if (control_type == "Label") {
        Label *lbl = Object::cast_to<Label>(ctrl);
        return lbl ? Variant(lbl->get_text()) : Variant();
    }
    if (control_type == "RichTextLabel") {
        RichTextLabel *rtl = Object::cast_to<RichTextLabel>(ctrl);
        if (!rtl) return Variant();
        if (rtl->has_method("get_parsed_text")) { return Variant(rtl->call("get_parsed_text").operator String()); }
        return Variant(rtl->get_text());
    }
    if (control_type == "LineEdit") {
        LineEdit *le = Object::cast_to<LineEdit>(ctrl);
        return le ? Variant(le->get_text()) : Variant();
    }
    if (control_type == "Button") {
        BaseButton *btn = Object::cast_to<BaseButton>(ctrl);
        return btn ? Variant(btn->is_pressed()) : Variant();
    }
    if (control_type == "CheckBox" || control_type == "CheckButton") {
        BaseButton *btn = Object::cast_to<BaseButton>(ctrl);
        return btn ? Variant(btn->is_pressed()) : Variant();
    }
    if (control_type == "SpinBox") {
        SpinBox *sb = Object::cast_to<SpinBox>(ctrl);
        return sb ? Variant(sb->get_value()) : Variant();
    }
    if (control_type == "OptionButton") {
        OptionButton *ob = Object::cast_to<OptionButton>(ctrl);
        if (!ob) return Variant();
        if (sub_property == "selected_text") {
            int idx = ob->get_selected();
            if (idx >= 0 && idx < ob->get_item_count()) { return ob->get_item_text(idx); }
            return String("");
        }
        return ob->get_selected(); // default: selected index
    }
    if (control_type == "ColorPickerButton") {
        ColorPickerButton *cpb = Object::cast_to<ColorPickerButton>(ctrl);
        return cpb ? Variant(cpb->get_pick_color()) : Variant();
    }

    // Fallback: try generic get
    return ctrl->get("value");
}

// Write a value to a Control based on control_type
void UISetPropertyExecutor::write_control_value(Control *ctrl, const String &control_type, const Variant &value) {
    if (control_type == "Label") {
        Label *lbl = Object::cast_to<Label>(ctrl);
        if (lbl) lbl->set_text(value.operator String());
        return;
    }
    if (control_type == "RichTextLabel") {
        RichTextLabel *rtl = Object::cast_to<RichTextLabel>(ctrl);
        if (rtl) rtl->set_text(value.operator String());
        return;
    }
    if (control_type == "LineEdit") {
        LineEdit *le = Object::cast_to<LineEdit>(ctrl);
        if (le) le->set_text(value.operator String());
        return;
    }
    if (control_type == "ProgressBar" || control_type == "SpinBox") {
        Range *r = Object::cast_to<Range>(ctrl);
        if (r) r->set_value((double)value);
        return;
    }
    if (control_type == "CheckBox" || control_type == "CheckButton") {
        BaseButton *btn = Object::cast_to<BaseButton>(ctrl);
        if (btn) btn->set_pressed(value.operator bool());
        return;
    }
    if (control_type == "ColorPickerButton") {
        ColorPickerButton *cpb = Object::cast_to<ColorPickerButton>(ctrl);
        if (cpb) {
            const Color color = value.operator Color();
            cpb->set_pick_color(color);
            cpb->set("color", color);
        }
        return;
    }
}

// Store a value into a local or global variable
void UISetPropertyExecutor::store_variable(
        Node *context, Node *runtime_node, const String &var_name, const String &scope, const Variant &value) {
    if (scope == "Global") {
        Node *globals = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
        if (globals && globals->has_method("set_variable")) { globals->call("set_variable", var_name, value); }
    } else {
        // Local scope: store in parent node's local_variables metadata
        Dictionary local_vars = context->get_meta("local_variables", Dictionary()).operator Dictionary();
        local_vars[var_name] = value;
        context->set_meta("local_variables", local_vars);
    }
}

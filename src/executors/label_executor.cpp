/**
 * LabelExecutor
 *
 * Modes:
 *   - "Set"      → Write text to a Label/RichTextLabel (variable or literal)
 *   - "Typewrite" -> Reveal narration entries one character at a time using
 *                   RichTextLabel.visible_characters; supports {VarName}
 *                   token interpolation (local-then-global), BBCode, multi-
 *                   entry queue, skip_on_retrigger, auto_advance, loop.
 */

#include "label_executor.h"
#include "../core/brick_schema.h"
#include "../core/node_lookup.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

using namespace godot;

GDLINK_BRICK_SCHEMA(LabelExecutor) {
    s.id("label").name("Label").category(LogicBrick::TYPE_EXECUTOR).menu("UI").menu_slot(405).icon("Label");
    s.dimension("Shared")
            .hosts({ "Node2D", "Node3D", "Control" })
            .menu_tooltip(
                    "Writes text to a UI node. Show a value immediately or reveal dialogue a character at a time.");
    s.prop_option("mode", "Set", { "Set", "Typewrite", "Goto Narration" })
            .label("Mode")
            .tooltip(
                    "Set writes a value/literal once. Typewrite reveals String, Number, Array, or Narration data character-by-character. Goto Narration jumps to a specific entry index (NPC dialog branching).");
    s.prop_int("target_index", 0)
            .label("Target Index")
            .tooltip("[Goto Narration] Zero-based index of the Narration entry/group line to jump to.")
            .min(0)
            .max(99)
            .visible_if("mode", "Goto Narration");
    s.prop_string("target_node", "")
            .label("Target Node")
            .tooltip("Name of Label/Label3D/RichTextLabel node (empty = self)");
    s.prop_variable("property_name", "")
            .label("Variable")
            .tooltip("Variable to display")
            .visible_if("mode", "Set")
            .variable_scope_property("scope");
    s.prop_option("scope", "Global", { "Global", "Local" })
            .label("Scope")
            .tooltip(
                    "Where to read the variable displayed in Set mode. Local reads this object. Global reads a shared variable.")
            .visible_if("mode", "Set");
    s.prop_int("property_array_index", 0)
            .label("Array Index")
            .tooltip("If Variable is an Array, display this element")
            .min(0)
            .max(999999)
            .visible_if("mode", "Set");
    s.prop_option("property_array_index_source", "Manual", { "Manual", "Variable", "Whole Array" })
            .label("Idx Source")
            .tooltip("Manual uses Array Index. Variable reads an Integer variable.")
            .visible_if("mode", "Set");
    s.prop_variable("property_array_index_var", "")
            .label("Idx Var")
            .tooltip("Integer variable used as the Label array index")
            .visible_if("mode", "Set")
            .visible_if("property_array_index_source", "Variable")
            .variable_scope_property("property_array_index_scope");
    s.prop_option("property_array_index_scope", "Local", { "Local", "Global" })
            .label("Idx Scope")
            .tooltip(
                    "Where to read the Set mode index variable. Local reads this object. Global reads a shared variable.")
            .visible_if("mode", "Set")
            .visible_if("property_array_index_source", "Variable");
    s.prop_string("prefix", "").label("Prefix").tooltip("Text before value").visible_if("mode", "Set");
    s.prop_string("suffix", "").label("Suffix").tooltip("Text after value").visible_if("mode", "Set");
    s.prop_int("decimals", 2)
            .label("Decimals")
            .tooltip("Decimal places for floats")
            .min(0)
            .max(10)
            .visible_if("mode", "Set");
    s.prop_option(
             "time_format", "Default", { "Default", "Seconds", "MM:SS", "MM:SS.mmm", "HH:MM:SS", "Raw Milliseconds" })
            .label("Time Format")
            .tooltip(
                    "Render Float/Int values (and Array elements) as durations in the chosen format. Default uses Decimals.")
            .visible_if("mode", "Set");
    s.prop_float("chars_per_second", 30.0)
            .label("Chars/sec")
            .tooltip("Default reveal speed in characters per second")
            .min(1.0)
            .max(500.0)
            .visible_if("mode", "Typewrite");
    s.prop_option("narration_source", "Slots", { "Slots", "Group" })
            .label("Source")
            .tooltip(
                    "Slots: 4 flat data variables. Group: a single Array/Narration Group variable played line-by-line.")
            .visible_if("mode", "Typewrite");
    s.prop_variable("narration_group_var", "")
            .label("Group Var")
            .tooltip("Array or Narration Group variable played line-by-line")
            .visible_if("mode", "Typewrite")
            .visible_if("narration_source", "Group")
            .variable_scope_property("narration_group_scope");
    s.prop_option("narration_group_scope", "Local", { "Global", "Local" })
            .label("Group Scope")
            .tooltip(
                    "Where to read the variable that holds the narration group. Local reads this object. Global reads a shared variable.")
            .visible_if("mode", "Typewrite")
            .visible_if("narration_source", "Group");
    s.prop_int("narration_array_index", 0)
            .label("Array Index")
            .tooltip("If a Typewrite slot variable is an Array, reveal this element")
            .min(0)
            .max(999999)
            .visible_if("mode", "Typewrite")
            .visible_if("narration_source", "Slots");
    s.prop_option("narration_array_index_source", "Manual", { "Manual", "Variable", "Whole Array" })
            .label("Idx Source")
            .tooltip("Manual uses Array Index. Variable reads an Integer variable.")
            .visible_if("mode", "Typewrite")
            .visible_if("narration_source", "Slots");
    s.prop_variable("narration_array_index_var", "")
            .label("Idx Var")
            .tooltip("Integer variable used as the Typewrite array index")
            .visible_if("mode", "Typewrite")
            .visible_if("narration_array_index_source", "Variable")
            .visible_if("narration_source", "Slots")
            .variable_scope_property("narration_array_index_scope");
    s.prop_option("narration_array_index_scope", "Local", { "Global", "Local" })
            .label("Idx Scope")
            .tooltip(
                    "Where to read the Typewrite array index variable. Local reads this object. Global reads a shared variable.")
            .visible_if("mode", "Typewrite")
            .visible_if("narration_array_index_source", "Variable")
            .visible_if("narration_source", "Slots");
    s.prop_variable("narration_var_1", "")
            .label("Data 1")
            .tooltip("Variable holding String, Number, Array, or Narration data (BBCode + {Tokens} OK for text)")
            .visible_if("mode", "Typewrite")
            .visible_if("narration_source", "Slots")
            .variable_scope_property("narration_scope_1");
    s.prop_option("narration_scope_1", "Global", { "Global", "Local" })
            .label("Scope 1")
            .tooltip("Where to read Data 1 during Typewrite. Local reads this object. Global reads a shared variable.")
            .visible_if("mode", "Typewrite")
            .visible_if("narration_source", "Slots");
    s.prop_float("narration_speed_1", 0.0)
            .label("Speed 1")
            .tooltip("Per-entry speed override (0 = use default Chars/sec)")
            .min(0.0)
            .max(500.0)
            .visible_if("mode", "Typewrite")
            .visible_if("narration_source", "Slots");
    s.prop_variable("narration_var_2", "")
            .label("Data 2")
            .tooltip("Variable holding String, Number, Array, or Narration data (BBCode + {Tokens} OK for text)")
            .visible_if("mode", "Typewrite")
            .visible_if("narration_source", "Slots")
            .variable_scope_property("narration_scope_2");
    s.prop_option("narration_scope_2", "Global", { "Global", "Local" })
            .label("Scope 2")
            .tooltip("Where to read Data 2 during Typewrite. Local reads this object. Global reads a shared variable.")
            .visible_if("mode", "Typewrite")
            .visible_if("narration_source", "Slots");
    s.prop_float("narration_speed_2", 0.0)
            .label("Speed 2")
            .tooltip("Per-entry speed override (0 = use default Chars/sec)")
            .min(0.0)
            .max(500.0)
            .visible_if("mode", "Typewrite")
            .visible_if("narration_source", "Slots");
    s.prop_variable("narration_var_3", "")
            .label("Data 3")
            .tooltip("Variable holding String, Number, Array, or Narration data (BBCode + {Tokens} OK for text)")
            .visible_if("mode", "Typewrite")
            .visible_if("narration_source", "Slots")
            .variable_scope_property("narration_scope_3");
    s.prop_option("narration_scope_3", "Global", { "Global", "Local" })
            .label("Scope 3")
            .tooltip("Where to read Data 3 during Typewrite. Local reads this object. Global reads a shared variable.")
            .visible_if("mode", "Typewrite")
            .visible_if("narration_source", "Slots");
    s.prop_float("narration_speed_3", 0.0)
            .label("Speed 3")
            .tooltip("Per-entry speed override (0 = use default Chars/sec)")
            .min(0.0)
            .max(500.0)
            .visible_if("mode", "Typewrite")
            .visible_if("narration_source", "Slots");
    s.prop_variable("narration_var_4", "")
            .label("Data 4")
            .tooltip("Variable holding String, Number, Array, or Narration data (BBCode + {Tokens} OK for text)")
            .visible_if("mode", "Typewrite")
            .visible_if("narration_source", "Slots")
            .variable_scope_property("narration_scope_4");
    s.prop_option("narration_scope_4", "Global", { "Global", "Local" })
            .label("Scope 4")
            .tooltip("Where to read Data 4 during Typewrite. Local reads this object. Global reads a shared variable.")
            .visible_if("mode", "Typewrite")
            .visible_if("narration_source", "Slots");
    s.prop_float("narration_speed_4", 0.0)
            .label("Speed 4")
            .tooltip("Per-entry speed override (0 = use default Chars/sec)")
            .min(0.0)
            .max(500.0)
            .visible_if("mode", "Typewrite")
            .visible_if("narration_source", "Slots");
    s.prop_bool("skip_on_retrigger", true)
            .label("Skip on Retrigger")
            .tooltip("If a re-trigger arrives while still revealing, snap to fully revealed instead of advancing")
            .visible_if("mode", "Typewrite");
    s.prop_bool("auto_advance", false)
            .label("Auto-advance")
            .tooltip("Automatically advance to the next narration entry after Auto Delay seconds")
            .visible_if("mode", "Typewrite");
    s.prop_float("auto_advance_delay", 1.5)
            .label("Auto Delay")
            .tooltip("Seconds to wait after a narration entry completes before auto-advancing")
            .min(0.1)
            .max(30.0)
            .visible_if("auto_advance", true)
            .visible_if("mode", "Typewrite");
    s.prop_bool("loop", false)
            .label("Loop")
            .tooltip("After the last narration entry, restart from the first")
            .visible_if("mode", "Typewrite");
    s.prop_string("play_only_indices", "")
            .label("Only Lines")
            .tooltip(
                    "Optional comma-separated 0-based indices (e.g. \"0,2,4\"). When non-empty, Typewrite advances only through these entries in order. Empty = play all in sequence.")
            .visible_if("mode", "Typewrite");
    s.prop_bool("expose_state", false)
            .label("Expose State")
            .tooltip(
                    "Writes the current line, playback status, and revealed character count into variables each tick. Use this to trigger sounds or react when a line finishes.")
            .visible_if("mode", "Typewrite");
    s.prop_string("expose_state_prefix", "narration")
            .label("State Prefix")
            .tooltip("Variable namespace for exposed narration state. Writes {prefix}_index, {prefix}_is_playing, etc.")
            .visible_if("expose_state", true)
            .visible_if("mode", "Typewrite");
    s.prop_option("expose_state_scope", "Local", { "Local", "Global" })
            .label("State Scope")
            .tooltip("Where to write exposed narration state.")
            .visible_if("expose_state", true)
            .visible_if("mode", "Typewrite");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log Label operations (controlled by ladybug button)")
            .hidden();
    s.prop_string("text_content", "")
            .label("Text")
            .tooltip("Text to show when no variable is chosen (between Prefix and Suffix)")
            .visible_if("mode", "Set");
}

void LabelExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &LabelExecutor::execute);
}

LabelExecutor::LabelExecutor() { set_brick_type(TYPE_EXECUTOR); }

// Helpers

static String pad_two(int value) { return value < 10 ? "0" + String::num_int64(value) : String::num_int64(value); }

static String pad_three(int value) {
    if (value < 10) return "00" + String::num_int64(value);
    if (value < 100) return "0" + String::num_int64(value);
    return String::num_int64(value);
}

static String format_duration(double seconds, const String &format) {
    double clamped_seconds = seconds < 0.0 ? 0.0 : seconds;
    int64_t total_ms = (int64_t)std::llround(clamped_seconds * 1000.0);
    int64_t total_seconds = total_ms / 1000;
    int hours = int(total_seconds / 3600);
    int minutes = int((total_seconds % 3600) / 60);
    int secs = int(total_seconds % 60);
    int millis = int(total_ms % 1000);

    if (format == "Raw Milliseconds") return String::num_int64(total_ms);
    if (format == "Seconds") return String::num(clamped_seconds, 3);
    if (format == "HH:MM:SS") return pad_two(hours) + ":" + pad_two(minutes) + ":" + pad_two(secs);
    if (format == "MM:SS.mmm") {
        int total_minutes = int(total_seconds / 60);
        return pad_two(total_minutes) + ":" + pad_two(secs) + "." + pad_three(millis);
    }
    int total_minutes = int(total_seconds / 60);
    return pad_two(total_minutes) + ":" + pad_two(secs);
}

static bool is_timer_dictionary(const Dictionary &value) { return value.has("mode") && value.has("elapsed_seconds"); }

static String format_timer_dictionary(const Dictionary &timer_state) {
    String mode = timer_state.get("mode", "Count Up").operator String();
    String format = timer_state.get("format", "MM:SS").operator String();
    double elapsed = (double)timer_state.get("elapsed_seconds", 0.0);
    double duration = (double)timer_state.get("duration_seconds", 0.0);
    double display_seconds = mode == "Count Down" ? (duration - elapsed) : elapsed;
    return format_duration(display_seconds, format);
}

static String variant_to_string(const Variant &value, const String &time_format = String()) {
    switch (value.get_type()) {
        case Variant::STRING: return value.operator String();
        case Variant::INT:
            if (!time_format.is_empty()) { return format_duration((double)value.operator int64_t(), time_format); }
            return String::num_int64(value.operator int64_t());
        case Variant::FLOAT:
            if (!time_format.is_empty()) { return format_duration(value.operator double(), time_format); }
            return String::num_real(value.operator double());
        case Variant::BOOL: return value.operator bool() ? "True" : "False";
        case Variant::DICTIONARY: {
            Dictionary dict = value.operator Dictionary();
            if (is_timer_dictionary(dict)) { return format_timer_dictionary(dict); }
            // _system_time-shaped dict — render formatted field if present.
            if (dict.has("formatted") && dict.has("hour") && dict.has("minute")) {
                return dict.get("formatted", "").operator String();
            }
            return value.operator String();
        }
        case Variant::ARRAY: {
            Array arr = value.operator Array();
            String joined;
            for (int i = 0; i < arr.size(); i++) {
                if (i > 0) { joined += "\n"; }
                joined += variant_to_string(arr[i], time_format);
            }
            return joined;
        }
        case Variant::VECTOR2: {
            Vector2 v = value.operator Vector2();
            return vformat("(%s, %s)", String::num_real(v.x), String::num_real(v.y));
        }
        case Variant::VECTOR3: {
            Vector3 v = value.operator Vector3();
            return vformat("(%s, %s, %s)", String::num_real(v.x), String::num_real(v.y), String::num_real(v.z));
        }
        default: return value.operator String();
    }
}

static String strip_bbcode_tags(const String &text) {
    String out;
    bool in_tag = false;
    for (int i = 0; i < text.length(); i++) {
        String ch = text.substr(i, 1);
        if (ch == "[") {
            in_tag = true;
            continue;
        }
        if (ch == "]" && in_tag) {
            in_tag = false;
            continue;
        }
        if (!in_tag) { out += ch; }
    }
    return out;
}

static bool supports_bbcode(Node *label) { return label && label->get("bbcode_enabled").get_type() != Variant::NIL; }

static bool looks_like_bbcode(const String &text) { return text.find("[") >= 0 && text.find("]") >= 0; }

static String display_text_for_label(Node *label, const String &text) {
    return supports_bbcode(label) ? text : strip_bbcode_tags(text);
}

static void set_label_text(Node *label, const String &text) {
    if (!label || label->get("text").get_type() == Variant::NIL) return;
    if (supports_bbcode(label)) {
        label->set("bbcode_enabled", true);
        if (looks_like_bbcode(text) && label->has_method("parse_bbcode")) {
            label->call("parse_bbcode", text);
            return;
        }
        if (label->get("bbcode_text").get_type() != Variant::NIL) {
            label->set("bbcode_text", text);
            return;
        }
    }
    label->set("text", display_text_for_label(label, text));
}

static int get_visible_character_count(Node *label, const String &fallback_text) {
    if (label && label->has_method("get_total_character_count")) {
        Variant total = label->call("get_total_character_count");
        if (total.get_type() == Variant::INT) { return (int)total.operator int64_t(); }
    }
    return fallback_text.length();
}

// Look up a variable in Local (parent-chain meta walk) or Global (autoload).
// Walk ancestors so Narration {Tokens} resolve from any node up the chain
// that owns local_variables (e.g. NPC root with the runtime brick on a child).
static bool lookup_variable(Node *runtime_node, const String &var_name, const String &scope, Variant &out_value) {
    if (!runtime_node || var_name.is_empty()) return false;
    if (scope == "Local") {
        Node *cursor = runtime_node->get_parent();
        while (cursor) {
            if (cursor->has_meta("local_variables")) {
                Dictionary locals = cursor->get_meta("local_variables", Dictionary()).operator Dictionary();
                if (locals.has(var_name)) {
                    out_value = locals[var_name];
                    return true;
                }
            }
            cursor = cursor->get_parent();
        }
        return false;
    }
    Node *globals = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
    if (globals && globals->has_method("has_variable")) {
        Variant has_var = globals->call("has_variable", var_name);
        if (has_var.operator bool()) {
            out_value = globals->call("get_variable", var_name);
            return true;
        }
    }
    return false;
}

Node *LabelExecutor::resolve_target_label(Node *runtime_node) {
    if (!runtime_node) return nullptr;
    Node *host = runtime_node->get_parent();
    if (!host) return nullptr;
    String target_node_name = get_property("target_node").operator String();
    if (target_node_name.is_empty()) return host;
    Node *found = NodeLookup::find_host_first(target_node_name, host);
    return found ? found : host;
}

// Interpolate {VarName} or {VarName.field} tokens. Resolves Local first, then Global.
// Dotted paths read Dictionary subfields (e.g. {_system_time.formatted}).
String LabelExecutor::interpolate_tokens(Node *runtime_node, const String &src) {
    if (src.find("{") < 0) return src;
    String out;
    int len = src.length();
    int i = 0;
    while (i < len) {
        int open = src.find("{", i);
        if (open < 0) {
            out += src.substr(i, len - i);
            break;
        }
        int close = src.find("}", open + 1);
        if (close < 0) {
            out += src.substr(i, len - i);
            break;
        }
        out += src.substr(i, open - i);
        String token = src.substr(open + 1, close - open - 1);
        // Split var.field if present.
        int dot = token.find(".");
        String var_name = dot >= 0 ? token.substr(0, dot) : token;
        String field = dot >= 0 ? token.substr(dot + 1, token.length() - dot - 1) : String();
        Variant v;
        bool found = lookup_variable(runtime_node, var_name, "Local", v);
        if (!found) found = lookup_variable(runtime_node, var_name, "Global", v);
        if (found) {
            if (!field.is_empty() && v.get_type() == Variant::DICTIONARY) {
                Dictionary d = v.operator Dictionary();
                if (d.has(field)) {
                    out += variant_to_string(d[field]);
                } else {
                    out += "{" + token + "}";
                }
            } else {
                out += variant_to_string(v);
            }
        } else {
            out += "{" + token + "}";
        }
        i = close + 1;
    }
    return out;
}

static String get_string_property(const LogicBrick *brick, const String &key) {
    Variant v = brick->get_property(key);
    if (v.get_type() == Variant::NIL) return String();
    String s = v.operator String();
    if (s == "<null>") return String();
    return s;
}

static int resolve_label_array_index(Node *runtime_node, const LogicBrick *brick, const String &manual_key,
        const String &source_key, const String &var_key, const String &scope_key) {
    int index = (int)brick->get_property(manual_key).operator int64_t();
    if (get_string_property(brick, source_key) == "Variable") {
        Variant index_value;
        String index_var = get_string_property(brick, var_key);
        String scope = get_string_property(brick, scope_key);
        if (scope.is_empty()) { scope = "Local"; }
        if (lookup_variable(runtime_node, index_var, scope, index_value)) {
            index = (int)index_value.operator int64_t();
        }
    }
    return MAX(index, 0);
}

static Variant select_array_element_for_label(Node *runtime_node, const LogicBrick *brick, const Variant &value,
        const String &manual_key, const String &source_key, const String &var_key, const String &scope_key) {
    if (value.get_type() != Variant::ARRAY) { return value; }
    Dictionary props = brick->get_properties();
    // "Whole Array" shows the array itself.
    if (String(props.get(source_key, "Manual")) == "Whole Array") { return value; }
    Array array_value = value.operator Array();
    if (array_value.is_empty()) { return value; }
    int index = resolve_label_array_index(runtime_node, brick, manual_key, source_key, var_key, scope_key);
    if (index >= array_value.size()) { return Variant(); }
    return array_value[index];
}

bool LabelExecutor::is_group_source() const {
    String source = get_string_property(this, "narration_source");
    return source == "Group";
}

Array LabelExecutor::fetch_group_lines(Node *runtime_node) {
    Array empty;
    String var_name = get_string_property(this, "narration_group_var");
    if (var_name.is_empty()) return empty;
    String scope = get_string_property(this, "narration_group_scope");
    if (scope.is_empty()) scope = "Local";
    Variant v;
    if (!lookup_variable(runtime_node, var_name, scope, v)) return empty;
    if (v.get_type() != Variant::ARRAY) return empty;
    return v.operator Array();
}

int LabelExecutor::count_narration_entries() const {
    if (is_group_source()) { return _group_cached ? _cached_group_lines.size() : 0; }
    int n = 0;
    for (int i = 1; i <= 4; i++) {
        String v = get_string_property(this, vformat("narration_var_%d", i));
        if (!v.is_empty()) n = i;
    }
    return n;
}

String LabelExecutor::resolve_narration_text(
        Node *runtime_node, const String &var_name, const String &scope, bool *out_found) {
    Variant v;
    bool found = lookup_variable(runtime_node, var_name, scope, v);
    if (out_found) *out_found = found;
    if (!found) return "";
    v = select_array_element_for_label(runtime_node, this, v, "narration_array_index", "narration_array_index_source",
            "narration_array_index_var", "narration_array_index_scope");
    if (v.get_type() == Variant::NIL) return "";
    return variant_to_string(v);
}

// Set mode

void LabelExecutor::execute_set(Node *runtime_node) {
    if (!runtime_node) return;
    Node *target = runtime_node->get_parent();
    if (!target) return;

    Dictionary props = get_properties();
    String property_name = props.get("property_name", String()).operator String();
    String scope = props.get("scope", String("Global")).operator String();
    String prefix = props.get("prefix", String()).operator String();
    String suffix = props.get("suffix", String()).operator String();
    int decimals = static_cast<int>(props.get("decimals", 2));
    String text_content = props.get("text_content", String()).operator String();
    bool variable_debug = props.get("property_name_var_debug", false).operator bool();
    String time_format = props.get("time_format", String()).operator String();
    if (time_format == "Default") time_format = String();

    String final_text;
    if (!property_name.is_empty()) {
        Variant value_variant;
        bool found = lookup_variable(runtime_node, property_name, scope, value_variant);
        String value_text;
        if (found) {
            value_variant = select_array_element_for_label(runtime_node, this, value_variant, "property_array_index",
                    "property_array_index_source", "property_array_index_var", "property_array_index_scope");
            Variant::Type type = value_variant.get_type();
            if (type == Variant::NIL) {
                value_text = "ERR: " + property_name;
            } else if (type == Variant::FLOAT) {
                if (!time_format.is_empty()) {
                    value_text = format_duration(value_variant.operator double(), time_format);
                } else {
                    value_text = String::num(value_variant.operator double(), decimals);
                }
            } else if (type == Variant::INT) {
                if (!time_format.is_empty()) {
                    value_text = format_duration((double)value_variant.operator int64_t(), time_format);
                } else {
                    value_text = String::num_int64(value_variant.operator int64_t());
                }
            } else {
                value_text = variant_to_string(value_variant, time_format);
            }
        } else {
            value_text = "ERR: " + property_name;
        }
        if (variable_debug) {
            LogicBrick::log_variable_debug(
                    runtime_node, this, "property_name", scope, property_name, value_variant, !found);
        }
        final_text = prefix + value_text + suffix;
    } else {
        final_text = prefix + text_content + suffix;
    }

    final_text = interpolate_tokens(runtime_node, final_text);

    if (final_text.contains("{timer}")) {
        double t = Time::get_singleton()->get_ticks_msec() / 1000.0;
        final_text = final_text.replace("{timer}", UtilityFunctions::snapped(t, 0.1).operator String());
    }

    Node *label_node = resolve_target_label(runtime_node);
    if (!label_node) return;

    Variant text_value = label_node->get("text");
    if (text_value.get_type() == Variant::NIL) return;

    set_label_text(label_node, final_text);

    bool verbose = props.get("verbose", false).operator bool();
    if (verbose) {
        String target_label = label_node ? String(label_node->get_name()) : String("<self>");
        UtilityFunctions::print(
                vformat("[Label] %s | Set | target=%s | text=\"%s\"", get_name(), target_label, final_text));
    }
}

// Typewrite mode

bool LabelExecutor::start_narration_entry(Node *runtime_node, int idx) {
    bool group_mode = is_group_source();
    String raw;
    String var_name;
    if (group_mode) {
        if (!_group_cached) {
            _cached_group_lines = fetch_group_lines(runtime_node);
            _group_cached = true;
        }
        if (_cached_group_lines.is_empty() || idx >= _cached_group_lines.size()) {
            _is_playing = false;
            return false;
        }
        raw = variant_to_string(_cached_group_lines[idx]);
        var_name = vformat("group[%d]", idx);
    } else {
        int total = count_narration_entries();
        if (total == 0 || idx >= total) {
            _is_playing = false;
            return false;
        }
        var_name = get_string_property(this, vformat("narration_var_%d", idx + 1));
        String scope = get_string_property(this, vformat("narration_scope_%d", idx + 1));
        if (scope.is_empty()) scope = "Global";
        if (var_name.is_empty()) {
            _is_playing = false;
            return false;
        }
        bool found = false;
        raw = resolve_narration_text(runtime_node, var_name, scope, &found);
        if (!found) raw = "[MISSING " + var_name + "]";
    }
    String resolved = interpolate_tokens(runtime_node, raw);

    Node *label = resolve_target_label(runtime_node);
    if (!label) {
        _is_playing = false;
        return false;
    }
    _cached_target = label;

    // Set full text + start hidden reveal.
    set_label_text(label, resolved);
    if (label->get("visible_characters").get_type() != Variant::NIL) { label->set("visible_characters", 0); }

    _full_text = resolved;
    _full_text_length = get_visible_character_count(label, resolved);
    _elapsed_chars = 0.0f;
    _narration_index = idx;
    _is_playing = true;
    _waiting_auto_advance = false;
    _has_started = true;
    _expose_dirty = true;
    _auto_advance_remaining = 0.0f;
    set_state(STATE_ACTIVE);

    bool verbose = get_property("verbose").operator bool();
    if (verbose) {
        UtilityFunctions::print(vformat("[Label] Typewrite start[%d] var=%s len=%d", idx, var_name, _full_text_length));
    }
    return true;
}

// True when the current entry is the last one this narration will play: no loop, and no
// later index (in play_only_indices order when that filter is set).
bool LabelExecutor::is_final_entry() const {
    if (get_property("loop").operator bool()) return false;
    // Same parsing as handle_typewrite_trigger: only a filter with at least one valid index
    // counts (an unset property can read back as "<null>").
    String filter_str = get_property("play_only_indices").operator String();
    int last = -1;
    PackedStringArray parts = filter_str.split(",", false);
    for (int i = 0; i < parts.size(); i++) {
        String s = parts[i].strip_edges();
        if (s.is_valid_int()) last = s.to_int();
    }
    if (last >= 0) return _narration_index == last;
    return _narration_index + 1 >= count_narration_entries();
}

void LabelExecutor::finish_current_entry(bool arm_auto_advance) {
    if (_cached_target && _cached_target->get("visible_characters").get_type() != Variant::NIL) {
        _cached_target->set("visible_characters", _full_text_length);
    }
    _elapsed_chars = (float)_full_text_length;
    _is_playing = false;
    _waiting_auto_advance = false;
    _auto_advance_remaining = 0.0f;
    _expose_dirty = true;
    set_state(STATE_INACTIVE);

    // The story is finished once its final entry is fully revealed, with or without
    // auto-advance (a manual-advance story otherwise reported is_finished=false forever).
    if (is_final_entry()) { _narration_finished = true; }

    if (arm_auto_advance && get_property("auto_advance").operator bool()) {
        _auto_advance_remaining = (float)get_property("auto_advance_delay").operator double();
        if (_auto_advance_remaining <= 0.0f) _auto_advance_remaining = 1.0f;
        _waiting_auto_advance = true;
    }
}

void LabelExecutor::handle_typewrite_trigger(Node *runtime_node) {
    bool skip_on_retrigger = get_property("skip_on_retrigger").operator bool();

    if (_is_playing) {
        if (skip_on_retrigger && _elapsed_chars < (float)_full_text_length) { finish_current_entry(true); }
        return;
    }

    // Latch — once final entry has finished and loop=false, refuse re-trigger.
    if (_narration_finished) return;

    _waiting_auto_advance = false;
    // Re-cache group lines on each fresh sequence start (so authoring edits propagate)
    if (!_has_started && is_group_source()) {
        _cached_group_lines = fetch_group_lines(runtime_node);
        _group_cached = true;
    }

    // Optional play_only_indices — comma-separated 0-based whitelist.
    // When non-empty, the brick steps through ONLY those indices in order.
    String filter_str = get_property("play_only_indices").operator String();
    PackedInt32Array filter;
    if (!filter_str.is_empty()) {
        PackedStringArray parts = filter_str.split(",", false);
        for (int i = 0; i < parts.size(); i++) {
            String s = parts[i].strip_edges();
            if (s.is_valid_int()) filter.append(s.to_int());
        }
    }

    int next = 0;
    if (_has_started) {
        bool loop = get_property("loop").operator bool();
        if (filter.size() > 0) {
            // Find current position in filter, advance.
            int cur_pos = -1;
            for (int i = 0; i < filter.size(); i++) {
                if (filter[i] == _narration_index) {
                    cur_pos = i;
                    break;
                }
            }
            int next_pos = cur_pos + 1;
            if (next_pos >= filter.size()) {
                if (loop)
                    next_pos = 0;
                else {
                    _narration_finished = true;
                    _expose_dirty = true;
                    return;
                }
            }
            next = filter[next_pos];
        } else {
            next = _narration_index + 1;
            int total = count_narration_entries();
            if (next >= total) {
                if (loop && is_group_source()) {
                    _cached_group_lines = fetch_group_lines(runtime_node);
                    _group_cached = true;
                }
                if (loop) {
                    next = 0;
                } else {
                    _narration_finished = true;
                    _expose_dirty = true;
                    return;
                }
            }
        }
    } else if (filter.size() > 0) {
        next = filter[0];
    }
    start_narration_entry(runtime_node, next);
}

// Public dispatch

void LabelExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;
    String mode = get_property("mode").operator String();
    if (mode.is_empty()) mode = "Set";
    if (mode == "Typewrite") {
        _cached_runtime_node = runtime_node;
        handle_typewrite_trigger(runtime_node);
    } else if (mode == "Goto Narration") {
        // Jump to a specific narration index (Int or variable-bound).
        // Clears the finished latch so chains can re-fire.
        _cached_runtime_node = runtime_node;
        int target_index = (int)get_property("target_index").operator int64_t();
        if (target_index < 0) target_index = 0;
        int total = count_narration_entries();
        if (total > 0 && target_index >= total) target_index = total - 1;
        if (_is_playing) finish_current_entry(false);
        // Clear the latch after finishing the interrupted line (which may have been the last).
        _narration_finished = false;
        _expose_dirty = true;
        _waiting_auto_advance = false;
        _has_started = false; // re-cache group lines on next start
        start_narration_entry(runtime_node, target_index);
    } else {
        execute_set(runtime_node);
    }
}

void LabelExecutor::_on_tick() {
    String mode = get_property("mode").operator String();
    if (mode != "Typewrite") return;
    tick_typewrite();
    // Optional state exposure for sound-on-character / per-line drivers.
    // Written every tick while a line is typing, and once more after any change (line finished,
    // last line done, Goto), so _is_playing / _is_finished reach their final values.
    if (_is_playing || _expose_dirty) { write_exposed_state(); }
    _expose_dirty = false;
}

void LabelExecutor::write_exposed_state() {
    if (!get_property("expose_state").operator bool() || !_cached_runtime_node) return;
    String pfx = get_property("expose_state_prefix").operator String();
    if (pfx.is_empty()) pfx = "narration";
    String dscope = get_property("expose_state_scope").operator String();
    if (dscope.is_empty()) dscope = "Local";
    Node *dest_host = _cached_runtime_node->get_parent();
    auto write_var = [&](const String &key, const Variant &val) {
        if (dscope == "Global") {
            Node *g = _cached_runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
            if (g && g->has_method("set_variable")) g->call("set_variable", key, val);
        } else if (dest_host) {
            Dictionary locals = dest_host->get_meta("local_variables", Dictionary()).operator Dictionary();
            locals[key] = val;
            dest_host->set_meta("local_variables", locals);
        }
    };
    write_var(pfx + String("_index"), (int64_t)_narration_index);
    write_var(pfx + String("_is_playing"), _is_playing);
    write_var(pfx + String("_is_finished"), _narration_finished);
    write_var(pfx + String("_chars_revealed"), (int64_t)_elapsed_chars);
    write_var(pfx + String("_total_chars"), (int64_t)_full_text_length);
}

void LabelExecutor::tick_typewrite() {
    const float dt = 1.0f / 60.0f;

    if (_waiting_auto_advance) {
        _auto_advance_remaining -= dt;
        if (_auto_advance_remaining <= 0.0f) {
            _waiting_auto_advance = false;
            int next = _narration_index + 1;
            if (next >= count_narration_entries()) {
                if (get_property("loop").operator bool() && _cached_runtime_node) {
                    start_narration_entry(_cached_runtime_node, 0);
                } else {
                    // Latch — final entry's auto-advance must not re-fire it.
                    _narration_finished = true;
                    _expose_dirty = true;
                }
            } else if (_cached_runtime_node) {
                start_narration_entry(_cached_runtime_node, next);
            }
        }
        return;
    }

    if (!_is_playing || !_cached_target) return;
    set_state(STATE_ACTIVE);

    float speed = (float)get_property("chars_per_second").operator double();
    String speed_key = vformat("narration_speed_%d", _narration_index + 1);
    float entry_speed = (float)get_property(speed_key).operator double();
    if (entry_speed > 0.0f) speed = entry_speed;
    if (speed <= 0.0f) speed = 30.0f;

    _elapsed_chars += dt * speed;
    if (_elapsed_chars > (float)_full_text_length) _elapsed_chars = (float)_full_text_length;
    if (_cached_target->get("visible_characters").get_type() != Variant::NIL) {
        _cached_target->set("visible_characters", (int)_elapsed_chars);
    }

    if ((int)_elapsed_chars >= _full_text_length) { finish_current_entry(true); }
}

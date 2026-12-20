#include "value_parse.h"

#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace godot {
namespace ValueParse {

namespace {

bool is_identifier_char(char32_t c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

} // namespace

bool names_object(const String &p_text) {
    // Any of these identifiers followed by '(' makes str_to_var build an object. Matching inside quoted strings too is
    // deliberate: refusing a harmless string is better than parsing a crafted one.
    static const char *constructors[] = { "Object", "Resource", "SubResource", "ExtResource" };
    const int64_t length = p_text.length();
    for (const char *name : constructors) {
        const String word = name;
        int64_t from = 0;
        while (true) {
            const int64_t at = p_text.find(word, from);
            if (at < 0) { break; }
            from = at + 1;
            if (at > 0 && is_identifier_char(p_text[at - 1])) { continue; }
            // Skip what Godot's parser skips between tokens: control characters and spaces, and ';' comments.
            int64_t i = at + word.length();
            while (i < length) {
                if (p_text[i] <= 32) {
                    i++;
                } else if (p_text[i] == ';') {
                    while (i < length && p_text[i] != '\n') { i++; }
                } else {
                    break;
                }
            }
            if (i < length && p_text[i] == '(') { return true; }
        }
    }
    return false;
}

Variant parse(const String &p_text, bool &r_ok) {
    r_ok = false;
    if (names_object(p_text)) { return Variant(); }
    const Variant value = UtilityFunctions::str_to_var(p_text);
    r_ok = value.get_type() != Variant::NIL || p_text.strip_edges() == "null";
    return value;
}

Array array_literal(const String &p_text) {
    const String text = p_text.strip_edges();
    if (text.is_empty()) { return Array(); }
    bool ok = false;
    const Variant parsed = parse(text, ok);
    if (ok && parsed.get_type() == Variant::ARRAY) { return parsed; }
    Ref<JSON> json;
    json.instantiate();
    if (json->parse(text) == OK && json->get_data().get_type() == Variant::ARRAY) { return json->get_data(); }
    return Array();
}

}  // namespace ValueParse
}  // namespace godot

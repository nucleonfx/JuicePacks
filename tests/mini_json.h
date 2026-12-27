// mini_json.h - a small JSON reader for the JUCE-free tests (reads Resources/<unit>/layout.json). Numbers, strings,
// arrays, objects, true/false/null. Not for production use.
#pragma once
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace mj
{
struct Value
{
    enum Kind { null, number, string, array, object, boolean } kind = null;
    double num = 0; std::string str; bool b = false;
    std::vector<Value> arr; std::map<std::string, Value> obj;
    const Value& operator[] (const std::string& k) const { static const Value none; auto it = obj.find (k); return it == obj.end() ? none : it->second; }
    const Value& operator[] (size_t i) const { static const Value none; return i < arr.size() ? arr[i] : none; }
    float f() const { return (float) num; }
};

struct Parser
{
    const std::string& s; size_t i = 0;
    void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) ++i; }
    Value parse()
    {
        ws(); Value v;
        if (i >= s.size()) return v;
        const char c = s[i];
        if (c == '{') { v.kind = Value::object; ++i; ws(); if (s[i] == '}') { ++i; return v; }
                        for (;;) { ws(); const auto k = parse().str; ws(); ++i; /* : */ v.obj[k] = parse(); ws(); if (s[i++] == '}') break; } }
        else if (c == '[') { v.kind = Value::array; ++i; ws(); if (s[i] == ']') { ++i; return v; }
                             for (;;) { v.arr.push_back (parse()); ws(); if (s[i++] == ']') break; } }
        else if (c == '"') { v.kind = Value::string; ++i; while (s[i] != '"') { if (s[i] == '\\') ++i; v.str += s[i++]; } ++i; }
        else if (c == 't' || c == 'f') { v.kind = Value::boolean; v.b = c == 't'; i += v.b ? 4 : 5; }
        else if (c == 'n') { i += 4; }
        else { v.kind = Value::number; char* e = nullptr; v.num = std::strtod (s.c_str() + i, &e); i = (size_t) (e - s.c_str()); }
        return v;
    }
};

inline Value load (const std::string& path)
{
    std::ifstream f (path); std::stringstream ss; ss << f.rdbuf(); const std::string text = ss.str();
    Parser p { text }; return p.parse();
}
} // namespace mj

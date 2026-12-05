// testhooks.hpp — the helper's functions under the names of their Python forerunners, for the test suite
// (tests/shim/ calls them through `revish-helper testcall NAME`, the arguments as a JSON array on stdin). Each part adds
// its own hooks next to the code they reach, so nothing is made public for the tests' sake.
#pragma once
#include "json.hpp"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace testhooks {
using Fn = std::function<js::Value(const js::Value& args)>;
std::map<std::string, Fn>& registry();
struct Add {
    Add(const char* name, Fn fn) { registry()[name] = std::move(fn); }
};
int main(const std::vector<std::string>& args);

inline std::string S(const js::Value& v) { return v.isStr() ? v.s : ""; }          // a str argument; None is ""
inline js::Value strs(const std::vector<std::string>& v) {
    js::Value a = js::Value::array();
    for (auto& s : v) a.push(s);
    return a;
}
inline std::vector<std::string> strv(const js::Value& v) {
    std::vector<std::string> out;
    if (v.isArr()) for (auto& x : v.a) out.push_back(x.isStr() ? x.s : "");
    return out;
}
inline js::Value orNull(const std::string& s) { return s.empty() ? js::Value() : js::Value(s); }   // "" means None
}  // namespace testhooks

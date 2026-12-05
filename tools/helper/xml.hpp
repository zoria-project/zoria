// xml.hpp — a small element tree written the way Python's xml.etree.ElementTree writes one (indent(), then
// tostring(encoding="unicode")): attributes in the order given, empty elements as <tag />, two-space indentation.
#pragma once
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace xml {

struct Node {
    std::string tag;
    std::vector<std::pair<std::string, std::string>> attrs;
    bool hasText = false;
    std::string text, tail;
    std::vector<std::unique_ptr<Node>> children;

    Node& add(const std::string& t, std::vector<std::pair<std::string, std::string>> a = {}) {
        children.push_back(std::make_unique<Node>());
        Node& n = *children.back();
        n.tag = t;
        n.attrs = std::move(a);
        return n;
    }
    Node& add(const std::string& t, const std::string& body, std::vector<std::pair<std::string, std::string>> a = {}) {
        Node& n = add(t, std::move(a));
        n.hasText = true;
        n.text = body;
        return n;
    }
};

inline bool blank(const std::string& s) { return s.find_first_not_of(" \t\n\r") == std::string::npos; }

// ElementTree.indent: the root itself is left alone, every tail below it is set
inline void indentChildren(Node& e, int level, const std::string& space = "  ") {
    std::string childIndent = "\n" + std::string(size_t(level + 1) * space.size(), ' '), own = "\n" + std::string(size_t(level) * space.size(), ' ');
    if (!e.hasText || blank(e.text)) { e.text = childIndent; e.hasText = true; }
    for (auto& c : e.children) {
        if (!c->children.empty()) indentChildren(*c, level + 1, space);
        if (c->tail.empty() || blank(c->tail)) c->tail = childIndent;
    }
    if (blank(e.children.back()->tail)) e.children.back()->tail = own;
}
inline void indent(Node& root) { if (!root.children.empty()) indentChildren(root, 0); }

inline std::string escapeText(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else out += c;
    }
    return out;
}
inline std::string escapeAttr(const std::string& s) {
    std::string out;
    for (char c : s) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        case '\r': out += "&#13;"; break;
        case '\n': out += "&#10;"; break;
        case '\t': out += "&#09;"; break;
        default: out += c;
        }
    }
    return out;
}

inline void write(const Node& e, std::string& out) {
    out += "<" + e.tag;
    for (auto& [k, v] : e.attrs) out += " " + k + "=\"" + escapeAttr(v) + "\"";
    if ((e.hasText && !e.text.empty()) || !e.children.empty()) {
        out += ">";
        if (e.hasText) out += escapeText(e.text);
        for (auto& c : e.children) write(*c, out);
        out += "</" + e.tag + ">";
    } else {
        out += " />";
    }
    out += escapeText(e.tail);
}
inline std::string toString(const Node& root) { std::string out; write(root, out); return out; }

}  // namespace xml

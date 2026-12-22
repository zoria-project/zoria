// Prints what the rules say of each line of the standard input: "part FROM|TO", "link URL", "progress LINE", "tool MODE|HAS,..|URL".
#include "rules.hpp"
#include <QTextStream>
#include <cstdio>
int main() {
    QTextStream in(stdin), out(stdout);
    for (QString s; in.readLineInto(&s);) {
        const QString what = s.section(' ', 0, 0), a = s.section(' ', 1);
        if (what == "part") { const auto p = rules::part(a.section('|', 0, 0), a.section('|', 1)); out << (p.error.isEmpty() ? QStringList{p.label, p.length, p.section, p.suffix}.join('|') : "! " + p.error); }
        else if (what == "link") { const auto [f, t] = rules::ofLink(a); out << f << '|' << t; }
        else if (what == "progress") { const auto p = rules::progress(a); if (p.is) out << p.pct << '|' << p.speed << '|' << p.eta << '|' << p.size; else out << "-"; }
        else if (what == "tool") out << rules::toolFor(a.section('|', 2), a.section('|', 0, 0), a.section('|', 1, 1).split(','));
        else if (what == "good") out << rules::link(a);
        else if (what == "why") out << rules::why(a.split('~'));
        out << '\n';
    }
}

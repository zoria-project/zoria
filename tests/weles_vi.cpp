// SPDX-License-Identifier: MPL-2.0
// Weles's Vi mode: key sequences sent to a plain editor, and the text (and cursor) they leave. Compile with Qt6Widgets.
#include "../tools/apps/weles_vi.hpp"
#include <cstdio>
static int fails = 0;
static void keys(QPlainTextEdit &e, const QString &seq) {
    for (int i = 0; i < seq.size(); ++i) {
        QString t = seq.mid(i, 1); int key = 0;
        if (seq.mid(i).startsWith("<Esc>")) { key = Qt::Key_Escape; t = ""; i += 4; }
        else if (seq.mid(i).startsWith("<CR>")) { key = Qt::Key_Return; t = "\r"; i += 3; }
        else key = t[0].isLetter() ? Qt::Key_A + (t[0].toUpper().unicode() - 'A') : t[0].unicode();
        Qt::KeyboardModifiers m = t.size() && t[0].isUpper() ? Qt::ShiftModifier : Qt::NoModifier;
        QKeyEvent ov(QEvent::ShortcutOverride, key, m, t); QApplication::sendEvent(&e, &ov);
        QKeyEvent ev(QEvent::KeyPress, key, m, t); QApplication::sendEvent(&e, &ev);
    }
}
static void check(const char *name, const QString &start, int pos, const QString &seq, const QString &want, int wantPos = -1) {
    QPlainTextEdit e; Vi vi(&e); e.setPlainText(start); vi.setEnabled(true);
    auto c = e.textCursor(); c.setPosition(pos); e.setTextCursor(c);
    keys(e, seq);
    bool ok = e.toPlainText() == want && (wantPos < 0 || e.textCursor().position() == wantPos);
    if (!ok) { ++fails; printf("FAIL %s: got [%s] pos %d, want [%s] pos %d\n", name, qPrintable(e.toPlainText().replace('\n',"\\n")), e.textCursor().position(), qPrintable(QString(want).replace('\n',"\\n")), wantPos); }
    else printf("ok   %s\n", name);
}
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    check("x", "hello", 0, "x", "ello", 0);
    check("3x", "hello", 1, "3x", "ho", 1);
    check("dw", "foo bar baz", 0, "dw", "bar baz", 0);
    check("2dw", "foo bar baz", 0, "2dw", "baz", 0);
    check("d2w", "foo bar baz", 0, "d2w", "baz", 0);
    check("dw last word", "foo bar\nnext", 4, "dw", "foo \nnext");
    check("cw", "foo bar", 0, "cwxy<Esc>", "xy bar", 1);
    check("de", "foo bar", 0, "de", " bar", 0);
    check("d$", "foo bar", 4, "d$", "foo ", 3);
    check("D", "foo bar", 4, "D", "foo ", 3);
    check("d0", "foo bar", 4, "d0", "bar", 0);
    check("dd", "a\nb\nc", 2, "dd", "a\nc", 2);
    check("dd last", "a\nb\nc", 4, "dd", "a\nb", 2);
    check("2dd", "a\nb\nc", 0, "2dd", "c", 0);
    check("dj", "a\nb\nc", 0, "dj", "c", 0);
    check("yyp", "a\nb", 0, "yyp", "a\na\nb", 2);
    check("yyP", "a\nb", 2, "yyP", "a\nb\nb", 2);
    check("ywP", "foo bar", 0, "ywP", "foo foo bar");
    check("p char", "ab", 0, "xp", "ba", 1);
    check("i", "ab", 1, "iX<Esc>", "aXb", 1);
    check("a", "ab", 0, "aX<Esc>", "aXb", 1);
    check("A", "ab", 0, "AX<Esc>", "abX", 2);
    check("I", "  ab", 3, "IX<Esc>", "  Xab", 2);
    check("o", "  ab\ncd", 0, "oX<Esc>", "  ab\n  X\ncd");
    check("O", "ab", 0, "OX<Esc>", "X\nab");
    check("u", "hello", 0, "xxu", "ello");
    check("r", "abc", 1, "rZ", "aZc", 1);
    check("~", "abc", 0, "~~", "ABc", 2);
    check("J", "a\n  b", 0, "J", "a b");
    check("ciw", "foo bar baz", 5, "ciwX<Esc>", "foo X baz");
    check("daw", "foo bar baz", 5, "daw", "foo baz");
    check("ci\"", "say \"hi there\" ok", 7, "ci\"X<Esc>", "say \"X\" ok");
    check("di(", "f(a, b) x", 3, "di(", "f() x");
    check("da(", "f(a, b) x", 3, "da(", "f x");
    check("ci{ nested", "{ a { b } c }", 2, "ci{X<Esc>", "{X}");
    check("vd", "hello", 1, "vld", "hlo", 1);
    check("Vd", "a\nb\nc", 2, "Vd", "a\nc");
    check("Vjd", "a\nb\nc", 0, "Vjd", "c");
    check("viwy P", "foo bar", 4, "viwyP", "foo barbar");
    check("G", "a\nb\nc", 0, "Gx", "a\nb\n");
    check("gg", "a\nb\nc", 4, "ggx", "\nb\nc");
    check("2G", "a\nb\nc", 0, "2Gx", "a\n\nc");
    check("f", "a,b,c", 0, "f,x", "ab,c", 1);
    check("2f", "a,b,c", 0, "2f,x", "a,bc", 3);
    check("dt", "abc,d", 0, "dt,", ",d", 0);
    check("df", "abc,d", 0, "df,", "d", 0);
    check("w motion", "foo bar", 0, "wx", "foo ar", 4);
    check("b motion", "foo bar", 5, "bx", "foo ar", 4);
    check(">>", "a", 0, ">>", "a");   // no shift callback: unchanged
    check("S", "  abc\nd", 1, "SX<Esc>", "  X\nd");
    check("C", "abc def", 4, "CX<Esc>", "abc X");
    check("s", "abc", 1, "sX<Esc>", "aXc");
    check("count i ignored keys", "abc", 0, "q", "abc", 0);
    check("$", "abc", 0, "$x", "ab", 1);
    check("%", "(ab)", 0, "%x", "(ab", 2);
    check("dk", "a\nb\nc", 2, "dk", "c", 0);
    check("cc", "  ab\ncd", 0, "ccX<Esc>", "  X\ncd");
    // :s through substitute()
    { QPlainTextEdit e; Vi vi(&e); e.setPlainText("a a\nb a"); vi.setEnabled(true); vi.substitute("%s/a/x/g");
      if (e.toPlainText() != "x x\nb x") { ++fails; printf("FAIL :%%s got %s\n", qPrintable(e.toPlainText())); } else printf("ok   :%%s\n"); }
    { QPlainTextEdit e; Vi vi(&e); e.setPlainText("a a\nb a"); vi.setEnabled(true); vi.substitute("s/a/x/");
      if (e.toPlainText() != "x a\nb a") { ++fails; printf("FAIL :s got %s\n", qPrintable(e.toPlainText())); } else printf("ok   :s\n"); }
    printf("%d failures\n", fails);
    return fails != 0;
}

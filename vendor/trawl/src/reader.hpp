// reader.hpp — reading mode: the page's own text, set as a column, over the page itself.
//
// The page stays where it was, underneath and unseen: leaving the mode is taking one element away, nothing is loaded
// again. The script runs in TRAWL's own world. The text is copied node by node into new elements, by a short list of
// tags, without attributes other than a link's address and a picture's: nothing of the page's runs or styles there.
#pragma once
#include "apptheme.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QList>
#include <QPair>
#include <QString>

namespace reader {

inline QString quoted(const QString& s) {                         // as a string in JavaScript
    QString a = QString::fromUtf8(QJsonDocument(QJsonArray{s}).toJson(QJsonDocument::Compact));
    return a.mid(1, a.size() - 2);
}

static const QList<QPair<const char*, const char*>> LOOKS{{"desktop", "desktop"}, {"paper", "paper"}, {"amber", "amber"}};

inline QString css(const apptheme::Theme& t, const QString& look) {
    struct { QString bg, fg, dim, faint, line; bool dark; } c{t.bg, t.fg, t.fgDim, t.fgFaint, t.lineDim, t.dark};
    QString more;
    if (look == "paper") c = {"#f1ead9", "#2a241a", "#6f6552", "#a89c84", "#d3c8ae", false};
    if (look == "amber") {                                       // a terminal's tube: one colour, a glow, the lines of the beam
        c = {"#0c0800", "#ffb347", "#c98328", "#7a4e14", "#4a300c", true};
        more = "@media screen { main { font: 18px/1.5 'Less Perfect DOS VGA', '" + QString(t.font).remove('\'') + "', monospace; text-shadow: 0 0 7px #ff8c0066; }"
               ":host { background: #0c0800 repeating-linear-gradient(#0000 0 2px, #0005 2px 3px) fixed !important; }"
               "img { filter: grayscale(1) sepia(1) saturate(4) hue-rotate(-12deg) brightness(.8); } h1, h2, h3, h4, h5, h6 { font-weight: normal; } }";
    }
    return QString(R"(
:host { all: initial !important; position: fixed !important; inset: 0 !important; z-index: 2147483647 !important; display: block !important;
        overflow: auto !important; background: %1 !important; color: %2 !important; outline: none !important;
        color-scheme: %6 !important; scrollbar-color: %4 %1 !important; }
main { max-width: 42rem; margin: 0 auto; padding: 56px 32px 96px; font: 19px/1.65 'Noto Serif', serif; overflow-wrap: break-word; }
h1 { font-size: 1.7em; line-height: 1.25; font-weight: 500; margin: 0 0 .3em; }
h2, h3, h4, h5, h6 { font-size: 1.2em; line-height: 1.3; font-weight: 600; margin: 1.7em 0 .5em; }
header p { font-size: .8em; color: %3; margin: 0 0 2.2em; }
p, ul, ol, dl, blockquote, pre, figure, table { margin: 0 0 1.1em; }
a { color: inherit; text-decoration: underline; text-decoration-color: %4; text-underline-offset: .18em; }
a:hover { text-decoration-color: currentColor; }
img { max-width: 100%; height: auto; display: block; margin: 0 auto; }
figcaption { font-size: .8em; color: %3; margin-top: .5em; }
blockquote { margin-left: 0; padding-left: 1.1em; border-left: 2px solid %4; color: %3; }
pre, code, kbd, samp { font-family: monospace; font-size: .88em; }
pre { overflow-x: auto; padding: .8em 1em; border: 1px solid %5; line-height: 1.45; }
table { border-collapse: collapse; display: block; overflow-x: auto; font-size: .88em; }
td, th { border: 1px solid %5; padding: .35em .7em; text-align: left; vertical-align: top; }
hr { border: 0; border-top: 1px solid %5; margin: 2em 0; }
@media print { :host { position: static !important; overflow: visible !important; background: #fff !important; color: #000 !important; } main { padding: 0; max-width: none; } }
)").replace("%1", c.bg).replace("%2", c.fg).replace("%3", c.dim).replace("%4", c.faint).replace("%5", c.line).replace("%6", c.dark ? "dark" : "only light") + more;
}

// answers "on", "off" or "none" (the page has no text long enough to be one)
inline QString toggle(const apptheme::Theme& t, const QString& look) {
    return "(css => {" + QString(R"JS(
if (window.trawlReader) { window.trawlReader(); return "off"; }
const skip = new Set("SCRIPT STYLE NOSCRIPT TEMPLATE NAV ASIDE FOOTER FORM BUTTON INPUT SELECT TEXTAREA IFRAME OBJECT EMBED VIDEO AUDIO CANVAS SVG DIALOG MENU".split(" "));
const keep = new Set("P H1 H2 H3 H4 H5 H6 UL OL LI DL DT DD BLOCKQUOTE PRE CODE KBD SAMP EM STRONG B I U S SUB SUP SMALL MARK Q CITE BR HR FIGURE FIGCAPTION TABLE THEAD TBODY TFOOT TR TD TH CAPTION".split(" "));
const aside = /(^|[-_ ])(share|sharing|social|related|recommend\w*|promo|advert\w*|ads?|sponsor\w*|comments?|newsletter|subscribe|cookies?|consent|breadcrumbs?|sidebar|toolbar|pagination|nav|menu)([-_ ]|$)/i;
const words = e => (e.textContent || "").replace(/\s+/g, " ").trim();
const linked = e => { let n = 0; for (const a of e.querySelectorAll("a")) n += words(a).length; return n; };
const unseen = e => {
    if (skip.has(e.tagName.toUpperCase()) || e.hidden || e.getAttribute("aria-hidden") === "true") return true;
    if (e !== document.body && !/^(ARTICLE|MAIN|P|H[1-6])$/.test(e.tagName) && aside.test((typeof e.className === "string" ? e.className : "") + " " + e.id)) return true;
    const c = getComputedStyle(e);
    return c.display === "none" || c.visibility === "hidden";
};
const lost = e => { for (let x = e; x && x !== document.documentElement; x = x.parentElement) if (unseen(x)) return true; return false; };

// each piece of text speaks for what holds it, and half as loudly for what holds that
const score = new Map(), add = (e, n) => { if (e && e !== document.documentElement) score.set(e, (score.get(e) || 0) + n); };
for (const p of document.querySelectorAll("p, pre, blockquote, li, div, section, td")) {
    let n;
    if (p.matches("p, pre, blockquote, li")) n = words(p).length - 2 * linked(p);
    else { n = 0; for (const c of p.childNodes) if (c.nodeType === 3) n += c.data.trim().length; }   // text lying loose
    if (n < 40 || lost(p)) continue;
    if (p.matches("p, pre, blockquote, li")) { add(p.parentElement, n); add(p.parentElement && p.parentElement.parentElement, n / 2); }
    else { add(p, n); add(p.parentElement, n / 2); }
}
let best = null, most = 0;
for (const [e, n] of score) if (n > most) best = e, most = n;
if (!best || most < 250) return "none";
const whole = best.closest("article, [role=article], main, [role=main]");
if (whole) best = whole;
else while (best.parentElement && best.parentElement !== document.body && (score.get(best.parentElement) || 0) >= most * .6) best = best.parentElement;

const web = u => { try { const x = new URL(u, document.baseURI); return /^(https?|mailto):$/.test(x.protocol) ? x.href : ""; } catch (e) { return ""; } };
const make = document.createElement.bind(document);
let title = null, budget = 60000;
const copy = (from, to) => {
    for (const c of from.childNodes) {
        if (--budget < 0) return;
        if (c.nodeType === 3) { if (c.data.trim() || to.lastChild) to.append(c.data); continue; }
        if (c.nodeType !== 1 || c === title || unseen(c)) continue;
        const tag = c.tagName.toUpperCase();
        if (tag === "IMG") {
            const src = web(c.currentSrc || c.src || c.dataset.src || "");
            if (!src || (c.complete && c.naturalWidth && c.naturalWidth < 64)) continue;
            const i = make("img"); i.src = src; i.alt = c.alt || ""; to.append(i);
        } else if (tag === "A" && web(c.getAttribute("href") || "")) {
            const a = make("a"); a.href = web(c.getAttribute("href")); copy(c, a); if (a.childNodes.length) to.append(a);
        } else if (keep.has(tag)) {
            if (/^(UL|OL)$/.test(tag) && c.querySelectorAll("a").length > 3 && linked(c) > words(c).length * .8) continue;   // a menu
            const e = make(tag); copy(c, e);
            if (e.childNodes.length || tag === "BR" || tag === "HR") to.append(e);
        } else if (/^(block|flex|grid|flow-root)$/.test(getComputedStyle(c).display) && ![...c.children].some(k => /^(block|flex|grid|table|list-item)$/.test(getComputedStyle(k).display)) && words(c)) {
            const p = make("p"); copy(c, p); if (p.childNodes.length) to.append(p);           // a paragraph by another name
        } else copy(c, to);
    }
};
const heads = [...best.querySelectorAll("h1"), ...document.querySelectorAll("h1")].filter(h => words(h) && !lost(h));
title = heads[0] || null;
const main = make("main"), head = make("header"), h1 = make("h1"), by = make("p"), body = make("section");
h1.textContent = title ? words(title) : document.title;
by.textContent = location.host;
head.append(h1, by);
copy(best, body);
if (words(body).length < 200) return "none";
main.append(head, body);

const host = make("trawl-reader"), sheet = new CSSStyleSheet(), under = new CSSStyleSheet();
sheet.replaceSync(css);
under.replaceSync("html { overflow: hidden !important } body { visibility: hidden !important } @media print { html { overflow: visible !important } body { display: none !important } }");
const root = host.attachShadow({mode: "closed"});
root.adoptedStyleSheets = [sheet];
root.append(main);
host.tabIndex = -1;
document.adoptedStyleSheets = [...document.adoptedStyleSheets, under];
document.documentElement.append(host);
host.focus({preventScroll: true});
window.trawlReader = () => { host.remove(); document.adoptedStyleSheets = document.adoptedStyleSheets.filter(s => s !== under); window.trawlReader = null; };
window.trawlReaderText = () => body.innerText;
window.trawlReaderLook = css => sheet.replaceSync(css);
return "on";
)JS") + "})(" + quoted(css(t, look)) + ")";
}
inline QString relook(const apptheme::Theme& t, const QString& look) { return "window.trawlReader && window.trawlReaderLook(" + quoted(css(t, look)) + ")"; }
inline QString close() { return "window.trawlReader && window.trawlReader()"; }

}  // namespace reader

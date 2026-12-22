// port.hpp — the start page: the sea at night (by day in a light theme) with the moon as it stands today, a trawler, and
// the bookmarks as the small buttons of 88 by 31 pixels home pages once had. TRAWL draws those from a page's name and icon.
#pragma once
#include "store.hpp"

#include <QBuffer>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QHash>
#include <QHostAddress>
#include <QIcon>
#include <QImage>
#include <QPainter>

#include <cmath>
#include <functional>

namespace port {

static constexpr int SHOWN = 32;                                 // buttons on the page; the rest are a key away
static std::function<QString()> news;                            // rows of what is new, ready as HTML; none without it

// ---------------------------------------------------------------- the moon
struct Moon { double age, phase; int toFull; };                  // days since the new moon, 0..1 of the way round, days to the full one
static Moon moon(const QDateTime& at = QDateTime::currentDateTimeUtc()) {
    constexpr double round = 29.530588853;
    double age = std::fmod(double(at.toSecsSinceEpoch() - 947182440) / 86400.0, round);      // from the new moon of 6 January 2000, 18:14
    if (age < 0) age += round;
    double left = round / 2 - age;
    if (left < -0.5) left += round;
    return {age, age / round, std::max(0, int(std::lround(left)))};
}
static QString moonWords() {
    Moon m = moon();
    return m.toFull == 0 ? QString("full moon") : m.toFull == 1 ? QString("full moon tomorrow") : m.toFull < 15 ? QString("full moon in %1 days").arg(m.toFull)
         : m.age < 1 || m.phase > 0.98 ? QString("new moon") : QString("waning moon, %1 days old").arg(int(m.age));
}

// ---------------------------------------------------------------- the letters of the buttons, five by seven
static const uchar* letter(QChar c) {
    static const QHash<QChar, QByteArray> all = [] {
        QHash<QChar, QByteArray> h;
        const char* t[] = {"A0e11111f111111", "B1e11111e11111e", "C0e11101010110e", "D1e11111111111e", "E1f10101e10101f", "F1f10101e101010", "G0e11101711110f", "H1111111f111111", "I0e04040404040e",
            "J0702020202120c", "K11121418141211", "L1010101010101f", "M111b1515111111", "N11191513111111", "O0e11111111110e", "P1e11111e101010", "Q0e11111115120d", "R1e11111e141211", "S0f10100e01011e",
            "T1f040404040404", "U1111111111110e", "V11111111110a04", "W11111115151b11", "X11110a040a1111", "Y11110a04040404", "Z1f01020408101f", "00e11131519110e", "1040c040404040e", "20e11010204081f",
            "31f02040201110e", "402060a121f0202", "51f101e0101110e", "60608101e11110e", "71f010204080808", "80e11110e11110e", "90e11110f01020c", ".00000000000c0c", ",0000000c0c0408", "-0000001f000000", "_0000000000001f",
            ":000c0c000c0c00", "/01010204081010", "'0c040800000000", "!04040404000004", "?0e110102040004", "&0c12140815120d", "+0004041f040400", "(02040808080402", ")08040202020408", "#0a0a1f0a1f0a0a", "@0e11171517100e",
            "\"0a0a0000000000", "%18190204081303", "*00150e1f0e1500", "=00001f001f0000", " 00000000000000"};
        for (const char* s : t) h[QChar(s[0])] = QByteArray::fromHex(s + 1);
        h[QChar(0x141)] = QByteArray::fromHex("08080a0c18080f");                    // the Polish l with a stroke
        h[QChar(0xD8)] = QByteArray::fromHex("0e13131515190e"), h[QChar(0xC6)] = QByteArray::fromHex("0f14141e141417"), h[QChar(0x1E9E)] = QByteArray::fromHex("0e111e11111e10");
        return h;
    }();
    auto it = all.find(c);
    return it == all.end() ? nullptr : reinterpret_cast<const uchar*>(it->constData());
}
// S in capitals, taken apart into letters and the marks on them; false when a letter is not one of these
struct Cell { QChar base; QList<char16_t> marks; };
static bool cells(const QString& s, QList<Cell>& out) {
    out.clear();
    for (QChar c : QString(s).replace(QChar(0xDF), QChar(0x1E9E)).toUpper().normalized(QString::NormalizationForm_D)) {
        if (c.category() == QChar::Mark_NonSpacing) { if (!out.isEmpty()) out.last().marks << c.unicode(); continue; }
        if (c == QChar(0x2019) || c == QChar(0x2018)) c = '\'';
        if (c == QChar(0x2013) || c == QChar(0x2014)) c = '-';
        if (c == QChar(0x201C) || c == QChar(0x201D) || c == QChar(0x201E)) c = '"';
        if (!letter(c)) return false;
        out << Cell{c, {}};
    }
    return true;
}
static constexpr int LINE = 10;                                  // letters on a line
// the name in two lines; the second is the site's when the name needs only one
static QPair<QString, QString> lines(const QString& title, const QUrl& url) {
    QString name = title.simplified(), host = shownHost(url);
    if (host.startsWith("www.")) host = host.mid(4);
    for (const char* cut : {" - ", " | ", " – ", " — ", " · ", " :: "}) if (int i = int(name.indexOf(QString::fromUtf8(cut))); i > 2) name = name.left(i);
    if (name.isEmpty() || name.startsWith("http")) name = host;
    if (name.size() <= LINE) {
        const QString site = !QHostAddress(host).isNull() ? host : host.section('.', 0, -2).section('.', -1);
        return {name, name.compare(host, Qt::CaseInsensitive) && name.compare(site, Qt::CaseInsensitive) ? site : QString()};
    }
    int at = int(name.lastIndexOf(' ', LINE));
    if (at < 3) return {name.left(LINE), name.mid(LINE).trimmed()};
    return {name.left(at), name.mid(at + 1)};
}

// the colour an icon is remembered by: its most lively one
static QColor colourOf(const QImage& icon, const QString& host) {
    double r = 0, g = 0, b = 0, all = 0;
    for (int y = 0; y < icon.height(); y++)
        for (int x = 0; x < icon.width(); x++) {
            QColor c = icon.pixelColor(x, y);
            double w = c.alphaF() * (0.02 + c.hsvSaturationF() * c.valueF());
            r += c.redF() * w, g += c.greenF() * w, b += c.blueF() * w, all += w;
        }
    if (all > 0.5) { QColor c = QColor::fromRgbF(float(r / all), float(g / all), float(b / all)); if (c.hsvSaturationF() > 0.12) return c; return QColor::fromHsvF(0, 0, 0.7f); }
    uint h = 5381;
    for (QChar c : host) h = h * 33 + c.unicode();
    return QColor::fromHsv(int(h % 360), 120, 200);
}

static QImage button(const QString& title, const QUrl& url, const QImage& icon, bool dark) {
    QImage im(88, 31, QImage::Format_ARGB32_Premultiplied);
    QColor c = colourOf(icon, url.host());
    float h = std::max(0.f, c.hslHueF()), s = std::min(0.75f, c.hslSaturationF());
    const QColor back = QColor::fromHslF(h, s * 0.65f, dark ? 0.09f : 0.78f), fore = QColor::fromHslF(h, s, dark ? 0.78f : 0.12f);
    im.fill(back);
    QPainter p(&im);
    auto edge = [&](const QRect& r, double a) { QColor e = fore; e.setAlphaF(float(a)); p.fillRect(r, e); };
    edge({0, 0, 88, 1}, .75), edge({0, 1, 1, 30}, .75), edge({1, 30, 87, 1}, .3), edge({87, 1, 1, 29}, .3);
    if (!icon.isNull()) p.drawImage(QRect(5, 7, 17, 17), icon.scaled(17, 17, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    else if (const uchar* l = letter(url.host().startsWith("www.") ? url.host().at(4).toUpper() : url.host().isEmpty() ? QChar('?') : url.host().at(0).toUpper()))
        for (int y = 0; y < 7; y++) for (int x = 0; x < 5; x++) if (l[y] >> (4 - x) & 1) p.fillRect(8 + x * 2, 8 + y * 2, 2, 2, fore);
    auto write = [&](const QString& text, int y, double a) {
        QColor ink = fore;
        ink.setAlphaF(float(a));
        QList<Cell> l;
        if (!cells(text, l)) {                                    // letters of another kind: a font's, without soft edges
            QFont f(T.font);
            f.setPixelSize(10), f.setStyleStrategy(QFont::NoAntialias);
            p.setFont(f), p.setPen(ink);
            p.drawText(QRect(26, y - 3, 60, 13), Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(f).elidedText(text, Qt::ElideRight, 60));
            return;
        }
        for (int n = 0; n < std::min(LINE, int(l.size())); n++) {
            const uchar* m = letter(l[n].base);
            const int x = 26 + n * 6;
            for (int r = 0; r < 7; r++) for (int k = 0; k < 5; k++) if (m[r] >> (4 - k) & 1) p.fillRect(x + k, y + r, 1, 1, ink);
            for (char16_t mark : l[n].marks) {
                auto dot = [&](int dx, int dy) { p.fillRect(x + dx, y + dy, 1, 1, ink); };
                switch (mark) {
                    case 0x301: dot(3, -3), dot(2, -2); break;                    // acute
                    case 0x300: dot(1, -3), dot(2, -2); break;                    // grave
                    case 0x307: dot(2, -2); break;                                // a dot
                    case 0x308: dot(1, -2), dot(3, -2); break;                    // two
                    case 0x302: dot(2, -3), dot(1, -2), dot(3, -2); break;
                    case 0x30C: dot(1, -3), dot(3, -3), dot(2, -2); break;
                    case 0x303: dot(1, -2), dot(2, -3), dot(3, -2), dot(4, -3); break;
                    case 0x30A: dot(2, -3), dot(1, -2), dot(3, -2); break;
                    case 0x30B: dot(2, -3), dot(1, -2), dot(4, -3), dot(3, -2); break;
                    case 0x328: dot(4, 7), dot(3, 8), dot(4, 8); break;           // ogonek
                    case 0x327: dot(2, 7), dot(1, 8); break;                      // cedilla
                    default: break;
                }
            }
        }
    };
    auto [one, two] = lines(title, url);
    write(one, two.isEmpty() ? 12 : 6, 1);
    write(two, 18, .7);
    return im;
}

static QString asData(const QImage& im) {
    QByteArray png;
    QBuffer b(&png);
    b.open(QIODevice::WriteOnly);
    im.save(&b, "PNG");
    return "data:image/png;base64," + QString::fromLatin1(png.toBase64());
}

// the marks whose icons the page wants
static Marks shown() { return loadBookmarks().mid(0, SHOWN); }

static QString html(bool priv, const QHash<QString, QImage>& icons) {
    QString marks;
    if (!priv) {
        const Marks all = loadBookmarks();
        for (auto& [u, t] : all.mid(0, SHOWN))
            marks += QString("<a class=\"mark\" href=\"%1\" title=\"%2&#10;%1\"><img src=\"%3\" alt=\"%2\"></a>").arg(u.toHtmlEscaped(), t.toHtmlEscaped(), asData(button(t, QUrl(u), icons.value(u), T.dark)));
        if (all.size() > SHOWN) marks += QString("<p class=\"dim\">and %L1 more: ^⇧O</p>").arg(all.size() - SHOWN);
    }
    if (marks.isEmpty()) marks = priv ? "<p class=\"dim\">Nothing visited in this window is kept: no history, no cookies, no tabs.<br>Files you download and pages you bookmark stay.</p>"
                                      : "<p class=\"dim\">no bookmarks yet: Ctrl+D on any page</p>";
    const bool sea = S.text("port", "sea") == "sea";
    QJsonObject look{{"dark", T.dark}, {"bg", T.bg}, {"fg", T.fg}, {"accent", T.accent}, {"phase", priv ? 0.0 : moon().phase}};
    // the values go in at once, so that nothing in a bookmark's name is taken for one of the marks here
    QHash<QString, QString> in{
        {"SCHEME", T.dark ? "dark" : "light"}, {"TITLE", priv ? "private" : "TRAWL"}, {"BGALT", T.bgAlt}, {"BG", T.bg}, {"FGDIM", T.fgDim}, {"FGFAINT", T.fgFaint}, {"FG", T.fg},
        {"MONO", T.font}, {"DISPLAY", T.fontDisplay}, {"LINEDIM", T.lineDim}, {"LINE", T.line}, {"ONACCENT", T.onAccent}, {"ACCENT", T.accent}, {"R", QString::number(std::min(8, T.radius))},
        {"APP", APP}, {"MARKS", marks}, {"NEWS", !priv && news ? news() : QString()}, {"SEA", sea ? "sea" : "plain"}, {"PRIVATE", priv ? "<div class=\"sub\">private window</div>" : ""},
        {"LOOK", QString::fromUtf8(QJsonDocument(look).toJson(QJsonDocument::Compact))}};
    static const QString page = R"PORT(<!doctype html><html><head><meta charset="utf-8"><meta name="color-scheme" content="@SCHEME@"><title>@TITLE@</title>
<style>
 html,body{margin:0;min-height:100%;background:@BG@;color:@FG@;font-family:'@MONO@',monospace}
 body{display:flex;flex-direction:column;align-items:center;gap:22px;min-height:100vh;overflow-x:hidden}
 #scene{position:relative;width:100%;height:344px;overflow:hidden;flex:none}
 #scene canvas{position:absolute;left:0;top:0;image-rendering:pixelated}
 #boat{animation:swell 5s steps(1) infinite}
 @keyframes swell{0%{transform:translateY(0)}35%{transform:translateY(2px)}65%{transform:translateY(4px)}85%{transform:translateY(2px)}}
 @media (prefers-reduced-motion:reduce){#boat{animation:none}}
 .plain #scene{height:auto;padding-top:22vh}.plain #scene canvas{display:none}
 form{width:min(620px,86vw);display:flex;border:1px solid @LINE@;border-radius:@R@px;overflow:hidden;background:@BGALT@;position:absolute;left:50%;top:250px;transform:translateX(-50%)}
 .plain form{position:static;transform:none;margin:0 auto}
 input{flex:1;background:transparent;color:@FG@;border:0;padding:12px 14px;font:16px '@MONO@',monospace;outline:none;min-width:0}
 input::placeholder{color:@FGDIM@}
 button{background:@ACCENT@;color:@ONACCENT@;border:0;padding:0 18px;font:bold 13px '@MONO@',monospace;cursor:pointer}
 .sub{color:@FGDIM@;font-size:13px;letter-spacing:1px}
 .marks{display:flex;flex-wrap:wrap;justify-content:center;gap:12px;width:min(760px,92vw)}
 .mark{display:block;line-height:0;outline:1px solid transparent}.mark img{width:176px;height:62px;image-rendering:pixelated}
 .mark:hover,.mark:focus{outline-color:@LINE@;transform:translate(-1px,-1px)}.mark:active{transform:translate(1px,1px)}
 .dim{color:@FGDIM@;flex-basis:100%;text-align:center;line-height:1.6;margin:0}
 .news{width:min(740px,92vw)}.news h2{font-size:12px;font-weight:normal;color:@FGDIM@;display:flex;justify-content:space-between;border-bottom:1px solid @LINEDIM@;padding-bottom:6px;margin:0 0 4px}
 .news a{display:flex;gap:14px;height:28px;align-items:center;color:@FG@;text-decoration:none;font-size:14px}.news a:hover{background:@ACCENT@;color:@ONACCENT@}
 .news a>*{white-space:nowrap;overflow:hidden;text-overflow:ellipsis}.news a b{font-weight:normal;opacity:.65;width:140px;flex:none}.news a span{flex:1}.news a small{opacity:.65}
 .hint{color:@FGFAINT@;font-size:12px;margin:auto 0 16px}
</style></head><body class="@SEA@">
<div id="scene"><canvas id="sea"></canvas><canvas id="boat"></canvas>
<form onsubmit="location.href='@APP@:go?q='+encodeURIComponent(q.value);return false">
 <input id="q" autofocus autocomplete="off" placeholder="search or address"><button>CAST</button></form></div>
@PRIVATE@<div class="marks">@MARKS@</div>@NEWS@
<div class="hint">^L anywhere · ^T tab · ^⇧T bring one back · ^⇧N private window</div>
<script>
const L=@LOOK@,rgb=h=>{const n=parseInt(h.slice(1),16);return[n>>16&255,n>>8&255,n&255]},mix=(a,b,k)=>a.map((v,i)=>Math.round(v+(b[i]-v)*k));
const B=[[0,8,2,10],[12,4,14,6],[3,11,1,9],[15,7,13,5]],bg=rgb(L.bg),fg=rgb(L.fg),ac=rgb(L.accent),css=c=>`rgb(${c})`;
const sky=L.dark?[bg,fg]:[bg,ac],water=L.dark?[bg,fg]:[mix(ac,bg,.12),mix(ac,fg,.24)],ink=L.dark?fg:mix(ac,fg,.75);
function draw(){
 const W=Math.ceil(innerWidth/2),H=172,hz=112,c=document.getElementById('sea'),g=c.getContext('2d');
 c.width=W;c.height=H;c.style.width=W*2+'px';c.style.height=H*2+'px';
 const im=g.createImageData(W,H),mx=Math.round(W*.8),my=42,mr=25,edge=Math.cos(2*Math.PI*L.phase),grow=L.phase<.5,full=1-Math.abs(L.phase-.5)*2;
 const blot=(u,w,a,b,r,s,t)=>{const X=(u-a)*Math.cos(t)+(w-b)*Math.sin(t),Z=-(u-a)*Math.sin(t)+(w-b)*Math.cos(t);return X*X/r/r+Z*Z/s/s<1};
 for(let y=0;y<H;y++)for(let x=0;x<W;x++){
  let v,P=sky;const d=Math.hypot(x-mx,y-my);
  if(y<hz){
   if(L.dark){v=Math.max(0,.36*full-d/300)+Math.max(0,(y-70)/hz*.3);const h=Math.sin(x*12.9898+y*78.233)*43758.5453;if(h-Math.floor(h)>.9988)v=2}
   else v=.95-y/hz*.9;
   if(d<mr){const u=(x-mx)/mr,w=(y-my)/mr,k=u/Math.sqrt(Math.max(1e-6,1-w*w)),lit=grow?k>edge:k<-edge;
    // the hare in the moon
    const hare=blot(u,w,.05,.28,.38,.3,0)||blot(u,w,-.3,-.05,.2,.18,0)||blot(u,w,-.2,-.48,.08,.34,.28)||blot(u,w,.02,-.44,.08,.32,.55)||blot(u,w,-.42,.4,.12,.1,0);
    if(L.dark)v=lit?(hare?.42:2):.06;else{P=[[255,255,255],ac];v=lit?(hare?.4:-1):.55}}
  }else{P=water;const k=(y-hz)/(H-hz),s=Math.sin(x*.07/(k+.25)+y*1.3)+Math.sin(x*.031-y*.7),path=Math.abs(x-mx)<8+k*46&&s>.1;
   v=L.dark?.07+(s>1.25?.35*(1-k*.5):0):.35+k*.5+s*.12;if(path&&full>.12)v=L.dark?1.1*full+.1:0}
  const q=P[v>(B[y&3][x&3]+.5)/16?1:0],i=(y*W+x)*4;im.data[i]=q[0];im.data[i+1]=q[1];im.data[i+2]=q[2];im.data[i+3]=255}
 g.putImageData(im,0,0);
 // the trawler, its warp and its net
 const b=document.getElementById('boat'),q=b.getContext('2d');b.width=190;b.height=90;b.style.width='380px';b.style.height='180px';
 b.style.left=Math.max(0,Math.round(W*.27)-124)*2+'px';b.style.top=(hz-38)*2+'px';
 const bx=124,by=31,r=(x,y,w,h,o)=>{q.fillStyle=css(o||ink);q.fillRect(Math.round(x),Math.round(y),w,h)};
 for(let i=0;i<9;i++)r(bx+i*(i<6?.6:1),by+i,58-Math.round(i*1.3),1);r(bx+1,by+1,54,1,bg);
 r(bx+34,by-13,14,13);r(bx+37,by-10,3,4,bg);r(bx+42,by-10,3,4,bg);r(bx+32,by-15,18,2);r(bx+14,by-28,1,28);r(bx+40,by-24,1,10);
 for(let i=0;i<22;i++)r(bx+14-i*.55,by-28+i*1.25,1,1);for(let i=0;i<26;i++)r(bx+14+i,by-28+i*.5,1,1);
 for(let i=0;i<64;i++)r(bx-i,by+2+i*.55,1,1);
 for(let i=0;i<54;i++){const h=15-i*.24;for(let j=-Math.floor(h);j<h;j++)if((i+j)%5==0||(i-j)%5==0||h-Math.abs(j)<1)r(bx-64-i,by+37+j,1,1)}
}
if(document.body.className=='sea'){draw();let w=innerWidth;addEventListener('resize',()=>{if(innerWidth!=w){w=innerWidth;draw()}})}
</script></body></html>)PORT";
    static const QRegularExpression mark("@([A-Z]+)@");
    QString out;
    qsizetype last = 0;
    for (auto it = mark.globalMatch(page); it.hasNext();) {
        auto m = it.next();
        out += QStringView(page).mid(last, m.capturedStart() - last);
        out += in.value(m.captured(1));
        last = m.capturedEnd();
    }
    return out + QStringView(page).mid(last);
}

}  // namespace port

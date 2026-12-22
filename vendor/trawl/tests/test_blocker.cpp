// test_blocker.cpp — the ad blocker's rules, one by one; with a list file as argument, how long it takes on it
#include "../src/blocker.hpp"

#include <QElapsedTimer>
#include <QFile>

#include <cstdio>

using namespace blocker;
static int bad = 0;
static void check(bool good, const char* what) { printf("%s  %s\n", good ? "ok  " : "FAIL", what); if (!good) bad++; }
static bool blocked(const char* rules, const char* url, const char* page = "https://site.example/", uint32_t kind = Script) {
    Lists l;
    l.add(rules);
    return l.blocks(Request(url, page, kind));
}

int main(int argc, char** argv) {
    check(blocked("||ads.example^", "https://ads.example/a.js"), "a host");
    check(blocked("||ads.example^", "https://x.ads.example:8080/a.js"), "a host below it, with a port");
    check(!blocked("||ads.example^", "https://badads.example/a.js"), "not a host that only ends alike");
    check(!blocked("||ads.example^", "https://site.example/?u=ads.example/"), "not the name inside an address");
    check(!blocked("||ads.example^", "https://ads.example.org/"), "not a longer name");
    check(blocked("/banner/*/ad.", "https://site.example/banner/1/ad.png"), "a star in the middle");
    check(!blocked("/banner/*/ad.", "https://site.example/banner/ad.png"), "and what it needs around it");
    check(blocked("&adid=", "https://site.example/p?x=1&adid=3"), "a bare piece");
    check(blocked("-Ad-Frame.", "https://site.example/my-ad-frame.html"), "capitals do not matter");
    check(blocked("|https://track.", "https://track.example/x"), "anchored at the start");
    check(!blocked("|https://track.", "https://site.example/?r=https://track.example"), "only at the start");
    check(blocked("swf|", "https://site.example/a.swf") && !blocked("swf|", "https://site.example/a.swf?x"), "anchored at the end");
    check(blocked("||cdn.example/ads/", "https://a.cdn.example/ads/x.js"), "a host with a path");
    check(!blocked("||cdn.example/ads/", "https://cdn.example/good/x.js"), "another path stays");
    check(blocked("||t.example^$third-party", "https://t.example/x") && !blocked("||t.example^$third-party", "https://t.example/x", "https://www.t.example/"), "third parties only");
    check(!blocked("||t.co.uk^$third-party", "https://t.co.uk/x", "https://www.t.co.uk/"), "co.uk is not one owner");
    check(blocked("||shop.co.uk^$third-party", "https://shop.co.uk/x", "https://other.co.uk/"), "two shops under co.uk are strangers");
    check(blocked("||a.example^$image", "https://a.example/x", "https://s.example/", Image) && !blocked("||a.example^$image", "https://a.example/x"), "one kind of request");
    check(!blocked("||a.example^$~script", "https://a.example/x") && blocked("||a.example^$~script", "https://a.example/x", "https://s.example/", Image), "every kind but one");
    check(blocked("/ad.js$domain=site.example|~sub.site.example", "https://q.example/ad.js"), "on one page's domain");
    check(!blocked("/ad.js$domain=site.example|~sub.site.example", "https://q.example/ad.js", "https://sub.site.example/"), "but not under the one excepted");
    check(!blocked("/ad.js$domain=site.example", "https://q.example/ad.js", "https://else.example/"), "nor elsewhere");
    check(!blocked("||a.example^\n@@||a.example/needed.js", "https://a.example/needed.js"), "an exception");
    check(blocked("||a.example^$important\n@@||a.example/needed.js", "https://a.example/needed.js"), "important beats an exception");
    check(!blocked("||a.example^$csp=script-src 'none'", "https://a.example/x"), "a rule of another kind is left out");
    check(!blocked("||a.example^$popup", "https://a.example/x") && blocked("||a.example^$popup", "https://a.example/x", "https://s.example/", Popup), "a rule for new windows");
    check(!blocked("||a.example^", "https://a.example/", "https://a.example/", Document), "the page itself is never stopped");
    check(blocked("0.0.0.0 bad.example", "https://bad.example/x"), "a hosts file");
    check(!blocked("! comment\n[Adblock Plus 2.0]\n# note", "https://a.example/comment"), "comments");
    {
        Lists l;
        l.add("##.ad-box\n##.kept\n#@#.kept\nsite.example##.promo\nsite.example,~m.site.example##.side\nsite.example#@#.ad-box\n"
              "site.example##.x:has-text(ad)\nsite.example#?#.y\nsite.example##+js(nope)\n@@||quiet.example^$generichide\n@@||alone.example^$document\nx.example##a[href=\"##b\"]\n");
        check(l.hideEverywhere() == QStringList{".ad-box"}, "hidden everywhere, one taken back");
        check(l.hideOn("www.site.example") == (QStringList{".promo", ".side"}), "hidden on one site");
        check(l.hideOn("m.site.example") == QStringList{".promo"}, "not on the part left out");
        check(l.keepOn("site.example") == QStringList{".ad-box"}, "a general rule spared there");
        check(l.hideOn("other.example").isEmpty(), "nothing elsewhere");
        check(l.pageExcepted("https://quiet.example/a", GenericHide) && !l.pageExcepted("https://site.example/", GenericHide), "a page spared the general hiding");
        check(l.pageExcepted("https://alone.example/", Document), "a page left alone");
        check(l.skipped == 3, "what CSS cannot say is left out, and counted");
    }
    if (argc > 1) {
        Lists l;
        QElapsedTimer t;
        t.start();
        for (int i = 1; i < argc; i++) { QFile f(argv[i]); if (f.open(QIODevice::ReadOnly)) l.add(f.readAll()); }
        printf("%zu rules in %lld ms, %zu left out, %zu tried on every address\n", l.count(), (long long)t.elapsed(), l.skipped, l.loose());
        const char* urls[] = {"https://securepubads.g.doubleclick.net/tag/js/gpt.js", "https://www.google-analytics.com/analytics.js", "https://upload.wikimedia.org/wikipedia/commons/a/a9/Example.jpg",
                              "https://cdn.jsdelivr.net/npm/vue@3/dist/vue.global.prod.js", "https://site.example/assets/app.4f3c.js?v=12", "https://fonts.gstatic.com/s/inter/v13/x.woff2"};
        for (const char* u : urls) printf("  %s %s\n", l.blocks(Request(u, "https://site.example/", Script)) ? "stopped" : "let by ", u);
        t.restart();
        size_t n = 0;
        for (int i = 0; i < 60000; i++) n += l.blocks(Request(urls[i % 6], "https://site.example/", Script));
        printf("  %zu stopped, %.1f µs an address, %lld selectors everywhere\n", n, double(t.nsecsElapsed()) / 60000 / 1000, (long long)l.hideEverywhere().size());
    }
    puts(bad ? "BLOCKER FAILED" : "blocker passed");
    return bad ? 1 : 0;
}

// A terminal lamp. Two square-ish samples per cell, with empty space outside the glass.
#include "term.hpp"
#include <chrono>
#include <stdexcept>
#include <iterator>
#include <optional>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {
using term::RGB;
volatile std::sig_atomic_t stopped = 0;
void stop(int) { stopped = 1; }

RGB mix(RGB a, RGB b, double amount) {
    for (int i = 0; i < 3; ++i) a[i] += (b[i] - a[i]) * std::clamp(amount, 0., 1.);
    return a;
}
int pack(RGB c) {
    int value = 0;
    for (double v : c) value = value * 256 + int(v * 255 + .5);
    return value;
}
enum class Motion { Classic, Drift, Bubbles, Pulse, Orbit };
struct Lamp {
    Motion mode = Motion::Classic;
    int height = 110;
    bool auraEnabled = true;
    RGB hot, cool;
    double time;
    // One fixed palette per lamp. The stepped highlights stay still as wax moves.
    int metal[3], collar, aura[2], fluid[3], rim, wax, glow;
    void palette() {
        const RGB night{.035,.028,.055};
        for (int i=0; i<3; ++i) {
            double grey = .27 + .065*i;
            metal[i] = pack(mix({grey,grey,grey+.015},hot,.055));
        }
        collar = pack(mix(night,hot,.10));
        aura[0] = pack(mix(night,hot,.055));
        aura[1] = pack(mix(night,hot,.13));
        const RGB tint = mix(hot,cool,.22);
        for (int i=0; i<3; ++i) fluid[i] = pack(mix(night,tint,.31+.105*i));
        rim = pack(mix(tint,{.49,.43,.58},.67));
        wax = pack(mix(hot,{1.,1.,1.},.22));
        glow = pack(mix(night,hot,.82));
    }
    int sample(double x, double y) const {
        if (y < .015 || y >= .985) return -1;
        const double ax = std::abs(x);
        const double v = (y-.13)/.61;
        if (v < 0 || v >= 1) {
            const double r = v < 0 ? .29 + .16*y/.13 : .61 + 1.24*(y-.74);
            if (ax > r) return -1;
            if (v >= 1 && y < .77) return collar;
            if (y > .97) return metal[0];
            return metal[x < -.30*r ? 2 : x < .29*r ? 1 : 0];
        }
        // Curved shoulders, the widest glass just below centre.
        const double t = (v-.62)/.62;
        const double r = .84 - .40*t*t - .055*std::max(0.,t);
        const double d = r - ax;
        if (d < 0) {
            if (!auraEnabled) return -1;
            const double fade = -d + 1.55*(v-.52)*(v-.52);
            return fade < .16 ? aura[1] : fade < .37 ? aura[0] : -1;
        }
        if (d < .06 || (x < 0 && d > .19 && d < .27 && v > .14 && v < .92)) return rim;
        // Two large wax lobes alternately stretch off the top and bottom pools.
        double field = .033/(1.006-v) + .018/(.006+v);
        for (int i=0; i<(mode==Motion::Bubbles ? 7 : 2); ++i) {
            const double phase = time*(.37+.026*i) + .24 + i*4.58;
            double dy = v - (.5 - .52*std::sin(phase));
            double dx = x - .24*r*std::sin(phase*1.71);
            double radius = .28 + .059*std::sin(phase);
            double trail = .15*std::cos(phase);
            if (mode==Motion::Bubbles) {
                dy = v - 1.1 + std::fmod(time*(.11+.007*i)+.17*i,1.2);
                dx = x - .59*r*std::sin(phase);
                radius = .084+.022*(i%3);
                trail = .02;
            } else if (mode==Motion::Orbit) {
                const double angle = .62*time + i*3.14159265;
                dx = x - .51*r*std::cos(angle);
                dy = v - .5 - .33*std::sin(angle);
                radius = .21;
                trail = 0;
            } else if (mode==Motion::Pulse) {
                radius *= 1.12+.32*std::sin(time*1.6);
            } else if (mode==Motion::Drift) {
                dx = x - .48*r*std::sin(phase);
                dy = v - .5 - .38*std::cos(phase*.64);
                trail *= .45;
            }
            field += radius*radius/(dx*dx + 4.7*dy*dy + .001);
            // Stretch the trailing end toward the pool before the neck breaks.
            const double tail = dy - trail;
            field += .52*radius*radius/(dx*dx + 4.7*tail*tail + .001);
        }
        if (field > 1.13) return wax;
        if (field > .82) return glow;
        if (field > .56 || v > .77) return fluid[2];
        return fluid[v > .43 || field > .34 ? 1 : 0];
    }
};
void paint(const Lamp& lamp, int cols, int rows) {
    const int h = std::min({(rows-1)*2, (cols-1)*2, lamp.height*2});
    if (h < 8) return;
    const int w = h/2;  // One column per row, including the halo.
    const int pixels = std::min(h, 64);
    auto grid = [pixels](int n, int size) {
        return (std::floor((n+.5)*pixels/size)+.5)/pixels;
    };
    std::string out;
    for (int y=0; y<h; y+=2) {
        out += "\033[" + std::to_string((rows-h/2)/2+y/2+1) + ";" + std::to_string((cols-w)/2+1) + "H";
        for (int x=0; x<w; ++x) {
            double u = w <= 32 ? ((2.*x+1)/w-1)*1.25 : (std::floor((x+.5)*32/w)+.5)*2.5/32-1.25;
            int a = lamp.sample(u,grid(y,h)), b = lamp.sample(u,grid(y+1,h));
            auto ink = [&](int color, int code) {
                if (color < 0) { out += code == 38 ? "\033[39m" : "\033[49m"; return; }
                char buf[32];
                std::snprintf(buf,sizeof buf,"\033[%d;2;%d;%d;%dm",code,color>>16,(color>>8)&255,color&255);
                out += buf;
            };
            if (a < 0 && b >= 0) {
                ink(b,38); ink(-1,48);
                out += "▄";
            } else {
                ink(a,38); ink(b,48);
                out += a == b ? " " : "▀";
            }
        }
        out += "\033[0m";
    }
    std::fwrite(out.data(),1,out.size(),stdout);
    std::fflush(stdout);
}
}

int lavaLamp(const std::vector<std::string>& args) {
    if (args.size() < 2) return 2;
    static constexpr struct { const char *name, *wax, *glass; } palettes[] = {
        {"rose","ff456c","844da0"}, {"sunset","ff7838","d72165"},
        {"lagoon","30e6d3","2179fb"}, {"violet","bb79ff","5835ba"},
        {"mint","71ff98","109c94"}, {"ice","adf1ff","357cca"},
        {"ember","ff4129","ff9e22"}, {"honey","ffcf52","da7025"},
        {"mono","eeeeee","999999"}, {"bubblegum","ff88d8","64ccff"}
    };
    auto help = [] {
        std::puts("lavalamp [options]\n"
                  "  -p, --preset NAME   theme (default)");
        for (auto &p : palettes) std::printf("                      %s\n",p.name);
        std::puts("  -m, --mode NAME     classic, drift, bubbles, pulse, orbit\n"
                  "  -s, --size SIZE     auto, tiny, small, medium, large, or 6-110 rows\n"
                  "      --speed RATE    0.1-5 (default 1)\n"
                  "      --fps FPS       1-60 (default 15)\n"
                  "      --wax RRGGBB    override wax colour\n"
                  "      --glass RRGGBB  override glass tint\n"
                  "      --no-glow       hide the outer glow\n"
                  "      --frame         render one frame and exit\n"
                  "  -h, --help          show options and presets\n"
                  "Ctrl+C exits. Example: lavalamp -p rose -m bubbles -s small");
    };
    Lamp lamp{};
    bool frame = false, explicitHeight = false;
    double speed = 1.;
    int fps = 15;
    std::optional<RGB> wax, glass;
    auto colour = [](std::string value) {
        if (!value.empty() && value.front()=='#') value.erase(0,1);
        if (value.size()!=6 || value.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)
            throw std::invalid_argument("expected RRGGBB");
        return term::rgb("#"+value);
    };
    std::string key;
    try {
        lamp.hot = colour(args[0]); lamp.cool = colour(args[1]);
        for (size_t i=2; i<args.size(); ++i) {
            key = args[i];
            if (key=="--help" || key=="-h" || key=="--list") { help(); return 0; }
            if (key=="--frame") { frame = true; continue; }
            if (key=="--no-glow") { lamp.auraEnabled = false; continue; }
            if (++i==args.size()) throw std::invalid_argument("missing value or unknown flag");
            const auto &v = args[i];
            auto number = [&](double lo, double hi, bool integer=true) {
                size_t used = 0;
                double n = std::stod(v,&used);
                if (used!=v.size() || !std::isfinite(n) || n<lo || n>hi || (integer && n!=std::floor(n)))
                    throw std::invalid_argument("invalid value");
                return n;
            };
            if (key=="--preset" || key=="-p") {
                if (v=="theme") { lamp.hot=colour(args[0]); lamp.cool=colour(args[1]); continue; }
                auto it = std::find_if(std::begin(palettes),std::end(palettes),[&](auto &p){ return v==p.name; });
                if (it==std::end(palettes)) throw std::invalid_argument("unknown preset");
                lamp.hot=colour(it->wax); lamp.cool=colour(it->glass);
            } else if (key=="--mode" || key=="-m") {
                if (v=="classic") lamp.mode=Motion::Classic;
                else if (v=="bubbles") lamp.mode=Motion::Bubbles;
                else if (v=="drift") lamp.mode=Motion::Drift;
                else if (v=="pulse") lamp.mode=Motion::Pulse;
                else if (v=="orbit") lamp.mode=Motion::Orbit;
                else throw std::invalid_argument("unknown mode");
            } else if (key=="--size" || key=="-s") {
                explicitHeight = v!="auto";
                lamp.height = v=="auto" ? 110 : v=="tiny" ? 9 : v=="small" ? 15 :
                              v=="medium" ? 24 : v=="large" ? 36 : int(number(6,110));
            } else if (key=="--speed") speed=number(.1,5,false);
            else if (key=="--fps") fps=int(number(1,60));
            else if (key=="--wax") wax=colour(v);
            else if (key=="--glass") glass=colour(v);
            else throw std::invalid_argument("unknown flag");
        }
        if (wax) lamp.hot=*wax;
        if (glass) lamp.cool=*glass;
    } catch (const std::exception& e) {
        std::fprintf(stderr,"lavalamp: %s %s (see --help)\n",key.c_str(),e.what());
        return 2;
    }
    lamp.palette();
    lamp.time = 0;
    if (frame) {
        const int rows = explicitHeight ? lamp.height+1 : 32;
        paint(lamp,std::max(64,rows*2),rows);
        return 0;
    }
    if (!isatty(STDOUT_FILENO)) { std::fprintf(stderr,"Use lavalamp --frame for redirected output.\n"); return 1; }
    for (int sig : {SIGINT,SIGTERM,SIGHUP}) std::signal(sig,stop);
    std::printf("\033[?1049h\033[?25l");
    auto start = std::chrono::steady_clock::now();
    winsize prev{};
    while (!stopped && !std::ferror(stdout)) {
        winsize size{};
        if (ioctl(STDOUT_FILENO,TIOCGWINSZ,&size) < 0) break;
        if (size.ws_col != prev.ws_col || size.ws_row != prev.ws_row) std::printf("\033[2J");
        prev = size;
        lamp.time = speed*std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        paint(lamp,size.ws_col,size.ws_row);
        usleep(1000000/fps);
    }
    std::printf("\033[0m\033[?25h\033[?1049l");
    return 0;
}

#include "../integrations/wayfire/revish-deco/dialog.hpp"
#include <cassert>

int main() {
    revish::dialog_opening_t d;
    wf::toplevel_state_t s;
    wf::decoration_margins_t frame{1,1,1,38};
    wf::geometry_t area{0,30,1920,1050};
    auto fit = [&] { return d.fit(s, frame, area, {}, {}); };
    auto& g = s.geometry;
    g = {100,100,485,162};
    assert(!fit()); // no parent yet
    d.begin(s);
    assert(fit() && g.width == 562 && g.height == 259);
    s.margins = frame;
    assert(!fit()); // applying margins twice does not grow the client
    g = {0,0,320,100};
    assert(fit() && g.y >= 30 && g.x >= 0);
    g = {0,0,320,100};
    assert(fit());
    g = {0,0,320,100};
    assert(!fit()); // no resize fight with a client ignoring configure
    g = {0,0,0,0};
    d.begin(s);
    assert(!fit());
    g = {1800,1020,400,170};
    assert(fit() && g.x + g.width <= 1920 && g.y + g.height <= 1080);
    d.until = {};
    g = {0,0,330,120};
    assert(!fit());
    d.begin(s);
    s.tiled_edges = 1;
    assert(!fit());
    s.tiled_edges = 0;
    s.fullscreen = true;
    assert(!fit());
    s.fullscreen = false;
    assert(d.fit(s,frame,area,{700,350},{}) && g.width == 702 && g.height == 389);
    assert(d.fit(s,frame,area,{},{450,150}) && g.width == 452 && g.height == 189);
    area = {0,30,300,120};
    assert(fit() && g.width == 300 && g.height == 120);
}

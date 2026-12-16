#pragma once
#include <algorithm>
#include <chrono>
#include <wayfire/toplevel.hpp>

namespace revish
{
// Parent, output and client size can arrive in separate transactions. A client
// may also send its preferred size again after seeing the first configure.
struct dialog_opening_t
{
    using clock = std::chrono::steady_clock;
    clock::time_point until{};
    int corrections = 0;
    double preferred_width = 0, preferred_height = 0;

    void begin(const wf::toplevel_state_t& state)
    {
        const auto client = wf::shrink_geometry_by_margins(state.geometry, state.margins);
        preferred_width = client.width;
        preferred_height = client.height;
        corrections = 0;
        until = clock::now() + std::chrono::milliseconds(1200);
    }

    bool fit(wf::toplevel_state_t& state, const wf::decoration_margins_t& frame,
        wf::geometry_t area, wf::dimensions_t minimum, wf::dimensions_t maximum)
    {
        auto& g = state.geometry;
        if (corrections >= 3 || clock::now() >= until || state.fullscreen || state.tiled_edges ||
            area.width <= 0 || area.height <= 0 || g.width <= 0 || g.height <= 0) return false;

        const auto client = wf::shrink_geometry_by_margins(g, state.margins);
        auto extent = [](double requested, double floor, int low, int high) {
            double size = std::max({requested, floor, double(low)});
            return high > 0 ? std::min(size, double(high)) : size;
        };
        const double w = std::min(area.width, frame.left + frame.right +
            extent(std::max(client.width, preferred_width), 560, minimum.width, maximum.width));
        const double h = std::min(area.height, frame.top + frame.bottom +
            extent(std::max(client.height, preferred_height), 220, minimum.height, maximum.height));
        if (g.width == w && g.height == h) return false;
        g.x = std::clamp(g.x + (g.width - w) / 2, area.x, area.x + area.width - w);
        g.y = std::clamp(g.y + (g.height - h) / 2, area.y, area.y + area.height - h);
        g.width = w;
        g.height = h;
        ++corrections;
        return true;
    }
};
}

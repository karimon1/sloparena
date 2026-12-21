// SLOPARENA map light report: static light at chest height over every bot navigation node.
// Usage: sloparena_maplight <map> [threshold] [-v]   (-v lists the dark spots on a 256-unit grid)
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

#include "bots/navgraph.h"
#include "gameplay/game_world.h"

using namespace da;

int main(int argc, char** argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <map> [threshold] [-v]\n", argv[0]);
        return 2;
    }
    std::string err;
    auto m = loadMap(argv[1], err);
    if (!m) {
        fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    GameWorld w(m, 1);
    NavGraph nav;
    nav.build(*m, w.moveParams());
    const float thr = argc > 2 ? (float)std::atof(argv[2]) : 0.4f;
    const bool verbose = argc > 3 && std::strcmp(argv[3], "-v") == 0;
    std::vector<float> v;
    std::map<std::pair<int, int>, std::pair<int, Vec3>> dark;
    for (const auto& n : nav.nodes()) {
        const float b = mapBrightness(*m, n.pos + Vec3{0, 40, 0});
        v.push_back(b);
        if (b >= thr) continue;
        auto& c = dark[{(int)std::floor(n.pos.x / 256), (int)std::floor(n.pos.z / 256)}];
        c.first++;
        c.second = n.pos;
    }
    if (v.empty()) return 1;
    std::sort(v.begin(), v.end());
    auto pct = [&](float q) { return v[(size_t)(q * (float)(v.size() - 1))]; };
    size_t below = (size_t)(std::lower_bound(v.begin(), v.end(), thr) - v.begin());
    printf("%s: %zu nodes  p5 %.2f  p10 %.2f  p25 %.2f  p50 %.2f  p90 %.2f  below %.2f: %zu\n", argv[1], v.size(), pct(0.05f),
           pct(0.1f), pct(0.25f), pct(0.5f), pct(0.9f), thr, below);
    if (verbose)
        for (const auto& [k, c] : dark)
            printf("  cell %5d %5d  %3d nodes, e.g. %.0f %.0f %.0f\n", k.first * 256, k.second * 256, c.first, c.second.x, c.second.y, c.second.z);
    return 0;
}

#include <array>
#include <map>
#include "route.h"

#include <cstdio>

using namespace minimap;

static void strip(Tile& t, double ax, double az, double bx, double bz, double width)
{
    double len = std::hypot(bx - ax, bz - az);
    double nx = -(bz - az) / len * width * 0.5, nz = (bx - ax) / len * width * 0.5;
    auto at = [](double x, double z) { return Vertex{static_cast<float>(x), static_cast<float>(z), 0, 0, 0, 255}; };
    Vertex v[4] = {at(ax + nx, az + nz), at(ax - nx, az - nz), at(bx - nx, bz - nz), at(bx + nx, bz + nz)};
    t.layer[kRoadLayer].insert(t.layer[kRoadLayer].end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
}

static void slab(route::Ground& g, double x0, double z0, double x1, double z1, double y0, double y1, bool along_x)
{
    double a[3] = {x0, y0, z0}, b[3] = {x1, along_x ? y1 : y0, z0}, c[3] = {x1, y1, z1}, d[3] = {x0, along_x ? y0 : y1, z1};
    g.add(a, b, c);
    g.add(a, c, d);
}

static double length(const std::vector<float>& xz)
{
    double sum = 0;
    for (size_t i = 0; i + 3 < xz.size(); i += 2) sum += std::hypot(xz[i + 2] - xz[i], xz[i + 3] - xz[i + 1]);
    return sum;
}

static double to_segment(double x, double z, double ax, double az, double bx, double bz)
{
    double dx = bx - ax, dz = bz - az;
    double t = std::clamp(((x - ax) * dx + (z - az) * dz) / (dx * dx + dz * dz), 0.0, 1.0);
    return std::hypot(x - (ax + t * dx), z - (az + t * dz));
}

static void range(const std::vector<float>& xz, int axis, size_t skip, double& low, double& high, double& mean)
{
    low = 1e30, high = -1e30, mean = 0;
    size_t n = xz.size() / 2, used = 0;
    for (size_t i = skip; i + skip < n; ++i) {
        double v = xz[i * 2 + axis];
        low = std::min(low, v), high = std::max(high, v), mean += v;
        ++used;
    }
    if (used) mean /= double(used);
}

int wmain(int argc, wchar_t** argv)
{
    int failures = 0;
    auto check = [&](const char* what, bool ok) {
        printf("%s: %s\n", what, ok ? "yes" : "NO");
        if (!ok) ++failures;
    };
    {
        std::vector<Tile> tiles(10);
        for (int k = 0; k < 24; ++k) {
            double a = 6.283185307 * k / 24, b = 6.283185307 * (k + 1) / 24;
            auto at = [](double x, double z) { return Vertex{static_cast<float>(x), static_cast<float>(z), 0, 0, 0, 255}; };
            Vertex v[4] = {at(200 + 6 * std::cos(a), 15000 + 6 * std::sin(a)), at(200 + 15 * std::cos(a), 15000 + 15 * std::sin(a)),
                           at(200 + 15 * std::cos(b), 15000 + 15 * std::sin(b)), at(200 + 6 * std::cos(b), 15000 + 6 * std::sin(b))};
            tiles[9].layer[kRoadLayer].insert(tiles[9].layer[kRoadLayer].end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
        }
        strip(tiles[9], 200, 15013, 200, 15120, 8);
        strip(tiles[9], 200, 14987, 200, 14880, 8);
        strip(tiles[9], 213, 15000, 320, 15000, 8);
        strip(tiles[9], 187, 15000, 80, 15000, 8);
        strip(tiles[0], 0, 0, 400, 0, 8);
        strip(tiles[0], 400, 0, 400, 400, 8);
        strip(tiles[1], 0, 1000, 100, 1000, 8);
        strip(tiles[1], 102, 1000, 200, 1000, 8);
        strip(tiles[1], 206, 1000, 300, 1000, 8);
        strip(tiles[2], 0, 5000, 100, 5000, 8);
        strip(tiles[3], 0, 7000, 100, 7000, 8);
        strip(tiles[3], 300, 7000, 400, 7000, 8);
        auto cover = [](Tile& t, int layer, double x0, double z0, double x1, double z1) {
            auto at = [](double x, double z) { return Vertex{static_cast<float>(x), static_cast<float>(z), 0, 0, 0, 255}; };
            Vertex v[4] = {at(x0, z0), at(x1, z0), at(x1, z1), at(x0, z1)};
            t.layer[layer].insert(t.layer[layer].end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
        };
        cover(tiles[3], kRoadLayer, 100, 6900, 300, 7100);
        cover(tiles[3], 2, 100, 6900, 300, 7100);
        strip(tiles[4], 0, 3000, 400, 3000, 16);
        strip(tiles[5], 0, 3494, 400, 3494, 8);
        strip(tiles[5], 0, 3505, 400, 3505, 8);
        strip(tiles[5], -4, 3490, -4, 3509, 8);
        strip(tiles[5], 404, 3490, 404, 3509, 8);
        strip(tiles[6], 0, 9000, 400, 9000, 8);
        strip(tiles[6], 200, 8800, 200, 9200, 8);
        strip(tiles[6], 300, 9000, 300, 9200, 8);
        strip(tiles[6], 100, 9000, 100, 9200, 8);
        strip(tiles[8], 0, 13000, 400, 13000, 8);
        strip(tiles[8], -40, 13014, 440, 13014, 8);
        strip(tiles[7], 0, 11000, 600, 11000, 8);
        strip(tiles[7], 0, 11400, 300, 11400, 8);
        strip(tiles[7], 300, 11400, 300, 11460, 8);
        strip(tiles[7], 0, 11400, 0, 11460, 8);
        strip(tiles[7], 0, 11460, 300, 11460, 8);
        strip(tiles[7], 150, 11404, 150, 11456, 24);
        strip(tiles[7], 300, 10800, 300, 11200, 8);
        route::Ground ground;
        slab(ground, 100, 10990, 500, 11010, 20, 20, true);
        slab(ground, -10, 10790, 100, 11210, 20, 20, true);
        slab(ground, 100, 10790, 300, 11210, 20, 5, true);
        slab(ground, 300, 10790, 500, 11210, 5, 20, true);
        slab(ground, 500, 10790, 610, 11210, 20, 20, true);
        double under[3][3] = {{100, 19, 10990}, {500, 19, 11010}, {500, 19, 10990}};
        ground.add(under[0], under[1], under[2]);
        slab(ground, -10, 8990, 410, 9010, 20, 20, true);
        slab(ground, -20, 11380, 320, 11480, 30, 30, true);
        slab(ground, 138, 11404, 162, 11456, 36, 36, true);
        slab(ground, 190, 8790, 210, 9210, 5, 5, true);
        slab(ground, 290, 8990, 310, 9210, 20, 20, true);
        slab(ground, 90, 9004, 110, 9024, 20, 5, false);
        slab(ground, 90, 9024, 110, 9210, 5, 5, true);
        route::Graph graph;
        graph.build(tiles, ground);
        printf("test roads: %zu road cells, %zu with a height, %zu with two levels, %zu places, %d parts\n", graph.road_cells(), graph.measured_cells(),
               graph.stacked_cells(), graph.size(), graph.parts());
        std::vector<float> xz, half;
        bool found = graph.find(2, 0, 0, 400, 398, xz, half);
        double len = length(xz), worst = 0;
        for (size_t i = 0; i + 1 < xz.size(); i += 2)
            worst = std::max(worst, std::min(to_segment(xz[i], xz[i + 1], 0, 0, 400, 0), to_segment(xz[i], xz[i + 1], 400, 0, 400, 400)));
        printf("  around a corner: %.0f m in %zu points, at most %.1f m from the middle of the road, drawn %.1f m wide\n", len, xz.size() / 2, worst,
               half.empty() ? 0.0 : half[half.size() / 2] * 2.0);
        check("a route follows the middle of a road around a corner, as wide as the road", found && len > 740 && len < 860 && worst < 4.5 &&
                                                                                             half.size() == xz.size() / 2 && half[half.size() / 2] > 3.4 &&
                                                                                             half[half.size() / 2] < 4.6);
        check("a route ends on the road, not past it",
              found && xz.size() >= 4 && std::fabs(xz[xz.size() - 2] - 400.0f) < 4.5 && xz[xz.size() - 1] < 400.5f && xz[xz.size() - 1] > 385.0f);
        found = graph.find(5, 0, 1000, 195, 1000, xz, half);
        check("a 2 m crack between two road pieces is crossed", found && length(xz) > 170 && length(xz) < 215);
        found = graph.find(5, 0, 1000, 295, 1000, xz, half);
        check("a 6 m gap between two road ends is crossed", found && length(xz) > 270 && length(xz) < 310);
        found = graph.find(200, 0, 13000, 200, 13014, xz, half);
        printf("  two roads side by side with 6 m of grass between, from one to the other: %.0f m\n", length(xz));
        check("the grass between two roads side by side is not driven over", found && length(xz) > 300);
        check("no route between roads 2 km apart", !graph.find(5, 0, 5000, 50, 7000, xz, half) && xz.empty());
        found = graph.find(200, 0, 150, 400, 398, xz, half);
        check("from 150 m off the road the route starts where you stand and goes straight to the nearest road, drawn thin",
              found && xz.size() >= 4 && xz[0] == 200.0f && xz[1] == 150.0f && std::fabs(xz[2] - 200.0f) < 14 && xz[3] < 16 && half[0] < 2.0f && half[1] > 3.0f);
        found = graph.find(200, 0, 2, 400, 398, xz, half);
        check("on the road the route has no such start", found && xz.size() >= 2 && std::hypot(xz[0] - 200.0f, xz[1] - 2.0f) < 8.0f && half[0] > 3.0f);
        found = graph.find(200, 0, 1200, 400, 398, xz, half);
        check("1.2 km off the road there is still a route", found && xz.size() >= 4 && xz[0] == 200.0f && xz[1] == 1200.0f && std::fabs(xz[2] - 400.0f) < 14 && xz[3] < 400.5f);
        check("nothing within 2 km gives no route", !graph.find(200, 0, 2500, 400, 398, xz, half));
        {
            auto side = [&](double fz, double tz, double& low, double& high) {
                low = 1e9, high = -1e9;
                if (!graph.find(200, NAN, fz, 200, tz, xz, half)) return false;
                for (size_t i = 0; i + 1 < xz.size(); i += 2)
                    if (std::fabs(xz[i + 1] - 15000.0f) < 4.0f) low = std::min<double>(low, xz[i]), high = std::max<double>(high, xz[i]);
                return low <= high;
            };
            double low = 0, high = 0, back_low = 0, back_high = 0;
            bool south = side(15110, 14890, low, high), north = side(14890, 15110, back_low, back_high);
            printf("  roundabouts: %zu; through one going south the line is at x %.1f to %.1f beside the island at 200, going north at %.1f to %.1f\n", graph.roundabouts(), low,
                   high, back_low, back_high);
            check("a roundabout is driven round on the right: west of the island going south, east of it going north",
                  graph.roundabouts() == 1 && south && north && high < 193.5 && low > 185.0 && back_low > 206.5 && back_high < 215.0);
        }
        int grass = graph.nearest(200, 7050, -1);
        double gx = 0, gz = 0;
        graph.where(grass, gx, gz);
        check("ground under grass is not a road", grass >= 0 && (gx < 104 || gx > 296));

        double low, high, mean;
        found = graph.find(10, 0, 3000, 390, 3000, xz, half);
        range(xz, 1, 6, low, high, mean);
        bool east = found && mean < 2997.5 && mean > 2994.0 && high < 3000.0;
        printf("  16 m road, going east: z %.1f to %.1f (middle 3000), drawn %.1f m wide\n", low, high, half.empty() ? 0.0 : half[half.size() / 2] * 2.0);
        found = graph.find(390, 0, 3000, 10, 3000, xz, half);
        range(xz, 1, 6, low, high, mean);
        bool west = found && mean > 3002.5 && mean < 3006.0 && low > 3000.0;
        printf("  16 m road, going west: z %.1f to %.1f\n", low, high);
        check("on a wide road the route keeps to the right-hand half, half as wide", east && west && half[half.size() / 2] > 3.4 && half[half.size() / 2] < 4.6);

        found = graph.find(10, 0, 3494, 390, 3494, xz, half);
        range(xz, 1, 6, low, high, mean);
        east = found && high < 3498.5 && low > 3489.5;
        printf("  two carriageways, going east from the south one: z %.1f to %.1f\n", low, high);
        found = graph.find(10, 0, 3505, 390, 3505, xz, half);
        range(xz, 1, 12, low, high, mean);
        bool crossed = found && high < 3498.5;
        printf("  two carriageways, going east but starting on the north one: z %.1f to %.1f\n", low, high);
        found = graph.find(390, 0, 3494, 10, 3494, xz, half);
        range(xz, 1, 12, low, high, mean);
        west = found && low > 3501.0 && high < 3509.0;
        printf("  two carriageways, going west: z %.1f to %.1f\n", low, high);
        check("on a road with two carriageways the route is on the right-hand one", east && west);
        (void)crossed;

        std::vector<int> through;
        found = graph.find(10, 21, 9000, 200, 9190, xz, half, &through);
        range(xz, 1, 0, low, high, mean);
        bool stays = found && xz.size() >= 2 && std::fabs(xz[xz.size() - 2] - 200.0f) > 50.0f;
        double top = -1e30, bottom = 1e30;
        for (int node : through) top = std::max(top, graph.height(node)), bottom = std::min(bottom, graph.height(node));
        printf("  bridge at 20 m over a road at 5 m, wanting the road below: the route ends at %.0f, %.0f and stays at heights %.1f to %.1f\n",
               xz.size() >= 2 ? xz[xz.size() - 2] : 0.0f, xz.size() >= 2 ? xz[xz.size() - 1] : 0.0f, bottom, top);
        check("a bridge is not a junction: no turning from it onto the road under it", stays && bottom > 18.0);
        found = graph.find(200, 6, 8810, 200, 9190, xz, half, &through);
        range(xz, 0, 0, low, high, mean);
        top = -1e30;
        for (int node : through) top = std::max(top, graph.height(node));
        check("the road under the bridge goes on under it", found && length(xz) > 360 && length(xz) < 400 && low > 195.0 && high < 205.0 && top < 7.0);
        found = graph.find(10, 21, 9000, 300, 9190, xz, half);
        check("a side road at the bridge's own height is taken", found && length(xz) > 440 && length(xz) < 520 && xz[xz.size() - 1] > 9180.0f);
        found = graph.find(10, 21, 9000, 100, 9190, xz, half);
        check("a side road that drops away too steeply is not taken", found && xz[xz.size() - 1] < 9012.0f);
        found = graph.find(10, 21, 11000, 300, 11190, xz, half, &through);
        bottom = 1e30;
        for (int node : through) bottom = std::min(bottom, graph.height(node));
        printf("  viaduct over a valley with a road in it: the route ends at %.0f, %.0f, lowest height %.1f\n", xz.size() >= 2 ? xz[xz.size() - 2] : 0.0f,
               xz.size() >= 2 ? xz[xz.size() - 1] : 0.0f, bottom);
        check("no way down from a viaduct through the ground under it", found && bottom > 18.0 && xz[xz.size() - 1] < 11012.0f);
        found = graph.find(300, 6, 10810, 300, 11190, xz, half, &through);
        top = -1e30;
        for (int node : through) top = std::max(top, graph.height(node));
        check("the road in the valley goes on under the viaduct", found && length(xz) > 360 && length(xz) < 400 && top < 8.0);
        found = graph.find(10, 21, 11000, 590, 11000, xz, half, &through);
        bottom = 1e30;
        for (int node : through) bottom = std::min(bottom, graph.height(node));
        check("the viaduct itself is driven over", found && length(xz) > 560 && length(xz) < 600 && bottom > 18.0);
        found = graph.find(150, 31, 11400, 150, 11460, xz, half);
        printf("  a house between two streets 60 m apart: the route is %.0f m long\n", length(xz));
        check("a house between two streets is driven around, not through", found && length(xz) > 300 && length(xz) < 400);
        {
            std::vector<Tile> bored(1);
            strip(bored[0], 0, 0, 200, 0, 8);
            strip(bored[0], 300, 0, 500, 0, 8);
            auto line = [&](float z) {
                bored[0].outline.insert(bored[0].outline.end(), {200.0f, z - 0.2f, 300.0f, z - 0.2f, 300.0f, z + 0.2f, 200.0f, z + 0.2f});
            };
            route::Graph apart;
            route::Ground flat;
            apart.build(bored, flat);
            bool before = apart.find(10, 0, 0, 490, 0, xz, half);
            line(-3.6f);
            line(3.6f);
            route::Graph tunnel;
            tunnel.build(bored, flat);
            found = tunnel.find(10, 0, 0, 490, 0, xz, half);
            printf("  two roads with a 100 m tunnel between: %zu tunnels linked, a route of %.0f m\n", tunnel.bores_linked(), length(xz));
            check("a route goes through a tunnel the map draws as two thin lines", !before && found && tunnel.bores_linked() == 1 && length(xz) > 465 && length(xz) < 500);
            bool ahead = tunnel.find(270, 0, 1, 490, 0, xz, half) && std::fabs(xz[0] - 270.0f) < 1.0f && length(xz) > 205 && length(xz) < 230 && half.size() == xz.size() / 2;
            bool behind = tunnel.find(270, 0, 1, 10, 0, xz, half) && std::fabs(xz[0] - 270.0f) < 1.0f && length(xz) > 245 && length(xz) < 270 && half.size() == xz.size() / 2;
            check("a route that starts inside a tunnel goes on along it, either way", ahead && behind);
        }
        {
            std::vector<Tile> stack(1);
            strip(stack[0], 0, 0, 120, 240, 11);
            strip(stack[0], -150, 104, 300, 104, 13);
            strip(stack[0], -150, 120, 300, 120, 13);
            route::Ground heights;
            slab(heights, -200, -50, 350, 300, 5, 5, true);
            slab(heights, -200, 97, 350, 127, 13, 13, true);
            route::Graph lower;
            lower.build(stack, heights);
            double widest = 0, count = 0;
            for (int way = 0; way < 2; ++way) {
                found = way ? lower.find(115, 5, 230, 5, 10, xz, half) : lower.find(5, 5, 10, 115, 230, xz, half);
                double sum = 0, used = 0;
                for (int pass = 0; pass < 2; ++pass)
                    for (size_t k = 0; k + 1 < xz.size(); k += 2) {
                        if (xz[k + 1] < 60.0f || xz[k + 1] > 180.0f) continue;
                        double off = (xz[k] * 2.0 - xz[k + 1]) / 2.2360680;
                        if (pass == 0) sum += off, used += 1.0;
                        else widest = std::max(widest, std::fabs(off - sum / used));
                    }
                count += found ? used : 0.0;
            }
            printf("  a slanted road under a highway: the line leaves its straight by %.1f m at most\n", widest);
            check("the line stays straight on a road under a highway", count > 20 && widest < 1.0);
        }
        {
            route::Ground flat;
            int past = 0;
            for (int i = 0; i < 12; ++i) {
                std::vector<Tile> cut(1);
                float dx = 0.8575f, dz = 0.5145f, from = 100.0f + i * 0.7f, to = from + 5.5f;
                strip(cut[0], 0, 0, dx * from, dz * from, 7);
                strip(cut[0], dx * to, dz * to, dx * 220, dz * 220, 7);
                route::Graph graph_cut;
                graph_cut.build(cut, flat);
                if (graph_cut.find(dx * 10, 0, dz * 10, dx * 210, dz * 210, xz, half) && length(xz) > 190 && length(xz) < 215) ++past;
            }
            printf("  a road with 5.5 m of it missing under a railway: crossed %d times of 12\n", past);
            check("a road goes on past a few metres the map leaves out", past == 12);
        }
        {
            route::Ground flat;
            std::vector<Tile> twin(1);
            for (float z : {-8.0f, 8.0f}) {
                strip(twin[0], 0, z, 200, z, 13);
                strip(twin[0], 320, z, 520, z, 13);
            }
            strip(twin[0], 260, -80, 260, 80, 8);
            for (float z : {-15.5f, 15.5f})
                for (float x = 190.0f; x < 330.0f; x += 35.0f) twin[0].outline.insert(twin[0].outline.end(), {x, z - 0.7f, x + 35.0f, z - 0.7f, x + 35.0f, z + 0.7f, x, z + 0.7f});
            route::Graph highway;
            highway.build(twin, flat);
            bool eastward = highway.find(10, 0, -8, 510, -8, xz, half);
            bool right = eastward && length(xz) > 480 && length(xz) < 520;
            bool westward = highway.find(510, 0, 8, 10, 8, xz, half) && length(xz) > 480 && length(xz) < 520;
            highway.find(510, 0, -8, 10, -8, xz, half);
            bool wrong = false;
            for (size_t k = 0; k + 1 < xz.size(); k += 2) wrong = wrong || (xz[k] > 210.0f && xz[k] < 310.0f && xz[k + 1] < 0.0f);
            printf("  a highway with a tunnel for each way: %zu tunnels linked, east %d, west %d, against the traffic %d\n", highway.bores_linked(), right, westward, wrong);
            check("a highway tunnel is driven through under the road that crosses it", highway.bores_linked() == 2 && right && westward);
            std::vector<Tile> wide(1);
            strip(wide[0], 0, 0, 200, 0, 12);
            strip(wide[0], 300, 0, 500, 0, 12);
            for (float z : {-9.0f, 9.0f}) wide[0].outline.insert(wide[0].outline.end(), {200.0f, z - 0.7f, 300.0f, z - 0.7f, 300.0f, z + 0.7f, 200.0f, z + 0.7f});
            route::Graph road, house;
            road.build(wide, flat);
            bool driven = road.find(10, 0, 0, 490, 0, xz, half) && length(xz) > 465 && length(xz) < 500;
            for (float x : {200.0f, 300.0f}) wide[0].outline.insert(wide[0].outline.end(), {x - 0.7f, -9.0f, x - 0.7f, 9.0f, x + 0.7f, 9.0f, x + 0.7f, -9.0f});
            house.build(wide, flat);
            check("a wide road goes through its tunnel, and not through a building as wide", driven && road.bores_linked() == 1 && house.bores_linked() == 0);
            check("nobody is sent through a highway tunnel against the traffic", !wrong);
            route::Ground deep;
            slab(deep, -10, -14, 200, 14, 5, 5, true);
            slab(deep, 320, -14, 530, 14, 5, 5, true);
            slab(deep, 250, -90, 270, 90, 16, 16, true);
            route::Graph below;
            below.build(twin, deep);
            bool sent_east = below.find(262, 6, -7, 510, -8, xz, half) && std::fabs(xz[0] - 262.0f) < 1.0f && length(xz) > 230 && length(xz) < 262;
            bool sent_west = below.find(262, 6, 9, 10, 8, xz, half) && std::fabs(xz[0] - 262.0f) < 1.0f && length(xz) > 235 && length(xz) < 268;
            bool member = below.find(262, NAN, -7, 510, -8, xz, half) && std::fabs(xz[0] - 262.0f) < 1.0f && length(xz) < 262;
            bool above = below.find(260, 17, -7, 260, 76, xz, half) && length(xz) > 70 && length(xz) < 95;
            printf("  inside a highway tunnel with a road over it: east %d, west %d, a party member %d, on the road above %d\n", sent_east, sent_west, member, above);
            check("a route that starts in a highway tunnel stays in it, and one on the road above stays there", below.bores_linked() == 2 && sent_east && sent_west && member && above);
        }
        found = graph.find(150, 31, 11425, 300, 11430, xz, half);
        check("a route from inside a house goes straight to a street", found && xz.size() >= 4 && xz[1] == 11425.0f && std::fabs(xz[3] - 11400.0f) < 6);
    }
    {
        std::vector<Tile> tiles(1);
        strip(tiles[0], 0, 26000, 1000, 26000, 8);
        strip(tiles[0], 300, 25951, 700, 25951, 72);
        strip(tiles[0], 304, 25960, 304, 26004, 8);
        strip(tiles[0], 696, 25960, 696, 26004, 8);
        route::Ground ground;
        route::Graph graph;
        graph.build(tiles, ground);
        std::vector<float> xz, half;
        auto lowest = [&] {
            float low = 1e30f;
            for (size_t i = 1; i < xz.size(); i += 2) low = std::min(low, xz[i]);
            return low;
        };
        bool there = graph.find(20, 0, 26000, 980, 26000, xz, half);
        float east = lowest();
        bool back = graph.find(980, 0, 26000, 20, 26000, xz, half);
        float west = lowest();
        bool into = graph.find(20, 0, 26000, 500, 25940, xz, half);
        float end = xz.empty() ? 0.0f : xz.back();
        printf("a yard beside a road: %zu places in the yard; past it the line goes no lower than z %.1f eastward and %.1f westward (the road is at 26000), into it it ends at z %.1f\n",
               graph.yard_cells(), east, west, end);
        check("a road past a yard is followed both ways, not the yard, and a place in the yard is still reached", there && back && into && graph.yard_cells() > 500 && east > 25994.0f && west > 25994.0f && end < 25950.0f);
    }
    {
        std::vector<Tile> tiles(4);
        strip(tiles[0], 0, 20000, 5000, 20000, 8);
        strip(tiles[1], 0, 21000, 1000, 21000, 8);
        strip(tiles[1], 0, 21014, 1000, 21014, 8);
        strip(tiles[1], 0, 20996, 0, 21018, 8);
        strip(tiles[1], 1000, 20996, 1000, 21018, 8);
        strip(tiles[1], 500, 21014, 500, 21120, 8);
        strip(tiles[1], 900, 21000, 900, 20900, 8);
        strip(tiles[2], 200, 22800, 200, 23200, 8);
        strip(tiles[2], 0, 22994, 400, 22994, 8);
        strip(tiles[2], 0, 23006, 400, 23006, 8);
        strip(tiles[3], 150, 24000, 150, 24200, 8);
        strip(tiles[3], 150, 24050, 350, 24050, 8);
        strip(tiles[3], 350, 24050, 350, 24150, 8);
        strip(tiles[3], 350, 24150, 150, 24150, 8);
        route::Ground ground;
        slab(ground, 190, 22790, 210, 23210, 5, 5, true);
        slab(ground, -10, 22990, 410, 22998, 12, 12, true);
        slab(ground, -10, 23002, 410, 23010, 12, 12, true);
        slab(ground, 100, 23990, 400, 24210, 10, 10, true);
        slab(ground, 140, 24080, 160, 24120, 17, 17, true);
        route::Graph graph;
        graph.build(tiles, ground);
        printf("more test roads: %zu places, %zu on a road with a way to drive, %zu underpasses opened\n", graph.size(), graph.one_way_cells(), graph.tunnels());
        std::vector<float> xz, half;
        std::vector<int> through;
        bool found = graph.find(10, 0, 20000, 4990, 20000, xz, half);
        check("a map piece 5 km wide has its roads", found && length(xz) > 4900);
        found = graph.find(500, 0, 21110, 900, 20910, xz, half);
        bool wrong = false;
        for (size_t i = 0; i + 1 < xz.size(); i += 2) wrong = wrong || (xz[i + 1] > 21008.0f && xz[i] > 520.0f && xz[i] < 990.0f);
        printf("  two carriageways 14 m apart, joined at both ends, wanting to go east from the westbound one: %.0f m\n", length(xz));
        check("the long way round on the right carriageway is taken, not the short way against the traffic", found && !wrong && length(xz) > 1500 && length(xz) < 1750);
        found = graph.find(900, 0, 20910, 500, 21110, xz, half);
        wrong = false;
        for (size_t i = 0; i + 1 < xz.size(); i += 2) wrong = wrong || (xz[i + 1] < 21006.0f && xz[i] > 10.0f && xz[i] < 880.0f);
        printf("  and back, wanting to go west from the eastbound one: %.0f m\n", length(xz));
        check("and the same the other way", found && !wrong && length(xz) > 700 && length(xz) < 900);
        double low, high, mean;
        found = graph.find(100, 0, 21000, 800, 21000, xz, half);
        range(xz, 1, 6, low, high, mean);
        printf("  along the eastbound carriageway (z 20996 to 21004): the line is at z %.1f to %.1f, drawn %.1f m wide\n", low, high, half.empty() ? 0.0 : half[half.size() / 2] * 2.0);
        check("on a carriageway the line stays in its middle, as wide as the carriageway", found && low > 20999.0 && high < 21001.0 && half[half.size() / 2] > 3.4 && half[half.size() / 2] < 4.6);
        found = graph.find(200, 6, 22810, 200, 23190, xz, half, &through);
        double top = -1e30;
        for (int node : through) top = std::max(top, graph.height(node));
        printf("  a road under two bridges 4 m apart: %.0f m, highest %.1f\n", length(xz), top);
        check("the road under two bridges side by side goes on under both", found && length(xz) > 360 && length(xz) < 400 && top < 7.0);
        found = graph.find(150, 11, 24010, 150, 24190, xz, half);
        printf("  a road through a 40 m underpass with a 500 m way around: %.0f m\n", length(xz));
        check("an underpass is driven through, not around", found && graph.tunnels() == 1 && length(xz) < 200);
    }
    {
        std::vector<Tile> tiles(2);
        strip(tiles[0], 0, 30000, 1000, 30000, 8);
        strip(tiles[0], 0, 30000, 0, 29800, 8);
        strip(tiles[0], 0, 29800, 1000, 29800, 8);
        strip(tiles[0], 1000, 29800, 1000, 30000, 8);
        route::Ground ground;
        slab(ground, -50, 29700, 1100, 30100, 10, 10, true);
        for (int i = 0; i < 16; ++i) {
            double x = 200 + i * 40;
            strip(tiles[0], x, 30004, x, 30024, 12);
            slab(ground, x - 6, 30008, x + 6, 30024, 16, 16, true);
            strip(tiles[0], x, 29996, x, 29976, 12);
            slab(ground, x - 6, 29976, x + 6, 29992, 16, 16, true);
        }
        strip(tiles[1], 0, 31000, 4000, 31000, 12);
        strip(tiles[1], 0, 31016, 4000, 31016, 12);
        strip(tiles[1], 0, 30940, 4000, 30940, 8);
        strip(tiles[1], 0, 30936, 0, 31022, 8);
        strip(tiles[1], 4000, 30936, 4000, 31022, 8);
        route::Graph graph;
        graph.build(tiles, ground);
        printf("roads with speeds: %zu places, %zu on a highway, %zu in a town\n", graph.size(), graph.highway_cells(), graph.town_cells());
        std::vector<float> xz, half;
        int in_town = graph.nearest(500, 30000, -1), outside = graph.nearest(500, 29800, -1), highway = graph.nearest(2000, 31000, -1), beside = graph.nearest(2000, 30940, -1);
        printf("  limits: %d km/h between the houses, %d on the road around them, %d on the carriageway, %d on the road beside it\n", graph.limit(in_town),
               graph.limit(outside), graph.limit(highway), graph.limit(beside));
        check("a road between houses is 50, one away from them 90, a wide carriageway 130", graph.limit(in_town) == 50 && graph.limit(outside) == 90 &&
                                                                                              graph.limit(highway) == 130 && graph.limit(beside) == 90);
        bool found = graph.find(10, 11, 30000, 990, 30000, xz, half);
        printf("  1000 m through a town or 1400 m around it: %.0f m\n", length(xz));
        check("the longer road around a town is taken when it is quicker", found && length(xz) > 1300 && length(xz) < 1450);
        found = graph.find(100, 0, 30940, 3900, 30940, xz, half);
        double low, high, mean;
        range(xz, 1, 60, low, high, mean);
        printf("  3800 m on a plain road or 4320 m with a highway: %.0f m, mostly at z %.0f\n", length(xz), mean);
        check("the highway is taken when it is quicker, on the right carriageway", found && length(xz) > 4100 && mean > 30995 && mean < 31005);
        found = graph.find(1800, 0, 30940, 2200, 30940, xz, half);
        check("a short hop stays on the plain road", found && length(xz) > 380 && length(xz) < 420);
    }
    {
        const int w = 1920, h = 1009;
        double live[16] = {0.0009738, 0, 0, 0, 0, -8.1e-11, -0.000501253, 0, 0, 0.00185302, -2.19e-11, 0, 22.0602, 35.1553, -0.904762, 1};
        double wrong[16] = {0.0009738, 0, 0, 0, 0, 0, -0.0005, 0, 0, 0.0009738, 0, 0, 22.0602, 35.1553, -0.9, 1};
        double empty[16] = {};
        check("big map: the view read from the game is taken, one of another shape or an empty one is not",
              map_view_ok(live, w, h) && !map_view_ok(wrong, w, h) && !map_view_ok(empty, w, h) && !map_view_ok(live, 1280, 1024));
        double cx = -22.0602 / 0.0009738, cz = -35.1553 / 0.00185302;
        Line line;
        line.tx = cx + 500, line.tz = cz + 200;
        line.r = 255, line.g = 128, line.b = 0;
        for (int i = 0; i <= 50; ++i) {
            line.xz.push_back(static_cast<float>(cx + i * 10.0));
            line.xz.push_back(static_cast<float>(cz + (i > 30 ? (i - 30) * 10.0 : 0.0)));
            line.half.push_back(4.0f);
        }
        std::vector<Line> lines(1, line);
        Mark mark;
        mark.x = line.tx, mark.z = line.tz;
        std::vector<Vertex> shapes;
        Renderer::map_shapes(shapes, lines, &mark, 1, cx + 100, cz, live, w, h);
        float min_x = 1e9f, max_x = -1e9f, min_y = 1e9f, max_y = -1e9f;
        for (const Vertex& v : shapes) min_x = std::min(min_x, v.x), max_x = std::max(max_x, v.x), min_y = std::min(min_y, v.z), max_y = std::max(max_y, v.z);
        double px_per_m = 0.0009738 * w * 0.5;
        printf("  big map: a route 500 m east then 200 m north from 100 m east of the middle is drawn from x %.0f to %.0f and y %.0f to %.0f px of the middle, "
               "%.2f px a metre\n",
               min_x, max_x, min_y, max_y, px_per_m);
        check("big map: the route is drawn where the map shows those places, from where you are",
              !shapes.empty() && std::fabs(min_x - (100 * px_per_m - 4 * px_per_m * 0.4)) < 3 && std::fabs(max_x - (500 * px_per_m + 4 * px_per_m)) < 3 &&
                  std::fabs(min_y + 4 * px_per_m) < 3 && std::fabs(max_y - (200 * 0.00185302 * h * 0.5 + 4 * px_per_m * 0.4)) < 3);
        std::vector<Vertex> none;
        mark.x += 50;
        Renderer::map_shapes(none, lines, &mark, 1, cx, cz, live, w, h);
        check("big map: a route whose job is gone is not drawn", none.empty());
    }
    check("zoom: 1 on foot and up to 18 km/h, 1.5 at 99 km/h, 2 from 180 km/h",
          zoom_for_speed(0) == 1.0 && zoom_for_speed(5) == 1.0 && std::fabs(zoom_for_speed(27.5) - 1.5) < 1e-9 && zoom_for_speed(50) == 2.0 &&
              zoom_for_speed(300) == 2.0);
    if (argc > 2) {
        std::vector<Tile> tiles;
        int count = load_tiles_from(argv[1], tiles);
        count += load_tiles_from(argv[2], tiles, true);
        ULONGLONG began = GetTickCount64();
        route::Ground ground;
        route::load_ground(tiles, std::wstring(argv[2]) + L"\\..\\..", ground);
        ULONGLONG loaded = GetTickCount64();
        route::Graph graph;
        graph.build(tiles, ground);
        printf("roundabouts %zu; dirt road cells %zu; cells cut for buildings %zu; tunnels linked %zu:", graph.roundabouts(), graph.dirt_cells(), graph.house_cells(), graph.bores_linked()); for (size_t i = 0; i < graph.bores_linked(); ++i) { float ax, az, bx, bz; graph.bore_ends(i, ax, az, bx, bz); printf(" (%.0f,%.0f)-(%.0f,%.0f)", ax, az, bx, bz); } printf("; "); printf("real map: %d tiles, %zu triangles from %d height files in %llu ms; %zu road cells, %zu road ends, %zu with a height, %zu with two levels or more, %zu places, "
               "%d parts, built in %llu ms\n",
               count, ground.tri.size() / 9, ground.files, static_cast<unsigned long long>(loaded - began), graph.road_cells(), graph.road_ends(),
               graph.measured_cells(), graph.stacked_cells(), graph.size(), graph.parts(), static_cast<unsigned long long>(GetTickCount64() - loaded));
        printf("  %zu places are on a road with a way to drive, %zu underpasses opened, %zu on a highway, %zu in a town\n", graph.one_way_cells(), graph.tunnels(),
               graph.highway_cells(), graph.town_cells());
        printf("  %zu places lie in a yard\n", graph.yard_cells());
        double px = argc > 5 ? _wtof(argv[4]) : -23112.5, pz = argc > 5 ? _wtof(argv[5]) : -18856.5;
        int at = graph.nearest(px, pz, -1);
        double ax = 0, az = 0;
        graph.where(at, ax, az);
        std::vector<size_t> sizes(static_cast<size_t>(graph.parts()), 0);
        for (size_t i = 0; i < graph.size(); ++i) ++sizes[static_cast<size_t>(graph.part(static_cast<int>(i)))];
        std::vector<size_t> sorted(sizes);
        std::sort(sorted.rbegin(), sorted.rend());
        printf("  nearest road to the start is %.0f m away at height %.1f, in a part of %zu places; the biggest parts have", at < 0 ? -1.0 : std::hypot(ax - px, az - pz),
               graph.height(at), at < 0 ? size_t(0) : sizes[static_cast<size_t>(graph.part(at))]);
        for (size_t i = 0; i < sorted.size() && i < 8; ++i) printf(" %zu", sorted[i]);
        printf(" of %zu\n", graph.size());
        size_t by_levels[8] = {};
        for (size_t i = 0; i < graph.size(); ++i) ++by_levels[std::min(graph.levels(static_cast<int>(i)), 7)];
        printf("  places by how many levels their cell has:");
        for (int i = 1; i < 8; ++i) printf(" %d: %zu", i, by_levels[i]);
        printf("\n");
        if (argc > 5 && std::wstring(argv[3]) == L"probe") {
            std::vector<int> hops(graph.size(), -1), line;
            int source = graph.cell(_wtof(argv[4]), _wtof(argv[5]));
            if (source >= 0) {
                hops[static_cast<size_t>(source)] = 0;
                line.push_back(source);
                for (size_t head = 0; head < line.size(); ++head)
                    for (int k = 0; k < 8; ++k) {
                        int to = graph.link(line[head], k);
                        if (to < 0 || hops[static_cast<size_t>(to)] >= 0) continue;
                        hops[static_cast<size_t>(to)] = hops[static_cast<size_t>(line[head])] + 1;
                        line.push_back(to);
                    }
            }
            for (int i = 4; i + 1 < argc; i += 2) {
                double x = _wtof(argv[i]), z = _wtof(argv[i + 1]);
                int first = graph.cell(x, z);
                printf("  at %.0f, %.0f:", x, z);
                if (first < 0) {
                    printf(" no road\n");
                    continue;
                }
                printf(" mask %04x\n", graph.mask(first));
                for (int l = 0; l < graph.levels(first); ++l) {
                    int node = first + l;
                    double wx = 0, wz = 0;
                    bool way = graph.one_way(node, wx, wz);
                    printf("    level %d: height %.1f, hops %d, weight %.1f, shut %d, part of %zu, way %s %.2f %.2f, links", l, graph.height(node),
                           hops[static_cast<size_t>(node)], graph.weight(node), graph.shut(node) ? 1 : 0, sizes[static_cast<size_t>(graph.part(node))], way ? "yes" : "no", wx, wz);
                    for (int k = 0; k < 8; ++k) {
                        int to = graph.link(node, k);
                        if (to < 0) printf(" -");
                        else printf(" %.1f", graph.height(to));
                    }
                    printf("\n");
                }
            }
            return 0;
        }
        if (argc > 3 && std::wstring(argv[3]) == L"breaks") {
            std::vector<uint64_t> told;
            for (size_t i = 0; i < graph.size(); ++i) {
                int a = static_cast<int>(i);
                double x = 0, z = 0;
                graph.where(a, x, z);
                if (graph.nearest(x, z, -1) != a || sizes[static_cast<size_t>(graph.part(a))] < 150) continue;
                for (const auto& step : route::kSteps) {
                    double bx = x + step[0] * route::kCell, bz = z + step[1] * route::kCell, cx = 0, cz = 0;
                    int b = graph.nearest(bx, bz, -1);
                    graph.where(b, cx, cz);
                    if (b < 0 || cx != bx || cz != bz || graph.part(b) == graph.part(a) || sizes[static_cast<size_t>(graph.part(b))] < 150) continue;
                    uint64_t pair = (static_cast<uint64_t>(std::min(graph.part(a), graph.part(b))) << 32) | static_cast<uint32_t>(std::max(graph.part(a), graph.part(b)));
                    if (std::find(told.begin(), told.end(), pair) != told.end()) continue;
                    told.push_back(pair);
                    printf("  break at %.0f, %.0f (height %.1f, %d levels, part of %zu) next to %.0f, %.0f (height %.1f, %d levels, part of %zu)\n", x, z, graph.height(a),
                           graph.levels(a), sizes[static_cast<size_t>(graph.part(a))], bx, bz, graph.height(b), graph.levels(b), sizes[static_cast<size_t>(graph.part(b))]);
                }
            }
            return 0;
        }
        if (argc > 3 && std::wstring(argv[3]) == L"dump") {
            for (size_t i = 0; at >= 0 && i < graph.size(); ++i) {
                int node = static_cast<int>(i);
                double x = 0, z = 0;
                if (graph.part(node) != graph.part(at) || !graph.mask(node) || graph.first(node) != node) continue;
                graph.where(node, x, z);
                printf("M %.0f %.0f\n", x, z);
            }
            return 0;
        }
        if (argc > 3 && std::wstring(argv[3]) == L"parts") {
            std::map<int, std::array<double, 5>> box;
            for (size_t i = 0; i < graph.size(); ++i) {
                double x = 0, z = 0;
                graph.where(static_cast<int>(i), x, z);
                auto found = box.find(graph.part(static_cast<int>(i)));
                if (found == box.end()) found = box.emplace(graph.part(static_cast<int>(i)), std::array<double, 5>{x, z, x, z, 0}).first;
                auto& b = found->second;
                b[0] = std::min(b[0], x), b[1] = std::min(b[1], z), b[2] = std::max(b[2], x), b[3] = std::max(b[3], z), b[4] += 1;
            }
            for (const auto& b : box)
                if (b.second[4] >= 150) printf("P %6.0f cells, x %.0f to %.0f, z %.0f to %.0f\n", b.second[4], b.second[0], b.second[2], b.second[1], b.second[3]);
            return 0;
        }
        if (argc > 3 && std::wstring(argv[3]) == L"gaps") {
            std::vector<int> own;
            for (size_t i = 0; at >= 0 && i < graph.size(); ++i)
                if (graph.part(static_cast<int>(i)) == graph.part(at)) own.push_back(static_cast<int>(i));
            std::vector<float> xz, half;
            std::vector<int> through;
            std::map<uint64_t, int> seen;
            uint32_t seed = 777;
            int wanted = argc > 4 ? _wtoi(argv[4]) : 300;
            for (int r = 0; r < wanted && !own.empty(); ++r) {
                seed = seed * 1664525u + 1013904223u;
                int a = own[(seed >> 8) % own.size()];
                seed = seed * 1664525u + 1013904223u;
                int b = own[(seed >> 8) % own.size()];
                double sx = 0, sz = 0, ex = 0, ez = 0;
                graph.where(a, sx, sz);
                graph.where(b, ex, ez);
                if (!graph.find(sx, NAN, sz, ex, ez, xz, half, &through)) continue;
                for (size_t i = 8; i + 8 < through.size(); ++i) {
                    if (graph.mask(through[i])) continue;
                    double x = 0, z = 0;
                    graph.where(through[i], x, z);
                    uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(static_cast<int>(std::floor(x / 24.0)))) << 32) | static_cast<uint32_t>(static_cast<int>(std::floor(z / 24.0)));
                    if (seen[key]++ == 0) printf("G %.0f %.0f limit %d\n", x, z, graph.limit(through[i]));
                }
            }
            printf("  %zu places\n", seen.size());
            return 0;
        }
        if (argc > 3 && std::wstring(argv[3]) == L"scan") {
            std::vector<int> own;
            for (size_t i = 0; at >= 0 && i < graph.size(); ++i)
                if (graph.part(static_cast<int>(i)) == graph.part(at)) own.push_back(static_cast<int>(i));
            std::vector<float> xz, half;
            std::vector<uint64_t> told;
            uint32_t seed = 12345;
            int routes = 0, off = 0, bends = 0, steps = 0, sways = 0;
            size_t points = 0;
            int wanted = argc > 4 ? _wtoi(argv[4]) : 60;
            for (int r = 0; r < wanted && !own.empty(); ++r) {
                seed = seed * 1664525u + 1013904223u;
                int a = own[(seed >> 8) % own.size()];
                seed = seed * 1664525u + 1013904223u;
                int b = own[(seed >> 8) % own.size()];
                double sx = 0, sz = 0, ex = 0, ez = 0;
                graph.where(a, sx, sz);
                graph.where(b, ex, ez);
                if (!graph.find(sx, NAN, sz, ex, ez, xz, half)) continue;
                ++routes;
                size_t n = xz.size() / 2;
                points += n;
                double before = 0;
                for (size_t i = 1; i + 1 < n; ++i) {
                    double ux = xz[i * 2] - xz[i * 2 - 2], uz = xz[i * 2 + 1] - xz[i * 2 - 1], vx = xz[i * 2 + 2] - xz[i * 2], vz = xz[i * 2 + 3] - xz[i * 2 + 1];
                    double turn = std::atan2(ux * vz - uz * vx, ux * vx + uz * vz) * 57.29578;
                    if (std::fabs(turn) > 5.0 && std::fabs(before) > 5.0 && turn * before < 0) ++sways;
                    if (std::fabs(turn) > 5.0 || std::fabs(turn) < 1.0) before = turn;
                }
                for (size_t i = 3; i + 3 < n; ++i) {
                    double x = xz[i * 2], z = xz[i * 2 + 1];
                    const char* what = nullptr;
                    double much = 0;
                    if (!graph.road_at(x, z)) {
                        double least = 9.0;
                        for (double dz = -8.0; dz <= 8.0; dz += 0.5)
                            for (double dx = -8.0; dx <= 8.0; dx += 0.5)
                                if (graph.road_at(x + dx, z + dz)) least = std::min(least, std::hypot(dx, dz));
                        bool bored = false;
                        for (size_t k = 0; !bored && k < graph.bores_linked(); ++k) {
                            float fx, fz, gx, gz;
                            graph.bore_ends(k, fx, fz, gx, gz);
                            double dx = gx - fx, dz = gz - fz, t = std::clamp(((xz[i * 2] - fx) * dx + (xz[i * 2 + 1] - fz) * dz) / (dx * dx + dz * dz), 0.0, 1.0);
                            bored = std::hypot(xz[i * 2] - fx - dx * t, xz[i * 2 + 1] - fz - dz * t) < 16.0;
                        }
                        if (least >= 1.5 && !bored) what = "off the road", much = least, ++off;
                    }
                    double ux = x - xz[i * 2 - 2], uz = z - xz[i * 2 - 1], vx = xz[i * 2 + 2] - x, vz = xz[i * 2 + 3] - z;
                    double ul = std::hypot(ux, uz), vl = std::hypot(vx, vz);
                    if (ul > 24.0 || vl > 24.0) what = "a long step", much = std::max(ul, vl), ++steps;
                    else if (ul > 0.5 && vl > 0.5) {
                        double turn = std::fabs(std::atan2(ux * vz - uz * vx, ux * vx + uz * vz)) * 57.29578;
                        if (turn > 40.0) what = "a sharp bend", much = turn, ++bends;
                    }
                    if (!what) continue;
                    uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(static_cast<int>(std::floor(x / 40.0)))) << 32) | static_cast<uint32_t>(static_cast<int>(std::floor(z / 40.0)));
                    if (std::find(told.begin(), told.end(), key) != told.end()) continue;
                    told.push_back(key);
                    printf("  %s at %.0f, %.0f (%.0f) on the route %.0f %.0f %.0f %.0f\n", what, x, z, much, sx, sz, ex, ez);
                }
            }
            printf("  %d routes, %zu points, %d off the road, %d sharp bends, %d long steps, %d sways, %zu places\n", routes, points, off, bends, steps, sways, told.size());
            return 0;
        }
        int furthest = -1;
        double furthest_d = 0;
        for (size_t i = 0; at >= 0 && i < graph.size(); ++i) {
            if (graph.part(static_cast<int>(i)) != graph.part(at)) continue;
            double x = 0, z = 0;
            graph.where(static_cast<int>(i), x, z);
            double d = std::hypot(x - px, z - pz);
            if (d > furthest_d) furthest_d = d, furthest = static_cast<int>(i);
        }
        std::vector<float> xz, half;
        if (furthest >= 0 && argc <= 7) {
            double fx = 0, fz = 0;
            graph.where(furthest, fx, fz);
            began = GetTickCount64();
            bool found = false;
            for (int i = 0; i < 10; ++i) found = graph.find(px, NAN, pz, fx, fz, xz, half);
            ULONGLONG took = GetTickCount64() - began;
            printf("  the longest route from there: %.1f km by road, %.1f km in a straight line, %zu points, %.1f ms each\n", length(xz) / 1000.0,
                   furthest_d / 1000.0, xz.size() / 2, took / 10.0);
            check("a route across the real map is found", found && length(xz) >= furthest_d * 0.98);
        }
        if (argc > 3) {
            const int n = 900;
            double scale = argc > 8 ? _wtof(argv[8]) : route::kCell;
            double vx = argc > 10 ? _wtof(argv[9]) : px, vz = argc > 10 ? _wtof(argv[10]) : pz;
            std::vector<uint8_t> image(static_cast<size_t>(n) * n * 3, 0);
            for (int pzz = 0; pzz < n; ++pzz)
                for (int pxx = 0; pxx < n; ++pxx) {
                    double x = vx + (pxx - n / 2 + 0.5) * scale, z = vz + (pzz - n / 2 + 0.5) * scale;
                    uint8_t* p = &image[(static_cast<size_t>(pzz) * n + pxx) * 3];
                    if (!graph.road_at(x, z)) {
                        int gap = graph.cell(x, z);
                        if (gap >= 0 && !graph.mask(gap)) p[0] = 110, p[1] = 0, p[2] = 110;
                        continue;
                    }
                    if (argc > 11 && std::wstring(argv[11]) == L"plain") {
                        p[0] = p[1] = p[2] = 150;
                        continue;
                    }
                    int node = graph.nearest(x, z, -1);
                    bool two = graph.levels(node) > 1, apart = graph.shut(node) || sizes[static_cast<size_t>(graph.part(node))] != sorted[0];
                    p[0] = apart ? 40 : 255;
                    p[1] = apart ? 40 : two ? 200 : 255;
                    p[2] = apart ? 255 : two ? 120 : 255;
                    double wx = 0, wz = 0;
                    if (argc > 11 && std::wstring(argv[11]) == L"speed" && !apart) {
                        int limit = graph.limit(node);
                        if (limit == 130) p[0] = 255, p[1] = 120, p[2] = 60;
                        if (limit == 50) p[0] = 0, p[1] = 220, p[2] = 255;
                    } else if (!apart && graph.one_way(graph.nearest(x, z, -1), wx, wz)) {
                        p[0] = 60;
                        p[1] = static_cast<uint8_t>(128 + 120 * wz);
                        p[2] = static_cast<uint8_t>(128 + 120 * wx);
                    }
                }
            if (argc > 7 && graph.find(px, NAN, pz, _wtof(argv[6]), _wtof(argv[7]), xz, half)) {
                printf("  route to %.0f, %.0f: %.2f km in %zu points\n", _wtof(argv[6]), _wtof(argv[7]), length(xz) / 1000.0, xz.size() / 2);
                for (size_t i = 0; i + 1 < xz.size(); i += 16)
                    printf("    %3zu: picture %4.0f, %4.0f, drawn %.1f m wide\n", i / 2, (xz[i] - vx) / scale + n / 2, n / 2 - (xz[i + 1] - vz) / scale, half[i / 2] * 2.0);
                bool plain = argc > 11 && std::wstring(argv[11]) == L"plain";
                for (size_t i = 0; plain && i + 3 < xz.size(); i += 2) {
                    double ux = xz[i + 2] - xz[i], uz = xz[i + 3] - xz[i + 1], len = std::hypot(ux, uz);
                    if (len < 1e-6) continue;
                    for (int s = 0; s <= 40; ++s)
                        for (int side = -1; side <= 1; ++side) {
                            double hw = half[i / 2] + (half[std::min(i / 2 + 1, half.size() - 1)] - half[i / 2]) * s / 40.0;
                            double x = xz[i] + ux * s / 40.0 + uz / len * hw * side, z = xz[i + 1] + uz * s / 40.0 - ux / len * hw * side;
                            int qx = static_cast<int>(std::floor((x - vx) / scale)) + n / 2, qz = static_cast<int>(std::floor((z - vz) / scale)) + n / 2;
                            if (qx < 0 || qz < 0 || qx >= n || qz >= n) continue;
                            uint8_t* p = &image[(static_cast<size_t>(qz) * n + qx) * 3];
                            p[0] = 0, p[1] = side ? 150 : 60, p[2] = 255;
                        }
                }
                for (size_t i = 0; !plain && i + 3 < xz.size(); i += 2)
                    for (int s = 0; s <= 8; ++s) {
                        double x = xz[i] + (xz[i + 2] - xz[i]) * s / 8.0, z = xz[i + 1] + (xz[i + 3] - xz[i + 1]) * s / 8.0;
                        double w = argc > 11 && std::wstring(argv[11]) == L"thin" ? 1.2 : std::max(half[i / 2] / scale, 0.6);
                        for (int dz = static_cast<int>(-w); dz <= static_cast<int>(w); ++dz)
                            for (int dx = static_cast<int>(-w); dx <= static_cast<int>(w); ++dx) {
                                int qx = static_cast<int>(std::floor((x - vx) / scale)) + n / 2 + dx, qz = static_cast<int>(std::floor((z - vz) / scale)) + n / 2 + dz;
                                if (qx < 0 || qz < 0 || qx >= n || qz >= n) continue;
                                uint8_t* p = &image[(static_cast<size_t>(qz) * n + qx) * 3];
                                p[0] = 0, p[1] = 150, p[2] = 255;
                            }
                    }
            }
            FILE* f = nullptr;
            if (_wfopen_s(&f, argv[3], L"wb") == 0 && f) {
                int row = (n * 3 + 3) & ~3, size = 54 + row * n;
                uint8_t head[54] = {'B', 'M'};
                memcpy(head + 2, &size, 4);
                int v = 54;
                memcpy(head + 10, &v, 4);
                v = 40;
                memcpy(head + 14, &v, 4);
                memcpy(head + 18, &n, 4);
                memcpy(head + 22, &n, 4);
                head[26] = 1, head[28] = 24;
                fwrite(head, 1, 54, f);
                std::vector<uint8_t> line(static_cast<size_t>(row), 0);
                for (int y = 0; y < n; ++y) {
                    memcpy(line.data(), &image[static_cast<size_t>(y) * n * 3], static_cast<size_t>(n) * 3);
                    fwrite(line.data(), 1, line.size(), f);
                }
                fclose(f);
            }
        }
    }
    printf(failures ? "FAILED: %d\n" : "route test passed\n", failures);
    return failures ? 1 : 0;
}

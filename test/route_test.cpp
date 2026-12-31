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
        std::vector<Tile> tiles(9);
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
        check("from 150 m off the road the route starts at the nearest road", found && std::fabs(xz[0] - 200.0f) < 14 && xz[1] < 16);
        check("nothing within 400 m gives no route", !graph.find(200, 0, 2000, 400, 398, xz, half));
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
        found = graph.find(150, 31, 11425, 300, 11430, xz, half);
        check("a route from inside a house starts on a street", found && xz.size() >= 2 && std::fabs(xz[1] - 11400.0f) < 6);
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
        printf("real map: %d tiles, %zu triangles from %d height files in %llu ms; %zu road cells, %zu road ends, %zu with a height, %zu with two levels or more, %zu places, "
               "%d parts, built in %llu ms\n",
               count, ground.tri.size() / 9, ground.files, static_cast<unsigned long long>(loaded - began), graph.road_cells(), graph.road_ends(),
               graph.measured_cells(), graph.stacked_cells(), graph.size(), graph.parts(), static_cast<unsigned long long>(GetTickCount64() - loaded));
        printf("  %zu places are on a road with a way to drive, %zu underpasses opened, %zu on a highway, %zu in a town\n", graph.one_way_cells(), graph.tunnels(),
               graph.highway_cells(), graph.town_cells());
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
        if (argc > 3 && std::wstring(argv[3]) == L"scan") {
            std::vector<int> own;
            for (size_t i = 0; at >= 0 && i < graph.size(); ++i)
                if (graph.part(static_cast<int>(i)) == graph.part(at)) own.push_back(static_cast<int>(i));
            std::vector<float> xz, half;
            std::vector<uint64_t> told;
            uint32_t seed = 12345;
            int routes = 0, off = 0, bends = 0, steps = 0;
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
                for (size_t i = 3; i + 3 < n; ++i) {
                    double x = xz[i * 2], z = xz[i * 2 + 1];
                    const char* what = nullptr;
                    double much = 0;
                    if (!graph.road_at(x, z)) {
                        double least = 9.0;
                        for (double dz = -8.0; dz <= 8.0; dz += 0.5)
                            for (double dx = -8.0; dx <= 8.0; dx += 0.5)
                                if (graph.road_at(x + dx, z + dz)) least = std::min(least, std::hypot(dx, dz));
                        if (least >= 1.5) what = "off the road", much = least, ++off;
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
            printf("  %d routes, %zu points, %d off the road, %d sharp bends, %d long steps, %zu places\n", routes, points, off, bends, steps, told.size());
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
                    } else if (!apart && graph.one_way(node, wx, wz)) {
                        p[0] = 60;
                        p[1] = static_cast<uint8_t>(128 + 120 * wz);
                        p[2] = static_cast<uint8_t>(128 + 120 * wx);
                    }
                }
            if (argc > 7 && graph.find(px, NAN, pz, _wtof(argv[6]), _wtof(argv[7]), xz, half)) {
                printf("  route to %.0f, %.0f: %.2f km in %zu points\n", _wtof(argv[6]), _wtof(argv[7]), length(xz) / 1000.0, xz.size() / 2);
                for (size_t i = 0; i + 1 < xz.size(); i += 16)
                    printf("    %3zu: picture %4.0f, %4.0f, drawn %.1f m wide\n", i / 2, (xz[i] - vx) / scale + n / 2, n / 2 - (xz[i + 1] - vz) / scale, half[i / 2] * 2.0);
                for (size_t i = 0; i + 3 < xz.size(); i += 2)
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

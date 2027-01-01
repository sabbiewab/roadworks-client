#pragma once
#include "minimap.h"

#include <queue>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace route {

constexpr double kCell = 4.0;
constexpr int kSub = 4;
constexpr double kFine = kCell / kSub;
constexpr int kReach = 100;
constexpr float kEdgeWeight = 1.5f;
constexpr float kWrongSide = 2.0f;
constexpr float kWrongWay = 8.0f;
constexpr int kPair = 6;
constexpr int kNear = 10;
constexpr int kFamily = 40;
constexpr double kOneSided = 0.6;
constexpr double kPairRise = 4.0;
constexpr size_t kShortRun = 20;
constexpr double kTunnelWide = 4.5;
constexpr int kStrandMost = 70;
constexpr int kRoadMost = 100;
constexpr double kStrandThick = 1.45;
constexpr int kCarryOn = 150;
constexpr double kHeadroom = 3.5;
constexpr double kMaxSpan = 16000.0;
constexpr double kMaxArea = 9.0e7;
constexpr int kFar = 45;
constexpr double kWidest = 36.0;
constexpr double kThinnest = 1.5;
constexpr double kThickest = 4.0;
constexpr int kCrack = 3;
constexpr double kStartWeight = 4.0;
constexpr float kGapWeight = 3.0f;
constexpr float kCoveredWeight = 1.5f;
constexpr float kRoofedWeight = 20.0f;
constexpr size_t kBlobCells = 150;
constexpr double kBlobSpan = 48.0;
constexpr int kEndLook = 3;
constexpr double kEndAhead = 16.0;
constexpr double kEndBack = 10.0;
constexpr double kEndWide = 16.0;
constexpr double kSlitMost = 9.0;
constexpr double kSlitRun = 20.0;
constexpr int kEndMost = 16;
constexpr double kEndLean = 1.45;
constexpr double kNarrow = 9.5;
constexpr double kPullBack = 6.0;
constexpr int kLaneBreak = 6;
constexpr double kLaneGrow = 0.1;
constexpr double kLaneBulge = 1.2;
constexpr double kLaneMore = 3.0;
constexpr double kLaneFast = 0.4;
constexpr double kLaneSlit = 1.5;
constexpr int kLaneLast = 12;
constexpr size_t kRingArea = 1300;
constexpr size_t kRingLeast = 12;
constexpr int kRingSpan = 40;
constexpr double kRingRound = 0.7;
constexpr int kRingSpokes = 16;
constexpr double kRingGap = 2.5;
constexpr double kRingThinnest = 3.0;
constexpr double kRingWidest = 14.0;
constexpr int kSettle = 3;
constexpr double kLaneLeap = 4.0;
constexpr double kLaneStep = 0.5;
constexpr int kLaneNudge = 8;
constexpr float kHighwayPace = 1.0f;
constexpr float kOutsidePace = 130.0f / 90.0f;
constexpr float kTownPace = 130.0f / 50.0f;
constexpr float kDirtPace = 130.0f / 40.0f;
constexpr float kYardPace = 130.0f / 15.0f;
constexpr int kYardDeep = 3;
constexpr int kYardRim = 4;
constexpr size_t kYardLeast = 30;
constexpr double kHouseSpan = 90.0;
constexpr double kHouseRound = 30.0;
constexpr size_t kHouseLeast = 12;
constexpr double kWallGap = 2.5;
constexpr size_t kSliver = 40;
constexpr int kFarReach = 500;
constexpr double kLeadFrom = 8.0;
constexpr double kLeadHalf = 1.2;
constexpr double kBoreNear = 6.0;
constexpr double kBoreFar = 8.6;
constexpr double kBoreLeast = 20.0;
constexpr double kBoreJoin = 5.0;
constexpr double kBoreMouth = 10.0;
constexpr double kBoreStep = 8.0;
constexpr double kBoreHalf = 3.0;
constexpr double kTwinHalf = 4.0;
constexpr double kMouthClear = 12.0;
constexpr double kInsideNear = 9.0;
constexpr double kInsideUnder = 1.5;
constexpr double kInsideOver = 5.5;
constexpr double kInsideLow = 3.0;
constexpr size_t kUnderLeast = 4;
constexpr double kUnderOff = 11.0;
constexpr int kUnderHole = 6;
constexpr size_t kUnderOut = 4;
constexpr double kWideNear = 8.6;
constexpr double kTwinNear = 24.0;
constexpr double kTwinFar = 36.0;
constexpr double kTwinStep = 4.0;
constexpr size_t kTwinOver = 11;
constexpr double kHighwayWide = 10.5;
constexpr double kHighwayWidest = 36.0;
constexpr size_t kHighwayRun = 150;
constexpr int kHighwayFill = 25;
constexpr int kTownShift = 3;
constexpr int kTownReach = 3;
constexpr size_t kTownHouses = 6;
constexpr size_t kHouseCells = 5;
constexpr double kLevelGap = 2.5;
constexpr double kClimb = 1.7;
constexpr double kBucket = 32.0;
constexpr int kSteps[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
constexpr int kWays[4][2] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}};
constexpr int kSampleOrder[16] = {5, 6, 9, 10, 0, 3, 12, 15, 1, 2, 4, 7, 8, 11, 13, 14};

inline uint64_t key(int32_t gx, int32_t gz) { return (static_cast<uint64_t>(static_cast<uint32_t>(gx)) << 32) | static_cast<uint32_t>(gz); }

struct Ground {
    std::vector<float> tri;
    int files = 0;

    void add(const double a[3], const double b[3], const double c[3], double up = -1.0)
    {
        double ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
        double vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
        double nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
        double len = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (len < 1e-9 || ny * up < 0.5 * len) return;
        for (const double* p : {a, b, c})
            for (int k = 0; k < 3; ++k) tri.push_back(static_cast<float>(p[k]));
    }
};

inline bool attribute(const std::string& tag, const char* name, std::string& out)
{
    std::string want = std::string(" ") + name + "=\"";
    size_t at = tag.find(want);
    if (at == std::string::npos) return false;
    at += want.size();
    size_t end = tag.find('"', at);
    if (end == std::string::npos) return false;
    out = tag.substr(at, end - at);
    return true;
}

inline bool load_phys(const std::wstring& path, const double m[12], double cx, double cz, Ground& ground)
{
    std::vector<uint8_t> d;
    if (!minimap::read_file(path, d) || d.size() < 8 || memcmp(d.data(), "phys", 4) != 0) return false;
    size_t off = 6;
    double turn = m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
    double up = turn < 0 ? 1.0 : -1.0;
    uint16_t count = 0;
    memcpy(&count, d.data() + off, 2);
    off += 2;
    for (uint16_t k = 0; k < count; ++k) {
        uint16_t nv = 0, ni = 0;
        if (off + 2 > d.size()) return false;
        memcpy(&nv, d.data() + off, 2);
        off += 2;
        size_t verts = off;
        if (verts + size_t(nv) * 12 + 2 > d.size()) return false;
        off += size_t(nv) * 12;
        memcpy(&ni, d.data() + off, 2);
        off += 2;
        if (off + size_t(ni) * 4 > d.size()) return false;
        auto point = [&](size_t index, double out[3]) {
            float p[3];
            memcpy(p, d.data() + verts + index * 12, 12);
            if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
            out[0] = cx + p[0] * m[0] + p[1] * m[3] + p[2] * m[6] + m[9];
            out[1] = p[0] * m[1] + p[1] * m[4] + p[2] * m[7] + m[10];
            out[2] = cz + p[0] * m[2] + p[1] * m[5] + p[2] * m[8] + m[11];
            return true;
        };
        size_t corners = ni ? ni : nv;
        for (size_t i = 0; i + 2 < corners; i += 3) {
            double p[3][3];
            bool ok = true;
            for (int c = 0; c < 3 && ok; ++c) {
                size_t index = i + c;
                if (ni) {
                    uint32_t v = 0;
                    memcpy(&v, d.data() + off + (i + c) * 4, 4);
                    index = v;
                }
                ok = index < nv && point(index, p[c]);
            }
            if (ok) ground.add(p[0], p[1], p[2], up);
        }
        off += size_t(ni) * 4;
    }
    ++ground.files;
    return true;
}

inline void load_ground(const std::vector<minimap::Tile>& tiles, const std::wstring& game_root, Ground& ground)
{
    for (const minimap::Tile& tile : tiles) {
        if (tile.folder.empty()) continue;
        wchar_t name[64];
        swprintf_s(name, L"\\volcanic_%d_%d.xml", tile.i, tile.j);
        std::vector<uint8_t> raw;
        if (!minimap::read_file(tile.folder + name, raw)) continue;
        std::string xml(raw.begin(), raw.end());
        std::wstring root = tile.folder + L"\\..\\..";
        size_t at = 0;
        while ((at = xml.find("<physics_mesh ", at)) != std::string::npos) {
            size_t close = xml.find('>', at);
            if (close == std::string::npos) break;
            std::string tag = xml.substr(at, close - at);
            bool alone = close > 0 && xml[close - 1] == '/';
            size_t end = alone ? close : xml.find("</physics_mesh>", close);
            if (end == std::string::npos) end = close;
            std::string body = xml.substr(close, end - close);
            at = close + 1;
            std::string file, skip;
            if (attribute(tag, "parent_id", skip) || !attribute(tag, "file_name", file) || file.find("..") != std::string::npos) continue;
            double m[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
            size_t tr = body.find("<transform ");
            if (tr != std::string::npos) {
                std::string t = body.substr(tr, body.find('>', tr) - tr);
                for (int r = 0; r < 4; ++r)
                    for (int c = 0; c < 3; ++c) {
                        char id[3] = {static_cast<char>('0' + r), static_cast<char>('0' + c), 0};
                        std::string value;
                        if (attribute(t, id, value)) m[r * 3 + c] = atof(value.c_str());
                    }
            }
            std::wstring rel(file.begin(), file.end());
            for (wchar_t& ch : rel)
                if (ch == L'/') ch = L'\\';
            if (!load_phys(root + L"\\" + rel, m, tile.cx, tile.cz, ground) && !game_root.empty()) load_phys(game_root + L"\\" + rel, m, tile.cx, tile.cz, ground);
        }
    }
}

class Graph {
public:
    size_t size() const { return gx_.size(); }
    size_t road_cells() const { return roads_; }
    size_t stacked_cells() const { return stacked_; }
    size_t road_ends() const { return ends_; }
    size_t closed() const { return closed_; }
    bool shut(int node) const { return node < 0 || static_cast<size_t>(node) >= shut_.size() || shut_[static_cast<size_t>(node)]; }
    size_t measured_cells() const { return measured_; }
    int parts() const { return parts_; }

    bool where(int node, double& x, double& z) const
    {
        if (node < 0 || static_cast<size_t>(node) >= gx_.size()) return false;
        x = (gx_[node] + 0.5) * kCell;
        z = (gz_[node] + 0.5) * kCell;
        return true;
    }

    double height(int node) const { return node < 0 || static_cast<size_t>(node) >= y_.size() ? NAN : y_[node]; }
    int part(int node) const { return node < 0 || static_cast<size_t>(node) >= part_.size() ? -1 : part_[node]; }
    int levels(int node) const { return node < 0 || static_cast<size_t>(node) >= count_.size() ? 0 : count_[node]; }
    size_t one_way_cells() const { return one_way_count_; }
    size_t highway_cells() const { return highway_; }
    size_t town_cells() const { return town_; }
    size_t yard_cells() const { return yards_; }
    size_t dirt_cells() const { return dirt_.size(); }
    size_t bores_linked() const { return jumps_.size(); }
    void bore_ends(size_t i, float& ax, float& az, float& bx, float& bz) const
    {
        const std::vector<float>& line = jumps_[i].line;
        ax = line[0], az = line[1], bx = line[line.size() - 2], bz = line[line.size() - 1];
    }
    size_t house_cells() const { return housed_; }
    int limit(int node) const
    {
        if (node < 0 || static_cast<size_t>(node) >= pace_.size()) return 0;
        float pace = pace_[static_cast<size_t>(node)];
        return pace == kHighwayPace ? 130 : pace == kTownPace ? 50 : pace == kDirtPace ? 40 : 90;
    }
    size_t tunnels() const { return tunnels_; }
    size_t roundabouts() const { return rings_; }
    int link(int node, int k) const { return next_[static_cast<size_t>(node) * 8 + k]; }
    int first(int node) const { return first_[static_cast<size_t>(node)]; }
    int cell(double x, double z) const
    {
        auto found = index_.find(key(static_cast<int32_t>(std::floor(x / kCell)), static_cast<int32_t>(std::floor(z / kCell))));
        return found == index_.end() ? -1 : found->second;
    }
    unsigned mask(int node) const { return mask_[static_cast<size_t>(node)]; }
    float weight(int node) const { return weight_[static_cast<size_t>(node)]; }

    bool one_way(int node, double& dx, double& dz) const
    {
        if (node < 0 || static_cast<size_t>(node) >= one_way_.size() || !one_way_[static_cast<size_t>(node)]) return false;
        dx = way_z_[static_cast<size_t>(node)];
        dz = -way_x_[static_cast<size_t>(node)];
        return true;
    }

    bool road_at(double x, double z) const
    {
        int32_t sx = static_cast<int32_t>(std::floor(x / kFine)), sz = static_cast<int32_t>(std::floor(z / kFine));
        int32_t gx = static_cast<int32_t>(std::floor(double(sx) / kSub)), gz = static_cast<int32_t>(std::floor(double(sz) / kSub));
        auto found = index_.find(key(gx, gz));
        if (found == index_.end()) return false;
        int bit = (sz - gz * kSub) * kSub + (sx - gx * kSub);
        return (mask_[found->second] >> bit) & 1;
    }

    bool open_at(double x, double z, double y = NAN) const
    {
        int32_t sx = static_cast<int32_t>(std::floor(x / kFine)), sz = static_cast<int32_t>(std::floor(z / kFine));
        int32_t gx = static_cast<int32_t>(std::floor(double(sx) / kSub)), gz = static_cast<int32_t>(std::floor(double(sz) / kSub));
        auto found = index_.find(key(gx, gz));
        if (found == index_.end()) return false;
        size_t first = static_cast<size_t>(found->second);
        int bit = (sz - gz * kSub) * kSub + (sx - gx * kSub);
        if (!((mask_[first] >> bit) & 1) || shut_[first + count_[first] - 1] == 1) return false;
        if (!std::isfinite(y)) return true;
        for (size_t l = first; l < first + count_[first]; ++l)
            if (!std::isfinite(y_[l]) || std::fabs(y_[l] - y) <= kLevelGap) return true;
        return false;
    }

    void build(const std::vector<minimap::Tile>& tiles, const Ground& ground)
    {
        index_.clear();
        gx_.clear();
        gz_.clear();
        y_.clear();
        first_.clear();
        count_.clear();
        weight_.clear();
        mask_.clear();
        next_.clear();
        part_.clear();
        in_x_.clear();
        in_z_.clear();
        own_x_.clear();
        own_z_.clear();
        parts_ = 0;
        stacked_ = 0;
        measured_ = 0;
        ends_ = 0;
        closed_ = 0;
        houses_.clear();
        dirt_.clear();
        jumps_.clear();
        jump_.clear();
        housed_ = 0;
        std::unordered_map<uint64_t, uint16_t> cells, soft, walled;
        std::vector<uint8_t> samples;
        for (const minimap::Tile& tile : tiles) {
            double min_x = 1e30, min_z = 1e30, max_x = -1e30, max_z = -1e30;
            for (int layer = 0; layer <= kTopLayer; ++layer)
                for (const minimap::Vertex& v : tile.layer[layer]) {
                    min_x = std::min<double>(min_x, v.x), max_x = std::max<double>(max_x, v.x);
                    min_z = std::min<double>(min_z, v.z), max_z = std::max<double>(max_z, v.z);
                }
            if (min_x > max_x || max_x - min_x > kMaxSpan || max_z - min_z > kMaxSpan || (max_x - min_x) * (max_z - min_z) > kMaxArea) continue;
            Window w;
            w.x0 = static_cast<int>(std::floor(min_x / kCell)) * kSub;
            w.z0 = static_cast<int>(std::floor(min_z / kCell)) * kSub;
            w.nx = (static_cast<int>(std::floor(max_x / kCell)) + 1) * kSub - w.x0;
            w.nz = (static_cast<int>(std::floor(max_z / kCell)) + 1) * kSub - w.z0;
            samples.assign(static_cast<size_t>(w.nx) * w.nz, 0);
            w.at = samples.data();
            for (int layer = 0; layer <= kTopLayer; ++layer) {
                uint8_t bit = layer == minimap::kRoadLayer ? kGround : layer == minimap::kFieldLayer ? kTrack : layer < minimap::kFieldLayer ? kCover : kOver;
                const std::vector<minimap::Vertex>& v = tile.layer[layer];
                for (size_t i = 0; i + 2 < v.size(); i += 3) fill(w, v[i], v[i + 1], v[i + 2], bit);
            }
            for (size_t i = 0; i + 2 < tile.field.size(); i += 3) fill(w, tile.field[i], tile.field[i + 1], tile.field[i + 2], kField);
            walls(w, tile.outline, samples);
            auto paved = [&](int sx, int sz) {
                if (sx < 0 || sz < 0 || sx >= w.nx || sz >= w.nz) return false;
                return bare(samples[static_cast<size_t>(sz) * w.nx + sx]);
            };
            for (int sz = 0; sz < w.nz; ++sz)
                for (int sx = 0; sx < w.nx; ++sx) {
                    if (!paved(sx, sz)) continue;
                    bool broad = false;
                    for (int oz = -1; !broad && oz <= 0; ++oz)
                        for (int ox = -1; !broad && ox <= 0; ++ox)
                            broad = paved(sx + ox, sz + oz) && paved(sx + ox + 1, sz + oz) && paved(sx + ox, sz + oz + 1) && paved(sx + ox + 1, sz + oz + 1);
                    if (!broad) continue;
                    uint16_t bit = static_cast<uint16_t>(1u << ((sz % kSub) * kSub + (sx % kSub)));
                    uint64_t cell = key(w.x0 / kSub + sx / kSub, w.z0 / kSub + sz / kSub);
                    uint8_t f = samples[static_cast<size_t>(sz) * w.nx + sx];
                    cells[cell] |= bit;
                    if (f & (kTrack | kField)) soft[cell] |= bit;
                    if (f & kHouse) walled[cell] |= bit;
                }
        }
        {
            std::unordered_map<uint64_t, int> grouped;
            std::vector<uint64_t> stack, members, drop;
            grouped.reserve(cells.size());
            for (const auto& cell : cells) {
                if (!grouped.emplace(cell.first, 1).second) continue;
                members.clear();
                stack.assign(1, cell.first);
                int32_t min_x = INT32_MAX, min_z = INT32_MAX, max_x = INT32_MIN, max_z = INT32_MIN;
                while (!stack.empty()) {
                    uint64_t at = stack.back();
                    stack.pop_back();
                    members.push_back(at);
                    int32_t gx = static_cast<int32_t>(at >> 32), gz = static_cast<int32_t>(at & 0xffffffffu);
                    min_x = std::min(min_x, gx), max_x = std::max(max_x, gx), min_z = std::min(min_z, gz), max_z = std::max(max_z, gz);
                    uint16_t here = cells[at];
                    for (const auto& step : kSteps) {
                        auto to = cells.find(key(gx + step[0], gz + step[1]));
                        if (to == cells.end() || grouped.count(to->first) || !touch(here, to->second, step[0], step[1])) continue;
                        grouped.emplace(to->first, 1);
                        stack.push_back(to->first);
                    }
                }
                if (members.size() < kBlobCells && std::hypot(double(max_x - min_x + 1), double(max_z - min_z + 1)) * kCell < kBlobSpan) {
                    drop.insert(drop.end(), members.begin(), members.end());
                    if (members.size() >= kHouseCells) houses_.push_back(key((min_x + max_x) / 2, (min_z + max_z) / 2));
                }
            }
            for (uint64_t gone : drop) cells.erase(gone);
        }
        auto ones = [](uint16_t v) {
            int n = 0;
            for (; v; v = static_cast<uint16_t>(v & (v - 1))) ++n;
            return n;
        };
        {
            auto full = [&](int32_t gx, int32_t gz) {
                auto found = cells.find(key(gx, gz));
                return found != cells.end() && ones(found->second) >= 12;
            };
            yard_.clear();
            std::unordered_set<uint64_t> middles;
            for (const auto& cell : cells) {
                int32_t gx = static_cast<int32_t>(cell.first >> 32), gz = static_cast<int32_t>(cell.first & 0xffffffffu);
                bool deep = full(gx, gz) && full(gx - kYardDeep, gz) && full(gx + kYardDeep, gz) && full(gx, gz - kYardDeep) && full(gx, gz + kYardDeep);
                for (int dz = -kYardDeep; deep && dz <= kYardDeep; ++dz)
                    for (int dx = -kYardDeep; deep && dx <= kYardDeep; ++dx)
                        if (dx * dx + dz * dz <= kYardDeep * kYardDeep + 1) deep = full(gx + dx, gz + dz);
                if (deep) middles.insert(cell.first);
            }
            std::vector<uint64_t> group;
            while (!middles.empty()) {
                group.assign(1, *middles.begin());
                middles.erase(middles.begin());
                for (size_t head = 0; head < group.size(); ++head) {
                    int32_t gx = static_cast<int32_t>(group[head] >> 32), gz = static_cast<int32_t>(group[head] & 0xffffffffu);
                    for (int dz = -2; dz <= 2; ++dz)
                        for (int dx = -2; dx <= 2; ++dx)
                            if (middles.erase(key(gx + dx, gz + dz))) group.push_back(key(gx + dx, gz + dz));
                }
                if (group.size() < kYardLeast) continue;
                for (uint64_t at : group) {
                    int32_t gx = static_cast<int32_t>(at >> 32), gz = static_cast<int32_t>(at & 0xffffffffu);
                    for (int dz = -kYardRim; dz <= kYardRim; ++dz)
                        for (int dx = -kYardRim; dx <= kYardRim; ++dx)
                            if (dx * dx + dz * dz <= kYardRim * kYardRim + 2) yard_.insert(key(gx + dx, gz + dz));
                }
            }
        }
        for (auto it = cells.begin(); it != cells.end();) {
            auto wall = walled.find(it->first);
            if (wall != walled.end() && (it->second & wall->second)) {
                ++housed_;
                it->second = static_cast<uint16_t>(it->second & ~wall->second);
            }
            if (!it->second) {
                it = cells.erase(it);
                continue;
            }
            auto mud = soft.find(it->first);
            if (mud != soft.end() && ones(static_cast<uint16_t>(it->second & mud->second)) * 2 >= ones(it->second)) dirt_.insert(it->first);
            ++it;
        }
        roads_ = cells.size();
        std::vector<uint64_t> ends;
        std::vector<float> out_x, out_z;
        const int side = kEndLook * 2 + 1;
        std::vector<uint16_t> window(static_cast<size_t>(side) * side);
        std::vector<uint8_t> met(window.size()), loose;
        std::vector<int> reached;
        for (const auto& cell : cells) {
            int32_t gx = static_cast<int32_t>(cell.first >> 32), gz = static_cast<int32_t>(cell.first & 0xffffffffu);
            for (int dz = -kEndLook; dz <= kEndLook; ++dz)
                for (int dx = -kEndLook; dx <= kEndLook; ++dx) {
                    auto there = cells.find(key(gx + dx, gz + dz));
                    window[static_cast<size_t>(dz + kEndLook) * side + (dx + kEndLook)] = there == cells.end() ? uint16_t(0) : there->second;
                }
            for (int firm = 0; firm < 2; ++firm) {
                int around = 0;
                double sx = 0, sz = 0;
                std::fill(met.begin(), met.end(), uint8_t(0));
                reached.assign(1, kEndLook * side + kEndLook);
                met[static_cast<size_t>(reached[0])] = 1;
                for (size_t head = 0; head < reached.size(); ++head) {
                    int wx = reached[head] % side, wz = reached[head] / side;
                    for (const auto& step : kSteps) {
                        int nx = wx + step[0], nz = wz + step[1];
                        if (nx < 0 || nz < 0 || nx >= side || nz >= side) continue;
                        size_t onto = static_cast<size_t>(nz) * side + nx;
                        if (met[onto] || !window[onto] || (firm && !touch(window[static_cast<size_t>(reached[head])], window[onto], step[0], step[1]))) continue;
                        met[onto] = 1;
                        reached.push_back(nz * side + nx);
                        sx += nx - kEndLook, sz += nz - kEndLook;
                        ++around;
                    }
                }
                if (around == 0 || around > kEndMost || std::hypot(sx, sz) < kEndLean * around) continue;
                ends.push_back(cell.first);
                out_x.push_back(static_cast<float>(-sx / std::hypot(sx, sz)));
                out_z.push_back(static_cast<float>(-sz / std::hypot(sx, sz)));
                loose.push_back(static_cast<uint8_t>(firm));
                break;
            }
        }
        auto paved = [&](double x, double z) {
            int32_t sx = static_cast<int32_t>(std::floor(x / kFine)), sz = static_cast<int32_t>(std::floor(z / kFine));
            int32_t gx = static_cast<int32_t>(std::floor(double(sx) / kSub)), gz = static_cast<int32_t>(std::floor(double(sz) / kSub));
            auto found = cells.find(key(gx, gz));
            return found != cells.end() && ((found->second >> ((sz - gz * kSub) * kSub + (sx - gx * kSub))) & 1);
        };
        auto wide_at = [&](double x, double z, double dx, double dz) {
            double width = 0;
            for (int turn = -1; turn <= 1; turn += 2)
                for (double t = turn < 0 ? 1.0 : 0.0; t <= kEndWide; t += 1.0) {
                    if (!paved(x - dz * t * turn, z + dx * t * turn) && !paved(x - dz * (t + 1.0) * turn, z + dx * (t + 1.0) * turn)) break;
                    width += 1.0;
                }
            return width;
        };
        auto runs_on = [&](double x, double z, double dx, double dz) {
            for (double angle : {0.0, 0.15, -0.15, 0.3, -0.3, 0.45, -0.45}) {
                double ux = dx * std::cos(angle) - dz * std::sin(angle), uz = dx * std::sin(angle) + dz * std::cos(angle);
                bool all = true;
                for (double t = 2.0; all && t <= kSlitRun; t += 1.0) all = paved(x + ux * t, z + uz * t);
                if (all && wide_at(x + ux * 10.0, z + uz * 10.0, ux, uz) <= kEndWide && wide_at(x + ux * 17.0, z + uz * 17.0, ux, uz) <= kEndWide) return true;
            }
            return false;
        };
        ends_ = 0;
        crossed_.clear();
        for (size_t e = 0; e < ends.size(); ++e) {
            double cx = (static_cast<int32_t>(ends[e] >> 32) + 0.5) * kCell, cz = (static_cast<int32_t>(ends[e] & 0xffffffffu) + 0.5) * kCell;
            double ox = out_x[e], oz = out_z[e];
            double back = paved(cx - ox * kEndBack, cz - oz * kEndBack) ? kEndBack : kEndBack * 0.5;
            double bx = cx - ox * back, bz = cz - oz * back, width = 0;
            for (int turn = -1; turn <= 1; turn += 2)
                for (double t = turn < 0 ? 1.0 : 0.0; t <= kEndWide; t += 1.0) {
                    if (!paved(bx - oz * t * turn, bz + ox * t * turn) && !paved(bx - oz * (t + 1.0) * turn, bz + ox * (t + 1.0) * turn)) break;
                    width += 1.0;
                }
            if (width > kEndWide) continue;
            for (double angle : {0.0, 0.35, -0.35, 0.7, -0.7}) {
                double dx = ox * std::cos(angle) - oz * std::sin(angle), dz = ox * std::sin(angle) + oz * std::cos(angle);
                double left = -1, hit = -1;
                bool straight = false;
                for (double t = 1.0; t <= kEndAhead && !straight; t += 1.0) {
                    bool on = paved(cx + dx * t, cz + dz * t);
                    if (!on && left < 0) left = t;
                    if (!on || left < 0) continue;
                    if (hit < 0) hit = t;
                    if (t - left > kSlitMost) break;
                    straight = runs_on(cx + dx * (left - 1.0), cz + dz * (left - 1.0), -dx, -dz) && runs_on(cx + dx * t, cz + dz * t, dx, dz);
                    if (straight) hit = t;
                }
                if (hit < 0 || (loose[e] && !straight)) continue;
                int32_t lx = static_cast<int32_t>(ends[e] >> 32), lz = static_cast<int32_t>(ends[e] & 0xffffffffu);
                for (double t = left - 1.0; t <= hit; t += 0.5) {
                    int32_t hx = static_cast<int32_t>(std::floor((cx + dx * t) / kCell)), hz = static_cast<int32_t>(std::floor((cz + dz * t) / kCell));
                    cells.emplace(key(hx, hz), static_cast<uint16_t>(0));
                    for (int k = 0; straight && k < 8; ++k) {
                        if (hx - lx == kSteps[k][0] && hz - lz == kSteps[k][1]) crossed_[key(lx, lz)] |= static_cast<uint8_t>(1u << k);
                        if (lx - hx == kSteps[k][0] && lz - hz == kSteps[k][1]) crossed_[key(hx, hz)] |= static_cast<uint8_t>(1u << k);
                    }
                    lx = hx, lz = hz;
                }
                ++ends_;
                break;
            }
        }

        std::unordered_map<uint64_t, std::vector<uint32_t>> buckets;
        size_t triangles = ground.tri.size() / 9;
        for (size_t t = 0; t < triangles; ++t) {
            const float* p = &ground.tri[t * 9];
            double min_x = std::min({p[0], p[3], p[6]}), max_x = std::max({p[0], p[3], p[6]});
            double min_z = std::min({p[2], p[5], p[8]}), max_z = std::max({p[2], p[5], p[8]});
            int bx0 = static_cast<int>(std::floor(min_x / kBucket)), bx1 = static_cast<int>(std::floor(max_x / kBucket));
            int bz0 = static_cast<int>(std::floor(min_z / kBucket)), bz1 = static_cast<int>(std::floor(max_z / kBucket));
            if ((bx1 - bx0 + 1) * (bz1 - bz0 + 1) > 4096) continue;
            for (int bz = bz0; bz <= bz1; ++bz)
                for (int bx = bx0; bx <= bx1; ++bx) buckets[key(bx, bz)].push_back(static_cast<uint32_t>(t));
        }
        auto heights = [&](double x, double z, std::vector<float>& out) {
            auto found = buckets.find(key(static_cast<int32_t>(std::floor(x / kBucket)), static_cast<int32_t>(std::floor(z / kBucket))));
            if (found == buckets.end()) return;
            for (uint32_t t : found->second) {
                const float* p = &ground.tri[size_t(t) * 9];
                double d = (double(p[5]) - p[8]) * (double(p[0]) - p[6]) + (double(p[6]) - p[3]) * (double(p[2]) - p[8]);
                if (std::fabs(d) < 1e-9) continue;
                double a = ((double(p[5]) - p[8]) * (x - p[6]) + (double(p[6]) - p[3]) * (z - p[8])) / d;
                double b = ((double(p[8]) - p[2]) * (x - p[6]) + (double(p[0]) - p[6]) * (z - p[8])) / d;
                double c = 1.0 - a - b;
                if (a < -1e-6 || b < -1e-6 || c < -1e-6) continue;
                out.push_back(static_cast<float>(a * p[1] + b * p[4] + c * p[7]));
            }
        };

        std::vector<float> ys, level;
        std::vector<std::pair<uint64_t, uint16_t>> ordered(cells.begin(), cells.end());
        std::sort(ordered.begin(), ordered.end(), [](const std::pair<uint64_t, uint16_t>& a, const std::pair<uint64_t, uint16_t>& b) {
            int32_t ax = static_cast<int32_t>(a.first >> 32) >> 3, bx = static_cast<int32_t>(b.first >> 32) >> 3;
            int32_t az = static_cast<int32_t>(a.first & 0xffffffffu) >> 3, bz = static_cast<int32_t>(b.first & 0xffffffffu) >> 3;
            if (az != bz) return az < bz;
            if (ax != bx) return ax < bx;
            return a.first < b.first;
        });
        for (const auto& cell : ordered) {
            int32_t gx = static_cast<int32_t>(cell.first >> 32), gz = static_cast<int32_t>(cell.first & 0xffffffffu);
            ys.clear();
            int taken = 0;
            for (int bit : kSampleOrder) {
                if (!((cell.second >> bit) & 1)) continue;
                heights((gx * kSub + bit % kSub + 0.5) * kFine, (gz * kSub + bit / kSub + 0.5) * kFine, ys);
                if (++taken == 4) break;
            }
            if (!cell.second) heights((gx + 0.5) * kCell, (gz + 0.5) * kCell, ys);
            std::sort(ys.begin(), ys.end());
            level.clear();
            for (size_t i = 0; i < ys.size();) {
                size_t j = i;
                double sum = 0;
                while (j < ys.size() && (j == i || ys[j] - ys[j - 1] <= kLevelGap)) sum += ys[j++];
                level.push_back(static_cast<float>(sum / double(j - i)));
                i = j;
            }
            if (level.empty()) level.push_back(NAN);
            else ++measured_;
            if (level.size() > 6) level.resize(6);
            if (level.size() > 1) ++stacked_;
            int32_t first = static_cast<int32_t>(gx_.size());
            index_.emplace(cell.first, first);
            for (size_t l = 0; l < level.size(); ++l) {
                float y = level[l];
                gx_.push_back(gx);
                gz_.push_back(gz);
                y_.push_back(y);
                first_.push_back(first);
                count_.push_back(static_cast<uint8_t>(level.size()));
                mask_.push_back(cell.second);
                weight_.push_back(!cell.second ? kGapWeight : l + 1 < level.size() ? kCoveredWeight : 1.0f);
            }
        }

        size_t n = gx_.size();
        next_.assign(n * 8, -1);
        auto cell_mask = [&](int32_t gx, int32_t gz, int32_t& first) {
            auto found = index_.find(key(gx, gz));
            first = found == index_.end() ? -1 : found->second;
            return first < 0 ? static_cast<uint16_t>(0) : mask_[static_cast<size_t>(first)];
        };
        for (size_t id = 0; id < n; ++id) {
            bool inner = true;
            auto over = crossed_.find(key(gx_[id], gz_[id]));
            uint8_t across_gap = over == crossed_.end() ? uint8_t(0) : over->second;
            for (int k = 0; k < 8; ++k) {
                int dx = kSteps[k][0], dz = kSteps[k][1];
                int32_t to = -1;
                uint16_t other = cell_mask(gx_[id] + dx, gz_[id] + dz, to);
                if (to < 0) {
                    inner = false;
                    continue;
                }
                bool joined = !mask_[id] || !other || ((across_gap >> k) & 1) || touch(mask_[id], other, dx, dz);
                size_t mine = static_cast<size_t>(first_[id]), top = mine + count_[id];
                if (!joined && id + 1 >= top) continue;
                double limit = kClimb * (k < 4 ? 1.0 : 1.41421356), best = 1e30;
                auto rise = [&](size_t from, size_t onto) {
                    return std::isfinite(y_[from]) && std::isfinite(y_[onto]) ? std::fabs(double(y_[onto]) - y_[from]) : 0.0;
                };
                for (int l = 0; l < count_[to]; ++l) {
                    if (!joined && (l + 1 >= count_[to] || !std::isfinite(y_[id]) || !std::isfinite(y_[static_cast<size_t>(to) + l]))) continue;
                    size_t onto = static_cast<size_t>(to) + l;
                    double r = rise(id, onto);
                    if (r > limit || r >= best) continue;
                    bool pinched = false;
                    for (size_t above = id + 1; above < top && !pinched; ++above) pinched = rise(above, onto) <= limit;
                    for (size_t above = onto + 1; above < static_cast<size_t>(to) + count_[to] && !pinched; ++above) pinched = rise(id, above) <= limit;
                    if (pinched) continue;
                    best = r;
                    next_[id * 8 + k] = static_cast<int32_t>(onto);
                }
            }
            if (!inner && mask_[id] && weight_[id] < kEdgeWeight) weight_[id] = kEdgeWeight;
        }

        std::unordered_map<uint64_t, int32_t> depth;
        std::vector<uint64_t> queue;
        depth.reserve(cells.size() * 2);
        auto inward = [&](bool alone, std::vector<float>& to_x, std::vector<float>& to_z) {
            depth.clear();
            queue.clear();
            for (const auto& cell : cells) {
                depth.emplace(cell.first, 0);
                int32_t gx = static_cast<int32_t>(cell.first >> 32), gz = static_cast<int32_t>(cell.first & 0xffffffffu);
                if (!alone)
                    for (const auto& step : kSteps) depth.emplace(key(gx + step[0], gz + step[1]), 0);
            }
            for (auto& cell : depth) {
                int32_t gx = static_cast<int32_t>(cell.first >> 32), gz = static_cast<int32_t>(cell.first & 0xffffffffu);
                bool rim = false;
                for (int k = 0; k < 4 && !rim; ++k) rim = !depth.count(key(gx + kSteps[k][0], gz + kSteps[k][1]));
                if (!rim) continue;
                cell.second = 1;
                queue.push_back(cell.first);
            }
            for (size_t head = 0; head < queue.size(); ++head) {
                int32_t gx = static_cast<int32_t>(queue[head] >> 32), gz = static_cast<int32_t>(queue[head] & 0xffffffffu);
                int32_t here = depth[queue[head]];
                for (int k = 0; k < 4; ++k) {
                    auto found = depth.find(key(gx + kSteps[k][0], gz + kSteps[k][1]));
                    if (found == depth.end() || found->second != 0) continue;
                    found->second = here + 1;
                    queue.push_back(found->first);
                }
            }
            to_x.assign(n, 0.0f);
            to_z.assign(n, 0.0f);
            for (size_t id = 0; id < n; ++id) {
                if (first_[id] != static_cast<int32_t>(id)) {
                    to_x[id] = to_x[first_[id]];
                    to_z[id] = to_z[first_[id]];
                    continue;
                }
                int32_t here = depth[key(gx_[id], gz_[id])];
                double sx = 0, sz = 0;
                for (int k = 0; k < 8; ++k) {
                    auto found = depth.find(key(gx_[id] + kSteps[k][0], gz_[id] + kSteps[k][1]));
                    double rise = (found == depth.end() ? 0 : found->second) - here;
                    double len = k < 4 ? 1.0 : 1.41421356;
                    sx += rise * kSteps[k][0] / len;
                    sz += rise * kSteps[k][1] / len;
                }
                double len = std::hypot(sx, sz);
                if (len < 0.5) continue;
                to_x[id] = static_cast<float>(sx / len);
                to_z[id] = static_cast<float>(sz / len);
            }
        };
        inward(false, in_x_, in_z_);
        inward(true, own_x_, own_z_);

        bore(bores(tiles), false);
        bore(twins(tiles, false), false);
        bore(twins(tiles, true), true);
        part_.assign(n, -1);
        std::vector<int32_t> back_first(n + 1, 0), back_list;
        for (size_t id = 0; id < n; ++id)
            for (int k = 0; k < 8; ++k)
                if (next_[id * 8 + k] >= 0) ++back_first[static_cast<size_t>(next_[id * 8 + k]) + 1];
        for (size_t id = 0; id < n; ++id) back_first[id + 1] += back_first[id];
        back_list.assign(static_cast<size_t>(back_first[n]), -1);
        std::vector<int32_t> fill_at(back_first.begin(), back_first.end() - 1);
        for (size_t id = 0; id < n; ++id)
            for (int k = 0; k < 8; ++k)
                if (next_[id * 8 + k] >= 0) back_list[static_cast<size_t>(fill_at[next_[id * 8 + k]]++)] = static_cast<int32_t>(id);
        std::vector<int32_t> stack;
        for (size_t id = 0; id < n; ++id) {
            if (part_[id] >= 0) continue;
            part_[id] = parts_;
            stack.push_back(static_cast<int32_t>(id));
            while (!stack.empty()) {
                int32_t at = stack.back();
                stack.pop_back();
                auto visit = [&](int32_t to) {
                    if (to < 0 || part_[to] >= 0) return;
                    part_[to] = parts_;
                    stack.push_back(to);
                };
                for (int k = 0; k < 8; ++k) visit(next_[static_cast<size_t>(at) * 8 + k]);
                if (jump_[static_cast<size_t>(at)] >= 0) {
                    const Jump& jump = jumps_[static_cast<size_t>(jump_[static_cast<size_t>(at)])];
                    visit(jump.a);
                    visit(jump.b);
                }
                for (int32_t i = back_first[at]; i < back_first[static_cast<size_t>(at) + 1]; ++i) visit(back_list[static_cast<size_t>(i)]);
            }
            ++parts_;
        }
        std::vector<size_t> sizes(static_cast<size_t>(parts_), 0);
        for (size_t id = 0; id < n; ++id) ++sizes[static_cast<size_t>(part_[id])];
        shut_.assign(n, 0);
        for (size_t id = 0; id < n; ++id) {
            size_t top = static_cast<size_t>(first_[id]) + count_[id] - 1;
            bool small = sizes[static_cast<size_t>(part_[id])] < kBlobCells;
            bool roofed = id != top && std::isfinite(y_[top]) && sizes[static_cast<size_t>(part_[top])] < kBlobCells;
            if (small) shut_[id] = 1;
            else if (roofed) {
                shut_[id] = 2;
                weight_[id] = kRoofedWeight;
            }
        }
        for (Jump& jump : jumps_) {
            double last = y_[static_cast<size_t>(jump.a)];
            for (size_t k = 0; k + 1 < jump.line.size(); k += 2) {
                ys.clear();
                heights(jump.line[k] + 0.03, jump.line[k + 1] + 0.03, ys);
                double best = NAN;
                for (float h : ys)
                    if (!std::isfinite(best) || std::fabs(h - last) < std::fabs(best - last)) best = h;
                if (std::isfinite(best) && (!std::isfinite(last) || std::fabs(best - last) < kInsideLow)) last = best;
                jump.floor.push_back(static_cast<float>(last));
            }
        }
        open_tunnels();
        for (size_t id = 0; id < n; ++id)
            if (shut_[id]) ++closed_;
        slim_.assign(n, 0);
        divide();
        for (size_t id = 0; id < n; ++id) {
            if (one_way_[id] || own_x_[id] * in_x_[id] + own_z_[id] * in_z_[id] > 0.9f || slim(id)) continue;
            own_x_[id] = in_x_[id];
            own_z_[id] = in_z_[id];
        }
        for (size_t id = 0; id < n; ++id)
            if (one_way_[id] && dirt_.count(key(gx_[id], gz_[id]))) one_way_[id] = 0;
        speeds();
        rings();
        seen_.assign(n, 0);
        cost_.assign(n, 0.0f);
        from_.assign(n, -1);
        stamp_ = 0;
    }

    int nearest(double x, double z, int part, double y = NAN) const
    {
        int cx = static_cast<int>(std::floor(x / kCell)), cz = static_cast<int>(std::floor(z / kCell));
        int best = -1;
        double best_d = 1e30;
        auto look = [&](int gx, int gz) {
            auto found = index_.find(key(gx, gz));
            if (found == index_.end() || !mask_[static_cast<size_t>(found->second)]) return;
            double d = std::hypot((gx + 0.5) * kCell - x, (gz + 0.5) * kCell - z);
            if (d >= best_d) return;
            int pick = -1;
            double off = 1e30;
            for (int l = 0; l < count_[found->second]; ++l) {
                int node = found->second + l;
                if (part >= 0 && part_[node] != part) continue;
                double away = std::isfinite(y) && std::isfinite(y_[node]) ? std::fabs(y - y_[node]) : -double(l);
                if (away < off) off = away, pick = node;
            }
            if (pick < 0) return;
            best_d = d;
            best = pick;
        };
        for (int r = 0; r <= kReach; ++r) {
            if (best >= 0 && (r - 1) * kCell > best_d) break;
            if (r == 0) {
                look(cx, cz);
                continue;
            }
            for (int d = -r; d <= r; ++d) {
                look(cx + d, cz - r);
                look(cx + d, cz + r);
            }
            for (int d = -r + 1; d < r; ++d) {
                look(cx - r, cz + d);
                look(cx + r, cz + d);
            }
        }
        return best;
    }

    bool path(int start, int goal, std::vector<int>& out)
    {
        out.clear();
        size_t n = gx_.size();
        if (start < 0 || goal < 0 || static_cast<size_t>(start) >= n || static_cast<size_t>(goal) >= n) return false;
        if (++stamp_ == 0) {
            std::fill(seen_.begin(), seen_.end(), 0u);
            stamp_ = 1;
        }
        int32_t goal_cell = first_[goal];
        auto ahead = [&](int node) {
            return static_cast<float>(std::hypot(double(gx_[node]) - gx_[goal], double(gz_[node]) - gz_[goal]) * kCell);
        };
        using Entry = std::pair<float, int>;
        std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
        seen_[start] = stamp_;
        cost_[start] = 0.0f;
        from_[start] = -1;
        open.push(Entry(ahead(start), start));
        int reached = -1;
        while (!open.empty()) {
            Entry top = open.top();
            open.pop();
            int at = top.second;
            if (first_[at] == goal_cell) {
                reached = at;
                break;
            }
            if (top.first > cost_[at] + ahead(at) + 0.01f) continue;
            for (int k = 0; k < 8; ++k) {
                int to = next_[static_cast<size_t>(at) * 8 + k];
                if (to < 0 || shut_[static_cast<size_t>(to)] == 1) continue;
                float len = k < 4 ? 1.0f : 1.41421356f;
                bool divided = one_way_[static_cast<size_t>(to)] != 0;
                if (divided && one_way_[static_cast<size_t>(at)] && !((solid_[static_cast<size_t>(at)] >> k) & 1) && way_x_[at] * way_x_[to] + way_z_[at] * way_z_[to] < -0.5f) continue;
                float ix = divided ? way_x_[to] : own_x_[to], iz = divided ? way_z_[to] : own_z_[to];
                float to_the_right = (ix * kSteps[k][1] - iz * kSteps[k][0]) / len;
                float step = len * static_cast<float>(kCell) * 0.5f * (weight_[at] * pace_[at] + weight_[to] * pace_[to]) * (to_the_right > 0.35f ? (divided ? kWrongWay : kWrongSide) : 1.0f);
                float c = cost_[at] + step;
                if (seen_[to] == stamp_ && c >= cost_[to]) continue;
                seen_[to] = stamp_;
                cost_[to] = c;
                from_[to] = at;
                open.push(Entry(c + ahead(to), to));
            }
            int32_t hop = jump_.empty() ? -1 : jump_[static_cast<size_t>(at)];
            if (hop < 0) continue;
            const Jump& jump = jumps_[static_cast<size_t>(hop)];
            if (jump.one && jump.a != at) continue;
            int to = jump.a == at ? jump.b : jump.a;
            float c = cost_[at] + jump.metres * pace_[to];
            if (shut_[static_cast<size_t>(to)] == 1 || (seen_[to] == stamp_ && c >= cost_[to])) continue;
            seen_[to] = stamp_;
            cost_[to] = c;
            from_[to] = at;
            open.push(Entry(c + ahead(to), to));
        }
        if (reached < 0) return false;
        for (int at = reached; at >= 0; at = from_[at]) out.push_back(at);
        std::reverse(out.begin(), out.end());
        return true;
    }

    void spots(double x, double z, double y, std::unordered_map<int, std::pair<int, double>>& out, int reach = kReach, int stride = 1) const
    {
        out.clear();
        int cx = static_cast<int>(std::floor(x / kCell)), cz = static_cast<int>(std::floor(z / kCell));
        for (int gz = cz - reach; gz <= cz + reach; gz += stride)
            for (int gx = cx - reach; gx <= cx + reach; gx += stride) {
                auto found = index_.find(key(gx, gz));
                if (found == index_.end() || !mask_[static_cast<size_t>(found->second)]) continue;
                double flat = std::hypot((gx + 0.5) * kCell - x, (gz + 0.5) * kCell - z);
                if (flat > reach * kCell) continue;
                int count = count_[static_cast<size_t>(found->second)];
                for (int l = 0; l < count; ++l) {
                    int node = found->second + l;
                    if (shut_[static_cast<size_t>(node)]) continue;
                    double off = std::isfinite(y) && std::isfinite(y_[static_cast<size_t>(node)]) ? std::min(std::fabs(y - y_[static_cast<size_t>(node)]), 50.0) * 4.0
                                                                                                 : (count - 1 - l) * 0.01;
                    auto slot = out.find(part_[static_cast<size_t>(node)]);
                    if (slot == out.end()) out.emplace(part_[static_cast<size_t>(node)], std::make_pair(node, flat + off));
                    else if (flat + off < slot->second.second) slot->second = std::make_pair(node, flat + off);
                }
            }
    }

    bool beside(double x, double z, bool open) const
    {
        int cx = static_cast<int>(std::floor(x / kCell)), cz = static_cast<int>(std::floor(z / kCell));
        for (int gz = cz - 2; gz <= cz + 2; ++gz)
            for (int gx = cx - 2; gx <= cx + 2; ++gx) {
                auto found = index_.find(key(gx, gz));
                if (found != index_.end() && mask_[static_cast<size_t>(found->second)] && !(open && shut_[static_cast<size_t>(found->second)]) && std::hypot((gx + 0.5) * kCell - x, (gz + 0.5) * kCell - z) <= kLeadFrom) return true;
            }
        return false;
    }

    void straighten(const std::vector<int>& nodes, std::vector<double>& x, std::vector<double>& z, std::vector<double>& wide, std::vector<uint8_t>& straight) const
    {
        size_t n = nodes.size();
        auto stacked = [&](size_t i) { return count_[static_cast<size_t>(nodes[i])] > 1 && !one_way_[static_cast<size_t>(nodes[i])]; };
        for (size_t i = 1; i + 1 < n;) {
            if (!stacked(i)) {
                ++i;
                continue;
            }
            size_t end = i;
            while (end < n && stacked(end)) ++end;
            size_t from = i;
            i = end;
            if (end >= n || end - from < kUnderLeast) continue;
            auto plain = [&](size_t k) { return count_[static_cast<size_t>(nodes[k])] == 1; };
            size_t begin = from, stop = end;
            for (size_t out = kUnderOut + 1; out-- > 0;) {
                size_t a = begin - 1, b = stop;
                for (size_t k = 0; k < out && a > 0 && plain(a) && plain(a - 1); ++k) --a;
                for (size_t k = 0; k < out && b + 1 < n && plain(b) && plain(b + 1); ++k) ++b;
                from = a + 1, end = b;
                double most = 0;
                double dx = x[b] - x[a], dz = z[b] - z[a], d = std::hypot(dx, dz);
                bool good = d > 1.0;
                for (size_t k = from; good && k < end; ++k) most = std::max(most, std::fabs((x[k] - x[a]) * dz - (z[k] - z[a]) * dx) / d);
                good = good && most <= kUnderOff;
                int hole = 0, holes = 0;
                for (double t = 0; good && t <= d; t += 1.0) {
                    hole = road_at(x[a] + dx * t / d, z[a] + dz * t / d) ? 0 : hole + 1;
                    holes += hole > 0 ? 1 : 0;
                    good = hole <= kUnderHole;
                }
                good = good && holes * 4.0 <= d;
                if (!good) continue;
                std::vector<double> near_by;
                for (size_t k = a >= 9 ? a - 9 : 0; k <= a; ++k) near_by.push_back(wide[k]);
                for (size_t k = b; k < std::min(n, b + 10); ++k) near_by.push_back(wide[k]);
                std::nth_element(near_by.begin(), near_by.begin() + static_cast<std::ptrdiff_t>(near_by.size() / 2), near_by.end());
                for (size_t k = from; k < end; ++k) {
                    double t = double(k - a) / double(b - a);
                    x[k] = x[a] + dx * t, z[k] = z[a] + dz * t;
                    wide[k] = near_by[near_by.size() / 2];
                    straight[k] = 1;
                }
                break;
            }
        }
    }

    void trace(const std::vector<int>& nodes, std::vector<float>& xz, std::vector<float>& half)
    {
        size_t n = nodes.size();
        std::vector<double> x(n), z(n);
        for (size_t i = 0; i < n; ++i) where(nodes[i], x[i], z[i]);
        if (n > 4) smooth(x, z);

        std::vector<double> wide(n, 3.5);
        for (int pass = 0; pass < kSettle; ++pass) {
        std::vector<double> shift(n, 0.0), rx(n, 0.0), rz(n, 0.0);
        std::vector<uint8_t> known(n, 0), lane(n, 0);
        std::vector<double> to_left(n, 0.0), to_right(n, 0.0);
        for (size_t i = 0; i < n; ++i) {
            size_t a = i >= 2 ? i - 2 : 0, b = std::min(i + 2, n - 1);
            double dx = x[b] - x[a], dz = z[b] - z[a], len = std::hypot(dx, dz);
            if (len < 0.5) continue;
            rx[i] = dz / len;
            rz[i] = -dx / len;
            double left = 0, right = 0;
            if (one_way_[static_cast<size_t>(nodes[i])]) {
                double y = y_[static_cast<size_t>(nodes[i])];
                double moved = 0;
                bool on = open_at(x[i], z[i], y);
                for (int k = 1; !on && k <= 2 * kLaneNudge; ++k) {
                    moved = ((k + 1) / 2) * kLaneStep * (k % 2 ? 1.0 : -1.0);
                    on = open_at(x[i] + rx[i] * moved, z[i] + rz[i] * moved, y);
                }
                if (!on) continue;
                double sx = x[i] + rx[i] * moved, sz = z[i] + rz[i] * moved;
                if (!lane_edge(sx, sz, -rx[i], -rz[i], left, y, -rz[i], rx[i]) || !lane_edge(sx, sz, rx[i], rz[i], right, y, -rz[i], rx[i])) continue;
                if (left + right > kWidest) continue;
                to_left[i] = left + moved, to_right[i] = right - moved;
                lane[i] = 1;
                continue;
            }
            if (count_[nodes[i]] > 1) continue;
            double moved = 0;
            bool on = open_at(x[i], z[i]);
            for (int k = 1; !on && k <= 2 * kLaneNudge; ++k) {
                moved = ((k + 1) / 2) * kLaneStep * (k % 2 ? 1.0 : -1.0);
                on = open_at(x[i] + rx[i] * moved, z[i] + rz[i] * moved);
            }
            if (!on) continue;
            double sx = x[i] + rx[i] * moved, sz = z[i] + rz[i] * moved;
            if (!across(sx, sz, -rx[i], -rz[i], left) || !across(sx, sz, rx[i], rz[i], right)) continue;
            left += moved, right -= moved;
            double width = left + right, middle = (right - left) * 0.5;
            if (width > kWidest) continue;
            shift[i] = width <= kNarrow ? middle : middle + width * 0.25;
            wide[i] = std::clamp(width <= kNarrow ? width * 0.5 : width * 0.25, kThinnest, kThickest);
            known[i] = 1;
        }
        std::vector<size_t> lanes;
        for (size_t i = 0; i < n; ++i)
            if (lane[i]) lanes.push_back(i);
        size_t m = lanes.size();
        std::vector<double> own(m);
        std::vector<uint8_t> fresh(m, 0), keep_left(m, 0), leap(m, 0);
        for (size_t j = 0; j < m; ++j) {
            size_t i = lanes[j];
            own[j] = to_left[i] + to_right[i];
            fresh[j] = j == 0 || i - lanes[j - 1] > static_cast<size_t>(kLaneBreak);
            if (fresh[j]) continue;
            size_t h = lanes[j - 1];
            double ax = x[h] - rx[h] * to_left[h], az = z[h] - rz[h] * to_left[h], bx = x[i] - rx[i] * to_left[i], bz = z[i] - rz[i] * to_left[i];
            leap[j] = std::hypot(bx - ax, bz - az) > double(i - h) * kCell + kLaneLeap;
        }
        std::vector<double> full(own);
        std::vector<uint8_t> quick(m, 0);
        bool fast = false;
        for (size_t j = 1; j < m; ++j) {
            if (fresh[j]) {
                fast = false;
                continue;
            }
            if (leap[j]) {
                bool lasts = j + kLaneLast <= m;
                for (size_t k = 0; lasts && k < static_cast<size_t>(kLaneLast); ++k) lasts = (k == 0 || !fresh[j + k]) && full[j + k] > own[j - 1] + kLaneMore;
                if (lasts) fast = true;
            }
            double grow = fast ? kLaneFast : kLaneGrow;
            if (own[j] > own[j - 1] + grow) own[j] = own[j - 1] + grow, quick[j] = fast;
            else fast = false;
        }
        fast = false;
        for (size_t j = m; j-- > 1;) {
            if (fresh[j]) {
                fast = false;
                continue;
            }
            if (leap[j]) {
                bool lasts = j >= static_cast<size_t>(kLaneLast);
                for (size_t k = 0; lasts && k < static_cast<size_t>(kLaneLast); ++k) lasts = !fresh[j - k] && full[j - 1 - k] > own[j] + kLaneMore;
                if (lasts) fast = true;
            }
            double grow = fast ? kLaneFast : kLaneGrow;
            if (own[j - 1] > own[j] + grow) own[j - 1] = own[j] + grow, quick[j - 1] = fast;
            else fast = false;
        }
        for (size_t j = 0; j < m; ++j) {
            if (!bulges(to_left[lanes[j]] + to_right[lanes[j]], own[j])) continue;
            size_t end = j;
            bool steady = !fresh[j];
            while (end < m && (end == j || !fresh[end]) && bulges(to_left[lanes[end]] + to_right[lanes[end]], own[end])) {
                if (leap[end] || quick[end]) steady = false;
                ++end;
            }
            if (end < m && !fresh[end]) steady = steady && !leap[end];
            if (steady)
                for (size_t k = j; k < end; ++k) keep_left[k] = 1;
            j = end - 1;
        }
        for (size_t j = 0; j < m; ++j) {
            size_t i = lanes[j];
            shift[i] = keep_left[j] ? own[j] * 0.5 - to_left[i] : to_right[i] - own[j] * 0.5;
            wide[i] = std::clamp(own[j] * 0.5, kThinnest, kThickest);
            known[i] = 1;
        }
        bool any = false;
        for (size_t i = 0; i < n; ++i) any = any || known[i];
        if (any) {
            for (size_t i = 1; i < n; ++i)
                if (!known[i] && known[i - 1]) shift[i] = shift[i - 1], wide[i] = wide[i - 1], known[i] = 2;
            for (size_t i = n - 1; i-- > 0;)
                if (!known[i] && known[i + 1]) shift[i] = shift[i + 1], wide[i] = wide[i + 1], known[i] = 2;
            std::vector<double> ms(shift), mw(wide), window;
            const size_t reach = 4;
            for (size_t i = 0; i < n; ++i) {
                size_t a = i >= reach ? i - reach : 0, b = std::min(i + reach, n - 1);
                window.assign(shift.begin() + a, shift.begin() + b + 1);
                std::nth_element(window.begin(), window.begin() + window.size() / 2, window.end());
                ms[i] = window[window.size() / 2];
                window.assign(wide.begin() + a, wide.begin() + b + 1);
                std::nth_element(window.begin(), window.begin() + window.size() / 2, window.end());
                mw[i] = window[window.size() / 2];
            }
            for (size_t i = 0; i < n; ++i) {
                wide[i] = mw[i];
                double nx = x[i] + rx[i] * ms[i], nz = z[i] + rz[i] * ms[i];
                if (!open_at(nx, nz)) continue;
                x[i] = nx;
                z[i] = nz;
            }
            if (n > 4 && pass + 1 < kSettle) smooth(x, z);
            else if (n > 4) soften(x, z);
        }
        }
        std::vector<uint8_t> straight(n, 0);
        straighten(nodes, x, z, wide, straight);
        bool pulled = false;
        for (size_t i = 0; i < n; ++i) {
            if (straight[i] || !mask_[static_cast<size_t>(nodes[i])] || road_at(x[i], z[i])) continue;
            double least = 1e30, bx = 0, bz = 0;
            for (double dz = -kPullBack; dz <= kPullBack; dz += kFine)
                for (double dx = -kPullBack; dx <= kPullBack; dx += kFine) {
                    double away = std::hypot(dx, dz);
                    if (away >= least || !road_at(x[i] + dx, z[i] + dz)) continue;
                    least = away, bx = dx, bz = dz;
                }
            if (least > kPullBack * 2) continue;
            double more = road_at(x[i] + bx * (1.0 + kFine / least), z[i] + bz * (1.0 + kFine / least)) ? 1.0 + kFine / least : 1.0;
            x[i] += bx * more;
            z[i] += bz * more;
            pulled = true;
        }
        for (int pass = 0; pulled && pass < 2; ++pass) {
            std::vector<double> sx(x), sz(z);
            for (size_t i = 1; i + 1 < n; ++i) {
                double ax = (x[i - 1] + x[i] + x[i + 1]) / 3.0, az = (z[i - 1] + z[i] + z[i + 1]) / 3.0;
                if (mask_[static_cast<size_t>(nodes[i])] && !road_at(ax, az)) continue;
                sx[i] = ax, sz[i] = az;
            }
            x.swap(sx);
            z.swap(sz);
        }
        for (size_t i = 0; i < n; ++i) {
            int32_t on = ring_.empty() ? -1 : ring_[static_cast<size_t>(nodes[i])];
            if (on >= 0) {
                const Round& r = round_[static_cast<size_t>(on)];
                double dx = (gx_[nodes[i]] + 0.5) * kCell - r.x, dz = (gz_[nodes[i]] + 0.5) * kCell - r.z, away = std::hypot(dx, dz), mid = (r.inner + r.outer) * 0.5;
                x[i] = r.x + dx / away * mid;
                z[i] = r.z + dz / away * mid;
                wide[i] = std::clamp((r.outer - r.inner) * 0.5, kThinnest, kThickest);
            }
            if (i % 2 != 0 && i + 1 != n && on < 0) continue;
            xz.push_back(static_cast<float>(x[i]));
            xz.push_back(static_cast<float>(z[i]));
            half.push_back(static_cast<float>(wide[i]));
        }
    }

    bool find(double px, double py, double pz, double tx, double tz, std::vector<float>& xz, std::vector<float>& half, std::vector<int>* through = nullptr)
    {
        xz.clear();
        half.clear();
        if (gx_.empty()) return false;
        std::unordered_map<int, std::pair<int, double>> from, onto;
        int s = -1, d = -1;
        spots(tx, tz, NAN, onto);
        if (onto.empty()) spots(tx, tz, NAN, onto, kFarReach, 2);
        for (int wider = 0; wider < 2 && s < 0; ++wider) {
            spots(px, pz, py, from, wider ? kFarReach : kReach, wider ? 2 : 1);
            double best = 1e30;
            for (const auto& a : from) {
                auto b = onto.find(a.first);
                if (b == onto.end()) continue;
                double total = a.second.second * kStartWeight + b->second.second;
                if (total < best) best = total, s = a.second.first, d = b->second.first;
            }
        }
        std::vector<int> nodes;
        double left_x = 0, left_z = 0, leave_x = 0, leave_z = 0;
        bool within = false;
        size_t part_way = 0;
        double at_x = 0, at_z = 0;
        int32_t bored = inside(px, py, pz, part_way, at_x, at_z);
        if (bored >= 0) {
            const Jump& jump = jumps_[static_cast<size_t>(bored)];
            double least = 1e30;
            bool forth = true;
            for (int way = 0; way < (jump.one ? 1 : 2); ++way) {
                int out = way == 0 ? jump.b : jump.a;
                auto b = onto.find(part_[static_cast<size_t>(out)]);
                std::vector<int> tried;
                if (b == onto.end() || shut_[static_cast<size_t>(out)] == 1 || !path(out, b->second.first, tried)) continue;
                double ahead = 0, x = at_x, z = at_z;
                size_t points = jump.line.size() / 2;
                for (size_t n = way == 0 ? points - part_way - 1 : part_way + 1; n-- > 0;) {
                    size_t k = way == 0 ? points - 1 - n : n;
                    ahead += std::hypot(jump.line[k * 2] - x, jump.line[k * 2 + 1] - z);
                    x = jump.line[k * 2], z = jump.line[k * 2 + 1];
                }
                double total = ahead * pace_[static_cast<size_t>(out)] + cost_[static_cast<size_t>(tried.back())];
                if (total >= least) continue;
                least = total, forth = way == 0, within = true;
                nodes = std::move(tried);
            }
            if (within) {
                float wide = static_cast<float>(jump.one ? kTwinHalf : kBoreHalf);
                size_t points = jump.line.size() / 2;
                xz.insert(xz.end(), {static_cast<float>(at_x), static_cast<float>(at_z)});
                half.push_back(wide);
                if (forth) {
                    for (size_t k = part_way + 1; k < points; ++k) xz.insert(xz.end(), {jump.line[k * 2], jump.line[k * 2 + 1]}), half.push_back(wide);
                } else {
                    for (size_t k = part_way + 1; k-- > 0;) xz.insert(xz.end(), {jump.line[k * 2], jump.line[k * 2 + 1]}), half.push_back(wide);
                }
                size_t last = forth ? points - 1 : 0, last_but = forth ? points - 2 : 1;
                left_x = jump.line[last * 2], left_z = jump.line[last * 2 + 1];
                double away = std::hypot(left_x - jump.line[last_but * 2], left_z - jump.line[last_but * 2 + 1]);
                leave_x = away > 0 ? (left_x - jump.line[last_but * 2]) / away : 0.0, leave_z = away > 0 ? (left_z - jump.line[last_but * 2 + 1]) / away : 0.0;
            }
        }
        if (!within && (s < 0 || !path(s, d, nodes))) return false;
        if (through) *through = nodes;
        std::vector<int> run;
        for (size_t i = 0; i < nodes.size(); ++i) {
            run.push_back(nodes[i]);
            int32_t hop = i + 1 < nodes.size() && !jump_.empty() ? jump_[static_cast<size_t>(nodes[i])] : -1;
            if (hop < 0) continue;
            const Jump& jump = jumps_[static_cast<size_t>(hop)];
            bool forth = jump.a == nodes[i] && jump.b == nodes[i + 1], back = jump.b == nodes[i] && jump.a == nodes[i + 1];
            if (!forth && !back) continue;
            size_t before = half.size();
            trace(run, xz, half);
            run.clear();
            size_t points = jump.line.size() / 2;
            size_t first = forth ? 0 : points - 1, second = forth ? 1 : points - 2, last = points - 1 - first, last_but = points - 1 - second;
            clear_mouth(xz, half, before, left_x, left_z, leave_x, leave_z);
            double away = std::hypot(jump.line[second * 2] - jump.line[first * 2], jump.line[second * 2 + 1] - jump.line[first * 2 + 1]);
            while (away > 0 && half.size() > before + 1 && half.size() > 1) {
                size_t k = half.size() - 1;
                double along = ((xz[k * 2] - jump.line[first * 2]) * (jump.line[second * 2] - jump.line[first * 2]) + (xz[k * 2 + 1] - jump.line[first * 2 + 1]) * (jump.line[second * 2 + 1] - jump.line[first * 2 + 1])) / away;
                if (along < -kMouthClear || along > kMouthClear * 2.0) break;
                xz.resize(xz.size() - 2);
                half.pop_back();
            }
            away = std::hypot(jump.line[last * 2] - jump.line[last_but * 2], jump.line[last * 2 + 1] - jump.line[last_but * 2 + 1]);
            left_x = jump.line[last * 2], left_z = jump.line[last * 2 + 1];
            leave_x = away > 0 ? (left_x - jump.line[last_but * 2]) / away : 0.0, leave_z = away > 0 ? (left_z - jump.line[last_but * 2 + 1]) / away : 0.0;
            for (size_t k = 0; k < points; ++k) {
                size_t at = forth ? k : points - 1 - k;
                xz.insert(xz.end(), {jump.line[at * 2], jump.line[at * 2 + 1]});
                half.push_back(static_cast<float>(jump.one ? kTwinHalf : kBoreHalf));
            }
        }
        size_t before = half.size();
        trace(run, xz, half);
        clear_mouth(xz, half, before, left_x, left_z, leave_x, leave_z);
        if (!within && xz.size() >= 2 && !beside(px, pz, true) && std::hypot(px - xz[0], pz - xz[1]) > kLeadFrom) {
            xz.insert(xz.begin(), {static_cast<float>(px), static_cast<float>(pz)});
            half.insert(half.begin(), static_cast<float>(kLeadHalf));
        }
        if (xz.size() >= 2 && !beside(tx, tz, false) && std::hypot(tx - xz[xz.size() - 2], tz - xz[xz.size() - 1]) > kLeadFrom) {
            xz.insert(xz.end(), {static_cast<float>(tx), static_cast<float>(tz)});
            half.push_back(static_cast<float>(kLeadHalf));
        }
        return true;
    }

    int32_t inside(double x, double y, double z, size_t& part_way, double& at_x, double& at_z) const
    {
        int32_t best = -1;
        double least = kInsideNear;
        for (size_t i = 0; i < jumps_.size(); ++i) {
            const Jump& jump = jumps_[i];
            for (size_t k = 0; k + 3 < jump.line.size(); k += 2) {
                double ax = jump.line[k], az = jump.line[k + 1], dx = jump.line[k + 2] - ax, dz = jump.line[k + 3] - az, d = dx * dx + dz * dz;
                double t = d > 0 ? ((x - ax) * dx + (z - az) * dz) / d : 0.0;
                if ((k == 0 && t < 0.0) || (k + 5 >= jump.line.size() && t > 1.0)) continue;
                t = std::clamp(t, 0.0, 1.0);
                double away = std::hypot(x - (ax + t * dx), z - (az + t * dz));
                if (away >= least) continue;
                least = away, best = static_cast<int32_t>(i), part_way = k / 2, at_x = ax + t * dx, at_z = az + t * dz;
            }
        }
        if (best < 0 || !std::isfinite(y)) return best;
        const Jump& jump = jumps_[static_cast<size_t>(best)];
        double floor = part_way < jump.floor.size() ? jump.floor[part_way] : NAN;
        if (!std::isfinite(floor)) return best;
        if (y < floor - kInsideLow || y > floor + kInsideOver) return -1;
        int cx = static_cast<int>(std::floor(x / kCell)), cz = static_cast<int>(std::floor(z / kCell));
        for (int gz = cz - 2; gz <= cz + 2; ++gz)
            for (int gx = cx - 2; gx <= cx + 2; ++gx) {
                auto found = index_.find(key(gx, gz));
                if (found == index_.end() || !mask_[static_cast<size_t>(found->second)] || std::hypot((gx + 0.5) * kCell - x, (gz + 0.5) * kCell - z) > kLeadFrom) continue;
                for (int l = 0; l < count_[static_cast<size_t>(found->second)]; ++l) {
                    double road = y_[static_cast<size_t>(found->second + l)];
                    if (std::isfinite(road) && road > floor + kLevelGap && y > road - kInsideUnder) return -1;
                }
            }
        return best;
    }

private:
    static void clear_mouth(std::vector<float>& xz, std::vector<float>& half, size_t from, double x, double z, double dx, double dz)
    {
        if (dx == 0.0 && dz == 0.0) return;
        size_t gone = from;
        while (gone + 1 < half.size()) {
            double along = (xz[gone * 2] - x) * dx + (xz[gone * 2 + 1] - z) * dz;
            if (along > kMouthClear || along < -kMouthClear * 2.0) break;
            ++gone;
        }
        xz.erase(xz.begin() + static_cast<std::ptrdiff_t>(from * 2), xz.begin() + static_cast<std::ptrdiff_t>(gone * 2));
        half.erase(half.begin() + static_cast<std::ptrdiff_t>(from), half.begin() + static_cast<std::ptrdiff_t>(gone));
    }

    static constexpr int kTopLayer = 7;
    static constexpr uint8_t kGround = 1, kCover = 2, kTrack = 4, kOver = 8, kField = 16, kHouse = 32;

    struct Window {
        int x0 = 0, z0 = 0, nx = 0, nz = 0;
        uint8_t* at = nullptr;
    };

    struct Jump {
        int32_t a, b;
        float metres;
        std::vector<float> line;
        bool one = false;
        std::vector<float> floor;
    };

    struct Stroke {
        double ax, az, bx, bz;
        double length() const { return std::hypot(bx - ax, bz - az); }
    };

    static std::vector<uint8_t> corners(const std::vector<float>& l, float gap)
    {
        size_t count = l.size() / 4;
        std::vector<uint8_t> out(count, 0);
        std::unordered_map<uint64_t, std::vector<size_t>> ends;
        for (size_t i = 0; i < count; ++i) {
            if (std::hypot(l[i * 4 + 2] - l[i * 4], l[i * 4 + 3] - l[i * 4 + 1]) < 1.5f) continue;
            for (int end = 0; end < 2; ++end)
                ends[key(static_cast<int32_t>(std::floor(l[i * 4 + end * 2] / 2.0f)), static_cast<int32_t>(std::floor(l[i * 4 + end * 2 + 1] / 2.0f)))].push_back(i * 2 + end);
        }
        for (size_t i = 0; i < count; ++i) {
            double dx = l[i * 4 + 2] - l[i * 4], dz = l[i * 4 + 3] - l[i * 4 + 1], d = std::hypot(dx, dz);
            for (int end = 0; end < 2; ++end) {
                float x = l[i * 4 + end * 2], z = l[i * 4 + end * 2 + 1];
                int32_t gx = static_cast<int32_t>(std::floor(x / 2.0f)), gz = static_cast<int32_t>(std::floor(z / 2.0f));
                for (int32_t oz = -1; oz <= 1; ++oz)
                    for (int32_t ox = -1; ox <= 1; ++ox) {
                        auto found = ends.find(key(gx + ox, gz + oz));
                        if (found == ends.end()) continue;
                        for (size_t other : found->second) {
                            size_t o = other / 2, e = other % 2;
                            if (o == i || std::hypot(l[o * 4 + e * 2] - x, l[o * 4 + e * 2 + 1] - z) > gap) continue;
                            double ex = l[o * 4 + 2] - l[o * 4], ez = l[o * 4 + 3] - l[o * 4 + 1];
                            if (std::fabs(dx * ez - dz * ex) > 0.5 * d * std::hypot(ex, ez)) out[i] = 1;
                        }
                    }
            }
        }
        return out;
    }

    static std::vector<std::vector<double>> bores(const std::vector<minimap::Tile>& tiles)
    {
        std::vector<Stroke> thin;
        for (const minimap::Tile& tile : tiles) {
            const std::vector<float>& l = tile.outline;
            size_t count = l.size() / 4;
            std::vector<uint8_t> used(count, 0);
            std::vector<uint8_t> cornered = corners(l, 1.0f);
            for (size_t i = 0; i < count; ++i) {
                const float* a = &l[i * 4];
                if (used[i] || std::hypot(a[2] - a[0], a[3] - a[1]) < 2.0f) continue;
                for (size_t j = i + 1; j < count && j < i + 7; ++j) {
                    const float* b = &l[j * 4];
                    if (used[j] || std::hypot(a[0] - b[2], a[1] - b[3]) >= 1.2f || std::hypot(a[2] - b[0], a[3] - b[1]) >= 1.2f) continue;
                    used[i] = used[j] = 1;
                    if (cornered[i] || cornered[j]) break;
                    thin.push_back(Stroke{(a[0] + b[2]) * 0.5, (a[1] + b[3]) * 0.5, (a[2] + b[0]) * 0.5, (a[3] + b[1]) * 0.5});
                    break;
                }
            }
        }
        auto low = [](const Stroke& v) { return std::min(v.ax, v.bx); };
        std::sort(thin.begin(), thin.end(), [&](const Stroke& a, const Stroke& b) { return low(a) < low(b); });
        std::vector<Stroke> middle;
        std::vector<uint8_t> paired(thin.size(), 0);
        for (size_t a = 0; a < thin.size(); ++a) {
            if (paired[a]) continue;
            const Stroke& p = thin[a];
            double length = p.length();
            if (length < 2.0) continue;
            double ux = (p.bx - p.ax) / length, uz = (p.bz - p.az) / length;
            for (size_t b = a + 1; b < thin.size() && low(thin[b]) <= std::max(p.ax, p.bx) + kBoreFar + 1.0; ++b) {
                if (paired[b]) continue;
                const Stroke& q = thin[b];
                double other = q.length();
                if (other < 2.0 || std::fabs((q.bx - q.ax) * uz - (q.bz - q.az) * ux) / other > 0.06) continue;
                double s1 = (q.ax - p.ax) * uz - (q.az - p.az) * ux, s2 = (q.bx - p.ax) * uz - (q.bz - p.az) * ux;
                if (s1 * s2 <= 0 || std::fabs(s1) < kBoreNear || std::fabs(s1) > kBoreFar || std::fabs(s2) < kBoreNear || std::fabs(s2) > kBoreFar) continue;
                double t1 = (q.ax - p.ax) * ux + (q.az - p.az) * uz, t2 = (q.bx - p.ax) * ux + (q.bz - p.az) * uz;
                if (std::min(length, std::max(t1, t2)) - std::max(0.0, std::min(t1, t2)) < 0.4 * std::min(length, other)) continue;
                double from = std::min({0.0, t1, t2}), to = std::max({length, t1, t2}), off = (s1 + s2) * 0.25;
                middle.push_back(Stroke{p.ax + ux * from + uz * off, p.az + uz * from - ux * off, p.ax + ux * to + uz * off, p.az + uz * to - ux * off});
                paired[a] = paired[b] = 1;
                break;
            }
        }
        return chains(middle);
    }

    static std::vector<std::vector<double>> chains(const std::vector<Stroke>& middle)
    {
        std::vector<std::vector<double>> out;
        std::vector<uint8_t> used(middle.size(), 0);
        for (size_t a = 0; a < middle.size(); ++a) {
            if (used[a]) continue;
            used[a] = 1;
            std::vector<double> line{middle[a].ax, middle[a].az, middle[a].bx, middle[a].bz};
            for (int end = 0; end < 2; ++end) {
                for (bool grown = true; grown;) {
                    grown = false;
                    size_t n = line.size();
                    double x = line[n - 2], z = line[n - 1], dx = x - line[n - 4], dz = z - line[n - 3], d = std::hypot(dx, dz);
                    for (size_t b = 0; b < middle.size() && !grown && d > 0.1; ++b) {
                        if (used[b]) continue;
                        const Stroke& m = middle[b];
                        bool first = std::hypot(m.ax - x, m.az - z) < kBoreJoin, last = !first && std::hypot(m.bx - x, m.bz - z) < kBoreJoin;
                        if (!first && !last) continue;
                        double fx = first ? m.bx : m.ax, fz = first ? m.bz : m.az, ex = fx - x, ez = fz - z, e = std::hypot(ex, ez);
                        if (e < 2.0 || (dx * ex + dz * ez) / (d * e) < 0.7) continue;
                        line.insert(line.end(), {fx, fz});
                        used[b] = 1;
                        grown = true;
                    }
                }
                std::vector<double> turned;
                for (size_t i = line.size() / 2; i-- > 0;) turned.insert(turned.end(), {line[i * 2], line[i * 2 + 1]});
                line.swap(turned);
            }
            double total = 0;
            for (size_t i = 2; i + 1 < line.size(); i += 2) total += std::hypot(line[i] - line[i - 2], line[i + 1] - line[i - 1]);
            if (total >= kBoreLeast) out.push_back(std::move(line));
        }
        return out;
    }

    std::vector<std::vector<double>> twins(const std::vector<minimap::Tile>& tiles, bool twin) const
    {
        const double near_by = twin ? kTwinNear : kWideNear, far_off = twin ? kTwinFar : kTwinNear;
        std::vector<Stroke> wall;
        for (const minimap::Tile& tile : tiles) {
            const std::vector<float>& l = tile.outline;
            size_t count = l.size() / 4;
            std::vector<uint8_t> used(count, 0);
            std::vector<uint8_t> cornered = corners(l, 2.0f);
            for (size_t i = 0; i < count; ++i) {
                const float* a = &l[i * 4];
                if (used[i] || std::hypot(a[2] - a[0], a[3] - a[1]) < 15.0f) continue;
                for (size_t j = i + 1; j < count && j < i + 7; ++j) {
                    const float* b = &l[j * 4];
                    if (used[j] || std::hypot(a[0] - b[2], a[1] - b[3]) >= 1.6f || std::hypot(a[2] - b[0], a[3] - b[1]) >= 1.6f) continue;
                    used[i] = used[j] = 1;
                    if (!twin && (cornered[i] || cornered[j])) break;
                    wall.push_back(Stroke{(a[0] + b[2]) * 0.5, (a[1] + b[3]) * 0.5, (a[2] + b[0]) * 0.5, (a[3] + b[1]) * 0.5});
                    break;
                }
            }
        }
        auto low = [](const Stroke& v) { return std::min(v.ax, v.bx); };
        std::sort(wall.begin(), wall.end(), [&](const Stroke& a, const Stroke& b) { return low(a) < low(b); });
        std::vector<Stroke> lanes;
        for (size_t a = 0; a < wall.size(); ++a) {
            const Stroke& p = wall[a];
            double length = p.length(), ux = (p.bx - p.ax) / length, uz = (p.bz - p.az) / length;
            for (size_t b = a + 1; b < wall.size() && low(wall[b]) <= std::max(p.ax, p.bx) + far_off + 1.0; ++b) {
                const Stroke& q = wall[b];
                double other = q.length();
                if (std::fabs((q.bx - q.ax) * uz - (q.bz - q.az) * ux) / other > 0.06) continue;
                double s1 = (q.ax - p.ax) * uz - (q.az - p.az) * ux, s2 = (q.bx - p.ax) * uz - (q.bz - p.az) * ux, apart = (s1 + s2) * 0.5;
                if (s1 * s2 <= 0 || std::fabs(apart) < near_by || std::fabs(apart) > far_off || std::fabs(s1 - s2) > 3.0) continue;
                double t1 = (q.ax - p.ax) * ux + (q.az - p.az) * uz, t2 = (q.bx - p.ax) * ux + (q.bz - p.az) * uz;
                double from = std::max(0.0, std::min(t1, t2)), to = std::min(length, std::max(t1, t2));
                if (to - from < 0.4 * std::min(length, other)) continue;
                for (double share : {0.25, 0.5, 0.75}) {
                    if ((share == 0.5) == twin) continue;
                    double off = apart * share;
                    Stroke lane{p.ax + ux * from + uz * off, p.az + uz * from - ux * off, p.ax + ux * to + uz * off, p.az + uz * to - ux * off};
                    if ((share < 0.5) == (apart > 0)) std::swap(lane.ax, lane.bx), std::swap(lane.az, lane.bz);
                    lanes.push_back(lane);
                }
            }
        }
        std::vector<std::vector<double>> out;
        for (const std::vector<double>& line : chains(lanes)) {
            double fx = 0, fz = 0;
            for (const Stroke& lane : lanes)
                if ((std::hypot(lane.ax - line[0], lane.az - line[1]) < 0.01 && std::hypot(lane.bx - line[2], lane.bz - line[3]) < 0.01) || (std::hypot(lane.bx - line[0], lane.bz - line[1]) < 0.01 && std::hypot(lane.ax - line[2], lane.az - line[3]) < 0.01)) {
                    fx = lane.bx - lane.ax, fz = lane.bz - lane.az;
                    break;
                }
            bool turned = fx * (line[2] - line[0]) + fz * (line[3] - line[1]) < 0;
            std::vector<double> points;
            for (size_t i = 0; i + 3 < line.size(); i += 2) {
                double dx = line[i + 2] - line[i], dz = line[i + 3] - line[i + 1], d = std::hypot(dx, dz);
                int steps = std::max(1, static_cast<int>(d / kTwinStep));
                for (int k = 0; k < steps; ++k) points.insert(points.end(), {line[i] + dx * k / steps, line[i + 1] + dz * k / steps});
            }
            points.insert(points.end(), {line[line.size() - 2], line[line.size() - 1]});
            size_t count = points.size() / 2;
            std::vector<uint8_t> on(count, 0);
            for (size_t i = 0; i < count; ++i)
                for (double ox = -2.0; ox <= 2.0 && !on[i]; ox += 2.0)
                    for (double oz = -2.0; oz <= 2.0 && !on[i]; oz += 2.0) on[i] = road_at(points[i * 2] + ox, points[i * 2 + 1] + oz);
            for (size_t i = 0; i < count;) {
                size_t end = i;
                while (end < count && on[end] == on[i]) ++end;
                if (on[i] && i > 0 && end < count && end - i <= kTwinOver) std::fill(on.begin() + static_cast<std::ptrdiff_t>(i), on.begin() + static_cast<std::ptrdiff_t>(end), uint8_t(0));
                i = end;
            }
            for (size_t i = 0; i < count;) {
                size_t end = i;
                while (end < count && on[end] == on[i]) ++end;
                if (!on[i] && i > 0 && end < count && std::hypot(points[end * 2 - 2] - points[i * 2], points[end * 2 - 1] - points[i * 2 + 1]) >= kBoreLeast) {
                    std::vector<double> run;
                    for (size_t k = i; k < end; ++k) {
                        size_t at = turned ? end - 1 - (k - i) : k;
                        run.insert(run.end(), {points[at * 2], points[at * 2 + 1]});
                    }
                    out.push_back(std::move(run));
                }
                i = end;
            }
        }
        return out;
    }

    int32_t mouth(double x, double z, double ox, double oz) const
    {
        int cx = static_cast<int>(std::floor(x / kCell)), cz = static_cast<int>(std::floor(z / kCell)), reach = static_cast<int>(kBoreMouth / kCell) + 1;
        int32_t best = -1;
        double least = kBoreMouth;
        for (int gz = cz - reach; gz <= cz + reach; ++gz)
            for (int gx = cx - reach; gx <= cx + reach; ++gx) {
                auto found = index_.find(key(gx, gz));
                if (found == index_.end() || !mask_[static_cast<size_t>(found->second)]) continue;
                double dx = (gx + 0.5) * kCell - x, dz = (gz + 0.5) * kCell - z;
                double along = dx * ox + dz * oz, across = dx * oz - dz * ox;
                if (along < -3.0 || std::fabs(across) > 5.0) continue;
                double away = std::hypot(along - 3.0, across);
                if (away < least) least = away, best = found->second;
            }
        return best;
    }

    void bore(const std::vector<std::vector<double>>& lines, bool one)
    {
        jump_.resize(gx_.size(), -1);
        for (const std::vector<double>& line : lines) {
            size_t n = line.size();
            if (n < 4) continue;
            auto out = [](double x, double z, double ix, double iz, double& ox, double& oz) {
                double d = std::hypot(x - ix, z - iz);
                ox = d > 0 ? (x - ix) / d : 0.0, oz = d > 0 ? (z - iz) / d : 0.0;
            };
            double ox, oz;
            out(line[0], line[1], line[2], line[3], ox, oz);
            int32_t a = mouth(line[0], line[1], ox, oz);
            out(line[n - 2], line[n - 1], line[n - 4], line[n - 3], ox, oz);
            int32_t b = mouth(line[n - 2], line[n - 1], ox, oz);
            if (one && a >= 0 && b >= 0) a += count_[static_cast<size_t>(a)] - 1, b += count_[static_cast<size_t>(b)] - 1;
            if (a < 0 || b < 0 || a == b || jump_[static_cast<size_t>(a)] >= 0 || jump_[static_cast<size_t>(b)] >= 0) continue;
            Jump jump{a, b, 0.0f, {}, one, {}};
            double metres = std::hypot((gx_[a] + 0.5) * kCell - line[0], (gz_[a] + 0.5) * kCell - line[1]) + std::hypot((gx_[b] + 0.5) * kCell - line[n - 2], (gz_[b] + 0.5) * kCell - line[n - 1]);
            jump.line.insert(jump.line.end(), {static_cast<float>(line[0]), static_cast<float>(line[1])});
            for (size_t i = 2; i + 1 < n; i += 2) {
                double dx = line[i] - line[i - 2], dz = line[i + 1] - line[i - 1], d = std::hypot(dx, dz);
                int steps = std::max(1, static_cast<int>(d / kBoreStep));
                for (int k = 1; k <= steps; ++k)
                    jump.line.insert(jump.line.end(), {static_cast<float>(line[i - 2] + dx * k / steps), static_cast<float>(line[i - 1] + dz * k / steps)});
                metres += d;
            }
            jump.metres = static_cast<float>(metres);
            jump_[static_cast<size_t>(a)] = jump_[static_cast<size_t>(b)] = static_cast<int32_t>(jumps_.size());
            jumps_.push_back(std::move(jump));
        }
    }

    static bool bare(uint8_t f) { return (f & (kGround | kTrack | kField)) && !(f & (kCover | kOver)); }

    static std::vector<std::pair<double, double>> around(std::vector<std::pair<double, double>> points)
    {
        std::sort(points.begin(), points.end());
        points.erase(std::unique(points.begin(), points.end()), points.end());
        size_t n = points.size();
        if (n < 3) return {};
        auto turn = [](const std::pair<double, double>& o, const std::pair<double, double>& a, const std::pair<double, double>& b) {
            return (a.first - o.first) * (b.second - o.second) - (a.second - o.second) * (b.first - o.first);
        };
        std::vector<std::pair<double, double>> hull(n * 2);
        size_t k = 0;
        for (size_t i = 0; i < n; ++i) {
            while (k >= 2 && turn(hull[k - 2], hull[k - 1], points[i]) <= 0) --k;
            hull[k++] = points[i];
        }
        for (size_t i = n - 1, low = k + 1; i-- > 0;) {
            while (k >= low && turn(hull[k - 2], hull[k - 1], points[i]) <= 0) --k;
            hull[k++] = points[i];
        }
        hull.resize(k - 1);
        return hull;
    }

    static void walls(const Window& w, const std::vector<float>& lines, std::vector<uint8_t>& samples)
    {
        size_t count = lines.size() / 4;
        if (!count) return;
        std::vector<int> parent(count);
        for (size_t i = 0; i < count; ++i) parent[i] = static_cast<int>(i);
        auto root = [&](int a) {
            while (parent[static_cast<size_t>(a)] != a) {
                parent[static_cast<size_t>(a)] = parent[static_cast<size_t>(parent[static_cast<size_t>(a)])];
                a = parent[static_cast<size_t>(a)];
            }
            return a;
        };
        std::unordered_map<uint64_t, std::vector<int>> close_by;
        for (size_t i = 0; i < count; ++i)
            for (int end = 0; end < 2; ++end) {
                float x = lines[i * 4 + end * 2], z = lines[i * 4 + end * 2 + 1];
                int32_t gx = static_cast<int32_t>(std::floor(x / kWallGap)), gz = static_cast<int32_t>(std::floor(z / kWallGap));
                for (int32_t dz = -1; dz <= 1; ++dz)
                    for (int32_t dx = -1; dx <= 1; ++dx) {
                        auto found = close_by.find(key(gx + dx, gz + dz));
                        if (found == close_by.end()) continue;
                        for (int other : found->second) {
                            size_t o = static_cast<size_t>(other) / 2, e = static_cast<size_t>(other) % 2;
                            if (std::hypot(lines[o * 4 + e * 2] - x, lines[o * 4 + e * 2 + 1] - z) > kWallGap) continue;
                            parent[static_cast<size_t>(root(static_cast<int>(i)))] = root(static_cast<int>(o));
                        }
                    }
                close_by[key(gx, gz)].push_back(static_cast<int>(i * 2 + end));
            }
        std::vector<size_t> order(count);
        for (size_t i = 0; i < count; ++i) order[i] = i;
        std::vector<int> group_of(count);
        for (size_t i = 0; i < count; ++i) group_of[i] = root(static_cast<int>(i));
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return group_of[a] < group_of[b]; });
        std::vector<int> inside, edge, queue;
        std::vector<std::pair<double, double>> points;
        std::vector<double> cuts;
        std::vector<uint8_t> state;
        for (size_t from = 0; from < order.size();) {
            size_t to = from;
            int group = group_of[order[from]];
            points.clear();
            double min_x = 1e30, min_z = 1e30, max_x = -1e30, max_z = -1e30;
            for (; to < order.size() && group_of[order[to]] == group; ++to)
                for (int end = 0; end < 2; ++end) {
                    double x = lines[order[to] * 4 + end * 2], z = lines[order[to] * 4 + end * 2 + 1];
                    points.emplace_back(x, z);
                    min_x = std::min(min_x, x), max_x = std::max(max_x, x);
                    min_z = std::min(min_z, z), max_z = std::max(max_z, z);
                }
            from = to;
            if (max_x - min_x > kHouseSpan || max_z - min_z > kHouseSpan || max_x < w.x0 * kFine || min_x > (w.x0 + w.nx) * kFine || max_z < w.z0 * kFine || min_z > (w.z0 + w.nz) * kFine) continue;
            std::vector<std::pair<double, double>> hull = around(points);
            double area = 0, across = 0;
            for (size_t k = 0; k < hull.size(); ++k) {
                const auto& p = hull[k];
                const auto& q = hull[(k + 1) % hull.size()];
                area += (p.first * q.second - q.first * p.second) * 0.5;
                for (const auto& other : hull) across = std::max(across, std::hypot(other.first - p.first, other.second - p.second));
            }
            area = std::fabs(area);
            if (area < kHouseLeast || area < across * 2.0) continue;
            int z0 = std::max(static_cast<int>(std::ceil(min_z / kFine - 0.5)), w.z0), z1 = std::min(static_cast<int>(std::floor(max_z / kFine - 0.5)), w.z0 + w.nz - 1);
            inside.clear();
            size_t hard = 0;
            for (int sz = z0; sz <= z1; ++sz) {
                double z = (sz + 0.5) * kFine;
                cuts.clear();
                for (size_t k = 0; k < hull.size(); ++k) {
                    const auto& p = hull[k];
                    const auto& q = hull[(k + 1) % hull.size()];
                    if ((p.second <= z) == (q.second <= z)) continue;
                    cuts.push_back(p.first + (q.first - p.first) * (z - p.second) / (q.second - p.second));
                }
                std::sort(cuts.begin(), cuts.end());
                for (size_t k = 0; k + 1 < cuts.size(); k += 2) {
                    int x0 = std::max(static_cast<int>(std::ceil(cuts[k] / kFine - 0.5)), w.x0), x1 = std::min(static_cast<int>(std::floor(cuts[k + 1] / kFine - 0.5)), w.x0 + w.nx - 1);
                    for (int sx = x0; sx <= x1; ++sx) {
                        int at = (sz - w.z0) * w.nx + (sx - w.x0);
                        inside.push_back(at);
                        if (bare(samples[static_cast<size_t>(at)])) ++hard;
                    }
                }
            }
            if (inside.size() < kHouseLeast || hard * 10 < inside.size() * 7) continue;
            int bx0 = std::max(static_cast<int>(std::floor((min_x - kHouseRound) / kFine)), w.x0) - w.x0, bx1 = std::min(static_cast<int>(std::ceil((max_x + kHouseRound) / kFine)), w.x0 + w.nx - 1) - w.x0;
            int bz0 = std::max(static_cast<int>(std::floor((min_z - kHouseRound) / kFine)), w.z0) - w.z0, bz1 = std::min(static_cast<int>(std::ceil((max_z + kHouseRound) / kFine)), w.z0 + w.nz - 1) - w.z0;
            if (bx1 < bx0 || bz1 < bz0) continue;
            int bw = bx1 - bx0 + 1, bh = bz1 - bz0 + 1;
            state.assign(static_cast<size_t>(bw) * bh, 0);
            auto local = [&](int at) { return (at / w.nx - bz0) * bw + (at % w.nx - bx0); };
            for (int at : inside) state[static_cast<size_t>(local(at))] = 1;
            edge.clear();
            for (int at : inside) {
                int lx = at % w.nx - bx0, lz = at / w.nx - bz0;
                for (int dz = -1; dz <= 1; ++dz)
                    for (int dx = -1; dx <= 1; ++dx) {
                        int nx = lx + dx, nz = lz + dz;
                        if (nx < 0 || nz < 0 || nx >= bw || nz >= bh) continue;
                        size_t l = static_cast<size_t>(nz) * bw + nx;
                        if (state[l] || !bare(samples[static_cast<size_t>(nz + bz0) * w.nx + (nx + bx0)])) continue;
                        state[l] = 2;
                        edge.push_back(static_cast<int>(l));
                    }
            }
            int roads = 0;
            for (int first : edge) {
                if (state[static_cast<size_t>(first)] == 3) continue;
                queue.assign(1, first);
                state[static_cast<size_t>(first)] = 3;
                for (size_t head = 0; head < queue.size(); ++head) {
                    int lx = queue[head] % bw, lz = queue[head] / bw;
                    for (int dz = -1; dz <= 1; ++dz)
                        for (int dx = -1; dx <= 1; ++dx) {
                            int nx = lx + dx, nz = lz + dz;
                            if (nx < 0 || nz < 0 || nx >= bw || nz >= bh) continue;
                            size_t l = static_cast<size_t>(nz) * bw + nx;
                            if (state[l] == 1 || state[l] == 3 || !bare(samples[static_cast<size_t>(nz + bz0) * w.nx + (nx + bx0)])) continue;
                            state[l] = 3;
                            queue.push_back(static_cast<int>(l));
                        }
                }
                if (queue.size() > kSliver) ++roads;
                else
                    for (int l : queue) inside.push_back((l / bw + bz0) * w.nx + l % bw + bx0);
            }
            if (roads > 1) continue;
            for (int at : inside) samples[static_cast<size_t>(at)] |= kHouse;
        }
    }

    static bool touch(uint16_t a, uint16_t b, int dx, int dz, int crack = kCrack)
    {
        for (int i = 0; i < 16; ++i) {
            if (!((a >> i) & 1)) continue;
            int ax = i % kSub, az = i / kSub;
            for (int j = 0; j < 16; ++j) {
                if (!((b >> j) & 1)) continue;
                int bx = j % kSub + dx * kSub, bz = j / kSub + dz * kSub;
                if (std::abs(bx - ax) <= crack && std::abs(bz - az) <= crack) return true;
            }
        }
        return false;
    }

    void open_tunnels()
    {
        size_t n = gx_.size();
        std::vector<uint8_t> done(n, 0);
        std::vector<uint32_t> seen(n, 0);
        std::vector<int32_t> group, doors, around;
        uint32_t stamp = 0;
        tunnels_ = 0;
        for (size_t start = 0; start < n; ++start) {
            if (shut_[start] != 2 || done[start]) continue;
            group.assign(1, static_cast<int32_t>(start));
            doors.clear();
            done[start] = 1;
            for (size_t head = 0; head < group.size(); ++head) {
                size_t at = static_cast<size_t>(group[head]);
                for (int k = 0; k < 8; ++k) {
                    int32_t to = next_[at * 8 + k];
                    if (to < 0) continue;
                    size_t b = static_cast<size_t>(to);
                    if (shut_[b] == 2) {
                        if (!done[b]) done[b] = 1, group.push_back(to);
                    } else if (shut_[b] == 0 && mask_[b]) doors.push_back(to);
                }
            }
            if (doors.size() < 2) continue;
            double cx = 0, cz = 0;
            for (int32_t id : group) cx += gx_[static_cast<size_t>(id)], cz += gz_[static_cast<size_t>(id)];
            cx /= double(group.size()), cz /= double(group.size());
            double sxx = 0, sxz = 0, szz = 0;
            auto spread = [&](const std::vector<int32_t>& ids) {
                for (int32_t id : ids) {
                    double dx = gx_[static_cast<size_t>(id)] - cx, dz = gz_[static_cast<size_t>(id)] - cz;
                    sxx += dx * dx, sxz += dx * dz, szz += dz * dz;
                }
            };
            spread(group);
            spread(doors);
            double turn = 0.5 * std::atan2(2.0 * sxz, sxx - szz), ax = std::cos(turn), az = std::sin(turn);
            double low = 1e30, high = -1e30, left = 1e30, right = -1e30, room = 1e30;
            for (int32_t id : group) {
                size_t a = static_cast<size_t>(id);
                double along = (gx_[a] - cx) * ax + (gz_[a] - cz) * az, side = (gz_[a] - cz) * ax - (gx_[a] - cx) * az;
                low = std::min(low, along), high = std::max(high, along), left = std::min(left, side), right = std::max(right, side);
                size_t top = static_cast<size_t>(first_[a]) + count_[a];
                if (a + 1 < top && std::isfinite(y_[a]) && std::isfinite(y_[a + 1])) room = std::min(room, double(y_[a + 1]) - y_[a]);
            }
            if (right - left > kTunnelWide || room < kHeadroom) continue;
            ++stamp;
            for (int32_t id : group) seen[static_cast<size_t>(id)] = stamp;
            around.assign(1, doors[0]);
            seen[static_cast<size_t>(doors[0])] = stamp;
            int reach = std::min(static_cast<int>(2.0 * (high - low + right - left)) + 12, 60);
            size_t head = 0;
            for (int step = 0; step < reach && head < around.size(); ++step)
                for (size_t end = around.size(); head < end; ++head) {
                    size_t at = static_cast<size_t>(around[head]);
                    for (int k = 0; k < 8; ++k) {
                        int32_t to = next_[at * 8 + k];
                        if (to < 0 || seen[static_cast<size_t>(to)] == stamp || shut_[static_cast<size_t>(to)] != 0) continue;
                        seen[static_cast<size_t>(to)] = stamp;
                        around.push_back(to);
                    }
                }
            bool ring = true;
            for (int32_t id : doors) ring = ring && seen[static_cast<size_t>(id)] == stamp;
            if (ring) continue;
            for (int32_t id : group) {
                shut_[static_cast<size_t>(id)] = 0;
                weight_[static_cast<size_t>(id)] = kCoveredWeight;
            }
            ++tunnels_;
        }
    }

    bool slim(size_t id)
    {
        if (slim_[id]) return slim_[id] == 1;
        double x = (gx_[id] + 0.5) * kCell, z = (gz_[id] + 0.5) * kCell, least = 1e30;
        if (!open_at(x, z)) x += own_x_[id] * kCell * 0.5, z += own_z_[id] * kCell * 0.5;
        if (open_at(x, z))
            for (int k = 0; k < 4; ++k) {
                double size = std::hypot(double(kWays[k][0]), double(kWays[k][1])), dx = kWays[k][0] / size, dz = kWays[k][1] / size, left = 0, right = 0;
                if (across(x, z, -dx, -dz, left) && across(x, z, dx, dz, right)) least = std::min(least, left + right);
            }
        bool yes = least < kHighwayWide;
        slim_[id] = yes ? 1 : 2;
        return yes;
    }

    void divide()
    {
        size_t n = gx_.size();
        way_x_.assign(n, 0.0f);
        way_z_.assign(n, 0.0f);
        one_way_.assign(n, 0);
        one_way_count_ = 0;
        std::vector<uint32_t> mark(n, 0), want(n, 0);
        std::vector<uint8_t> state(n, 0), open(n, 0);
        std::vector<int32_t> queue, found;
        uint32_t stamp = 0;
        int32_t min_x = INT32_MAX, min_z = INT32_MAX, max_x = INT32_MIN, max_z = INT32_MIN;
        for (size_t a = 0; a < n; ++a)
            min_x = std::min(min_x, gx_[a]), max_x = std::max(max_x, gx_[a]), min_z = std::min(min_z, gz_[a]), max_z = std::max(max_z, gz_[a]);
        int64_t wide = n ? int64_t(max_x) - min_x + 1 : 0, deep = n ? int64_t(max_z) - min_z + 1 : 0;
        std::vector<int32_t> table;
        if (wide > 0 && deep > 0 && wide * deep <= (int64_t(1) << 25)) {
            table.assign(static_cast<size_t>(wide * deep), -1);
            for (size_t a = 0; a < n; ++a)
                if (first_[a] == static_cast<int32_t>(a)) table[static_cast<size_t>((int64_t(gz_[a]) - min_z) * wide + (gx_[a] - min_x))] = static_cast<int32_t>(a);
        }
        auto cell_at = [&](int32_t gx, int32_t gz) -> int32_t {
            if (!table.empty()) {
                if (gx < min_x || gx > max_x || gz < min_z || gz > max_z) return -1;
                return table[static_cast<size_t>((int64_t(gz) - min_z) * wide + (gx - min_x))];
            }
            auto cell = index_.find(key(gx, gz));
            return cell == index_.end() ? -1 : cell->second;
        };
        std::vector<uint8_t> lot(n, 0);
        for (size_t a = 0; a < n; ++a) lot[a] = count_[static_cast<size_t>(first_[a])] == 1 && yard_.count(key(gx_[a], gz_[a])) ? 1 : 0;
        auto usable = [&](size_t id) { return mask_[id] && shut_[id] != 1 && !lot[id]; };
        std::vector<uint8_t> by_lot(n, 0), seed(n, 0);
        solid_.assign(n, 0);
        for (size_t a = 0; a < n; ++a)
            for (int k = 0; k < 8; ++k) {
                int32_t to = next_[a * 8 + k];
                if (to < 0) continue;
                size_t b = static_cast<size_t>(to);
                bool under = a + 1 < static_cast<size_t>(first_[a]) + count_[a] || b + 1 < static_cast<size_t>(first_[b]) + count_[b];
                if (under || !mask_[a] || !mask_[b] || touch(mask_[a], mask_[b], kSteps[k][0], kSteps[k][1], 1)) solid_[a] |= static_cast<uint8_t>(1u << k);
            }
        auto level = [&](size_t a, size_t b) { return !std::isfinite(y_[a]) || !std::isfinite(y_[b]) || std::fabs(double(y_[a]) - y_[b]) <= kPairRise; };
        for (size_t a = 0; a < n; ++a) {
            if (!usable(a)) continue;
            ++stamp;
            queue.assign(1, static_cast<int32_t>(a));
            mark[a] = stamp;
            size_t head = 0;
            int pending = 0;
            auto grow = [&](int steps, int within) {
                for (int s = 0; s < steps && head < queue.size(); ++s)
                    for (size_t end = queue.size(); head < end; ++head) {
                        size_t at = static_cast<size_t>(queue[head]);
                        for (int k = 0; k < 8; ++k) {
                            int32_t to = next_[at * 8 + k];
                            if (to < 0 || mark[static_cast<size_t>(to)] == stamp || shut_[static_cast<size_t>(to)] == 1) continue;
                            if (std::abs(gx_[static_cast<size_t>(to)] - gx_[a]) > within || std::abs(gz_[static_cast<size_t>(to)] - gz_[a]) > within) continue;
                            mark[static_cast<size_t>(to)] = stamp;
                            if (want[static_cast<size_t>(to)] == stamp) --pending;
                            queue.push_back(to);
                        }
                    }
            };
            grow(kNear, kPair + 1);
            if (queue.size() > static_cast<size_t>(kStrandMost) * 3) {
                open[a] = 1;
                continue;
            }
            found.clear();
            int mine = 0;
            double ox = 0, oz = 0, oxx = 0, oxz = 0, ozz = 0;
            for (int dz = -kPair; dz <= kPair; ++dz)
                for (int dx = -kPair; dx <= kPair; ++dx) {
                    if (dx * dx + dz * dz > kPair * kPair) continue;
                    int32_t cell = cell_at(gx_[a] + dx, gz_[a] + dz);
                    if (cell < 0 || !mask_[static_cast<size_t>(cell)]) continue;
                    for (int l = 0; l < count_[static_cast<size_t>(cell)]; ++l) {
                        size_t b = static_cast<size_t>(cell) + l;
                        if (mark[b] == stamp && b == static_cast<size_t>(cell) + count_[static_cast<size_t>(cell)] - 1) ++mine, ox += dx, oz += dz, oxx += dx * dx, oxz += dx * dz, ozz += dz * dz;
                        if (shut_[b] == 1 || part_[b] != part_[a] || mark[b] == stamp || !level(a, b)) continue;
                        if (lot[b]) by_lot[a] = 1;
                        found.push_back(static_cast<int32_t>(b));
                        want[b] = stamp;
                    }
                }
            open[a] = mine > kRoadMost;
            if (found.empty() || mine > kStrandMost || found.size() > static_cast<size_t>(kStrandMost)) continue;
            pending = static_cast<int>(found.size());
            head = 0;
            for (int ring = 0; ring < kFamily && pending > 0 && head < queue.size(); ++ring) grow(1, kFamily);
            double mx = 0, mz = 0, sxx = 0, sxz = 0, szz = 0, px = 0, pz = 0, pxx = 0, pxz = 0, pzz = 0;
            int alone = 0;
            for (int32_t other : found) {
                size_t b = static_cast<size_t>(other);
                double ux = gx_[b] - gx_[a], uz = gz_[b] - gz_[a], len = std::hypot(ux, uz);
                if (mark[b] != stamp) px += ux, pz += uz, pxx += ux * ux, pxz += ux * uz, pzz += uz * uz;
                ux /= len, uz /= len;
                sxx += ux * ux, sxz += ux * uz, szz += uz * uz;
                if (mark[b] == stamp) continue;
                mx += ux, mz += uz;
                ++alone;
            }
            double pull = std::hypot(mx, mz);
            bool beside = false;
            auto thin = [](double count, double sx, double sz, double sxx_, double sxz_, double szz_, double& lay) {
                double cx = sx / count, cz = sz / count, vxx = sxx_ / count - cx * cx, vxz = sxz_ / count - cx * cz, vzz = szz_ / count - cz * cz;
                lay = 0.5 * std::atan2(2.0 * vxz, vxx - vzz);
                double minor = 0.5 * (vxx + vzz) - std::sqrt(0.25 * (vxx - vzz) * (vxx - vzz) + vxz * vxz);
                return minor <= kStrandThick * kStrandThick;
            };
            if (alone >= 4 && pull > 0 && mine > 0) {
                double lay = 0, own = 0;
                bool narrow = thin(alone, px, pz, pxx, pxz, pzz, lay);
                beside = narrow && thin(mine, ox, oz, oxx, oxz, ozz, own) && std::fabs(std::cos(lay) * mx + std::sin(lay) * mz) < 0.5 * pull;
            }
            if (beside && pull >= kOneSided * alone) {
                way_x_[a] = static_cast<float>(mx / pull);
                way_z_[a] = static_cast<float>(mz / pull);
                state[a] = 1;
            } else {
                double turn = 0.5 * std::atan2(2.0 * sxz, sxx - szz);
                way_x_[a] = static_cast<float>(std::cos(turn));
                way_z_[a] = static_cast<float>(std::sin(turn));
                state[a] = alone > 0 ? 2 : 3;
            }
        }
        for (size_t a = 0; a < n; ++a) seed[a] = state[a] != 1 ? 0 : by_lot[a] ? 1 : 2;
        std::vector<float> nearest(n, 1e30f);
        std::vector<int32_t> lent(n, -1);
        auto fits = [&](size_t a, size_t b) {
            double ox = state[a] == 3 ? way_x_[a] : in_x_[a], oz = state[a] == 3 ? way_z_[a] : in_z_[a];
            return (ox == 0 && oz == 0) || std::fabs(ox * way_x_[b] + oz * way_z_[b]) > 0.7;
        };
        for (size_t b = 0; b < n; ++b) {
            if (state[b] != 1) continue;
            for (int dz = -kPair; dz <= kPair; ++dz)
                for (int dx = -kPair; dx <= kPair; ++dx) {
                    double reach = std::hypot(double(dx), double(dz));
                    if (reach > kPair || reach == 0 || -(dx * way_x_[b] + dz * way_z_[b]) < 0.3 * reach) continue;
                    int32_t cell = cell_at(gx_[b] + dx, gz_[b] + dz);
                    if (cell < 0 || !mask_[static_cast<size_t>(cell)]) continue;
                    for (int l = 0; l < count_[static_cast<size_t>(cell)]; ++l) {
                        size_t a = static_cast<size_t>(cell) + l;
                        if (state[a] == 1 || state[a] == 2 || shut_[a] == 1 || part_[a] != part_[b] || !level(a, b) || reach >= nearest[a] || !fits(a, b)) continue;
                        nearest[a] = static_cast<float>(reach);
                        lent[a] = static_cast<int32_t>(b);
                    }
                }
        }
        queue.clear();
        for (size_t a = 0; a < n; ++a) {
            if (state[a] == 1) one_way_[a] = 1;
            if (lent[a] < 0) continue;
            way_x_[a] = way_x_[static_cast<size_t>(lent[a])];
            way_z_[a] = way_z_[static_cast<size_t>(lent[a])];
            one_way_[a] = 1;
        }
        for (size_t a = 0; a < n; ++a)
            if (one_way_[a]) queue.push_back(static_cast<int32_t>(a));
        std::vector<uint16_t> carried(n, 0);
        for (size_t head = 0; head < queue.size(); ++head) {
            size_t at = static_cast<size_t>(queue[head]);
            for (int k = 0; k < 8; ++k) {
                int32_t to = next_[at * 8 + k];
                if (to < 0 || !((solid_[at] >> k) & 1)) continue;
                size_t onto = static_cast<size_t>(to);
                if (one_way_[onto] || state[onto] == 1) continue;
                if (state[onto] == 0) {
                    if (carried[at] >= kCarryOn || open[onto] || !mask_[onto] || shut_[onto] == 1 || onto + 1 != static_cast<size_t>(first_[onto]) + count_[onto]) continue;
                    double agree = double(in_x_[onto]) * way_x_[at] + double(in_z_[onto]) * way_z_[at];
                    bool flat = in_x_[onto] == 0 && in_z_[onto] == 0;
                    if (!flat && agree <= 0.2) continue;
                    bool fresh = agree >= 0.45;
                    way_x_[onto] = fresh ? in_x_[onto] : way_x_[at];
                    way_z_[onto] = fresh ? in_z_[onto] : way_z_[at];
                    one_way_[onto] = 2;
                    carried[onto] = static_cast<uint16_t>(fresh ? carried[at] + 1 : kCarryOn);
                    queue.push_back(to);
                    continue;
                }
                double along = double(way_x_[onto]) * way_x_[at] + double(way_z_[onto]) * way_z_[at];
                if (std::fabs(along) < 0.5) continue;
                if (along < 0) way_x_[onto] = -way_x_[onto], way_z_[onto] = -way_z_[onto];
                one_way_[onto] = 1;
                queue.push_back(to);
            }
        }
        for (size_t a = 0; a < n; ++a)
            if (lot[a]) one_way_[a] = 0;
        std::fill(mark.begin(), mark.end(), 0u);
        for (size_t a = 0; a < n; ++a) {
            if (!one_way_[a] || mark[a]) continue;
            queue.assign(1, static_cast<int32_t>(a));
            mark[a] = 1;
            for (size_t head = 0; head < queue.size(); ++head) {
                size_t at = static_cast<size_t>(queue[head]);
                for (int k = 0; k < 8; ++k) {
                    int32_t to = next_[at * 8 + k];
                    if (to < 0 || !one_way_[static_cast<size_t>(to)] || mark[static_cast<size_t>(to)]) continue;
                    mark[static_cast<size_t>(to)] = 1;
                    queue.push_back(to);
                }
            }
            bool lots = false, roads = false;
            for (int32_t at : queue) {
                lots = lots || seed[static_cast<size_t>(at)] == 1;
                roads = roads || seed[static_cast<size_t>(at)] == 2;
            }
            bool false_pair = lots && !roads;
            size_t broad = 0;
            for (size_t i = 0; false_pair && i < queue.size(); ++i) {
                if (!lot[static_cast<size_t>(queue[i])] && !slim(static_cast<size_t>(queue[i]))) ++broad;
                false_pair = broad < kHighwayRun;
            }
            if (queue.size() < kShortRun || false_pair)
                for (int32_t gone : queue) one_way_[static_cast<size_t>(gone)] = 0;
            else one_way_count_ += queue.size();
        }
    }

    void rings()
    {
        rings_ = 0;
        size_t n = gx_.size();
        ring_.assign(n, -1);
        round_.clear();
        std::unordered_map<uint64_t, uint8_t> seen;
        std::vector<std::pair<int32_t, int32_t>> stack, members;
        std::vector<double> ends, heights;
        std::vector<int> picked;
        const double pi = 3.14159265358979;
        for (size_t a = 0; a < n; ++a) {
            if (first_[a] != static_cast<int32_t>(a) || !mask_[a]) continue;
            for (int b = 0; b < kSub * kSub; ++b) {
                if ((mask_[a] >> b) & 1) continue;
                int32_t sx = gx_[a] * kSub + b % kSub, sz = gz_[a] * kSub + b / kSub;
                if (seen.count(key(sx, sz))) continue;
                bool closed = true;
                for (int side = 0; closed && side < 4; ++side) {
                    int out = 1;
                    while (out <= kRingSpan && !road_at((sx + kSteps[side][0] * out + 0.5) * kFine, (sz + kSteps[side][1] * out + 0.5) * kFine)) ++out;
                    closed = out <= kRingSpan;
                }
                if (!closed) continue;
                bool big = false;
                members.clear();
                stack.assign(1, std::make_pair(sx, sz));
                seen[key(sx, sz)] = 1;
                for (size_t head = 0; head < stack.size() && !big; ++head) {
                    std::pair<int32_t, int32_t> at = stack[head];
                    members.push_back(at);
                    if (members.size() > kRingArea) {
                        big = true;
                        break;
                    }
                    for (int k = 0; k < 4; ++k) {
                        int32_t tx = at.first + kSteps[k][0], tz = at.second + kSteps[k][1];
                        if (road_at((tx + 0.5) * kFine, (tz + 0.5) * kFine)) continue;
                        auto known = seen.find(key(tx, tz));
                        if (known != seen.end()) {
                            if (known->second == 2) big = true;
                            continue;
                        }
                        seen[key(tx, tz)] = 1;
                        stack.push_back(std::make_pair(tx, tz));
                    }
                }
                if (big) {
                    for (const auto& m : stack) seen[key(m.first, m.second)] = 2;
                    continue;
                }
                if (members.size() < kRingLeast) continue;
                double cx = 0, cz = 0, reach = 0;
                for (const auto& m : members) cx += (m.first + 0.5) * kFine, cz += (m.second + 0.5) * kFine;
                cx /= double(members.size()), cz /= double(members.size());
                for (const auto& m : members) reach = std::max(reach, std::hypot((m.first + 0.5) * kFine - cx, (m.second + 0.5) * kFine - cz));
                reach += kFine * 0.5;
                if (double(members.size()) * kFine * kFine < kRingRound * pi * reach * reach) continue;
                ends.clear();
                int met = 0;
                for (int d = 0; d < kRingSpokes; ++d) {
                    double ux = std::cos(2.0 * pi * d / kRingSpokes), uz = std::sin(2.0 * pi * d / kRingSpokes), r = reach - kFine;
                    while (r < reach + kRingGap && !road_at(cx + ux * r, cz + uz * r)) r += kLaneStep;
                    if (r >= reach + kRingGap) continue;
                    ++met;
                    double from = r;
                    while (r < from + kRingWidest + kFine && road_at(cx + ux * r, cz + uz * r)) r += kLaneStep;
                    if (r - from >= kRingThinnest && r - from <= kRingWidest) ends.push_back(r);
                }
                if (met < kRingSpokes - 2 || ends.size() * 2 < static_cast<size_t>(kRingSpokes)) continue;
                std::sort(ends.begin(), ends.end());
                double outer = ends[ends.size() / 4] + kFine;
                picked.clear();
                heights.clear();
                int32_t g0x = static_cast<int32_t>(std::floor((cx - outer) / kCell)), g1x = static_cast<int32_t>(std::floor((cx + outer) / kCell));
                int32_t g0z = static_cast<int32_t>(std::floor((cz - outer) / kCell)), g1z = static_cast<int32_t>(std::floor((cz + outer) / kCell));
                for (int32_t gz = g0z; gz <= g1z; ++gz)
                    for (int32_t gx = g0x; gx <= g1x; ++gx) {
                        auto found = index_.find(key(gx, gz));
                        if (found == index_.end() || !mask_[static_cast<size_t>(found->second)]) continue;
                        double away = std::hypot((gx + 0.5) * kCell - cx, (gz + 0.5) * kCell - cz);
                        if (away > outer || away < 0.5) continue;
                        picked.push_back(found->second);
                        if (count_[static_cast<size_t>(found->second)] == 1 && std::isfinite(y_[static_cast<size_t>(found->second)])) heights.push_back(y_[static_cast<size_t>(found->second)]);
                    }
                std::sort(heights.begin(), heights.end());
                double level = heights.empty() ? NAN : heights[heights.size() / 2];
                bool any = false;
                for (int first : picked) {
                    size_t f = static_cast<size_t>(first);
                    for (size_t l = f; l < f + count_[f]; ++l) {
                        if (shut_[l] == 1) continue;
                        if (count_[f] > 1 && !(std::isfinite(level) && std::isfinite(y_[l]) && std::fabs(y_[l] - level) <= kLevelGap)) continue;
                        double dx = (gx_[l] + 0.5) * kCell - cx, dz = (gz_[l] + 0.5) * kCell - cz, away = std::hypot(dx, dz);
                        one_way_[l] = 1;
                        way_x_[l] = static_cast<float>(-dx / away);
                        way_z_[l] = static_cast<float>(-dz / away);
                        ring_[l] = static_cast<int32_t>(round_.size());
                        any = true;
                    }
                }
                if (!any) continue;
                ++rings_;
                round_.push_back(Round{cx, cz, reach, outer - kFine});
            }
        }
    }

    void speeds()
    {
        size_t n = gx_.size();
        pace_.assign(n, kOutsidePace);
        highway_ = town_ = yards_ = 0;
        std::unordered_map<uint64_t, std::vector<int32_t>> houses;
        int32_t next = parts_;
        for (uint64_t at : houses_) {
            int32_t gx = static_cast<int32_t>(at >> 32), gz = static_cast<int32_t>(at & 0xffffffffu);
            houses[key(gx >> kTownShift, gz >> kTownShift)].push_back(next++);
        }
        for (size_t a = 0; a < n; ++a) {
            if (shut_[a] != 1) continue;
            std::vector<int32_t>& here = houses[key(gx_[a] >> kTownShift, gz_[a] >> kTownShift)];
            if (std::find(here.begin(), here.end(), part_[a]) == here.end()) here.push_back(part_[a]);
        }
        std::unordered_map<uint64_t, uint8_t> towns;
        std::vector<int32_t> near_by;
        auto in_town = [&](int32_t bx, int32_t bz) {
            auto known = towns.find(key(bx, bz));
            if (known != towns.end()) return known->second != 0;
            near_by.clear();
            for (int dz = -kTownReach; dz <= kTownReach; ++dz)
                for (int dx = -kTownReach; dx <= kTownReach; ++dx) {
                    auto found = houses.find(key(bx + dx, bz + dz));
                    if (found != houses.end()) near_by.insert(near_by.end(), found->second.begin(), found->second.end());
                }
            std::sort(near_by.begin(), near_by.end());
            bool yes = static_cast<size_t>(std::unique(near_by.begin(), near_by.end()) - near_by.begin()) >= kTownHouses;
            towns.emplace(key(bx, bz), static_cast<uint8_t>(yes));
            return yes;
        };
        std::vector<uint8_t> fast(n, 0), thin(n, 0);
        for (size_t a = 0; a < n; ++a) {
            if (!one_way_[a] || !mask_[a]) continue;
            double size = std::hypot(double(way_x_[a]), double(way_z_[a]));
            if (size < 0.5) continue;
            double x = (gx_[a] + 0.5) * kCell, z = (gz_[a] + 0.5) * kCell, y = y_[a], wx = way_x_[a] / size, wz = way_z_[a] / size, left = 0, right = 0;
            if (!open_at(x, z, y)) continue;
            if (!across(x, z, -wx, -wz, left, 1, kLaneStep, y) || !across(x, z, wx, wz, right, 1, kLaneStep, y)) continue;
            if (left + right < kHighwayWide) thin[a] = 1;
            else if (left + right <= kHighwayWidest) fast[a] = 1;
        }
        std::vector<int32_t> queue;
        std::vector<uint8_t> grouped(n, 0);
        for (size_t a = 0; a < n; ++a) {
            if (!fast[a] || grouped[a]) continue;
            queue.assign(1, static_cast<int32_t>(a));
            grouped[a] = 1;
            for (size_t head = 0; head < queue.size(); ++head)
                for (int k = 0; k < 8; ++k) {
                    int32_t to = next_[static_cast<size_t>(queue[head]) * 8 + k];
                    if (to < 0 || !fast[static_cast<size_t>(to)] || grouped[static_cast<size_t>(to)]) continue;
                    grouped[static_cast<size_t>(to)] = 1;
                    queue.push_back(to);
                }
            if (queue.size() < kHighwayRun)
                for (int32_t gone : queue) fast[static_cast<size_t>(gone)] = 0;
        }
        std::vector<uint8_t> spread(n, 0);
        queue.clear();
        for (size_t a = 0; a < n; ++a)
            if (fast[a]) queue.push_back(static_cast<int32_t>(a));
        for (size_t head = 0; head < queue.size(); ++head) {
            size_t at = static_cast<size_t>(queue[head]);
            if (spread[at] >= kHighwayFill) continue;
            for (int k = 0; k < 8; ++k) {
                int32_t to = next_[at * 8 + k];
                if (to < 0) continue;
                size_t onto = static_cast<size_t>(to);
                if (fast[onto] || thin[onto] || !mask_[onto] || shut_[onto] || (!one_way_[onto] && onto + 1 != static_cast<size_t>(first_[onto]) + count_[onto])) continue;
                fast[onto] = 1;
                spread[onto] = static_cast<uint8_t>(spread[at] + 1);
                queue.push_back(to);
            }
        }
        for (size_t a = 0; a < n; ++a) {
            if (dirt_.count(key(gx_[a], gz_[a]))) pace_[a] = kDirtPace;
            else if (fast[a]) pace_[a] = kHighwayPace, ++highway_;
            else if (in_town(gx_[a] >> kTownShift, gz_[a] >> kTownShift)) pace_[a] = kTownPace, ++town_;
            if (!fast[a] && !one_way_[a] && count_[static_cast<size_t>(first_[a])] == 1 && yard_.count(key(gx_[a], gz_[a]))) pace_[a] = kYardPace, ++yards_;
        }
    }

    static bool bulges(double width, double own) { return width > kLaneBulge * own && width > own + kLaneMore; }

    static void soften(std::vector<double>& x, std::vector<double>& z)
    {
        std::vector<double> sx(x), sz(z);
        for (size_t i = 1; i + 1 < x.size(); ++i) {
            sx[i] = (x[i - 1] + 2.0 * x[i] + x[i + 1]) * 0.25;
            sz[i] = (z[i - 1] + 2.0 * z[i] + z[i + 1]) * 0.25;
        }
        x.swap(sx);
        z.swap(sz);
    }

    static void smooth(std::vector<double>& x, std::vector<double>& z)
    {
        std::vector<double> sx(x), sz(z);
        for (size_t i = 1; i + 1 < x.size(); ++i) {
            size_t a = i >= 2 ? i - 2 : 0, b = std::min(i + 2, x.size() - 1);
            double ax = 0, az = 0;
            for (size_t k = a; k <= b; ++k) ax += x[k], az += z[k];
            sx[i] = ax / double(b - a + 1);
            sz[i] = az / double(b - a + 1);
        }
        x.swap(sx);
        z.swap(sz);
    }

    bool across(double x, double z, double nx, double nz, double& reach, int crack = kCrack, double step = kFine, double y = NAN) const
    {
        double last = 0;
        int gap = 0, most = static_cast<int>(kFar * kFine / step);
        for (int i = 1; i <= most; ++i) {
            if (open_at(x + nx * i * step, z + nz * i * step, y)) {
                last = i * step;
                gap = 0;
            } else if (++gap >= crack) {
                reach = last + step * 0.5;
                return true;
            }
        }
        return false;
    }

    bool same_way(double x, double z, double y, double tx, double tz) const
    {
        int at = cell(x, z);
        if (at < 0) return false;
        size_t first = static_cast<size_t>(at);
        for (size_t l = first; l < first + count_[first]; ++l) {
            if (std::isfinite(y) && std::isfinite(y_[l]) && std::fabs(y_[l] - y) > kLevelGap) continue;
            if (one_way_[l] && way_z_[l] * tx - way_x_[l] * tz > 0.5) return true;
        }
        return false;
    }

    bool lane_edge(double x, double z, double nx, double nz, double& reach, double y, double tx, double tz) const
    {
        double last = 0;
        int most = static_cast<int>(kFar * kFine / kLaneStep), slit = static_cast<int>(kLaneSlit / kLaneStep);
        for (int i = 1; i <= most; ++i) {
            if (open_at(x + nx * i * kLaneStep, z + nz * i * kLaneStep, y)) {
                last = i * kLaneStep;
                continue;
            }
            int over = 0;
            for (int k = 1; !over && k <= slit; ++k)
                if (open_at(x + nx * (i + k) * kLaneStep, z + nz * (i + k) * kLaneStep, y)) over = i + k;
            if (!over || !same_way(x + nx * over * kLaneStep, z + nz * over * kLaneStep, y, tx, tz)) {
                reach = last + kLaneStep * 0.5;
                return true;
            }
            i = over;
            last = i * kLaneStep;
        }
        return false;
    }

    static void fill(const Window& w, const minimap::Vertex& a, const minimap::Vertex& b, const minimap::Vertex& c, uint8_t bit)
    {
        double min_z = std::min({a.z, b.z, c.z}), max_z = std::max({a.z, b.z, c.z});
        if ((double(b.x) - a.x) * (double(c.z) - a.z) - (double(b.z) - a.z) * (double(c.x) - a.x) == 0.0) return;
        const minimap::Vertex* p[3] = {&a, &b, &c};
        int z0 = std::max(static_cast<int>(std::ceil(min_z / kFine - 0.5)), w.z0), z1 = std::min(static_cast<int>(std::floor(max_z / kFine - 0.5)), w.z0 + w.nz - 1);
        for (int sz = z0; sz <= z1; ++sz) {
            double z = (sz + 0.5) * kFine, left = 1e30, right = -1e30;
            for (int e = 0; e < 3; ++e) {
                const minimap::Vertex& u = *p[e];
                const minimap::Vertex& v = *p[(e + 1) % 3];
                if ((u.z < z && v.z < z) || (u.z > z && v.z > z)) continue;
                if (u.z == v.z) {
                    left = std::min({left, double(u.x), double(v.x)}), right = std::max({right, double(u.x), double(v.x)});
                    continue;
                }
                double x = u.x + (double(v.x) - u.x) * (z - u.z) / (double(v.z) - u.z);
                left = std::min(left, x), right = std::max(right, x);
            }
            if (left > right) continue;
            int x0 = std::max(static_cast<int>(std::ceil(left / kFine - 0.5)), w.x0), x1 = std::min(static_cast<int>(std::floor(right / kFine - 0.5)), w.x0 + w.nx - 1);
            uint8_t* row = w.at + static_cast<size_t>(sz - w.z0) * w.nx - w.x0;
            for (int sx = x0; sx <= x1; ++sx) row[sx] |= bit;
        }
    }

    std::unordered_map<uint64_t, int32_t> index_;
    std::vector<int32_t> gx_, gz_, first_, next_, part_, from_;
    std::vector<float> y_, weight_, cost_, in_x_, in_z_, own_x_, own_z_, way_x_, way_z_, pace_;
    std::vector<uint64_t> houses_;
    std::unordered_set<uint64_t> yard_;
    std::unordered_map<uint64_t, uint8_t> crossed_;
    std::vector<uint8_t> slim_;
    std::unordered_set<uint64_t> dirt_;
    size_t housed_ = 0;
    std::vector<Jump> jumps_;
    std::vector<int32_t> jump_;
    struct Round {
        double x, z, inner, outer;
    };
    std::vector<Round> round_;
    std::vector<int32_t> ring_;
    size_t rings_ = 0;
    std::vector<uint16_t> mask_;
    std::vector<uint8_t> count_, shut_, one_way_, solid_;
    std::vector<uint32_t> seen_;
    uint32_t stamp_ = 0;
    size_t roads_ = 0, stacked_ = 0, measured_ = 0, ends_ = 0, closed_ = 0, one_way_count_ = 0, tunnels_ = 0, highway_ = 0, town_ = 0, yards_ = 0;
    int parts_ = 0;
};

}

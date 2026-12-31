#pragma once
#include "minimap.h"

#include <queue>
#include <string>
#include <unordered_map>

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
constexpr int kEndMost = 16;
constexpr double kEndLean = 1.45;
constexpr double kNarrow = 9.5;
constexpr double kPullBack = 6.0;
constexpr int kLaneBreak = 6;
constexpr double kLaneGrow = 0.1;
constexpr double kLaneBulge = 1.2;
constexpr double kLaneLeap = 4.0;
constexpr double kLaneStep = 0.5;
constexpr int kLaneNudge = 8;
constexpr float kHighwayPace = 1.0f;
constexpr float kOutsidePace = 130.0f / 90.0f;
constexpr float kTownPace = 130.0f / 50.0f;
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
    int limit(int node) const
    {
        if (node < 0 || static_cast<size_t>(node) >= pace_.size()) return 0;
        float pace = pace_[static_cast<size_t>(node)];
        return pace == kHighwayPace ? 130 : pace == kTownPace ? 50 : 90;
    }
    size_t tunnels() const { return tunnels_; }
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
        parts_ = 0;
        stacked_ = 0;
        measured_ = 0;
        ends_ = 0;
        closed_ = 0;
        houses_.clear();
        std::unordered_map<uint64_t, uint16_t> cells;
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
            for (int sz = 0; sz < w.nz; ++sz)
                for (int sx = 0; sx < w.nx; ++sx) {
                    uint8_t f = samples[static_cast<size_t>(sz) * w.nx + sx];
                    bool open = ((f & kGround) && !(f & kCover)) || (f & kTrack);
                    if (!open || (f & kOver)) continue;
                    uint16_t bit = static_cast<uint16_t>(1u << ((sz % kSub) * kSub + (sx % kSub)));
                    cells[key(w.x0 / kSub + sx / kSub, w.z0 / kSub + sz / kSub)] |= bit;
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
        roads_ = cells.size();
        std::vector<uint64_t> ends;
        std::vector<float> out_x, out_z;
        const int side = kEndLook * 2 + 1;
        std::vector<uint8_t> window(static_cast<size_t>(side) * side);
        std::vector<int> reached;
        for (const auto& cell : cells) {
            int32_t gx = static_cast<int32_t>(cell.first >> 32), gz = static_cast<int32_t>(cell.first & 0xffffffffu);
            for (int dz = -kEndLook; dz <= kEndLook; ++dz)
                for (int dx = -kEndLook; dx <= kEndLook; ++dx)
                    window[static_cast<size_t>(dz + kEndLook) * side + (dx + kEndLook)] = cells.count(key(gx + dx, gz + dz)) ? 1 : 0;
            int around = 0;
            double sx = 0, sz = 0;
            reached.assign(1, kEndLook * side + kEndLook);
            window[static_cast<size_t>(reached[0])] = 2;
            for (size_t head = 0; head < reached.size(); ++head) {
                int wx = reached[head] % side, wz = reached[head] / side;
                for (const auto& step : kSteps) {
                    int nx = wx + step[0], nz = wz + step[1];
                    if (nx < 0 || nz < 0 || nx >= side || nz >= side || window[static_cast<size_t>(nz) * side + nx] != 1) continue;
                    window[static_cast<size_t>(nz) * side + nx] = 2;
                    reached.push_back(nz * side + nx);
                    sx += nx - kEndLook, sz += nz - kEndLook;
                    ++around;
                }
            }
            if (around == 0 || around > kEndMost || std::hypot(sx, sz) < kEndLean * around) continue;
            ends.push_back(cell.first);
            out_x.push_back(static_cast<float>(-sx / std::hypot(sx, sz)));
            out_z.push_back(static_cast<float>(-sz / std::hypot(sx, sz)));
        }
        auto paved = [&](double x, double z) {
            int32_t sx = static_cast<int32_t>(std::floor(x / kFine)), sz = static_cast<int32_t>(std::floor(z / kFine));
            int32_t gx = static_cast<int32_t>(std::floor(double(sx) / kSub)), gz = static_cast<int32_t>(std::floor(double(sz) / kSub));
            auto found = cells.find(key(gx, gz));
            return found != cells.end() && ((found->second >> ((sz - gz * kSub) * kSub + (sx - gx * kSub))) & 1);
        };
        ends_ = 0;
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
                for (double t = 1.0; t <= kEndAhead && hit < 0; t += 1.0) {
                    bool on = paved(cx + dx * t, cz + dz * t);
                    if (!on && left < 0) left = t;
                    if (on && left >= 0) hit = t;
                }
                if (hit < 0) continue;
                for (double t = left - 1.0; t <= hit; t += 0.5)
                    cells.emplace(key(static_cast<int32_t>(std::floor((cx + dx * t) / kCell)), static_cast<int32_t>(std::floor((cz + dz * t) / kCell))), static_cast<uint16_t>(0));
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
            for (int k = 0; k < 8; ++k) {
                int dx = kSteps[k][0], dz = kSteps[k][1];
                int32_t to = -1;
                uint16_t other = cell_mask(gx_[id] + dx, gz_[id] + dz, to);
                if (to < 0) {
                    inner = false;
                    continue;
                }
                bool joined = !mask_[id] || !other || touch(mask_[id], other, dx, dz);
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
        for (const auto& cell : cells) {
            depth.emplace(cell.first, 0);
            int32_t gx = static_cast<int32_t>(cell.first >> 32), gz = static_cast<int32_t>(cell.first & 0xffffffffu);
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
        in_x_.assign(n, 0.0f);
        in_z_.assign(n, 0.0f);
        for (size_t id = 0; id < n; ++id) {
            if (first_[id] != static_cast<int32_t>(id)) {
                in_x_[id] = in_x_[first_[id]];
                in_z_[id] = in_z_[first_[id]];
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
            in_x_[id] = static_cast<float>(sx / len);
            in_z_[id] = static_cast<float>(sz / len);
        }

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
        open_tunnels();
        for (size_t id = 0; id < n; ++id)
            if (shut_[id]) ++closed_;
        divide();
        speeds();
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
                float ix = divided ? way_x_[to] : in_x_[to], iz = divided ? way_z_[to] : in_z_[to];
                float to_the_right = (ix * kSteps[k][1] - iz * kSteps[k][0]) / len;
                float step = len * static_cast<float>(kCell) * 0.5f * (weight_[at] * pace_[at] + weight_[to] * pace_[to]) * (to_the_right > 0.35f ? (divided ? kWrongWay : kWrongSide) : 1.0f);
                float c = cost_[at] + step;
                if (seen_[to] == stamp_ && c >= cost_[to]) continue;
                seen_[to] = stamp_;
                cost_[to] = c;
                from_[to] = at;
                open.push(Entry(c + ahead(to), to));
            }
        }
        if (reached < 0) return false;
        for (int at = reached; at >= 0; at = from_[at]) out.push_back(at);
        std::reverse(out.begin(), out.end());
        return true;
    }

    void spots(double x, double z, double y, std::unordered_map<int, std::pair<int, double>>& out) const
    {
        out.clear();
        int cx = static_cast<int>(std::floor(x / kCell)), cz = static_cast<int>(std::floor(z / kCell));
        for (int gz = cz - kReach; gz <= cz + kReach; ++gz)
            for (int gx = cx - kReach; gx <= cx + kReach; ++gx) {
                auto found = index_.find(key(gx, gz));
                if (found == index_.end() || !mask_[static_cast<size_t>(found->second)]) continue;
                double flat = std::hypot((gx + 0.5) * kCell - x, (gz + 0.5) * kCell - z);
                if (flat > kReach * kCell) continue;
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

    bool find(double px, double py, double pz, double tx, double tz, std::vector<float>& xz, std::vector<float>& half, std::vector<int>* through = nullptr)
    {
        xz.clear();
        half.clear();
        if (gx_.empty()) return false;
        std::unordered_map<int, std::pair<int, double>> from, onto;
        spots(px, pz, py, from);
        spots(tx, tz, NAN, onto);
        int s = -1, d = -1;
        double best = 1e30;
        for (const auto& a : from) {
            auto b = onto.find(a.first);
            if (b == onto.end()) continue;
            double total = a.second.second * kStartWeight + b->second.second;
            if (total < best) best = total, s = a.second.first, d = b->second.first;
        }
        if (s < 0) return false;
        std::vector<int> nodes;
        if (!path(s, d, nodes)) return false;
        if (through) *through = nodes;
        size_t n = nodes.size();
        std::vector<double> x(n), z(n);
        for (size_t i = 0; i < n; ++i) where(nodes[i], x[i], z[i]);
        if (n > 4) smooth(x, z);

        std::vector<double> shift(n, 0.0), wide(n, 3.5), rx(n, 0.0), rz(n, 0.0);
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
                if (!across(sx, sz, -rx[i], -rz[i], left, 1, kLaneStep, y) || !across(sx, sz, rx[i], rz[i], right, 1, kLaneStep, y)) continue;
                if (left + right > kWidest) continue;
                to_left[i] = left + moved, to_right[i] = right - moved;
                lane[i] = 1;
                continue;
            }
            if (count_[nodes[i]] > 1 || !open_at(x[i], z[i])) continue;
            if (!across(x[i], z[i], -rx[i], -rz[i], left) || !across(x[i], z[i], rx[i], rz[i], right)) continue;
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
        for (size_t j = 1; j < m; ++j)
            if (!fresh[j]) own[j] = std::min(own[j], own[j - 1] + kLaneGrow);
        for (size_t j = m; j-- > 1;)
            if (!fresh[j]) own[j - 1] = std::min(own[j - 1], own[j] + kLaneGrow);
        for (size_t j = 0; j < m; ++j) {
            if (to_left[lanes[j]] + to_right[lanes[j]] <= kLaneBulge * own[j]) continue;
            size_t end = j;
            bool steady = !fresh[j];
            while (end < m && (end == j || !fresh[end]) && to_left[lanes[end]] + to_right[lanes[end]] > kLaneBulge * own[end]) {
                if (leap[end]) steady = false;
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
            for (size_t i = 0; i < n; ++i) {
                size_t a = i >= 4 ? i - 4 : 0, b = std::min(i + 4, n - 1);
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
            if (n > 4) smooth(x, z);
        }
        bool pulled = false;
        for (size_t i = 0; i < n; ++i) {
            if (!mask_[static_cast<size_t>(nodes[i])] || road_at(x[i], z[i])) continue;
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
            if (i % 2 != 0 && i + 1 != n) continue;
            xz.push_back(static_cast<float>(x[i]));
            xz.push_back(static_cast<float>(z[i]));
            half.push_back(static_cast<float>(wide[i]));
        }
        return true;
    }

private:
    static constexpr int kTopLayer = 7;
    static constexpr uint8_t kGround = 1, kCover = 2, kTrack = 4, kOver = 8;

    struct Window {
        int x0 = 0, z0 = 0, nx = 0, nz = 0;
        uint8_t* at = nullptr;
    };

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
        auto usable = [&](size_t id) { return mask_[id] && shut_[id] != 1; };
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
            if (queue.size() < kShortRun)
                for (int32_t gone : queue) one_way_[static_cast<size_t>(gone)] = 0;
            else one_way_count_ += queue.size();
        }
    }

    void speeds()
    {
        size_t n = gx_.size();
        pace_.assign(n, kOutsidePace);
        highway_ = town_ = 0;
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
            if (fast[a]) pace_[a] = kHighwayPace, ++highway_;
            else if (in_town(gx_[a] >> kTownShift, gz_[a] >> kTownShift)) pace_[a] = kTownPace, ++town_;
        }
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
    std::vector<float> y_, weight_, cost_, in_x_, in_z_, way_x_, way_z_, pace_;
    std::vector<uint64_t> houses_;
    std::vector<uint16_t> mask_;
    std::vector<uint8_t> count_, shut_, one_way_, solid_;
    std::vector<uint32_t> seen_;
    uint32_t stamp_ = 0;
    size_t roads_ = 0, stacked_ = 0, measured_ = 0, ends_ = 0, closed_ = 0, one_way_count_ = 0, tunnels_ = 0, highway_ = 0, town_ = 0;
    int parts_ = 0;
};

}

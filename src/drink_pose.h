#pragma once
#include <algorithm>
#include <cmath>

namespace drink {

constexpr float kGrip[3] = {0.0f, 0.015f, 0.3f};
constexpr float kGripTurn[3] = {0.0f, -0.3f, 0.1f};
constexpr double kDegree = 3.14159265358979323846 / 180.0;
constexpr double kStandTip = 8.0 * kDegree, kDrinkTip = 60.0 * kDegree, kLean = 4.0 * kDegree, kAround = 50.0 * kDegree;
constexpr double kHeadBack = 18.0 * kDegree, kLowest = -10.0 * kDegree, kFollow = 0.85, kHeadDown = -32.0 * kDegree, kHeadUp = 44.0 * kDegree;
constexpr double kArc = 0.05, kLifted = 0.7, kTipping = 0.45, kElbow = 38.0 * kDegree, kElbowFar = 0.6;
constexpr double kLidAcross = -0.064, kLidSide = -0.047, kLidSideWoman = -0.052, kLidTop = -0.1005, kLidRound = 0.0278;
constexpr double kEyeTip = 62.0 * kDegree, kEyeStand[3] = {0.05, -0.10, 0.05}, kEyeDrink[3] = {0.05, -0.07, 0.025}, kEyeRest[3] = {0.06, -0.10, 0.04};
constexpr double kEyeDip = 0.03, kEyeUp = 10.0 * kDegree, kEyeUpMost = 40.0 * kDegree, kStretch = 0.95, kArmMan = 0.459, kArmLady = 0.4245;
constexpr double kWoman = 0.144;
constexpr double kCarryDown[3] = {0.10, -0.45, 0.08}, kCarryEyes[3] = {0.06, 0.07, 0.41}, kCarrySeat[3] = {0.08, -0.10, 0.40}, kCarryTurn = 90.0 * kDegree;
constexpr double kLiftMs = 520.0, kLowerMs = 420.0, kHoldMs = 1450.0, kOpenMs = 560.0;

struct Body {
    double head[3], lip[3];
};
constexpr Body kMan = {{0.0, 0.187, 0.018}, {0.0, -0.030, 0.106}};
constexpr Body kLady = {{0.0, 0.170, 0.018}, {0.0, -0.030, 0.099}};

struct Vec {
    double v[3];
    double& operator[](int i) { return v[i]; }
    double operator[](int i) const { return v[i]; }
};
struct Turn {
    Vec row[3];
};

struct Pose {
    float hand[3];
    float kick[3];
    double elbow[3];
    double elbow_share;
    double head_back;
};

inline double ease(double x)
{
    x = std::clamp(x, 0.0, 1.0);
    return x * x * (3.0 - 2.0 * x);
}

inline double dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline Vec cross(const Vec& a, const Vec& b) { return {{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}}; }
inline Vec mix(const Vec& a, double s, const Vec& b, double t) { return {{a[0] * s + b[0] * t, a[1] * s + b[1] * t, a[2] * s + b[2] * t}}; }
inline Vec unit(const Vec& a)
{
    double n = std::sqrt(dot(a, a));
    return n > 1e-9 ? mix(a, 1.0 / n, a, 0.0) : Vec{{0.0, 0.0, 1.0}};
}
inline Vec through(const Vec& a, const Turn& m) { return mix(mix(m.row[0], a[0], m.row[1], a[1]), 1.0, m.row[2], a[2]); }
inline Vec against(const Vec& a, const Turn& m) { return {{dot(a, m.row[0]), dot(a, m.row[1]), dot(a, m.row[2])}}; }
inline Turn both(const Turn& a, const Turn& b) { return {{through(a.row[0], b), through(a.row[1], b), through(a.row[2], b)}}; }
inline Turn back_by(double angle)
{
    double c = std::cos(angle), s = std::sin(angle);
    return {{{{1.0, 0.0, 0.0}}, {{0.0, c, -s}}, {{0.0, s, c}}}};
}

inline Turn from_angles(const double* t)
{
    double ca = std::cos(t[0]), sa = std::sin(t[0]), cb = std::cos(t[1]), sb = std::sin(t[1]), cc = std::cos(t[2]), sc = std::sin(t[2]);
    double m[3][3] = {{cb * cc, cb * sc, -sb}, {cc * sb * sa - sc * ca, sc * sb * sa + cc * ca, cb * sa}, {cc * sb * ca + sc * sa, sc * sb * ca - cc * sa, cb * ca}};
    Turn out;
    for (int i = 0; i < 3; ++i) out.row[i] = {{m[i][1], -m[i][2], -m[i][0]}};
    return out;
}

inline void to_angles(const Turn& m, double* t)
{
    auto at = [&](int i, int j) { return j == 0 ? -m.row[i][2] : j == 1 ? m.row[i][0] : -m.row[i][1]; };
    t[0] = std::atan2(at(1, 2), at(2, 2));
    t[1] = -std::asin(std::clamp(at(0, 2), -1.0, 1.0));
    t[2] = std::atan2(at(0, 1), at(0, 0));
}

inline Turn between(const Turn& a, const Turn& b, double share)
{
    double d[3][3];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) d[i][j] = a.row[0][i] * b.row[0][j] + a.row[1][i] * b.row[1][j] + a.row[2][i] * b.row[2][j];
    double angle = std::acos(std::clamp((d[0][0] + d[1][1] + d[2][2] - 1.0) / 2.0, -1.0, 1.0));
    if (angle < 1e-6 || angle > 3.1) return share < 0.5 ? a : b;
    Vec axis = unit({{d[1][2] - d[2][1], d[2][0] - d[0][2], d[0][1] - d[1][0]}});
    double c = std::cos(angle * share), s = std::sin(angle * share);
    Turn out;
    for (int i = 0; i < 3; ++i) out.row[i] = mix(mix(a.row[i], c, cross(axis, a.row[i]), s), 1.0, axis, dot(axis, a.row[i]) * (1.0 - c));
    return out;
}

inline Turn can_held(double tip)
{
    Vec up = unit({{-std::sin(kLean), std::cos(tip) * std::cos(kLean), -std::sin(tip) * std::cos(kLean)}});
    Vec ahead = unit(mix({{0.0, 0.0, 1.0}}, 1.0, up, -up[2]));
    Vec left = cross(ahead, up);
    Turn out;
    out.row[0] = mix(ahead, -std::cos(kAround), left, -std::sin(kAround));
    out.row[2] = mix(up, -1.0, up, 0.0);
    out.row[1] = cross(out.row[2], out.row[0]);
    return out;
}

inline Vec wrist_for(const Turn& held, const Vec& lip, double side)
{
    Vec middle = through({{kLidAcross, side, kLidTop}}, held);
    double x = held.row[0][2], y = held.row[1][2], n = std::hypot(x, y);
    if (n < 1e-9) return mix(lip, 1.0, middle, -1.0);
    Vec rim = mix(held.row[0], -kLidRound * x / n, held.row[1], -kLidRound * y / n);
    return mix(mix(lip, 1.0, middle, -1.0), 1.0, rim, -1.0);
}

inline Vec elbow_way(const Vec& wrist)
{
    Vec way = unit(wrist);
    Vec down = unit(mix({{0.0, -1.0, 0.0}}, 1.0, way, way[1]));
    Vec out = cross(way, down);
    if (out[0] < 0.0) out = mix(out, -1.0, out, 0.0);
    return mix(mix(down, std::cos(kElbow), out, std::sin(kElbow)), kElbowFar, wrist, 0.5);
}

inline Turn face_from(const float* aim)
{
    double looking = std::asin(std::clamp(static_cast<double>(aim[7]), -1.0, 1.0));
    return back_by(std::clamp(looking, kHeadDown, kHeadUp) - looking);
}

inline bool face_from(const float* aim, const double* chest, const float* head, Turn* out)
{
    for (int i = 0; i < 3; ++i) {
        double side = i == 1 ? 1.0 : -1.0, world[3] = {};
        for (int k = 0; k < 3; ++k)
            for (int j = 0; j < 3; ++j) world[j] += side * head[i * 3 + k] * chest[k * 4 + j];
        for (int j = 0; j < 3; ++j) out->row[i][j] = world[0] * aim[j * 3] + world[1] * aim[j * 3 + 1] + world[2] * aim[j * 3 + 2];
        double size = dot(out->row[i], out->row[i]);
        if (!(size > 0.98 && size < 1.02)) return false;
    }
    return std::fabs(dot(out->row[1], out->row[2])) < 0.02 && std::fabs(dot(out->row[0], out->row[1])) < 0.02;
}

inline bool rest_by_eye(const float* aim, float* rest)
{
    double looking = std::asin(std::clamp(static_cast<double>(aim[7]), -1.0, 1.0)), share = ease((looking - kEyeUp) / (kEyeUpMost - kEyeUp));
    for (int i = 0; i < 3; ++i) rest[i] += static_cast<float>(kEyeRest[i] * share);
    return share > 0.0;
}

inline bool pose(double amount, const float* aim, const double* chest, const float* shoulder, const Turn& ahead, const float* rest, const float* turn, bool smg, Pose* out, const double* eye = nullptr)
{
    bool woman = std::fabs(shoulder[0]) < kWoman;
    const Body& body = woman ? kLady : kMan;
    Vec head{};
    for (int i = 0; i < 3; ++i) {
        for (int k = 0; k < 3; ++k) {
            double way = 0.0;
            for (int j = 0; j < 3; ++j) way += chest[k * 4 + j] * aim[i * 3 + j];
            head[i] += way * (body.head[k] - shoulder[k]);
        }
        if (!std::isfinite(head[i])) return false;
    }
    double far = dot(head, head);
    if (!(far > 0.02 && far < 0.12) || !std::isfinite(aim[7])) return false;
    double looking = std::asin(std::clamp(ahead.row[2][0] * aim[1] + ahead.row[2][1] * aim[4] + ahead.row[2][2] * aim[7], -1.0, 1.0));
    double lift = ease(amount / kLifted), tip = ease((amount - kTipping) / (1.0 - kTipping));
    double level = std::max(0.0, kLowest - looking) * kFollow, back = kHeadBack * std::clamp((60.0 * kDegree - looking) / (40.0 * kDegree), 0.0, 1.0);
    Turn face = both(back_by(level), ahead);
    Vec lip = mix(head, 1.0, through({{body.lip[0], body.lip[1], body.lip[2]}}, both(back_by(level + back * tip), ahead)), 1.0);
    if (eye) {
        Vec from{};
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                double joint = chest[12 + j];
                for (int k = 0; k < 3; ++k) joint += chest[k * 4 + j] * shoulder[k];
                from[i] += aim[i * 3 + j] * (eye[j] - joint);
            }
            from[i] += kEyeStand[i] + (kEyeDrink[i] - kEyeStand[i]) * tip;
        }
        if (!(dot(from, from) < 0.5)) return false;
        face = back_by(0.0);
        lip = from;
        level = back = 0.0;
    }
    Turn held = can_held(kStandTip + ((eye ? kEyeTip : kDrinkTip) - kStandTip) * tip);
    Vec there = through(wrist_for(held, against(lip, face), woman && !smg ? kLidSideWoman : kLidSide), face);
    double first[3] = {turn[0], turn[1], turn[2]}, angles[3];
    to_angles(between(from_angles(first), both(held, face), lift), angles);
    Vec hand{};
    for (int i = 0; i < 3; ++i) hand[i] = rest[i] + (there[i] - rest[i]) * lift + (i == 2 ? kArc * 4.0 * lift * (1.0 - lift) : 0.0);
    if (eye) {
        hand[1] -= kEyeDip * 4.0 * lift * (1.0 - lift);
        double far_out = std::sqrt(dot(hand, hand)), most = kStretch * (woman ? kArmLady : kArmMan);
        if (far_out > most) hand = mix(hand, most / far_out, hand, 0.0);
    }
    Vec elbow = through(elbow_way(against(hand, face)), face);
    for (int i = 0; i < 3; ++i) {
        out->hand[i] = static_cast<float>(hand[i]);
        out->kick[i] = lift > 0.0 ? static_cast<float>(angles[i] - turn[i]) : 0.0f;
        out->elbow[i] = elbow[i];
        if (!std::isfinite(out->hand[i]) || !std::isfinite(out->kick[i]) || !std::isfinite(elbow[i])) return false;
    }
    out->elbow_share = ease(amount * 2.0);
    out->head_back = level * lift + back * tip;
    return true;
}

inline bool carry(const float* aim, const float* shoulder, const float* turn, bool eyes, bool seated, float* hand, float* kick)
{
    Turn to = {{{{aim[0], aim[1], aim[2]}}, {{aim[3], aim[4], aim[5]}}, {{aim[6], aim[7], aim[8]}}}};
    double across = std::hypot(to.row[0][0], to.row[0][2]);
    if (!(across > 0.5) || !std::isfinite(aim[4]) || !std::isfinite(aim[7])) return false;
    Turn level;
    level.row[0] = {{to.row[0][0] / across, 0.0, to.row[0][2] / across}};
    level.row[1] = {{0.0, 1.0, 0.0}};
    level.row[2] = {{-level.row[0][2], 0.0, level.row[0][0]}};
    const double* spot = eyes ? kCarryEyes : seated ? kCarrySeat : kCarryDown;
    Vec at = {{spot[0], spot[1], spot[2]}};
    if (!eyes) at = against(through(at, level), to);
    double most = kStretch * (std::fabs(shoulder[0]) < kWoman ? kArmLady : kArmMan), far_out = std::sqrt(dot(at, at));
    if (far_out > most) at = mix(at, most / far_out, at, 0.0);
    double angle = std::atan2(dot(level.row[2], to.row[2]), dot(level.row[2], to.row[1]));
    const double angles[3] = {0.0, angle, 0.0};
    for (int i = 0; i < 3; ++i) {
        hand[i] = static_cast<float>(at[i]);
        kick[i] = static_cast<float>(angles[i] - turn[i]);
        if (!std::isfinite(hand[i]) || !std::isfinite(kick[i])) return false;
    }
    return true;
}

inline void bend(const Pose& p, const float* aim, const double* chest, const float* shoulder, double* pole)
{
    for (int i = 0; i < 3; ++i) {
        double want = chest[12 + i];
        for (int k = 0; k < 3; ++k) want += chest[k * 4 + i] * shoulder[k] + p.elbow[k] * aim[k * 3 + i];
        if (std::isfinite(want)) pole[i] += (want - pole[i]) * p.elbow_share;
    }
}

inline void lean_head(double angle, float* head)
{
    double c = std::cos(angle), s = std::sin(angle);
    for (int j = 0; j < 3; ++j) {
        double up = head[3 + j], back = head[6 + j];
        head[3 + j] = static_cast<float>(c * up + s * back);
        head[6 + j] = static_cast<float>(c * back - s * up);
    }
}

class Motion {
public:
    void sip(double now, bool fresh)
    {
        if (amount_ <= 0.0 || fresh) from_ = now + (fresh ? kOpenMs : 0.0);
        until_ = std::max(now, from_) + kHoldMs;
    }

    double step(double now)
    {
        double dt = at_ > 0.0 ? std::clamp(now - at_, 0.0, 100.0) : 0.0;
        at_ = now;
        bool up = now >= from_ && now < until_;
        amount_ = std::clamp(amount_ + (up ? dt / kLiftMs : -dt / kLowerMs), 0.0, 1.0);
        return amount_;
    }

    bool busy(double now) const { return amount_ > 0.0 || now < until_; }

private:
    double from_ = 0.0, until_ = 0.0, at_ = 0.0, amount_ = 0.0;
};

}

#include "Profile.h"
#include <algorithm>

namespace roaster {

float Curve::at(float t, float fallback) const {
    if (points.empty()) return fallback;
    if (t <= points.front().t) return points.front().v;
    if (t >= points.back().t) return points.back().v;
    for (size_t i = 1; i < points.size(); ++i) {
        const CurvePoint& b = points[i];
        if (t > b.t) continue;
        const CurvePoint& a = points[i - 1];
        const float span = b.t - a.t;
        return span <= 0 ? b.v : a.v + (b.v - a.v) * (t - a.t) / span;
    }
    return points.back().v;
}

void Curve::sort() {
    std::stable_sort(points.begin(), points.end(), [](const CurvePoint& a, const CurvePoint& b) { return a.t < b.t; });
}

Profile Profile::defaults() {
    Profile p;
    p.id = "medium";
    p.name = "Medium (City+)";
    p.notes = "General purpose 12 minute roast. Tune the curve for your beans and batch size.";
    p.fcTemp = 196;
    p.preheat.temp = 190;
    p.temp.points = {{0, 190}, {60, 150}, {240, 165}, {420, 185}, {600, 205}, {720, 216}};
    p.fan.points = {{0, 20}, {300, 30}, {540, 45}, {720, 60}};
    p.drop.temp = 218;
    p.drop.maxSec = 780;
    return p;
}

std::vector<Profile> Profile::builtins() {
    Profile light = defaults();
    light.id = "light";
    light.name = "Light (City)";
    light.notes = "Bright, acidic. Drops soon after first crack.";
    light.preheat.temp = 185;
    light.temp.points = {{0, 185}, {60, 148}, {240, 162}, {420, 182}, {570, 200}, {660, 208}};
    light.drop.temp = 210;
    light.drop.maxSec = 690;

    Profile dark = defaults();
    dark.id = "dark";
    dark.name = "Dark (Full City+)";
    dark.notes = "Heavier body. Watch for second crack; keep the batch small.";
    dark.preheat.temp = 195;
    dark.temp.points = {{0, 195}, {60, 152}, {240, 168}, {420, 190}, {600, 210}, {780, 225}};
    dark.fan.points = {{0, 20}, {300, 35}, {600, 55}, {780, 70}};
    dark.drop.temp = 228;
    dark.drop.maxSec = 840;
    return {light, defaults(), dark};
}

bool validProfileId(const std::string& id) {
    if (id.empty() || id.size() > 32) return false;
    return std::all_of(id.begin(), id.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    });
}

std::string Profile::validate() const {
    if (!validProfileId(id)) return "id: 1-32 characters a-z, 0-9, '-' or '_'";
    if (name.empty()) return "name is empty";
    if (preheat.temp < 50 || preheat.temp > 260) return "preheat.temp: 50..260 C";
    if (temp.empty()) return "temp curve has no points";
    if (fcTemp < 0 || fcTemp > 260) return "fcTemp: 0..260 C (0 = none)";
    for (const Curve* c : {&temp, &fan, &drum, &convection})
        for (size_t i = 0; i < c->points.size(); ++i) {
            if (c->points[i].t < 0 || c->points[i].t > 3600) return "curve time: 0..3600 s";
            if (i && c->points[i].t < c->points[i - 1].t) return "curve points must be in time order";
        }
    for (const CurvePoint& p : temp.points)
        if (p.v < 0 || p.v > 260) return "temp curve: 0..260 C";
    for (const Curve* c : {&fan, &drum, &convection})
        for (const CurvePoint& p : c->points)
            if (p.v < 0 || p.v > 100) return "fan / drum / convection curves: 0..100 %";
    if (drop.maxSec < 60 || drop.maxSec > 3600) return "drop.maxSec: 60..3600 s";
    if (drop.temp < 0 || drop.temp > 260) return "drop.temp: 0..260 C";
    if (cool.seconds < 0 || cool.seconds > 1800) return "cool.seconds: 0..1800 s";
    return {};
}

}  // namespace roaster

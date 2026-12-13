#include "Thermocouple.h"
#include <cmath>

namespace roaster::ktype {

double millivolts(double t) {
    if (t < 0) t = 0;  // below freezing is not a roaster's range
    static const double c[] = {-0.176004136860e-1, 0.389212049750e-1,  0.185587700320e-4,  -0.994575928740e-7,
                               0.318409457190e-9,  -0.560728448890e-12, 0.560750590590e-15, -0.320207200030e-18,
                               0.971511471520e-22, -0.121047212750e-25};
    double e = 0, p = 1;
    for (double ci : c) {
        e += ci * p;
        p *= t;
    }
    return e + 0.118597600000 * std::exp(-0.118343200000e-3 * (t - 126.9686) * (t - 126.9686));
}

double celsius(double mv) {
    if (mv < 0) mv = 0;
    static const double d[] = {0.0,          2.508355e1,  7.860106e-2, -2.503131e-1, 8.315270e-2,
                               -1.228034e-2, 9.804036e-4, -4.413030e-5, 1.057734e-6, -1.052755e-8};
    double t = 0, p = 1;
    for (double di : d) {
        t += di * p;
        p *= mv;
    }
    return t;
}

}  // namespace roaster::ktype

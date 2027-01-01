// MealKit addition (not part of Luau): x ^ y from +, -, *, / and exact bit operations only, so every PC, phone and browser gets the same bits.
// The C library's pow() may differ in the last bit between systems. Whole exponents up to 1024 are repeated multiplication.
// Otherwise exp2(y * log2(x)) with series (about 1e-13 relative error, enough for game rules).
#pragma once

#include <math.h>
#include <stdint.h>
#include <string.h>

inline double luauDetPow(double x, double y)
{
    if (y == 0.0 || x == 1.0)
        return 1.0;
    if (x != x || y != y)
        return x + y;
    if (y == 0.5)
        return sqrt(x);
    const double whole = floor(y);
    if (whole == y && y >= -1024.0 && y <= 1024.0)
    {
        unsigned n = unsigned(y < 0 ? -y : y);
        double r = 1.0, b = x;
        for (; n; n >>= 1)
        {
            if (n & 1)
                r *= b;
            b *= b;
        }
        return y < 0 ? 1.0 / r : r;
    }
    const double inf = HUGE_VAL;
    if (x < 0.0)
        return whole == y ? luauDetPow(-x, y) * (floor(y * 0.5) * 2.0 == y ? 1.0 : -1.0) : 0.0 * inf;
    if (x == 0.0)
        return y > 0.0 ? 0.0 : inf;
    if (x == inf)
        return y > 0.0 ? inf : 0.0;
    int e = 0;
    double m = frexp(x, &e); // exact
    if (m < 0.70710678118654752)
    {
        m *= 2.0;
        e -= 1;
    }
    const double t = (m - 1.0) / (m + 1.0), t2 = t * t;
    double s = 0.0;
    for (int k = 27; k >= 1; k -= 2)
        s = s * t2 + 1.0 / k;
    const double p = y * (double(e) + 2.0 * t * s * 1.4426950408889634);
    if (p > 1100.0)
        return inf;
    if (p < -1100.0)
        return 0.0;
    const double n = floor(p + 0.5), f = (p - n) * 0.69314718055994531;
    double q = 1.0;
    for (int k = 18; k >= 1; --k)
        q = 1.0 + q * f / k;
    return ldexp(q, int(n)); // exact
}

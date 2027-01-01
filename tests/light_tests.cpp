// Light in the air: how the stored points mix.
#include "engine/render/air_light.h"
#include <cmath>
#include <cstdio>

static int failures = 0;
static void check(const char* what, bool ok) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failures += !ok;
}
static bool close(float a, float b) { return std::fabs(a - b) < 1e-3f; }

int main() {
    AirLight air;
    check("without points, the light of the open air", close(air.at({}).x, AirLight::kOpenAir));
    air.set({{{0, 0, 0}, 100, {1, 1, 1}}, {{100, 0, 0}, 100, {0, 0, 0}}}, {1.5f, 1.5f, 1.5f});
    check("on a point, its own light times the map's", close(air.at({0, 0, 0}).x, 1.5f));
    check("halfway, the average", close(air.at({50, 0, 0}).x, .75f));
    check("outside every radius, the nearest point", close(air.at({-500, 0, 0}).x, 1.5f) && close(air.at({900, 0, 0}).x, 0));
    return failures;
}

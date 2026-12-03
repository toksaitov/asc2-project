/*
 * snprintf of doubles, which Alm computes in soft float: %f, %e and %g at
 * precisions from 0 to 17 of values from the smallest to the largest, with
 * the halfway cases, infinities and NaN, the round trip through strtod, and
 * the arithmetic and functions whose results IEEE 754 fixes exactly.
 */

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const double values[] = {
    0.0, 1.0, -1.0, 0.1, 0.5, 2.5, 1.0 / 3.0, 2.0 / 3.0, 123456789.125,
    1e-10, 6.02214076e23, 1e300, 1e-300, DBL_MAX, DBL_MIN, 4.9406564584124654e-324,
    9007199254740993.0, 0.000123456789
};

#define VALUES ((int)(sizeof values / sizeof values[0]))

int main(void)
{
    char buf[400];
    int precisions[] = { 0, 1, 3, 6, 10, 17 };

    for (int i = 0; i < VALUES; i++) {
        double v = values[i];

        printf("%d:", i);
        for (int j = 0; j < 6; j++) {
            int p = precisions[j];

            snprintf(buf, sizeof buf, "%.*e", p, v);
            printf(" %s", buf);
            snprintf(buf, sizeof buf, "%.*g", p, v);
            printf(" %s", buf);
        }
        snprintf(buf, sizeof buf, "%.17f", v);
        printf(" %.40s", buf);
        printf("\n");
    }

    printf("%f %e %g %f %e %g\n", INFINITY, -INFINITY, INFINITY, NAN, NAN, NAN);
    printf("%.0f %.0f %.0f %.0f %.1f %.1f %.2f\n", 0.5, 1.5, 2.5, 3.5, 0.25, 0.35, 1.005);
    printf("%.3f %.20f\n", -0.0, 0.1);
    printf("%f\n", 1e20);

    int same = 0;
    for (int i = 0; i < VALUES; i++) {
        snprintf(buf, sizeof buf, "%.17g", values[i]);
        same += strtod(buf, NULL) == values[i];
    }
    printf("strtod round trips: %d of %d\n", same, VALUES);
    printf("strtod: %.17g %.17g %.17g\n", strtod("0.1", NULL), strtod("1e-320", NULL),
           strtod("0x1.8p1", NULL));

    volatile double a = 1.0, b = 3.0, c = 2.0;
    printf("arithmetic: %.17g %.17g %.17g %.17g\n", a / b, a / b * b, a - a / b, c * c * c);
    printf("sqrt: %.17g %.17g %.17g\n", sqrt(c), sqrt(1e-300), sqrt(144.0));
    printf("floor %g ceil %g trunc %g round %g fmod %.17g\n", floor(-2.5), ceil(-2.5),
           trunc(-2.5), round(-2.5), fmod(10.0, 3.0));
    printf("conversions: %d %d %lld %.17g\n", (int)-2.9, (int)2.9,
           (long long)9.0e15, (double)(1LL << 53) + 1.0);
    printf("float: %.9g %.9g\n", (double)(1.0f / 3.0f), (double)(float)0.1);
    return 0;
}

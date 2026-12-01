/* Builds a natural cubic spline of sin on [0, pi] and prints a few values. */
#include "nimbus/nimbus.h"

#include <math.h>
#include <stdio.h>

static int sample_sin(double x, double *y, void *userdata)
{
    (void) userdata;
    *y = sin(x);
    return 0;
}

static int report(nb_status st, const char *what)
{
    if (st != NB_OK) {
        fprintf(stderr, "%s failed: %s (%s)\n", what, nb_status_string(st),
                nb_last_error_message());
        return 1;
    }
    return 0;
}

int main(void)
{
    const double pi = 3.14159265358979323846;
    int major, minor, patch;
    nb_version(&major, &minor, &patch);
    printf("nimbus %d.%d.%d\n", major, minor, patch);

    nb_spline_options opts;
    nb_spline_options_default(&opts);
    opts.bc = NB_SPLINE_NATURAL;

    nb_spline *s = NULL;
    if (report(nb_spline_from_function(sample_sin, NULL, 0.0, pi, 11, &opts, &s),
               "nb_spline_from_function")) {
        return 1;
    }

    printf("%8s %14s %14s %12s\n", "x", "spline(x)", "sin(x)", "error");
    for (int i = 0; i <= 8; i++) {
        double x = pi * i / 8.0, y;
        if (report(nb_spline_eval(s, x, &y), "nb_spline_eval")) {
            nb_spline_free(s);
            return 1;
        }
        printf("%8.4f %14.10f %14.10f %12.2e\n", x, y, sin(x), y - sin(x));
    }

    double area, slope;
    if (report(nb_spline_integrate(s, 0.0, pi, &area), "nb_spline_integrate") ||
        report(nb_spline_deriv(s, 0.0, 1, &slope), "nb_spline_deriv")) {
        nb_spline_free(s);
        return 1;
    }
    printf("integral over [0, pi] = %.8f (exact: 2)\n", area);
    printf("s'(0) = %.8f (exact: 1)\n", slope);

    /* Error handling: evaluating outside the domain with NB_EXTRAP_ERROR. */
    double y;
    nb_status st = nb_spline_eval(s, 4.0, &y);
    printf("eval at 4.0 -> %s: %s\n", nb_status_string(st), nb_last_error_message());

    nb_spline_free(s);
    return 0;
}

/* Tests for the spline module. Plain C, run through CTest. */
#include "nimbus/nimbus.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);               \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define CHECK_STATUS(expr, expected)                                                               \
    do {                                                                                           \
        nb_status st_ = (expr);                                                                    \
        if (st_ != (expected)) {                                                                   \
            fprintf(stderr, "%s:%d: %s returned %s (%d), expected %s\n", __FILE__, __LINE__,       \
                    #expr, nb_status_string(st_), (int) st_, #expected);                           \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define CHECK_CLOSE(a, b, tol)                                                                     \
    do {                                                                                           \
        double a_ = (a), b_ = (b);                                                                 \
        if (!(fabs(a_ - b_) <= (tol))) {                                                           \
            fprintf(stderr, "%s:%d: %s = %.17g, expected %.17g (tol %g)\n", __FILE__, __LINE__,    \
                    #a, a_, b_, (double) (tol));                                                   \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static const double PI = 3.14159265358979323846;

static double cubic(double x)
{
    return 2.0 * x * x * x - 3.0 * x * x + 0.5 * x - 1.0;
}

static double cubic_d1(double x)
{
    return 6.0 * x * x - 6.0 * x + 0.5;
}

static nb_spline_options make_opts(nb_spline_bc bc, nb_extrap extrap)
{
    nb_spline_options o;
    nb_spline_options_default(&o);
    o.bc = bc;
    o.extrap = extrap;
    return o;
}

static int sample_sin(double x, double *y, void *userdata)
{
    int *calls = userdata;
    if (calls != NULL) {
        (*calls)++;
    }
    *y = sin(x);
    return 0;
}

static int sample_fail_after_3(double x, double *y, void *userdata)
{
    int *calls = userdata;
    (*calls)++;
    if (*calls > 3) {
        return 42;
    }
    *y = x;
    return 0;
}

static void test_options_default(void)
{
    nb_spline_options o;
    memset(&o, 0xff, sizeof o);
    nb_spline_options_default(&o);
    CHECK(o.bc == NB_SPLINE_NOT_A_KNOT);
    CHECK(o.deriv_left == 0.0 && o.deriv_right == 0.0);
    CHECK(o.extrap == NB_EXTRAP_ERROR);
    nb_spline_options_default(NULL); /* must not crash */
}

/* Not-a-knot reproduces a cubic exactly, also on non-uniform knots. */
static void test_not_a_knot_cubic(void)
{
    const double x[] = {-1.0, -0.3, 0.2, 0.9, 1.4, 2.5};
    double y[6];
    for (int i = 0; i < 6; i++) {
        y[i] = cubic(x[i]);
    }
    nb_spline *s = NULL;
    CHECK_STATUS(nb_spline_create(x, y, 6, NULL, &s), NB_OK);
    CHECK(nb_spline_size(s) == 6);

    for (double t = -1.0; t <= 2.5; t += 0.01) {
        double v, d;
        CHECK_STATUS(nb_spline_eval(s, t, &v), NB_OK);
        CHECK_CLOSE(v, cubic(t), 1e-12);
        CHECK_STATUS(nb_spline_deriv(s, t, 1, &d), NB_OK);
        CHECK_CLOSE(d, cubic_d1(t), 1e-11);
        CHECK_STATUS(nb_spline_deriv(s, t, 3, &d), NB_OK);
        CHECK_CLOSE(d, 12.0, 1e-10);
    }
    /* Exact integral of the cubic over [-1, 2.5]. */
    double F_hi = 0.5 * pow(2.5, 4) - pow(2.5, 3) + 0.25 * 2.5 * 2.5 - 2.5;
    double F_lo = 0.5 - (-1.0) + 0.25 - (-1.0);
    double integral;
    CHECK_STATUS(nb_spline_integrate(s, -1.0, 2.5, &integral), NB_OK);
    CHECK_CLOSE(integral, F_hi - F_lo, 1e-12);

    /* Minimum n = 4 also works. */
    nb_spline *s4 = NULL;
    CHECK_STATUS(nb_spline_create(x, y, 4, NULL, &s4), NB_OK);
    double v;
    CHECK_STATUS(nb_spline_eval(s4, 0.5, &v), NB_OK);
    CHECK_CLOSE(v, cubic(0.5), 1e-12);
    nb_spline_free(s4);
    nb_spline_free(s);
}

/* Clamped with the exact end slopes also reproduces a cubic. */
static void test_clamped_cubic(void)
{
    const double x[] = {0.0, 0.5, 1.7, 2.0};
    double y[4];
    for (int i = 0; i < 4; i++) {
        y[i] = cubic(x[i]);
    }
    nb_spline_options o = make_opts(NB_SPLINE_CLAMPED, NB_EXTRAP_ERROR);
    o.deriv_left = cubic_d1(0.0);
    o.deriv_right = cubic_d1(2.0);
    nb_spline *s = NULL;
    CHECK_STATUS(nb_spline_create(x, y, 4, &o, &s), NB_OK);
    double v;
    for (double t = 0.0; t <= 2.0; t += 0.05) {
        CHECK_STATUS(nb_spline_eval(s, t, &v), NB_OK);
        CHECK_CLOSE(v, cubic(t), 1e-12);
    }
    nb_spline_options got;
    CHECK_STATUS(nb_spline_get_options(s, &got), NB_OK);
    CHECK(got.bc == NB_SPLINE_CLAMPED && got.deriv_left == o.deriv_left &&
          got.deriv_right == o.deriv_right && got.extrap == NB_EXTRAP_ERROR);
    nb_spline_free(s);

    /* Two-point clamped spline is the Hermite cubic. */
    const double x2[] = {0.0, 1.0}, y2[] = {0.0, 1.0};
    o.deriv_left = 0.0;
    o.deriv_right = 0.0;
    CHECK_STATUS(nb_spline_create(x2, y2, 2, &o, &s), NB_OK);
    CHECK_STATUS(nb_spline_eval(s, 0.5, &v), NB_OK);
    CHECK_CLOSE(v, 0.5, 1e-15);
    CHECK_STATUS(nb_spline_deriv(s, 0.0, 1, &v), NB_OK);
    CHECK_CLOSE(v, 0.0, 1e-15);
    nb_spline_free(s);
}

/* Natural spline of sin on [0, pi]: integral ~ 2, interpolation, s'' = 0 at the ends,
   and continuity of s, s', s'' at the knots. */
static void test_natural_sin(void)
{
    enum { N = 21 };
    double x[N], y[N];
    for (int i = 0; i < N; i++) {
        x[i] = PI * i / (N - 1);
        y[i] = sin(x[i]);
    }
    nb_spline_options o = make_opts(NB_SPLINE_NATURAL, NB_EXTRAP_ERROR);
    nb_spline *s = NULL;
    CHECK_STATUS(nb_spline_create(x, y, N, &o, &s), NB_OK);

    double v;
    CHECK_STATUS(nb_spline_integrate(s, 0.0, PI, &v), NB_OK);
    CHECK_CLOSE(v, 2.0, 1e-4);
    CHECK_STATUS(nb_spline_integrate(s, PI, 0.0, &v), NB_OK); /* a > b */
    CHECK_CLOSE(v, -2.0, 1e-4);
    CHECK_STATUS(nb_spline_integrate(s, 1.0, 1.0, &v), NB_OK);
    CHECK(v == 0.0);

    for (int i = 0; i < N; i++) {
        CHECK_STATUS(nb_spline_eval(s, x[i], &v), NB_OK);
        CHECK_CLOSE(v, y[i], 1e-14);
    }
    CHECK_STATUS(nb_spline_eval(s, 1.0, &v), NB_OK);
    CHECK_CLOSE(v, sin(1.0), 1e-4);

    CHECK_STATUS(nb_spline_deriv(s, 0.0, 2, &v), NB_OK);
    CHECK_CLOSE(v, 0.0, 1e-12);
    CHECK_STATUS(nb_spline_deriv(s, PI, 2, &v), NB_OK);
    CHECK_CLOSE(v, 0.0, 1e-12);

    /* Continuity at interior knots: compare the polynomials of both adjacent intervals. */
    double c[4 * (N - 1)];
    CHECK_STATUS(nb_spline_coefficients(s, c, 4 * (N - 1)), NB_OK);
    for (int i = 1; i < N - 1; i++) {
        const double *L = c + 4 * (i - 1), *R = c + 4 * i;
        double h = x[i] - x[i - 1];
        double val_l = L[0] + h * (L[1] + h * (L[2] + h * L[3]));
        double d1_l = L[1] + h * (2.0 * L[2] + 3.0 * h * L[3]);
        double d2_l = 2.0 * L[2] + 6.0 * h * L[3];
        CHECK_CLOSE(val_l, R[0], 1e-13);
        CHECK_CLOSE(d1_l, R[1], 1e-12);
        CHECK_CLOSE(d2_l, 2.0 * R[2], 1e-11);
    }
    /* Same property through the public deriv function, just either side of a knot. */
    double dl, dr, eps = 1e-9;
    CHECK_STATUS(nb_spline_deriv(s, x[7] - eps, 1, &dl), NB_OK);
    CHECK_STATUS(nb_spline_deriv(s, x[7] + eps, 1, &dr), NB_OK);
    CHECK_CLOSE(dl, dr, 1e-7);
    nb_spline_free(s);

    /* Natural with two points is a straight line. */
    const double x2[] = {1.0, 3.0}, y2[] = {2.0, 6.0};
    CHECK_STATUS(nb_spline_create(x2, y2, 2, &o, &s), NB_OK);
    CHECK_STATUS(nb_spline_eval(s, 2.5, &v), NB_OK);
    CHECK_CLOSE(v, 5.0, 1e-15);
    nb_spline_free(s);
}

static void test_eval_array_and_coefficients(void)
{
    const double x[] = {0.0, 1.0, 2.0, 3.0, 4.0};
    const double y[] = {1.0, 3.0, 2.0, 0.0, 5.0};
    nb_spline *s = NULL;
    CHECK_STATUS(nb_spline_create(x, y, 5, NULL, &s), NB_OK);

    double pts[] = {0.0, 0.25, 1.5, 3.999, 4.0};
    double out[5], single;
    CHECK_STATUS(nb_spline_eval_array(s, pts, 5, out), NB_OK);
    for (int j = 0; j < 5; j++) {
        CHECK_STATUS(nb_spline_eval(s, pts[j], &single), NB_OK);
        CHECK(out[j] == single);
    }
    CHECK_STATUS(nb_spline_eval_array(s, NULL, 0, NULL), NB_OK);

    /* In-place evaluation. */
    CHECK_STATUS(nb_spline_eval_array(s, pts, 5, pts), NB_OK);
    CHECK(memcmp(pts, out, sizeof out) == 0);

    /* Domain error leaves the output untouched. */
    double bad[] = {1.0, 9.0};
    double sentinel[2] = {-123.0, -123.0};
    CHECK_STATUS(nb_spline_eval_array(s, bad, 2, sentinel), NB_ERR_DOMAIN);
    CHECK(sentinel[0] == -123.0 && sentinel[1] == -123.0);
    CHECK(strstr(nb_last_error_message(), "x[1]") != NULL);

    /* Coefficients: row-major, c[i*4 + 0] == y[i]. */
    double c[16];
    CHECK_STATUS(nb_spline_coefficients(s, c, 16), NB_OK);
    for (int i = 0; i < 4; i++) {
        CHECK(c[4 * i] == y[i]);
    }
    double big[20];
    CHECK_STATUS(nb_spline_coefficients(s, big, 20), NB_OK); /* larger buffer is fine */
    CHECK_STATUS(nb_spline_coefficients(s, c, 15), NB_ERR_SIZE);

    /* Knots are a borrowed copy of the input. */
    const double *k = nb_spline_knots(s);
    CHECK(k != NULL && k != x);
    CHECK(memcmp(k, x, sizeof x) == 0);
    nb_spline_free(s);
}

static void test_extrapolation(void)
{
    const double x[] = {0.0, 1.0, 2.0, 3.0};
    const double y[] = {0.0, 1.0, 4.0, 9.0};
    nb_spline *s = NULL;
    double v, y0, yn, d0, dn;

    nb_spline_options o = make_opts(NB_SPLINE_NOT_A_KNOT, NB_EXTRAP_ERROR);
    CHECK_STATUS(nb_spline_create(x, y, 4, &o, &s), NB_OK);
    CHECK_STATUS(nb_spline_eval(s, -0.1, &v), NB_ERR_DOMAIN);
    CHECK(strstr(nb_last_error_message(), "outside") != NULL);
    CHECK_STATUS(nb_spline_eval(s, 3.1, &v), NB_ERR_DOMAIN);
    CHECK_STATUS(nb_spline_eval(s, NAN, &v), NB_ERR_DOMAIN);
    CHECK_STATUS(nb_spline_deriv(s, 3.1, 1, &v), NB_ERR_DOMAIN);
    CHECK_STATUS(nb_spline_integrate(s, -1.0, 1.0, &v), NB_ERR_DOMAIN);
    CHECK_STATUS(nb_spline_integrate(s, 1.0, 4.0, &v), NB_ERR_DOMAIN);
    CHECK_STATUS(nb_spline_eval(s, 3.0, &v), NB_OK); /* both ends are inside */
    CHECK_CLOSE(v, 9.0, 1e-14);
    CHECK_STATUS(nb_spline_eval(s, 0.0, &v), NB_OK);
    CHECK_CLOSE(v, 0.0, 1e-14);
    nb_spline_free(s);

    o.extrap = NB_EXTRAP_CONSTANT;
    CHECK_STATUS(nb_spline_create(x, y, 4, &o, &s), NB_OK);
    CHECK_STATUS(nb_spline_eval(s, -5.0, &v), NB_OK);
    CHECK_CLOSE(v, 0.0, 1e-14);
    CHECK_STATUS(nb_spline_eval(s, 10.0, &v), NB_OK);
    CHECK_CLOSE(v, 9.0, 1e-14);
    CHECK_STATUS(nb_spline_deriv(s, 10.0, 1, &v), NB_OK);
    CHECK(v == 0.0);
    CHECK_STATUS(nb_spline_eval(s, NAN, &v), NB_ERR_DOMAIN);
    /* y = x^2 inside; constant 9 on [3, 5] adds 18; constant 0 on [-2, 0] adds 0. */
    CHECK_STATUS(nb_spline_integrate(s, -2.0, 5.0, &v), NB_OK);
    CHECK_CLOSE(v, 9.0 + 18.0, 1e-12);
    CHECK_STATUS(nb_spline_integrate(s, 5.0, -2.0, &v), NB_OK);
    CHECK_CLOSE(v, -27.0, 1e-12);
    nb_spline_free(s);

    o.extrap = NB_EXTRAP_LINEAR;
    CHECK_STATUS(nb_spline_create(x, y, 4, &o, &s), NB_OK);
    CHECK_STATUS(nb_spline_eval(s, 0.0, &y0), NB_OK);
    CHECK_STATUS(nb_spline_eval(s, 3.0, &yn), NB_OK);
    CHECK_STATUS(nb_spline_deriv(s, 0.0, 1, &d0), NB_OK);
    CHECK_STATUS(nb_spline_deriv(s, 3.0, 1, &dn), NB_OK);
    CHECK_CLOSE(d0, 0.0, 1e-12); /* the data is x^2 */
    CHECK_CLOSE(dn, 6.0, 1e-12);
    CHECK_STATUS(nb_spline_eval(s, -2.0, &v), NB_OK);
    CHECK_CLOSE(v, y0 - 2.0 * d0, 1e-12);
    CHECK_STATUS(nb_spline_eval(s, 4.0, &v), NB_OK);
    CHECK_CLOSE(v, yn + dn, 1e-12);
    CHECK_STATUS(nb_spline_deriv(s, 4.0, 1, &v), NB_OK);
    CHECK_CLOSE(v, dn, 1e-12);
    CHECK_STATUS(nb_spline_deriv(s, 4.0, 2, &v), NB_OK);
    CHECK(v == 0.0);
    /* Integral over [3, 4] of 9 + 6 (t - 3) = 12. */
    CHECK_STATUS(nb_spline_integrate(s, 3.0, 4.0, &v), NB_OK);
    CHECK_CLOSE(v, 12.0, 1e-12);
    nb_spline_free(s);
}

static void test_from_function(void)
{
    nb_spline_options o = make_opts(NB_SPLINE_NATURAL, NB_EXTRAP_ERROR);
    nb_spline *s = NULL;
    int calls = 0;
    CHECK_STATUS(nb_spline_from_function(sample_sin, &calls, 0.0, PI, 41, &o, &s), NB_OK);
    CHECK(calls == 41);
    CHECK(nb_spline_size(s) == 41);
    const double *k = nb_spline_knots(s);
    CHECK(k[0] == 0.0 && k[40] == PI);
    double v;
    CHECK_STATUS(nb_spline_integrate(s, 0.0, PI, &v), NB_OK);
    CHECK_CLOSE(v, 2.0, 1e-5);
    nb_spline_free(s);

    /* NULL userdata is allowed. */
    CHECK_STATUS(nb_spline_from_function(sample_sin, NULL, 0.0, 1.0, 5, NULL, &s), NB_OK);
    nb_spline_free(s);

    /* Callback abort: stops at the first failure and leaves out untouched. */
    calls = 0;
    s = NULL;
    CHECK_STATUS(nb_spline_from_function(sample_fail_after_3, &calls, 0.0, 1.0, 10, &o, &s),
                 NB_ERR_CALLBACK);
    CHECK(calls == 4);
    CHECK(s == NULL);
    CHECK(strstr(nb_last_error_message(), "returned 42") != NULL);

    /* Argument errors. */
    CHECK_STATUS(nb_spline_from_function(NULL, NULL, 0.0, 1.0, 5, NULL, &s), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_from_function(sample_sin, NULL, 0.0, 1.0, 5, NULL, NULL),
                 NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_from_function(sample_sin, NULL, 1.0, 0.0, 5, NULL, &s),
                 NB_ERR_INVALID_ARG);
    CHECK_STATUS(nb_spline_from_function(sample_sin, NULL, 0.0, INFINITY, 5, NULL, &s),
                 NB_ERR_INVALID_ARG);
    CHECK_STATUS(nb_spline_from_function(sample_sin, NULL, 0.0, 1.0, 3, NULL, &s),
                 NB_ERR_INVALID_ARG);
    CHECK_STATUS(nb_spline_from_function(sample_sin, NULL, 1.0, nextafter(1.0, 2.0), 5, NULL, &s),
                 NB_ERR_NOT_SORTED);
}

static void test_copy(void)
{
    const double x[] = {0.0, 1.0, 2.0, 3.0, 4.0};
    const double y[] = {1.0, -1.0, 2.0, 0.5, 0.0};
    nb_spline_options o = make_opts(NB_SPLINE_NATURAL, NB_EXTRAP_LINEAR);
    nb_spline *s = NULL, *t = NULL;
    CHECK_STATUS(nb_spline_create(x, y, 5, &o, &s), NB_OK);
    CHECK_STATUS(nb_spline_copy(s, &t), NB_OK);
    CHECK(t != s);
    CHECK(nb_spline_knots(t) != nb_spline_knots(s));
    nb_spline_free(s); /* the copy is independent */
    double v;
    CHECK_STATUS(nb_spline_eval(t, 2.0, &v), NB_OK);
    CHECK_CLOSE(v, 2.0, 1e-14);
    nb_spline_options got;
    CHECK_STATUS(nb_spline_get_options(t, &got), NB_OK);
    CHECK(got.bc == NB_SPLINE_NATURAL && got.extrap == NB_EXTRAP_LINEAR);
    nb_spline_free(t);
}

static void test_errors(void)
{
    const double x[] = {0.0, 1.0, 2.0, 3.0};
    const double y[] = {0.0, 1.0, 0.0, 1.0};
    nb_spline *s = NULL;
    nb_spline_options o;
    double v, buf[12];

    /* NB_ERR_NULL_ARG. */
    CHECK_STATUS(nb_spline_create(NULL, y, 4, NULL, &s), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_create(x, NULL, 4, NULL, &s), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_create(x, y, 4, NULL, NULL), NB_ERR_NULL_ARG);
    CHECK(strstr(nb_last_error_message(), "out") != NULL);

    CHECK_STATUS(nb_spline_create(x, y, 4, NULL, &s), NB_OK);
    CHECK_STATUS(nb_spline_copy(NULL, &s), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_copy(s, NULL), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_get_options(NULL, &o), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_get_options(s, NULL), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_eval(NULL, 0.5, &v), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_eval(s, 0.5, NULL), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_eval_array(NULL, x, 4, buf), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_eval_array(s, NULL, 4, buf), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_eval_array(s, x, 4, NULL), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_deriv(NULL, 0.5, 1, &v), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_deriv(s, 0.5, 1, NULL), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_integrate(NULL, 0.0, 1.0, &v), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_integrate(s, 0.0, 1.0, NULL), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_coefficients(NULL, buf, 12), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_spline_coefficients(s, NULL, 12), NB_ERR_NULL_ARG);

    /* NULL-safe infallible functions. */
    nb_spline_free(NULL);
    CHECK(nb_spline_size(NULL) == 0);
    CHECK(nb_spline_knots(NULL) == NULL);

    /* NB_ERR_INVALID_ARG: derivative order. */
    CHECK_STATUS(nb_spline_deriv(s, 0.5, 0, &v), NB_ERR_INVALID_ARG);
    CHECK_STATUS(nb_spline_deriv(s, 0.5, 4, &v), NB_ERR_INVALID_ARG);
    CHECK(strstr(nb_last_error_message(), "order") != NULL);
    nb_spline_free(s);

    /* NB_ERR_INVALID_ARG: too few points, bad enums, non-finite data. */
    s = NULL;
    CHECK_STATUS(nb_spline_create(x, y, 3, NULL, &s), NB_ERR_INVALID_ARG); /* not-a-knot */
    o = make_opts(NB_SPLINE_NATURAL, NB_EXTRAP_ERROR);
    CHECK_STATUS(nb_spline_create(x, y, 1, &o, &s), NB_ERR_INVALID_ARG);
    CHECK_STATUS(nb_spline_create(x, y, 0, &o, &s), NB_ERR_INVALID_ARG);
    o.bc = (nb_spline_bc) 7;
    CHECK_STATUS(nb_spline_create(x, y, 4, &o, &s), NB_ERR_INVALID_ARG);
    CHECK(strstr(nb_last_error_message(), "boundary") != NULL);
    o = make_opts(NB_SPLINE_NATURAL, (nb_extrap) -1);
    CHECK_STATUS(nb_spline_create(x, y, 4, &o, &s), NB_ERR_INVALID_ARG);
    o = make_opts(NB_SPLINE_CLAMPED, NB_EXTRAP_ERROR);
    o.deriv_right = NAN;
    CHECK_STATUS(nb_spline_create(x, y, 4, &o, &s), NB_ERR_INVALID_ARG);
    const double y_inf[] = {0.0, INFINITY, 0.0, 1.0};
    CHECK_STATUS(nb_spline_create(x, y_inf, 4, NULL, &s), NB_ERR_INVALID_ARG);
    CHECK(s == NULL);

    /* NB_ERR_NOT_SORTED, with the documented message. */
    const double x_dup[] = {0.0, 1.0, 2.0, 2.0};
    const double x_dec[] = {0.0, 2.0, 1.5, 3.0};
    CHECK_STATUS(nb_spline_create(x_dup, y, 4, NULL, &s), NB_ERR_NOT_SORTED);
    CHECK_STATUS(nb_spline_create(x_dec, y, 4, NULL, &s), NB_ERR_NOT_SORTED);
    CHECK(strcmp(nb_last_error_message(), "x[2] = 1.5 is not greater than x[1] = 2") == 0);
    CHECK(s == NULL);
}

int main(void)
{
    test_options_default();
    test_not_a_knot_cubic();
    test_clamped_cubic();
    test_natural_sin();
    test_eval_array_and_coefficients();
    test_extrapolation();
    test_from_function();
    test_copy();
    test_errors();
    if (failures > 0) {
        fprintf(stderr, "test_spline: %d check(s) failed\n", failures);
        return 1;
    }
    printf("test_spline: all checks passed\n");
    return 0;
}

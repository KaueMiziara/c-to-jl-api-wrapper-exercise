#include "nimbus/spline.h"

#include "internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

struct nb_spline {
    size_t n;               /* number of knots */
    double *x;              /* n knots */
    double *c;              /* (n-1) x 4 coefficients, row-major: c[i*4 + k] */
    nb_spline_options opts; /* options the spline was built with */
};

/* ------------------------------------------------------------------------------------------ */
/* Construction                                                                               */
/* ------------------------------------------------------------------------------------------ */

static nb_status validate_options(const nb_spline_options *opts, size_t n, const char *func)
{
    if (opts->bc != NB_SPLINE_NATURAL && opts->bc != NB_SPLINE_CLAMPED &&
        opts->bc != NB_SPLINE_NOT_A_KNOT) {
        return nb_fail(NB_ERR_INVALID_ARG, "%s: invalid boundary condition %d", func,
                       (int) opts->bc);
    }
    if (opts->extrap != NB_EXTRAP_ERROR && opts->extrap != NB_EXTRAP_CONSTANT &&
        opts->extrap != NB_EXTRAP_LINEAR) {
        return nb_fail(NB_ERR_INVALID_ARG, "%s: invalid extrapolation mode %d", func,
                       (int) opts->extrap);
    }
    size_t min_n = opts->bc == NB_SPLINE_NOT_A_KNOT ? 4 : 2;
    if (n < min_n) {
        return nb_fail(NB_ERR_INVALID_ARG,
                       "%s: need at least %zu points for this boundary "
                       "condition, got %zu",
                       func, min_n, n);
    }
    if (opts->bc == NB_SPLINE_CLAMPED &&
        !(isfinite(opts->deriv_left) && isfinite(opts->deriv_right))) {
        return nb_fail(NB_ERR_INVALID_ARG, "%s: clamped end derivatives must be finite", func);
    }
    return NB_OK;
}

/* Solves a tridiagonal system in place (Thomas algorithm). sub[0] and sup[m-1] are unused.
   The systems built below are strictly diagonally dominant, so no pivoting is needed.
   On return rhs holds the solution; diag and rhs are overwritten. */
static void
solve_tridiagonal(const double *sub, double *diag, const double *sup, double *rhs, size_t m)
{
    for (size_t i = 1; i < m; i++) {
        double w = sub[i] / diag[i - 1];
        diag[i] -= w * sup[i - 1];
        rhs[i] -= w * rhs[i - 1];
    }
    rhs[m - 1] /= diag[m - 1];
    for (size_t i = m - 1; i-- > 0;) {
        rhs[i] = (rhs[i] - sup[i] * rhs[i + 1]) / diag[i];
    }
}

/* Computes the second derivatives M[0..n-1] at the knots. Returns NB_ERR_ALLOC on failure. */
static nb_status second_derivatives(
    const double *x, const double *y, size_t n, const nb_spline_options *opts, double *M)
{
    memset(M, 0, n * sizeof *M);
    if (opts->bc == NB_SPLINE_NATURAL && n == 2) {
        return NB_OK; /* a straight line */
    }

    double *work = malloc(4 * n * sizeof *work);
    if (work == NULL) {
        return nb_fail(NB_ERR_ALLOC, "nb_spline_create: out of memory");
    }
    double *sub = work, *diag = work + n, *sup = work + 2 * n, *rhs = work + 3 * n;

    /* Standard interior equations, row i for knot i (1 <= i <= n-2):
       h[i-1] M[i-1] + 2 (h[i-1] + h[i]) M[i] + h[i] M[i+1] = 6 (d[i] - d[i-1]),
       where h[i] = x[i+1] - x[i] and d[i] = (y[i+1] - y[i]) / h[i]. */
    for (size_t i = 1; i + 1 < n; i++) {
        double h0 = x[i] - x[i - 1], h1 = x[i + 1] - x[i];
        sub[i] = h0;
        diag[i] = 2.0 * (h0 + h1);
        sup[i] = h1;
        rhs[i] = 6.0 * ((y[i + 1] - y[i]) / h1 - (y[i] - y[i - 1]) / h0);
    }

    if (opts->bc == NB_SPLINE_NATURAL) {
        /* M[0] = M[n-1] = 0: solve rows 1..n-2. */
        solve_tridiagonal(sub + 1, diag + 1, sup + 1, rhs + 1, n - 2);
        memcpy(M + 1, rhs + 1, (n - 2) * sizeof *M);
    } else if (opts->bc == NB_SPLINE_CLAMPED) {
        double h0 = x[1] - x[0], hl = x[n - 1] - x[n - 2];
        diag[0] = 2.0 * h0;
        sup[0] = h0;
        rhs[0] = 6.0 * ((y[1] - y[0]) / h0 - opts->deriv_left);
        sub[n - 1] = hl;
        diag[n - 1] = 2.0 * hl;
        rhs[n - 1] = 6.0 * (opts->deriv_right - (y[n - 1] - y[n - 2]) / hl);
        solve_tridiagonal(sub, diag, sup, rhs, n);
        memcpy(M, rhs, n * sizeof *M);
    } else {
        /* Not-a-knot: s''' continuous at x[1] and x[n-2]. That gives
             M[0]   = ((h0 + h1) M[1] - h0 M[2]) / h1
             M[n-1] = ((a + b) M[n-2] - b M[n-3]) / a,  a = h[n-3], b = h[n-2],
           which are substituted into rows 1 and n-2 (n >= 4 keeps those rows distinct). */
        double h0 = x[1] - x[0], h1 = x[2] - x[1];
        diag[1] = (h0 + h1) * (h0 + 2.0 * h1) / h1;
        sup[1] = (h1 - h0) * (h1 + h0) / h1;
        double a = x[n - 2] - x[n - 3], b = x[n - 1] - x[n - 2];
        diag[n - 2] = (a + b) * (2.0 * a + b) / a;
        sub[n - 2] = (a - b) * (a + b) / a;
        solve_tridiagonal(sub + 1, diag + 1, sup + 1, rhs + 1, n - 2);
        memcpy(M + 1, rhs + 1, (n - 2) * sizeof *M);
        M[0] = ((h0 + h1) * M[1] - h0 * M[2]) / h1;
        M[n - 1] = ((a + b) * M[n - 2] - b * M[n - 3]) / a;
    }

    free(work);
    return NB_OK;
}

nb_status nb_spline_create(
    const double *x, const double *y, size_t n, const nb_spline_options *opts, nb_spline **out)
{
    static const char *func = "nb_spline_create";
    NB_CHECK_NULL(x, func);
    NB_CHECK_NULL(y, func);
    NB_CHECK_NULL(out, func);

    nb_spline_options o;
    if (opts != NULL) {
        o = *opts;
    } else {
        nb_spline_options_default(&o);
    }
    nb_status st = validate_options(&o, n, func);
    if (st != NB_OK) {
        return st;
    }
    for (size_t i = 0; i < n; i++) {
        if (!isfinite(x[i]) || !isfinite(y[i])) {
            return nb_fail(NB_ERR_INVALID_ARG, "%s: x[%zu] = %g, y[%zu] = %g is not finite", func,
                           i, x[i], i, y[i]);
        }
        if (i > 0 && !(x[i] > x[i - 1])) {
            return nb_fail(NB_ERR_NOT_SORTED, "x[%zu] = %g is not greater than x[%zu] = %g", i,
                           x[i], i - 1, x[i - 1]);
        }
    }

    nb_spline *s = calloc(1, sizeof *s);
    double *M = malloc(n * sizeof *M);
    if (s != NULL) {
        s->x = malloc(n * sizeof *s->x);
        s->c = malloc(4 * (n - 1) * sizeof *s->c);
    }
    if (s == NULL || M == NULL || s->x == NULL || s->c == NULL) {
        free(M);
        nb_spline_free(s);
        return nb_fail(NB_ERR_ALLOC, "%s: out of memory", func);
    }

    st = second_derivatives(x, y, n, &o, M);
    if (st != NB_OK) {
        free(M);
        nb_spline_free(s);
        return st;
    }

    s->n = n;
    s->opts = o;
    memcpy(s->x, x, n * sizeof *x);
    for (size_t i = 0; i + 1 < n; i++) {
        double h = x[i + 1] - x[i];
        double *ci = s->c + 4 * i;
        ci[0] = y[i];
        ci[1] = (y[i + 1] - y[i]) / h - h * (2.0 * M[i] + M[i + 1]) / 6.0;
        ci[2] = M[i] / 2.0;
        ci[3] = (M[i + 1] - M[i]) / (6.0 * h);
    }
    free(M);
    *out = s;
    return NB_OK;
}

void nb_spline_options_default(nb_spline_options *opts)
{
    if (opts == NULL) {
        return;
    }
    opts->bc = NB_SPLINE_NOT_A_KNOT;
    opts->deriv_left = 0.0;
    opts->deriv_right = 0.0;
    opts->extrap = NB_EXTRAP_ERROR;
}

nb_status nb_spline_from_function(nb_sample_fn f,
                                  void *userdata,
                                  double a,
                                  double b,
                                  size_t n,
                                  const nb_spline_options *opts,
                                  nb_spline **out)
{
    static const char *func = "nb_spline_from_function";
    if (f == NULL) {
        return nb_fail(NB_ERR_NULL_ARG, "%s: argument 'f' is NULL", func);
    }
    NB_CHECK_NULL(out, func);
    if (!(isfinite(a) && isfinite(b) && a < b)) {
        return nb_fail(NB_ERR_INVALID_ARG, "%s: need finite a < b, got a = %g, b = %g", func, a, b);
    }
    nb_spline_options o;
    if (opts != NULL) {
        o = *opts;
    } else {
        nb_spline_options_default(&o);
    }
    nb_status st = validate_options(&o, n, func);
    if (st != NB_OK) {
        return st;
    }

    double *xs = malloc(2 * n * sizeof *xs);
    if (xs == NULL) {
        return nb_fail(NB_ERR_ALLOC, "%s: out of memory", func);
    }
    double *ys = xs + n;
    for (size_t i = 0; i < n; i++) {
        double xi = i + 1 == n ? b : a + (b - a) * ((double) i / (double) (n - 1));
        xs[i] = xi;
        int rc = f(xi, &ys[i], userdata);
        if (rc != 0) {
            free(xs);
            return nb_fail(NB_ERR_CALLBACK, "%s: callback returned %d at x = %g", func, rc, xi);
        }
    }
    st = nb_spline_create(xs, ys, n, &o, out);
    free(xs);
    return st;
}

nb_status nb_spline_copy(const nb_spline *s, nb_spline **out)
{
    NB_CHECK_NULL(s, "nb_spline_copy");
    NB_CHECK_NULL(out, "nb_spline_copy");
    nb_spline *t = calloc(1, sizeof *t);
    if (t != NULL) {
        t->x = malloc(s->n * sizeof *t->x);
        t->c = malloc(4 * (s->n - 1) * sizeof *t->c);
    }
    if (t == NULL || t->x == NULL || t->c == NULL) {
        nb_spline_free(t);
        return nb_fail(NB_ERR_ALLOC, "nb_spline_copy: out of memory");
    }
    t->n = s->n;
    t->opts = s->opts;
    memcpy(t->x, s->x, s->n * sizeof *t->x);
    memcpy(t->c, s->c, 4 * (s->n - 1) * sizeof *t->c);
    *out = t;
    return NB_OK;
}

void nb_spline_free(nb_spline *s)
{
    if (s == NULL) {
        return;
    }
    free(s->x);
    free(s->c);
    free(s);
}

/* ------------------------------------------------------------------------------------------ */
/* Queries                                                                                    */
/* ------------------------------------------------------------------------------------------ */

size_t nb_spline_size(const nb_spline *s)
{
    return s == NULL ? 0 : s->n;
}

nb_status nb_spline_get_options(const nb_spline *s, nb_spline_options *out)
{
    NB_CHECK_NULL(s, "nb_spline_get_options");
    NB_CHECK_NULL(out, "nb_spline_get_options");
    *out = s->opts;
    return NB_OK;
}

const double *nb_spline_knots(const nb_spline *s)
{
    return s == NULL ? NULL : s->x;
}

/* ------------------------------------------------------------------------------------------ */
/* Evaluation                                                                                 */
/* ------------------------------------------------------------------------------------------ */

/* Index i of the interval [x[i], x[i+1]] containing x, clamped to 0..n-2. */
static size_t find_interval(const nb_spline *s, double x)
{
    size_t lo = 0, hi = s->n - 1;
    while (hi - lo > 1) {
        size_t mid = lo + (hi - lo) / 2;
        if (x < s->x[mid]) {
            hi = mid;
        } else {
            lo = mid;
        }
    }
    return lo;
}

/* k-th derivative (0..3) of the polynomial of interval i at offset t = x - x[i]. */
static double poly(const nb_spline *s, size_t i, double t, int k)
{
    const double *c = s->c + 4 * i;
    switch (k) {
    case 0:
        return c[0] + t * (c[1] + t * (c[2] + t * c[3]));
    case 1:
        return c[1] + t * (2.0 * c[2] + t * 3.0 * c[3]);
    case 2:
        return 2.0 * c[2] + 6.0 * c[3] * t;
    default:
        return 6.0 * c[3];
    }
}

/* Value (k = 0) or derivative of the spline at the left (right = 0) or right end. */
static double end_value(const nb_spline *s, int right, int k)
{
    if (!right) {
        return poly(s, 0, 0.0, k);
    }
    size_t last = s->n - 2;
    return poly(s, last, s->x[s->n - 1] - s->x[last], k);
}

static nb_status check_point(const nb_spline *s, double x, const char *func)
{
    if (isnan(x)) {
        return nb_fail(NB_ERR_DOMAIN, "%s: x is NaN", func);
    }
    double lo = s->x[0], hi = s->x[s->n - 1];
    if (s->opts.extrap == NB_EXTRAP_ERROR && (x < lo || x > hi)) {
        return nb_fail(NB_ERR_DOMAIN, "%s: x = %g is outside [%g, %g]", func, x, lo, hi);
    }
    return NB_OK;
}

/* k-th derivative (0..3) of the extended spline at a point already validated by check_point. */
static double eval_checked(const nb_spline *s, double x, int k)
{
    double lo = s->x[0], hi = s->x[s->n - 1];
    if (x < lo || x > hi) {
        int right = x > hi;
        double edge = right ? hi : lo;
        if (k == 0) {
            double y = end_value(s, right, 0);
            if (s->opts.extrap == NB_EXTRAP_LINEAR) {
                y += end_value(s, right, 1) * (x - edge);
            }
            return y;
        }
        if (k == 1 && s->opts.extrap == NB_EXTRAP_LINEAR) {
            return end_value(s, right, 1);
        }
        return 0.0;
    }
    size_t i = find_interval(s, x);
    return poly(s, i, x - s->x[i], k);
}

nb_status nb_spline_eval(const nb_spline *s, double x, double *out)
{
    NB_CHECK_NULL(s, "nb_spline_eval");
    NB_CHECK_NULL(out, "nb_spline_eval");
    nb_status st = check_point(s, x, "nb_spline_eval");
    if (st != NB_OK) {
        return st;
    }
    *out = eval_checked(s, x, 0);
    return NB_OK;
}

nb_status nb_spline_eval_array(const nb_spline *s, const double *x, size_t m, double *out)
{
    static const char *func = "nb_spline_eval_array";
    NB_CHECK_NULL(s, func);
    if (m == 0) {
        return NB_OK;
    }
    NB_CHECK_NULL(x, func);
    NB_CHECK_NULL(out, func);
    for (size_t j = 0; j < m; j++) {
        nb_status st = check_point(s, x[j], func);
        if (st != NB_OK) {
            return nb_fail(st, "%s: x[%zu] = %g is not in the domain [%g, %g]", func, j, x[j],
                           s->x[0], s->x[s->n - 1]);
        }
    }
    for (size_t j = 0; j < m; j++) {
        out[j] = eval_checked(s, x[j], 0);
    }
    return NB_OK;
}

nb_status nb_spline_deriv(const nb_spline *s, double x, int order, double *out)
{
    NB_CHECK_NULL(s, "nb_spline_deriv");
    NB_CHECK_NULL(out, "nb_spline_deriv");
    if (order < 1 || order > 3) {
        return nb_fail(NB_ERR_INVALID_ARG, "nb_spline_deriv: order = %d is not in 1..3", order);
    }
    nb_status st = check_point(s, x, "nb_spline_deriv");
    if (st != NB_OK) {
        return st;
    }
    *out = eval_checked(s, x, order);
    return NB_OK;
}

/* Integral of the extended spline from x[0] to x (negative when x < x[0]). */
static double antiderivative(const nb_spline *s, double x)
{
    double lo = s->x[0], hi = s->x[s->n - 1];
    int linear = s->opts.extrap == NB_EXTRAP_LINEAR;
    if (x < lo) {
        double d = x - lo;
        return end_value(s, 0, 0) * d + (linear ? end_value(s, 0, 1) * d * d / 2.0 : 0.0);
    }
    size_t last = x > hi ? s->n - 2 : find_interval(s, x);
    double total = 0.0;
    for (size_t i = 0; i <= last; i++) {
        const double *c = s->c + 4 * i;
        double t = (i < last || x > hi) ? s->x[i + 1] - s->x[i] : x - s->x[i];
        total += t * (c[0] + t * (c[1] / 2.0 + t * (c[2] / 3.0 + t * c[3] / 4.0)));
    }
    if (x > hi) {
        double d = x - hi;
        total += end_value(s, 1, 0) * d + (linear ? end_value(s, 1, 1) * d * d / 2.0 : 0.0);
    }
    return total;
}

nb_status nb_spline_integrate(const nb_spline *s, double a, double b, double *out)
{
    NB_CHECK_NULL(s, "nb_spline_integrate");
    NB_CHECK_NULL(out, "nb_spline_integrate");
    nb_status st = check_point(s, a, "nb_spline_integrate");
    if (st == NB_OK) {
        st = check_point(s, b, "nb_spline_integrate");
    }
    if (st != NB_OK) {
        return st;
    }
    *out = antiderivative(s, b) - antiderivative(s, a);
    return NB_OK;
}

nb_status nb_spline_coefficients(const nb_spline *s, double *out, size_t len)
{
    NB_CHECK_NULL(s, "nb_spline_coefficients");
    NB_CHECK_NULL(out, "nb_spline_coefficients");
    size_t need = 4 * (s->n - 1);
    if (len < need) {
        return nb_fail(NB_ERR_SIZE, "nb_spline_coefficients: len = %zu, need at least %zu", len,
                       need);
    }
    memcpy(out, s->c, need * sizeof *out);
    return NB_OK;
}

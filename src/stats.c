#include "nimbus/stats.h"

#include "internal.h"

#include <math.h>
#include <stdlib.h>

struct nb_rstats {
    size_t count;
    double mean;
    double m2; /* sum of squared deviations from the mean */
    double min;
    double max;
};

static void rstats_clear(nb_rstats *s)
{
    s->count = 0;
    s->mean = 0.0;
    s->m2 = 0.0;
    s->min = INFINITY;
    s->max = -INFINITY;
}

static void rstats_add(nb_rstats *s, double x)
{
    s->count += 1;
    double delta = x - s->mean;
    s->mean += delta / (double) s->count;
    s->m2 += delta * (x - s->mean);
    if (x < s->min) {
        s->min = x;
    }
    if (x > s->max) {
        s->max = x;
    }
}

static nb_status require_nonempty(const nb_rstats *s, const char *func)
{
    if (s->count == 0) {
        return nb_fail(NB_ERR_INVALID_ARG, "%s: accumulator is empty", func);
    }
    return NB_OK;
}

nb_status nb_rstats_create(nb_rstats **out)
{
    NB_CHECK_NULL(out, "nb_rstats_create");
    nb_rstats *s = malloc(sizeof *s);
    if (s == NULL) {
        return nb_fail(NB_ERR_ALLOC, "nb_rstats_create: out of memory");
    }
    rstats_clear(s);
    *out = s;
    return NB_OK;
}

void nb_rstats_free(nb_rstats *s)
{
    free(s);
}

nb_status nb_rstats_push(nb_rstats *s, double x)
{
    NB_CHECK_NULL(s, "nb_rstats_push");
    rstats_add(s, x);
    return NB_OK;
}

nb_status nb_rstats_push_array(nb_rstats *s, const double *x, size_t n)
{
    NB_CHECK_NULL(s, "nb_rstats_push_array");
    if (n > 0) {
        NB_CHECK_NULL(x, "nb_rstats_push_array");
    }
    for (size_t i = 0; i < n; i++) {
        rstats_add(s, x[i]);
    }
    return NB_OK;
}

nb_status nb_rstats_merge(nb_rstats *dst, const nb_rstats *src)
{
    NB_CHECK_NULL(dst, "nb_rstats_merge");
    NB_CHECK_NULL(src, "nb_rstats_merge");
    const nb_rstats b = *src; /* copy first: dst and src may alias */
    if (b.count == 0) {
        return NB_OK;
    }
    if (dst->count == 0) {
        *dst = b;
        return NB_OK;
    }
    double na = (double) dst->count;
    double nb = (double) b.count;
    double n = na + nb;
    double delta = b.mean - dst->mean;
    dst->mean += delta * nb / n;
    dst->m2 += b.m2 + delta * delta * na * nb / n;
    dst->count += b.count;
    dst->min = fmin(dst->min, b.min);
    dst->max = fmax(dst->max, b.max);
    return NB_OK;
}

void nb_rstats_reset(nb_rstats *s)
{
    if (s != NULL) {
        rstats_clear(s);
    }
}

size_t nb_rstats_count(const nb_rstats *s)
{
    return s == NULL ? 0 : s->count;
}

nb_status nb_rstats_mean(const nb_rstats *s, double *out)
{
    NB_CHECK_NULL(s, "nb_rstats_mean");
    NB_CHECK_NULL(out, "nb_rstats_mean");
    nb_status st = require_nonempty(s, "nb_rstats_mean");
    if (st != NB_OK) {
        return st;
    }
    *out = s->mean;
    return NB_OK;
}

nb_status nb_rstats_variance(const nb_rstats *s, int ddof, double *out)
{
    NB_CHECK_NULL(s, "nb_rstats_variance");
    NB_CHECK_NULL(out, "nb_rstats_variance");
    if (ddof < 0) {
        return nb_fail(NB_ERR_INVALID_ARG, "nb_rstats_variance: ddof = %d is negative", ddof);
    }
    if (s->count <= (size_t) ddof) {
        return nb_fail(NB_ERR_INVALID_ARG,
                       "nb_rstats_variance: need more than ddof = %d observations, have %zu", ddof,
                       s->count);
    }
    *out = s->m2 / (double) (s->count - (size_t) ddof);
    return NB_OK;
}

nb_status nb_rstats_min(const nb_rstats *s, double *out)
{
    NB_CHECK_NULL(s, "nb_rstats_min");
    NB_CHECK_NULL(out, "nb_rstats_min");
    nb_status st = require_nonempty(s, "nb_rstats_min");
    if (st != NB_OK) {
        return st;
    }
    *out = s->min;
    return NB_OK;
}

nb_status nb_rstats_max(const nb_rstats *s, double *out)
{
    NB_CHECK_NULL(s, "nb_rstats_max");
    NB_CHECK_NULL(out, "nb_rstats_max");
    nb_status st = require_nonempty(s, "nb_rstats_max");
    if (st != NB_OK) {
        return st;
    }
    *out = s->max;
    return NB_OK;
}

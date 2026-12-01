/* Tests for the core and stats modules. Plain C, run through CTest. */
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

static void test_core(void)
{
    int major = -1, minor = -1, patch = -1;
    nb_version(&major, &minor, &patch);
    CHECK(major == NB_VERSION_MAJOR && minor == NB_VERSION_MINOR && patch == NB_VERSION_PATCH);
    nb_version(NULL, NULL, NULL); /* must not crash */

    for (int st = NB_OK; st <= NB_ERR_CALLBACK; st++) {
        const char *msg = nb_status_string((nb_status) st);
        CHECK(msg != NULL && strlen(msg) > 0);
    }
    CHECK(strcmp(nb_status_string((nb_status) 999), "unknown status") == 0);

    /* No failure yet on this thread. */
    CHECK(strcmp(nb_last_error_message(), "") == 0);
    CHECK_STATUS(nb_rstats_create(NULL), NB_ERR_NULL_ARG);
    CHECK(strstr(nb_last_error_message(), "nb_rstats_create") != NULL);
}

static void test_basic(void)
{
    nb_rstats *s = NULL;
    CHECK_STATUS(nb_rstats_create(&s), NB_OK);
    CHECK(s != NULL);
    CHECK(nb_rstats_count(s) == 0);

    const double data[] = {2.0, 4.0, 4.0, 4.0, 5.0, 5.0, 7.0, 9.0};
    CHECK_STATUS(nb_rstats_push_array(s, data, 8), NB_OK);
    CHECK(nb_rstats_count(s) == 8);

    double v;
    CHECK_STATUS(nb_rstats_mean(s, &v), NB_OK);
    CHECK_CLOSE(v, 5.0, 1e-14);
    CHECK_STATUS(nb_rstats_variance(s, 0, &v), NB_OK);
    CHECK_CLOSE(v, 4.0, 1e-14);
    CHECK_STATUS(nb_rstats_variance(s, 1, &v), NB_OK);
    CHECK_CLOSE(v, 32.0 / 7.0, 1e-14);
    CHECK_STATUS(nb_rstats_min(s, &v), NB_OK);
    CHECK(v == 2.0);
    CHECK_STATUS(nb_rstats_max(s, &v), NB_OK);
    CHECK(v == 9.0);

    CHECK_STATUS(nb_rstats_push(s, -1.0), NB_OK);
    CHECK(nb_rstats_count(s) == 9);
    CHECK_STATUS(nb_rstats_min(s, &v), NB_OK);
    CHECK(v == -1.0);

    CHECK_STATUS(nb_rstats_push_array(s, NULL, 0), NB_OK); /* empty push is fine */
    CHECK(nb_rstats_count(s) == 9);

    nb_rstats_reset(s);
    CHECK(nb_rstats_count(s) == 0);
    CHECK_STATUS(nb_rstats_mean(s, &v), NB_ERR_INVALID_ARG);

    nb_rstats_free(s);
}

static void test_merge(void)
{
    const double data[] = {1.5, -2.0, 3.25, 8.0, 0.5, 4.0, -7.5, 2.0, 6.0, 1.0};
    nb_rstats *all = NULL, *a = NULL, *b = NULL, *empty = NULL;
    CHECK_STATUS(nb_rstats_create(&all), NB_OK);
    CHECK_STATUS(nb_rstats_create(&a), NB_OK);
    CHECK_STATUS(nb_rstats_create(&b), NB_OK);
    CHECK_STATUS(nb_rstats_create(&empty), NB_OK);
    CHECK_STATUS(nb_rstats_push_array(all, data, 10), NB_OK);
    CHECK_STATUS(nb_rstats_push_array(a, data, 4), NB_OK);
    CHECK_STATUS(nb_rstats_push_array(b, data + 4, 6), NB_OK);

    CHECK_STATUS(nb_rstats_merge(a, b), NB_OK);
    CHECK(nb_rstats_count(a) == 10);
    CHECK(nb_rstats_count(b) == 6); /* src unchanged */
    double x, y;
    nb_rstats_mean(a, &x);
    nb_rstats_mean(all, &y);
    CHECK_CLOSE(x, y, 1e-13);
    nb_rstats_variance(a, 1, &x);
    nb_rstats_variance(all, 1, &y);
    CHECK_CLOSE(x, y, 1e-12);
    nb_rstats_min(a, &x);
    CHECK(x == -7.5);
    nb_rstats_max(a, &x);
    CHECK(x == 8.0);

    /* Merging an empty accumulator is a no-op; merging into an empty one copies. */
    CHECK_STATUS(nb_rstats_merge(a, empty), NB_OK);
    CHECK(nb_rstats_count(a) == 10);
    CHECK_STATUS(nb_rstats_merge(empty, b), NB_OK);
    CHECK(nb_rstats_count(empty) == 6);

    /* Self-merge doubles the data: mean unchanged, population variance unchanged. */
    double mean0, var0;
    nb_rstats_mean(b, &mean0);
    nb_rstats_variance(b, 0, &var0);
    CHECK_STATUS(nb_rstats_merge(b, b), NB_OK);
    CHECK(nb_rstats_count(b) == 12);
    nb_rstats_mean(b, &x);
    CHECK_CLOSE(x, mean0, 1e-13);
    nb_rstats_variance(b, 0, &x);
    CHECK_CLOSE(x, var0, 1e-12);

    nb_rstats_free(all);
    nb_rstats_free(a);
    nb_rstats_free(b);
    nb_rstats_free(empty);
}

static void test_errors(void)
{
    nb_rstats *s = NULL;
    double v = 0.0;
    CHECK_STATUS(nb_rstats_create(&s), NB_OK);

    /* NB_ERR_NULL_ARG on every pointer argument. */
    CHECK_STATUS(nb_rstats_push(NULL, 1.0), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_rstats_push_array(NULL, &v, 1), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_rstats_push_array(s, NULL, 3), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_rstats_merge(NULL, s), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_rstats_merge(s, NULL), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_rstats_mean(NULL, &v), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_rstats_mean(s, NULL), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_rstats_variance(NULL, 0, &v), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_rstats_variance(s, 0, NULL), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_rstats_min(NULL, &v), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_rstats_min(s, NULL), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_rstats_max(NULL, &v), NB_ERR_NULL_ARG);
    CHECK_STATUS(nb_rstats_max(s, NULL), NB_ERR_NULL_ARG);

    /* NULL-safe infallible functions. */
    nb_rstats_free(NULL);
    nb_rstats_reset(NULL);
    CHECK(nb_rstats_count(NULL) == 0);

    /* NB_ERR_INVALID_ARG on empty accumulators and bad ddof. */
    CHECK_STATUS(nb_rstats_mean(s, &v), NB_ERR_INVALID_ARG);
    CHECK(strstr(nb_last_error_message(), "empty") != NULL);
    CHECK_STATUS(nb_rstats_min(s, &v), NB_ERR_INVALID_ARG);
    CHECK_STATUS(nb_rstats_max(s, &v), NB_ERR_INVALID_ARG);
    CHECK_STATUS(nb_rstats_variance(s, 0, &v), NB_ERR_INVALID_ARG);
    CHECK_STATUS(nb_rstats_push(s, 3.0), NB_OK);
    CHECK_STATUS(nb_rstats_variance(s, 0, &v), NB_OK);
    CHECK(v == 0.0);
    CHECK_STATUS(nb_rstats_variance(s, 1, &v), NB_ERR_INVALID_ARG);
    CHECK_STATUS(nb_rstats_variance(s, -1, &v), NB_ERR_INVALID_ARG);
    CHECK(strstr(nb_last_error_message(), "negative") != NULL);

    /* Successful calls leave the last error message in place. */
    CHECK_STATUS(nb_rstats_push(s, 4.0), NB_OK);
    CHECK(strstr(nb_last_error_message(), "negative") != NULL);

    nb_rstats_free(s);
}

int main(void)
{
    test_core();
    test_basic();
    test_merge();
    test_errors();
    if (failures > 0) {
        fprintf(stderr, "test_stats: %d check(s) failed\n", failures);
        return 1;
    }
    printf("test_stats: all checks passed\n");
    return 0;
}

/**
 * @file stats.h
 * @brief Running (streaming) statistics using Welford's algorithm.
 *
 * Objects are not thread-safe; independent objects may be used concurrently from different
 * threads.
 */
#ifndef NIMBUS_STATS_H
#define NIMBUS_STATS_H

#include "nimbus/core.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Opaque running-statistics accumulator. Create with nb_rstats_create(). */
typedef struct nb_rstats nb_rstats;

/**
 * @brief Creates an empty accumulator.
 *
 * @param[out] out Receives the new accumulator, owned by the caller; release it with
 *                 nb_rstats_free(). Untouched on failure.
 * @return ::NB_OK, ::NB_ERR_NULL_ARG or ::NB_ERR_ALLOC.
 */
NB_API nb_status nb_rstats_create(nb_rstats **out);

/**
 * @brief Releases an accumulator.
 *
 * @param s Accumulator to free; NULL is allowed and ignored.
 */
NB_API void nb_rstats_free(nb_rstats *s);

/**
 * @brief Adds one observation.
 *
 * @param s Accumulator.
 * @param x Observation.
 * @return ::NB_OK, ::NB_ERR_NULL_ARG.
 */
NB_API nb_status nb_rstats_push(nb_rstats *s, double x);

/**
 * @brief Adds @p n observations.
 *
 * @param s Accumulator.
 * @param x Array of @p n observations; may be NULL only when @p n is 0. Not retained.
 * @param n Number of observations.
 * @return ::NB_OK, ::NB_ERR_NULL_ARG.
 */
NB_API nb_status nb_rstats_push_array(nb_rstats *s, const double *x, size_t n);

/**
 * @brief Merges the observations summarised by @p src into @p dst (parallel Welford merge).
 *
 * @p src is not modified. @p dst and @p src may be the same object.
 *
 * @param dst Destination accumulator.
 * @param src Source accumulator. Not retained.
 * @return ::NB_OK, ::NB_ERR_NULL_ARG.
 */
NB_API nb_status nb_rstats_merge(nb_rstats *dst, const nb_rstats *src);

/**
 * @brief Removes all observations. NULL is allowed and ignored.
 *
 * @param s Accumulator.
 */
NB_API void nb_rstats_reset(nb_rstats *s);

/**
 * @brief Number of observations.
 *
 * @param s Accumulator; NULL yields 0.
 * @return The number of observations pushed (or merged) since creation or the last reset.
 */
NB_API size_t nb_rstats_count(const nb_rstats *s);

/**
 * @brief Arithmetic mean.
 *
 * @param s Accumulator.
 * @param[out] out Receives the mean.
 * @return ::NB_OK, ::NB_ERR_NULL_ARG, ::NB_ERR_INVALID_ARG if the accumulator is empty.
 */
NB_API nb_status nb_rstats_mean(const nb_rstats *s, double *out);

/**
 * @brief Variance with @p ddof delta degrees of freedom: M2 / (count - ddof).
 *
 * @param s Accumulator.
 * @param ddof 0 for the population variance, 1 for the sample (corrected) variance.
 * @param[out] out Receives the variance.
 * @return ::NB_OK, ::NB_ERR_NULL_ARG, ::NB_ERR_INVALID_ARG if @p ddof < 0 or count <= ddof.
 */
NB_API nb_status nb_rstats_variance(const nb_rstats *s, int ddof, double *out);

/**
 * @brief Smallest observation.
 *
 * @param s Accumulator.
 * @param[out] out Receives the minimum.
 * @return ::NB_OK, ::NB_ERR_NULL_ARG, ::NB_ERR_INVALID_ARG if the accumulator is empty.
 */
NB_API nb_status nb_rstats_min(const nb_rstats *s, double *out);

/**
 * @brief Largest observation.
 *
 * @param s Accumulator.
 * @param[out] out Receives the maximum.
 * @return ::NB_OK, ::NB_ERR_NULL_ARG, ::NB_ERR_INVALID_ARG if the accumulator is empty.
 */
NB_API nb_status nb_rstats_max(const nb_rstats *s, double *out);

#ifdef __cplusplus
}
#endif

#endif /* NIMBUS_STATS_H */

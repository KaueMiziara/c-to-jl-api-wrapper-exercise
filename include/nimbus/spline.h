/**
 * @file spline.h
 * @brief One-dimensional cubic spline interpolation.
 *
 * A spline built from knots x[0] < x[1] < ... < x[n-1] is a piecewise cubic polynomial with
 * continuous first and second derivatives. Objects are immutable after creation; they are not
 * guaranteed thread-safe (only the error message is thread-local), but independent objects may
 * be used concurrently from different threads.
 */
#ifndef NIMBUS_SPLINE_H
#define NIMBUS_SPLINE_H

#include "nimbus/core.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief End (boundary) condition used to close the spline system. */
typedef enum {
    NB_SPLINE_NATURAL = 0,   /**< s'' = 0 at both ends. Needs n >= 2. */
    NB_SPLINE_CLAMPED = 1,   /**< s' given at both ends (deriv_left/deriv_right). Needs n >= 2. */
    NB_SPLINE_NOT_A_KNOT = 2 /**< s''' continuous at x[1] and x[n-2]. Needs n >= 4. */
} nb_spline_bc;

/** @brief Behaviour when evaluating outside [x[0], x[n-1]]. */
typedef enum {
    NB_EXTRAP_ERROR = 0,    /**< Return ::NB_ERR_DOMAIN. */
    NB_EXTRAP_CONSTANT = 1, /**< Hold the end value (all derivatives are 0 outside). */
    NB_EXTRAP_LINEAR = 2    /**< Continue with the end slope (derivatives of order >= 2 are 0). */
} nb_extrap;

/** @brief Options for building a spline. Initialise with nb_spline_options_default(). */
typedef struct {
    nb_spline_bc bc;    /**< Boundary condition. */
    double deriv_left;  /**< s'(x[0]); used only when bc == ::NB_SPLINE_CLAMPED. */
    double deriv_right; /**< s'(x[n-1]); used only when bc == ::NB_SPLINE_CLAMPED. */
    nb_extrap extrap;   /**< Extrapolation mode. */
} nb_spline_options;

/** @brief Opaque cubic spline. Create with nb_spline_create() or nb_spline_from_function(). */
typedef struct nb_spline nb_spline;

/**
 * @brief Fills @p opts with the defaults: ::NB_SPLINE_NOT_A_KNOT, derivatives 0.0,
 *        ::NB_EXTRAP_ERROR.
 *
 * @param[out] opts Options to fill; NULL is allowed and ignored.
 */
NB_API void nb_spline_options_default(nb_spline_options *opts);

/**
 * @brief Builds a cubic spline through the points (x[i], y[i]).
 *
 * @param x Knots, strictly increasing, length @p n. Copied; not retained.
 * @param y Values, length @p n. Copied; not retained.
 * @param n Number of points: >= 4 for ::NB_SPLINE_NOT_A_KNOT, >= 2 otherwise.
 * @param opts Options, or NULL for the defaults. Copied; not retained.
 * @param[out] out Receives the new spline, owned by the caller; release it with
 *                 nb_spline_free(). Untouched on failure.
 * @return ::NB_OK, ::NB_ERR_NULL_ARG, ::NB_ERR_INVALID_ARG (bad enum value, @p n too small,
 *         non-finite value), ::NB_ERR_NOT_SORTED, ::NB_ERR_ALLOC.
 */
NB_API nb_status nb_spline_create(
    const double *x, const double *y, size_t n, const nb_spline_options *opts, nb_spline **out);

/**
 * @brief Sampling callback for nb_spline_from_function().
 *
 * @param x Point at which to sample.
 * @param[out] y Receives f(x).
 * @param userdata The pointer given to nb_spline_from_function(), passed through untouched.
 * @return 0 on success; any nonzero value aborts the build with ::NB_ERR_CALLBACK.
 */
typedef int (*nb_sample_fn)(double x, double *y, void *userdata);

/**
 * @brief Samples @p f at @p n equispaced points in [a, b] (both ends included) and builds a
 *        spline through the samples.
 *
 * The callback is invoked synchronously, in increasing order of x, from the calling thread, and
 * never after this function returns.
 *
 * @param f Sampling callback.
 * @param userdata Passed to every call of @p f; may be NULL. Not retained.
 * @param a Left end; must be finite and < @p b.
 * @param b Right end; must be finite.
 * @param n Number of samples; same minimum as nb_spline_create().
 * @param opts Options, or NULL for the defaults. Copied; not retained.
 * @param[out] out Receives the new spline, owned by the caller. Untouched on failure.
 * @return ::NB_OK, ::NB_ERR_NULL_ARG, ::NB_ERR_INVALID_ARG, ::NB_ERR_NOT_SORTED (interval too
 *         small to hold @p n distinct points), ::NB_ERR_CALLBACK, ::NB_ERR_ALLOC.
 */
NB_API nb_status nb_spline_from_function(nb_sample_fn f,
                                         void *userdata,
                                         double a,
                                         double b,
                                         size_t n,
                                         const nb_spline_options *opts,
                                         nb_spline **out);

/**
 * @brief Deep-copies a spline.
 *
 * @param s Spline to copy.
 * @param[out] out Receives the copy, owned by the caller. Untouched on failure.
 * @return ::NB_OK, ::NB_ERR_NULL_ARG, ::NB_ERR_ALLOC.
 */
NB_API nb_status nb_spline_copy(const nb_spline *s, nb_spline **out);

/**
 * @brief Releases a spline. Invalidates any pointer returned by nb_spline_knots().
 *
 * @param s Spline to free; NULL is allowed and ignored.
 */
NB_API void nb_spline_free(nb_spline *s);

/**
 * @brief Number of knots n.
 *
 * @param s Spline; NULL yields 0.
 * @return The number of knots.
 */
NB_API size_t nb_spline_size(const nb_spline *s);

/**
 * @brief Retrieves the options the spline was built with.
 *
 * @param s Spline.
 * @param[out] out Receives a copy of the options.
 * @return ::NB_OK, ::NB_ERR_NULL_ARG.
 */
NB_API nb_status nb_spline_get_options(const nb_spline *s, nb_spline_options *out);

/**
 * @brief Borrowed pointer to the n knots x[0..n-1].
 *
 * @param s Spline; NULL yields NULL.
 * @return Pointer owned by @p s, valid until nb_spline_free(s). Do not free or modify.
 */
NB_API const double *nb_spline_knots(const nb_spline *s);

/**
 * @brief Evaluates the spline at @p x.
 *
 * @param s Spline.
 * @param x Evaluation point. NaN always yields ::NB_ERR_DOMAIN.
 * @param[out] out Receives s(x).
 * @return ::NB_OK, ::NB_ERR_NULL_ARG, ::NB_ERR_DOMAIN.
 */
NB_API nb_status nb_spline_eval(const nb_spline *s, double x, double *out);

/**
 * @brief Evaluates the spline at @p m points.
 *
 * All points are validated before anything is written, so on failure @p out is untouched.
 *
 * @param s Spline.
 * @param x Evaluation points, length @p m; may be NULL only when @p m is 0.
 * @param m Number of points.
 * @param[out] out Receives s(x[i]), length @p m; may be NULL only when @p m is 0. May alias
 *                 @p x exactly (in-place evaluation).
 * @return ::NB_OK, ::NB_ERR_NULL_ARG, ::NB_ERR_DOMAIN.
 */
NB_API nb_status nb_spline_eval_array(const nb_spline *s, const double *x, size_t m, double *out);

/**
 * @brief Evaluates a derivative of the spline at @p x.
 *
 * @param s Spline.
 * @param x Evaluation point. NaN always yields ::NB_ERR_DOMAIN.
 * @param order Derivative order, 1, 2 or 3. The third derivative is piecewise constant; at a
 *              knot the value of the interval to the right is used (left at x[n-1]).
 * @param[out] out Receives the derivative.
 * @return ::NB_OK, ::NB_ERR_NULL_ARG, ::NB_ERR_INVALID_ARG (bad order), ::NB_ERR_DOMAIN.
 */
NB_API nb_status nb_spline_deriv(const nb_spline *s, double x, int order, double *out);

/**
 * @brief Definite integral of the spline from @p a to @p b.
 *
 * a > b is allowed and yields the negated integral. Outside the knot range the extrapolation
 * mode applies: with ::NB_EXTRAP_ERROR either bound outside [x[0], x[n-1]] is an error.
 *
 * @param s Spline.
 * @param a Lower bound.
 * @param b Upper bound.
 * @param[out] out Receives the integral.
 * @return ::NB_OK, ::NB_ERR_NULL_ARG, ::NB_ERR_DOMAIN.
 */
NB_API nb_status nb_spline_integrate(const nb_spline *s, double a, double b, double *out);

/**
 * @brief Writes the (n-1) x 4 polynomial coefficients in row-major order.
 *
 * out[i*4 + k] is the coefficient of (x - x[i])^k on interval i, i.e. [x[i], x[i+1]].
 *
 * @param s Spline.
 * @param[out] out Buffer of at least 4*(n-1) doubles.
 * @param len Length of @p out in doubles.
 * @return ::NB_OK, ::NB_ERR_NULL_ARG, ::NB_ERR_SIZE if @p len < 4*(n-1).
 */
NB_API nb_status nb_spline_coefficients(const nb_spline *s, double *out, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* NIMBUS_SPLINE_H */

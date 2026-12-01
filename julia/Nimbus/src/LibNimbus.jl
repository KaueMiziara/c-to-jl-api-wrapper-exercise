module LibNimbus

using Libdl: Libdl

"""
    libnimbus::String

Path of the shared library used by every binding in this module. Resolved at load time (in
`__init__`, never at precompile time) from `ENV["NIMBUS_LIB"]` if set, otherwise
`<repo>/build/libnimbus.<dlext>`.
"""
global libnimbus::String = ""

const DEFAULT_LIBRARY_PATH = normpath(
    joinpath(@__DIR__, "..", "..", "..", "build", "libnimbus." * Libdl.dlext)
)

function __init__()
    path = get(ENV, "NIMBUS_LIB", DEFAULT_LIBRARY_PATH)
    if Libdl.dlopen(path, Libdl.RTLD_LAZY; throw_error=false) === nothing
        error(
            "Nimbus: cannot load the C library at \"$path\". Build it with " *
            "`cmake -B build && cmake --build build` in the repository root, or set " *
            "ENV[\"NIMBUS_LIB\"] to the path of libnimbus.",
        )
    end
    global libnimbus = path
    return nothing
end

"""
    nb_status

Status code returned by every fallible nimbus function.

On any value other than ::NB\\_OK, a human-readable detail message is available from [`nb_last_error_message`](@ref)() on the same thread.
"""
@enum nb_status::UInt32 begin
    NB_OK = 0
    NB_ERR_NULL_ARG = 1
    NB_ERR_INVALID_ARG = 2
    NB_ERR_ALLOC = 3
    NB_ERR_DOMAIN = 4
    NB_ERR_NOT_SORTED = 5
    NB_ERR_SIZE = 6
    NB_ERR_CALLBACK = 7
end

"""
    nb_status_string(status)

Returns a short, static description of a status code.

# Arguments
* `status`: Any value; unknown values yield "unknown status".
# Returns
A pointer to a static string with program lifetime. Never NULL. Do not free.
"""
function nb_status_string(status)
    @ccall libnimbus.nb_status_string(status::nb_status)::Ptr{Cchar}
end

"""
    nb_last_error_message()

Returns the detail message of the last failing nimbus call on the calling thread.

The message is stored in thread-local storage. Successful calls do not clear it.

# Returns
A pointer to a thread-local, NUL-terminated buffer; "" if no call has failed on this thread yet. The pointer stays valid for the lifetime of the thread, but its contents are overwritten by the next failing nimbus call on the same thread. Do not free.
"""
function nb_last_error_message()
    @ccall libnimbus.nb_last_error_message()::Ptr{Cchar}
end

"""
    nb_version(major, minor, patch)

Reports the runtime version of the library.

Any of the output pointers may be NULL, in which case that component is not written.

# Arguments
* `major`:\\[out\\] Receives the major version.
* `minor`:\\[out\\] Receives the minor version.
* `patch`:\\[out\\] Receives the patch version.
"""
function nb_version(major, minor, patch)
    @ccall libnimbus.nb_version(major::Ptr{Cint}, minor::Ptr{Cint}, patch::Ptr{Cint})::Cvoid
end

"""
    nb_spline_bc

End (boundary) condition used to close the spline system.
"""
@enum nb_spline_bc::UInt32 begin
    NB_SPLINE_NATURAL = 0
    NB_SPLINE_CLAMPED = 1
    NB_SPLINE_NOT_A_KNOT = 2
end

"""
    nb_extrap

Behaviour when evaluating outside [x[0], x[n-1]].
"""
@enum nb_extrap::UInt32 begin
    NB_EXTRAP_ERROR = 0
    NB_EXTRAP_CONSTANT = 1
    NB_EXTRAP_LINEAR = 2
end

"""
    nb_spline_options

Options for building a spline. Initialise with [`nb_spline_options_default`](@ref)().
"""
struct nb_spline_options
    bc::nb_spline_bc
    deriv_left::Cdouble
    deriv_right::Cdouble
    extrap::nb_extrap
end

mutable struct nb_spline end

"""
    nb_spline_options_default(opts)

Fills `opts` with the defaults: ::NB\\_SPLINE\\_NOT\\_A\\_KNOT, derivatives 0.0, ::NB\\_EXTRAP\\_ERROR.

# Arguments
* `opts`:\\[out\\] Options to fill; NULL is allowed and ignored.
"""
function nb_spline_options_default(opts)
    @ccall libnimbus.nb_spline_options_default(opts::Ptr{nb_spline_options})::Cvoid
end

"""
    nb_spline_create(x, y, n, opts, out)

Builds a cubic spline through the points (x[i], y[i]).

# Arguments
* `x`: Knots, strictly increasing, length `n`. Copied; not retained.
* `y`: Values, length `n`. Copied; not retained.
* `n`: Number of points: >= 4 for ::NB\\_SPLINE\\_NOT\\_A\\_KNOT, >= 2 otherwise.
* `opts`: Options, or NULL for the defaults. Copied; not retained.
* `out`:\\[out\\] Receives the new spline, owned by the caller; release it with [`nb_spline_free`](@ref)(). Untouched on failure.
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG, ::NB\\_ERR\\_INVALID\\_ARG (bad enum value, `n` too small, non-finite value), ::NB\\_ERR\\_NOT\\_SORTED, ::NB\\_ERR\\_ALLOC.
"""
function nb_spline_create(x, y, n, opts, out)
    @ccall libnimbus.nb_spline_create(
        x::Ptr{Cdouble},
        y::Ptr{Cdouble},
        n::Csize_t,
        opts::Ptr{nb_spline_options},
        out::Ptr{Ptr{nb_spline}},
    )::nb_status
end

# typedef int ( * nb_sample_fn ) ( double x , double * y , void * userdata )
"""
Sampling callback for [`nb_spline_from_function`](@ref)().

# Arguments
* `x`: Point at which to sample.
* `y`:\\[out\\] Receives f(x).
* `userdata`: The pointer given to [`nb_spline_from_function`](@ref)(), passed through untouched.
# Returns
0 on success; any nonzero value aborts the build with ::NB\\_ERR\\_CALLBACK.
"""
const nb_sample_fn = Ptr{Cvoid}

"""
    nb_spline_from_function(f, userdata, a, b, n, opts, out)

Samples `f` at `n` equispaced points in [a, b] (both ends included) and builds a spline through the samples.

The callback is invoked synchronously, in increasing order of x, from the calling thread, and never after this function returns.

# Arguments
* `f`: Sampling callback.
* `userdata`: Passed to every call of `f`; may be NULL. Not retained.
* `a`: Left end; must be finite and < `b`.
* `b`: Right end; must be finite.
* `n`: Number of samples; same minimum as [`nb_spline_create`](@ref)().
* `opts`: Options, or NULL for the defaults. Copied; not retained.
* `out`:\\[out\\] Receives the new spline, owned by the caller. Untouched on failure.
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG, ::NB\\_ERR\\_INVALID\\_ARG, ::NB\\_ERR\\_NOT\\_SORTED (interval too small to hold `n` distinct points), ::NB\\_ERR\\_CALLBACK, ::NB\\_ERR\\_ALLOC.
"""
function nb_spline_from_function(f, userdata, a, b, n, opts, out)
    @ccall libnimbus.nb_spline_from_function(
        f::nb_sample_fn,
        userdata::Ptr{Cvoid},
        a::Cdouble,
        b::Cdouble,
        n::Csize_t,
        opts::Ptr{nb_spline_options},
        out::Ptr{Ptr{nb_spline}},
    )::nb_status
end

"""
    nb_spline_copy(s, out)

Deep-copies a spline.

# Arguments
* `s`: Spline to copy.
* `out`:\\[out\\] Receives the copy, owned by the caller. Untouched on failure.
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG, ::NB\\_ERR\\_ALLOC.
"""
function nb_spline_copy(s, out)
    @ccall libnimbus.nb_spline_copy(s::Ptr{nb_spline}, out::Ptr{Ptr{nb_spline}})::nb_status
end

"""
    nb_spline_free(s)

Releases a spline. Invalidates any pointer returned by [`nb_spline_knots`](@ref)().

# Arguments
* `s`: Spline to free; NULL is allowed and ignored.
"""
function nb_spline_free(s)
    @ccall libnimbus.nb_spline_free(s::Ptr{nb_spline})::Cvoid
end

"""
    nb_spline_size(s)

Number of knots n.

# Arguments
* `s`: Spline; NULL yields 0.
# Returns
The number of knots.
"""
function nb_spline_size(s)
    @ccall libnimbus.nb_spline_size(s::Ptr{nb_spline})::Csize_t
end

"""
    nb_spline_get_options(s, out)

Retrieves the options the spline was built with.

# Arguments
* `s`: Spline.
* `out`:\\[out\\] Receives a copy of the options.
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG.
"""
function nb_spline_get_options(s, out)
    @ccall libnimbus.nb_spline_get_options(
        s::Ptr{nb_spline}, out::Ptr{nb_spline_options}
    )::nb_status
end

"""
    nb_spline_knots(s)

Borrowed pointer to the n knots x[0..n-1].

# Arguments
* `s`: Spline; NULL yields NULL.
# Returns
Pointer owned by `s`, valid until [`nb_spline_free`](@ref)(s). Do not free or modify.
"""
function nb_spline_knots(s)
    @ccall libnimbus.nb_spline_knots(s::Ptr{nb_spline})::Ptr{Cdouble}
end

"""
    nb_spline_eval(s, x, out)

Evaluates the spline at `x`.

# Arguments
* `s`: Spline.
* `x`: Evaluation point. NaN always yields ::NB\\_ERR\\_DOMAIN.
* `out`:\\[out\\] Receives s(x).
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG, ::NB\\_ERR\\_DOMAIN.
"""
function nb_spline_eval(s, x, out)
    @ccall libnimbus.nb_spline_eval(
        s::Ptr{nb_spline}, x::Cdouble, out::Ptr{Cdouble}
    )::nb_status
end

"""
    nb_spline_eval_array(s, x, m, out)

Evaluates the spline at `m` points.

All points are validated before anything is written, so on failure `out` is untouched.

# Arguments
* `s`: Spline.
* `x`: Evaluation points, length `m`; may be NULL only when `m` is 0.
* `m`: Number of points.
* `out`:\\[out\\] Receives s(x[i]), length `m`; may be NULL only when `m` is 0. May alias `x` exactly (in-place evaluation).
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG, ::NB\\_ERR\\_DOMAIN.
"""
function nb_spline_eval_array(s, x, m, out)
    @ccall libnimbus.nb_spline_eval_array(
        s::Ptr{nb_spline}, x::Ptr{Cdouble}, m::Csize_t, out::Ptr{Cdouble}
    )::nb_status
end

"""
    nb_spline_deriv(s, x, order, out)

Evaluates a derivative of the spline at `x`.

# Arguments
* `s`: Spline.
* `x`: Evaluation point. NaN always yields ::NB\\_ERR\\_DOMAIN.
* `order`: Derivative order, 1, 2 or 3. The third derivative is piecewise constant; at a knot the value of the interval to the right is used (left at x[n-1]).
* `out`:\\[out\\] Receives the derivative.
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG, ::NB\\_ERR\\_INVALID\\_ARG (bad order), ::NB\\_ERR\\_DOMAIN.
"""
function nb_spline_deriv(s, x, order, out)
    @ccall libnimbus.nb_spline_deriv(
        s::Ptr{nb_spline}, x::Cdouble, order::Cint, out::Ptr{Cdouble}
    )::nb_status
end

"""
    nb_spline_integrate(s, a, b, out)

Definite integral of the spline from `a` to `b`.

a > b is allowed and yields the negated integral. Outside the knot range the extrapolation mode applies: with ::NB\\_EXTRAP\\_ERROR either bound outside [x[0], x[n-1]] is an error.

# Arguments
* `s`: Spline.
* `a`: Lower bound.
* `b`: Upper bound.
* `out`:\\[out\\] Receives the integral.
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG, ::NB\\_ERR\\_DOMAIN.
"""
function nb_spline_integrate(s, a, b, out)
    @ccall libnimbus.nb_spline_integrate(
        s::Ptr{nb_spline}, a::Cdouble, b::Cdouble, out::Ptr{Cdouble}
    )::nb_status
end

"""
    nb_spline_coefficients(s, out, len)

Writes the (n-1) x 4 polynomial coefficients in row-major order.

out[i*4 + k] is the coefficient of (x - x[i])^k on interval i, i.e. [x[i], x[i+1]].

# Arguments
* `s`: Spline.
* `out`:\\[out\\] Buffer of at least 4*(n-1) doubles.
* `len`: Length of `out` in doubles.
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG, ::NB\\_ERR\\_SIZE if `len` < 4*(n-1).
"""
function nb_spline_coefficients(s, out, len)
    @ccall libnimbus.nb_spline_coefficients(
        s::Ptr{nb_spline}, out::Ptr{Cdouble}, len::Csize_t
    )::nb_status
end

mutable struct nb_rstats end

"""
    nb_rstats_create(out)

Creates an empty accumulator.

# Arguments
* `out`:\\[out\\] Receives the new accumulator, owned by the caller; release it with [`nb_rstats_free`](@ref)(). Untouched on failure.
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG or ::NB\\_ERR\\_ALLOC.
"""
function nb_rstats_create(out)
    @ccall libnimbus.nb_rstats_create(out::Ptr{Ptr{nb_rstats}})::nb_status
end

"""
    nb_rstats_free(s)

Releases an accumulator.

# Arguments
* `s`: Accumulator to free; NULL is allowed and ignored.
"""
function nb_rstats_free(s)
    @ccall libnimbus.nb_rstats_free(s::Ptr{nb_rstats})::Cvoid
end

"""
    nb_rstats_push(s, x)

Adds one observation.

# Arguments
* `s`: Accumulator.
* `x`: Observation.
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG.
"""
function nb_rstats_push(s, x)
    @ccall libnimbus.nb_rstats_push(s::Ptr{nb_rstats}, x::Cdouble)::nb_status
end

"""
    nb_rstats_push_array(s, x, n)

Adds `n` observations.

# Arguments
* `s`: Accumulator.
* `x`: Array of `n` observations; may be NULL only when `n` is 0. Not retained.
* `n`: Number of observations.
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG.
"""
function nb_rstats_push_array(s, x, n)
    @ccall libnimbus.nb_rstats_push_array(
        s::Ptr{nb_rstats}, x::Ptr{Cdouble}, n::Csize_t
    )::nb_status
end

"""
    nb_rstats_merge(dst, src)

Merges the observations summarised by `src` into `dst` (parallel Welford merge).

`src` is not modified. `dst` and `src` may be the same object.

# Arguments
* `dst`: Destination accumulator.
* `src`: Source accumulator. Not retained.
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG.
"""
function nb_rstats_merge(dst, src)
    @ccall libnimbus.nb_rstats_merge(dst::Ptr{nb_rstats}, src::Ptr{nb_rstats})::nb_status
end

"""
    nb_rstats_reset(s)

Removes all observations. NULL is allowed and ignored.

# Arguments
* `s`: Accumulator.
"""
function nb_rstats_reset(s)
    @ccall libnimbus.nb_rstats_reset(s::Ptr{nb_rstats})::Cvoid
end

"""
    nb_rstats_count(s)

Number of observations.

# Arguments
* `s`: Accumulator; NULL yields 0.
# Returns
The number of observations pushed (or merged) since creation or the last reset.
"""
function nb_rstats_count(s)
    @ccall libnimbus.nb_rstats_count(s::Ptr{nb_rstats})::Csize_t
end

"""
    nb_rstats_mean(s, out)

Arithmetic mean.

# Arguments
* `s`: Accumulator.
* `out`:\\[out\\] Receives the mean.
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG, ::NB\\_ERR\\_INVALID\\_ARG if the accumulator is empty.
"""
function nb_rstats_mean(s, out)
    @ccall libnimbus.nb_rstats_mean(s::Ptr{nb_rstats}, out::Ptr{Cdouble})::nb_status
end

"""
    nb_rstats_variance(s, ddof, out)

Variance with `ddof` delta degrees of freedom: M2 / (count - ddof).

# Arguments
* `s`: Accumulator.
* `ddof`: 0 for the population variance, 1 for the sample (corrected) variance.
* `out`:\\[out\\] Receives the variance.
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG, ::NB\\_ERR\\_INVALID\\_ARG if `ddof` < 0 or count <= ddof.
"""
function nb_rstats_variance(s, ddof, out)
    @ccall libnimbus.nb_rstats_variance(
        s::Ptr{nb_rstats}, ddof::Cint, out::Ptr{Cdouble}
    )::nb_status
end

"""
    nb_rstats_min(s, out)

Smallest observation.

# Arguments
* `s`: Accumulator.
* `out`:\\[out\\] Receives the minimum.
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG, ::NB\\_ERR\\_INVALID\\_ARG if the accumulator is empty.
"""
function nb_rstats_min(s, out)
    @ccall libnimbus.nb_rstats_min(s::Ptr{nb_rstats}, out::Ptr{Cdouble})::nb_status
end

"""
    nb_rstats_max(s, out)

Largest observation.

# Arguments
* `s`: Accumulator.
* `out`:\\[out\\] Receives the maximum.
# Returns
::NB\\_OK, ::NB\\_ERR\\_NULL\\_ARG, ::NB\\_ERR\\_INVALID\\_ARG if the accumulator is empty.
"""
function nb_rstats_max(s, out)
    @ccall libnimbus.nb_rstats_max(s::Ptr{nb_rstats}, out::Ptr{Cdouble})::nb_status
end

const NB_VERSION_MAJOR = 0

const NB_VERSION_MINOR = 1

const NB_VERSION_PATCH = 0

# exports
const PREFIXES = ["nb_", "NB_"]
for name in names(@__MODULE__; all=true), prefix in PREFIXES
    if startswith(string(name), prefix)
        @eval export $name
    end
end

end # module

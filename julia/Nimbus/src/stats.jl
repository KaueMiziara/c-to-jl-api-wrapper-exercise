# High-level wrapper for the C `stats` module (nb_rstats_*).
#
# This file is the project's reference for how a C module is wrapped; see CONTRIBUTING.md.
# Everything that touches `Ptr`, `Cint` or `LibNimbus` stays in the private helpers below or in
# the bodies of the public methods; no public signature or return value exposes a C type.

"""
    RunningStats()
    RunningStats(xs)
    RunningStats(f::Function)

Streaming accumulator for count, mean, variance, minimum and maximum, computed in one pass
with Welford's algorithm in the nimbus C library. Memory use is constant in the number of
observations.

- `RunningStats()` creates an empty accumulator.
- `RunningStats(xs)` creates one holding every element of the iterable `xs` (elements must be
  `Real`).
- `RunningStats(f)` (do-block form) creates an empty accumulator, passes it to `f`, closes it
  afterwards (even if `f` throws) and returns `f`'s result.

Supports `push!`, `append!`, `merge!`, `merge`, `copy`, `empty!`, `length`, `isempty`,
`Statistics.mean`, `Statistics.var`, `Statistics.std`, `minimum`, `maximum`, `close` and
`isopen`.

The C object is released by `close` or, if you never call it, by the garbage collector. Using
the object after `close` throws an `InvalidStateException`.

Thread safety: a `RunningStats` is **not** thread-safe; guard concurrent use of one object with
a lock. Different objects may be used from different threads at the same time.

# Examples
```julia
julia> using Statistics

julia> s = RunningStats([2, 4, 4, 4, 5, 5, 7, 9]);

julia> length(s), mean(s), var(s; corrected=false), minimum(s), maximum(s)
(8, 5.0, 4.0, 2.0, 9.0)

julia> push!(s, 10.5); length(s)
9

julia> RunningStats() do acc
           append!(acc, 1:100)
           mean(acc)
       end
50.5
```
"""
mutable struct RunningStats
    handle::Ptr{LibNimbus.nb_rstats}

    function RunningStats()
        out = Ref{Ptr{LibNimbus.nb_rstats}}(C_NULL)
        @check LibNimbus.nb_rstats_create(out)
        return finalizer(_release!, new(out[]))
    end
end

RunningStats(xs) = append!(RunningStats(), xs)

function RunningStats(f::Function)
    s = RunningStats()
    try
        return f(s)
    finally
        close(s)
    end
end

# ---------------------------------------------------------------------------------------------
# Ownership
# ---------------------------------------------------------------------------------------------

# Used both as the finalizer and by `close`: no throwing, printing or task switches here.
function _release!(s::RunningStats)
    handle = s.handle
    s.handle = C_NULL
    LibNimbus.nb_rstats_free(handle)  # NULL-safe, so a second call is a no-op
    return nothing
end

"""
    close(s::RunningStats)

Release the C resources held by `s`. Idempotent: closing twice is allowed. Any other use of `s`
afterwards throws an `InvalidStateException`.

# Examples
```julia
julia> s = RunningStats([1.0, 2.0]);

julia> close(s); close(s); isopen(s)
false
```
"""
Base.close(s::RunningStats) = _release!(s)

"""
    isopen(s::RunningStats) -> Bool

Whether `s` still owns its C object, i.e. has not been closed.

# Examples
```julia
julia> s = RunningStats(); isopen(s)
true
```
"""
Base.isopen(s::RunningStats) = s.handle != C_NULL

# Lets `s` be passed directly to `LibNimbus` functions. `ccall` keeps `s` rooted for the
# duration of the call, so the finalizer cannot free the handle mid-call. This is also the
# single place that guards against use after `close`.
function Base.unsafe_convert(::Type{Ptr{LibNimbus.nb_rstats}}, s::RunningStats)
    isopen(s) || _throw_closed()
    return s.handle
end

@noinline _throw_closed() = throw(InvalidStateException("RunningStats is closed", :closed))

# ---------------------------------------------------------------------------------------------
# Adding observations
# ---------------------------------------------------------------------------------------------

"""
    push!(s::RunningStats, x::Real) -> s

Add the observation `x`.

# Examples
```julia
julia> s = RunningStats(); push!(s, 3); push!(s, 4.5); length(s)
2
```
"""
function Base.push!(s::RunningStats, x::Real)
    @check LibNimbus.nb_rstats_push(s, Float64(x))
    return s
end

"""
    append!(s::RunningStats, xs) -> s

Add every element of `xs`. An `AbstractVector{<:Real}` is passed to C in one call, without
copying when it is already a dense `Float64` vector; any other iterable of `Real`s is added
element by element.

# Examples
```julia
julia> s = RunningStats(); append!(s, [1.0, 2.0, 3.0]); append!(s, (x^2 for x in 1:3)); length(s)
6
```
"""
function Base.append!(s::RunningStats, xs::AbstractVector{<:Real})
    buffer = _float64_buffer(xs)
    @check LibNimbus.nb_rstats_push_array(s, buffer, length(buffer))
    return s
end

function Base.append!(s::RunningStats, xs)
    for x in xs
        push!(s, x)
    end
    return s
end

# Contiguous Float64 memory can be handed to C as is; anything else is converted once.
_float64_buffer(xs::DenseVector{Float64}) = xs
_float64_buffer(xs::AbstractVector{<:Real}) = convert(Vector{Float64}, xs)

"""
    merge!(dst::RunningStats, srcs::RunningStats...) -> dst

Fold the observations summarised by each of `srcs` into `dst`, as if they had been pushed into
`dst` directly. The sources are not modified; `dst` may also appear among them.

# Examples
```julia
julia> a = RunningStats(1:4); b = RunningStats(5:10);

julia> merge!(a, b); length(a), length(b)
(10, 6)
```
"""
function Base.merge!(dst::RunningStats, srcs::RunningStats...)
    for src in srcs
        @check LibNimbus.nb_rstats_merge(dst, src)
    end
    return dst
end

"""
    merge(a::RunningStats, others::RunningStats...) -> RunningStats

Return a new accumulator summarising the observations of all arguments, which are left
unchanged.

# Examples
```julia
julia> using Statistics

julia> mean(merge(RunningStats([1, 2]), RunningStats([3, 4])))
2.5
```
"""
Base.merge(a::RunningStats, others::RunningStats...) = merge!(copy(a), others...)

"""
    copy(s::RunningStats) -> RunningStats

Independent accumulator with the same observations as `s`.

# Examples
```julia
julia> s = RunningStats([1, 2]); t = copy(s); push!(t, 3); length(s), length(t)
(2, 3)
```
"""
Base.copy(s::RunningStats) = merge!(RunningStats(), s)

"""
    empty!(s::RunningStats) -> s

Remove all observations.

# Examples
```julia
julia> s = RunningStats(1:3); empty!(s); isempty(s)
true
```
"""
function Base.empty!(s::RunningStats)
    LibNimbus.nb_rstats_reset(s)
    return s
end

# ---------------------------------------------------------------------------------------------
# Queries
# ---------------------------------------------------------------------------------------------

"""
    length(s::RunningStats) -> Int

Number of observations in `s`.

# Examples
```julia
julia> length(RunningStats(1:5))
5
```
"""
Base.length(s::RunningStats) = Int(LibNimbus.nb_rstats_count(s))

"""
    isempty(s::RunningStats) -> Bool

Whether `s` holds no observations.

# Examples
```julia
julia> isempty(RunningStats())
true
```
"""
Base.isempty(s::RunningStats) = length(s) == 0

"""
    mean(s::RunningStats) -> Float64

Arithmetic mean of the observations. Throws an `ArgumentError` if `s` is empty (unlike
`mean(Float64[])`, which returns `NaN`).

# Examples
```julia
julia> using Statistics

julia> mean(RunningStats([1, 2, 6]))
3.0
```
"""
function Statistics.mean(s::RunningStats)
    _require_nonempty(s, "mean")
    return _query(LibNimbus.nb_rstats_mean, s)
end

"""
    var(s::RunningStats; corrected::Bool=true) -> Float64

Variance of the observations. With `corrected=true` (the default, like `Statistics.var`) the sum
of squared deviations is divided by `n - 1`, otherwise by `n`. Throws an `ArgumentError` when
`s` holds too few observations (`n <= 1` if corrected, `n == 0` otherwise).

# Examples
```julia
julia> using Statistics

julia> s = RunningStats([2, 4, 4, 4, 5, 5, 7, 9]);

julia> var(s; corrected=false), var(s) ≈ 32 / 7
(4.0, true)
```
"""
function Statistics.var(s::RunningStats; corrected::Bool=true)
    ddof = corrected ? 1 : 0
    n = length(s)
    n > ddof || throw(
        ArgumentError(
            "var(corrected=$corrected) needs more than $ddof observation(s), got $n"
        ),
    )
    return _query((h, out) -> LibNimbus.nb_rstats_variance(h, Cint(ddof), out), s)
end

"""
    std(s::RunningStats; corrected::Bool=true) -> Float64

Standard deviation, `sqrt(var(s; corrected))`.

# Examples
```julia
julia> using Statistics

julia> std(RunningStats([2, 4, 4, 4, 5, 5, 7, 9]); corrected=false)
2.0
```
"""
Statistics.std(s::RunningStats; corrected::Bool=true) = sqrt(Statistics.var(s; corrected))

"""
    minimum(s::RunningStats) -> Float64

Smallest observation. Throws an `ArgumentError` if `s` is empty, like `minimum` of an empty
collection.

# Examples
```julia
julia> minimum(RunningStats([3, -1, 2]))
-1.0
```
"""
function Base.minimum(s::RunningStats)
    _require_nonempty(s, "minimum")
    return _query(LibNimbus.nb_rstats_min, s)
end

"""
    maximum(s::RunningStats) -> Float64

Largest observation. Throws an `ArgumentError` if `s` is empty, like `maximum` of an empty
collection.

# Examples
```julia
julia> maximum(RunningStats([3, -1, 2]))
3.0
```
"""
function Base.maximum(s::RunningStats)
    _require_nonempty(s, "maximum")
    return _query(LibNimbus.nb_rstats_max, s)
end

# Checks that can be done in Julia are done before calling C, with a Base exception type.
function _require_nonempty(s::RunningStats, what::String)
    isempty(s) && throw(ArgumentError("$what of an empty RunningStats is undefined"))
    return nothing
end

# Calls a getter of the form `nb_status f(const nb_rstats *, double *out)`.
function _query(getter::F, s::RunningStats) where {F}
    out = Ref{Cdouble}()
    @check getter(s, out)
    return out[]
end

# ---------------------------------------------------------------------------------------------
# Display
# ---------------------------------------------------------------------------------------------

function Base.show(io::IO, s::RunningStats)
    if !isopen(s)
        print(io, "RunningStats(<closed>)")
    elseif isempty(s)
        print(io, "RunningStats(n=0)")
    else
        print(io, "RunningStats(n=", length(s), ", mean=", Statistics.mean(s), ")")
    end
    return nothing
end

function Base.show(io::IO, ::MIME"text/plain", s::RunningStats)
    if !isopen(s) || isempty(s)
        show(io, s)
        return nothing
    end
    n = length(s)
    println(io, "RunningStats with ", n, n == 1 ? " observation:" : " observations:")
    println(io, "  mean: ", Statistics.mean(s))
    n > 1 && println(io, "  std:  ", Statistics.std(s))
    println(io, "  min:  ", minimum(s))
    print(io, "  max:  ", maximum(s))
    return nothing
end

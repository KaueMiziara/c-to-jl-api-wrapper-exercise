# Contributing to nimbus

nimbus is a small C11 library with a Julia package (`julia/Nimbus`) on top. This guide covers the
conventions for both. The C rules keep the API easy to bind; the Julia rules keep the wrapper
idiomatic. `julia/Nimbus/src/stats.jl` is the reference implementation of the Julia rules, and
every example below is taken from it unless stated otherwise.

Before sending a change:

```sh
cmake -B build && cmake --build build && ctest --test-dir build      # C tests
cmake --build build --target format-check                            # clang-format
julia --project=julia/Nimbus -e 'using Pkg; Pkg.test()'              # Julia tests
julia --project=julia/Nimbus/format -e 'using JuliaFormatter; exit(format("julia/Nimbus"; overwrite=false) ? 0 : 1)'
```

See README.md for the full set of commands (ASan build, regenerating the bindings).

---

## C guidelines

### Naming

- Public functions and types use the `nb_` prefix; enum constants and macros use `NB_`.
- Opaque types are `nb_<name>` (`nb_rstats`, `nb_spline`), declared as
  `typedef struct nb_<name> nb_<name>;` in the header and defined only in the `.c` file.
- Functions are `nb_<module>_<verb>`: `nb_rstats_push`, `nb_spline_eval`.

### Function shape

- A function that can fail returns `nb_status`, and its outputs are pointer parameters placed
  **last**:

  ```c
  nb_status nb_rstats_mean(const nb_rstats *s, double *out);
  ```

- A constructor writes the new object to its last parameter and leaves it untouched on failure.
- Infallible getters return values directly (`size_t nb_rstats_count(const nb_rstats *s)`).
- `*_free` functions accept NULL. Infallible functions also tolerate NULL (returning 0 or NULL),
  because they cannot report an error.
- Every pointer argument of a fallible function is NULL-checked and returns `NB_ERR_NULL_ARG`.
  The only exception is an array pointer whose length is 0, which may be NULL.
- Every failure goes through `nb_fail(status, fmt, ...)` (in `src/internal.h`). It sets the
  thread-local detail message and returns the status:

  ```c
  return nb_fail(NB_ERR_NOT_SORTED, "x[%zu] = %g is not greater than x[%zu] = %g", ...);
  ```

- Validate everything before writing any output, so a failing call has no partial effects.

### Memory and lifetimes

- Input arrays are copied when the object keeps them; nothing the caller passes in is retained.
- A function returning a **borrowed pointer** documents in the header how long the pointer stays
  valid (for example "valid until `nb_spline_free(s)`. Do not free.").
- Callbacks receive a `void *userdata` that the library passes through unchanged. They are
  only called synchronously, and the header says so.
- The only mutable global state allowed is the `_Thread_local` error message in `core.c`.

### Build and style

- C11 with `-Wall -Wextra -Wpedantic -Werror`. Do not silence a warning; fix it.
- The library is built with `-fvisibility=hidden`. Only declarations marked `NB_API` are
  exported. Internal helpers are never marked.
- Every public declaration has a Doxygen `/** ... */` comment that documents parameters,
  `[out]` parameters, the possible return codes, and the lifetime of any returned pointer.
- Formatting follows `.clang-format`. Run `cmake --build build --target format`, and CI runs
  `format-check`.
- Tests are plain C files in `tests/c/` registered with CTest. Cover the happy paths, **every
  error code** the module can return, and the module's numerical properties. Run the suite under
  `-DNIMBUS_SANITIZE=ON` before merging.

---

## Julia guidelines

The package has two layers:

- `LibNimbus` (`src/LibNimbus.jl`) is **generated** by Clang.jl from `include/nimbus/nimbus.h`.
  Never edit it by hand. Change the header or `gen/` and regenerate (see README.md).
- The high-level files (`errors.jl`, `stats.jl`, ...) are written by hand. They are what users
  see.

### 1. Layering

`ccall`, `Ptr`, `Cint` and the C enums appear only in `LibNimbus` and in the private internals
of the high-level files. The public API never takes or returns a pointer or a C type.

```julia
# Private: the handle field and the LibNimbus calls stay inside the type and its methods.
mutable struct RunningStats
    handle::Ptr{LibNimbus.nb_rstats}
    ...
end

# Public: takes a Real, returns the wrapper. No Ptr or Cdouble appears in the signature.
function Base.push!(s::RunningStats, x::Real)
    @check LibNimbus.nb_rstats_push(s, Float64(x))
    return s
end
```

Errors follow the same rule. `NimbusError.code` is a Julia-side `ErrorCode` enum, not the C
`nb_status`.

### 2. Naming

Types are `CamelCase` and functions are `lowercase`. Mutating functions end in `!`. Don't use
`get_`/`set_` prefixes, and don't repeat the module or type name inside a function name.

```julia
RunningStats                    # not Running_Stats, not NbRstats
empty!(s)                       # not reset(s), not rstats_reset!(s)
length(s)                       # not get_count(s), not stats_count(s)
```

Private helpers start with `_` (`_release!`, `_query`, `_float64_buffer`).

### 3. Extend Base and stdlib generics

If a Base or stdlib function already means what you need, add a method to it instead of
inventing a name. Only add methods for types this package owns, so there is no type piracy.

```julia
Base.length(s::RunningStats) = Int(LibNimbus.nb_rstats_count(s))
Statistics.mean(s::RunningStats) = ...
Base.merge!(dst::RunningStats, srcs::RunningStats...) = ...
Base.copy(s::RunningStats) = merge!(RunningStats(), s)
Base.close(s::RunningStats) = _release!(s)
```

`Base.unsafe_convert(::Type{Ptr{LibNimbus.nb_rstats}}, ::RunningStats)` is not piracy either,
because both the pointer target type and the wrapper belong to this package.

### 4. Errors

Every fallible C call goes through `@check` (in `errors.jl`). It throws a `NimbusError` that
carries the `ErrorCode` and the C library's detail message:

```julia
@check LibNimbus.nb_rstats_merge(dst, src)
```

If a check can be done in Julia before calling C, do it there and throw the matching Base
exception (`ArgumentError`, `DomainError`, `DimensionMismatch`, `BoundsError`, ...). The error
message is then better, and the error type is the one Julia users expect:

```julia
function Statistics.var(s::RunningStats; corrected::Bool=true)
    ddof = corrected ? 1 : 0
    n = length(s)
    n > ddof || throw(ArgumentError("var(corrected=$corrected) needs more than $ddof observation(s), got $n"))
    return _query((h, out) -> LibNimbus.nb_rstats_variance(h, Cint(ddof), out), s)
end
```

The `@check` still stays. It reports what only C can detect (allocation failure, or a future
check the C side adds).

### 5. Resource handling

A type that owns a handle is a `mutable struct` that:

- registers a **finalizer** in its inner constructor;
- has an **idempotent `close`** that frees the handle and sets it to `C_NULL`;
- offers a **do-block constructor** when scoped use makes sense;
- **guards against use after close**, so a closed object throws a Julia error instead of
  crashing.

```julia
function RunningStats()
    out = Ref{Ptr{LibNimbus.nb_rstats}}(C_NULL)
    @check LibNimbus.nb_rstats_create(out)
    return finalizer(_release!, new(out[]))
end

function _release!(s::RunningStats)          # finalizer *and* close
    handle = s.handle
    s.handle = C_NULL
    LibNimbus.nb_rstats_free(handle)         # NULL-safe: second call is a no-op
    return nothing
end

function RunningStats(f::Function)           # RunningStats() do s ... end
    s = RunningStats()
    try
        return f(s)
    finally
        close(s)
    end
end
```

The use-after-close guard lives in one place, the `unsafe_convert` method that lets the wrapper
be passed straight to `LibNimbus` functions:

```julia
function Base.unsafe_convert(::Type{Ptr{LibNimbus.nb_rstats}}, s::RunningStats)
    isopen(s) || _throw_closed()             # InvalidStateException, never a segfault
    return s.handle
end
```

A finalizer must not throw, print (no `@warn`, no `println`), take locks, or switch tasks.
`_release!` only calls a `void` C function.

### 6. Memory safety

`ccall` keeps its arguments alive for the duration of the call. Passing the wrapper or a Julia
array **directly** to a `LibNimbus` function is therefore safe without extra work:

```julia
buffer = _float64_buffer(xs)                                  # a Vector{Float64}
@check LibNimbus.nb_rstats_push_array(s, buffer, length(buffer))  # s and buffer rooted by ccall
```

If a raw pointer is obtained and used *outside* a single `ccall` (`pointer(x)`,
`Base.unsafe_convert`, `unsafe_wrap`, pointer arithmetic), wrap the whole region in
`GC.@preserve` (generic example; `stats.jl` never needs it):

```julia
GC.@preserve x begin
    p = pointer(x)
    @check LibNimbus.some_call(handle, p, length(x))
    @check LibNimbus.other_call(handle, p + 8, length(x) - 1)
end
```

A **borrowed pointer** returned by C (whose lifetime is documented in the header) is either
copied right away into Julia-owned memory, or wrapped (for example with `unsafe_wrap`) in an
object that keeps a reference to the parent wrapper, so the parent can't be finalized while the
view is alive. Write down which of the two you chose, and why.

### 7. Data conventions

- Indices are **1-based** at the public boundary. Convert when C uses 0-based indices.
- **Row-major** C data must not be handed to users as if it were column-major. Either copy it
  into a correctly shaped Julia `Matrix`, or expose an explicit view such as
  `transpose(reshape(buf, ncols, nrows))`. Document the choice and the resulting shape.
- C enums map to Julia `Symbol`s (`:natural`, `:clamped`) or to a Julia-side `@enum`. Never
  expose the generated `LibNimbus` enum. `errors.jl` maps `nb_status` to `ErrorCode`.
- C options structs map to **keyword arguments with defaults**. The wrapper builds the struct
  internally.

(`stats.jl` has no index-, matrix- or options-shaped data. `errors.jl` shows the enum mapping.)

### 8. Generic inputs

Accept `Real`, `AbstractVector{<:Real}` and arbitrary iterables. Convert to `Float64` buffers
internally, and only when the input isn't already in that form:

```julia
_float64_buffer(xs::DenseVector{Float64}) = xs                         # passed to C as is
_float64_buffer(xs::AbstractVector{<:Real}) = convert(Vector{Float64}, xs)  # converted once

Base.append!(s::RunningStats, xs::AbstractVector{<:Real}) = ...  # one C call
Base.append!(s::RunningStats, xs) = (for x in xs; push!(s, x); end; s)  # any iterable
RunningStats(xs) = append!(RunningStats(), xs)
```

### 9. Callbacks

C callbacks are created with `@cfunction` from a **top-level** function (not a closure). Any
Julia state travels through the `void *userdata` argument. A Julia exception must never
unwind through C frames: catch it inside the callback, store it, return the failure code, and
rethrow it after the C call has returned. Skeleton (`stats.jl` has no callbacks):

```julia
# Top-level, concrete C signature, no captured variables.
function _callback(x::Cdouble, out::Ptr{Cdouble}, userdata::Ptr{Cvoid})::Cint
    # 1. recover the Julia state object from `userdata`
    # 2. try: compute, store the result through `out`, return 0
    # 3. catch: record the exception (and backtrace) in the state object, return nonzero
end

# Call site: keep the state object alive (GC.@preserve) while C may call back, and after the
# C call rethrow the recorded exception *before* interpreting the returned status.
```

### 10. Type stability

Public functions are type-stable. Concrete return types are documented (`-> Float64`), and the
tests check them with `@inferred`:

```julia
@test (@inferred mean(s)) ≈ mean(DATA)
@test (@inferred length(s)) === 8
```

When a C function pointer is passed to a helper, use a type parameter so the call specializes
(`_query(getter::F, s) where {F}`).

### 11. Docs

Every exported name has a docstring with its signature, its behaviour, the exceptions it throws,
and an `# Examples` section. Every handle-owning type states its **thread-safety**. For nimbus:
an object is **not** thread-safe, but independent objects may be used concurrently. See the
`RunningStats` docstring.

Methods added to Base generics get a docstring when their behaviour is specific (for example
`mean(s)` throws `ArgumentError` when empty, unlike `mean(Float64[])`).

### 12. Tests

Each public function gets:

- a **happy path**, compared against a trusted reference (here `Statistics.jl`) where one exists;
- its **error paths** (`@test_throws ArgumentError ...`, `@test_throws NimbusError ...`);
- a **GC/lifetime** test: create many objects, drop most of them, call `GC.gc()`, and keep using
  the survivors. Also test double `close` and use after `close`.

Put the tests for module `foo` in `test/test_foo.jl` and include that file from `runtests.jl`.
`Aqua.test_all(Nimbus)` must keep passing.

### Formatting

All Julia code (including the generated `LibNimbus.jl`) is formatted with JuliaFormatter using
`style = "blue"` (`julia/Nimbus/.JuliaFormatter.toml`). Run the formatter command from
README.md before committing.

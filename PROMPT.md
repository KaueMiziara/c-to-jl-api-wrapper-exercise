# Task: build "nimbus", a small scientific C library with a partial Julia wrapper (training exercise)

## Context

I'm practicing writing an idiomatic Julia interface on top of a C API. The real project I'll work on
already exists in C and Julia, and I'll add one module to the Julia side. Build a small version of
that situation for me:

- A small C library called **nimbus** (prefix `nb_`) with three modules: `core`, `stats` and `spline`.
- A Julia package `Nimbus.jl` with:
  - low-level bindings (`LibNimbus`) for the **whole** C API, so the C API is "already integrated";
  - a **high-level, idiomatic wrapper for `core` and `stats` only**. It is the project's existing
    reference code, and its style is what I'll copy.
- The **high-level Julia wrapper for `spline` is left for me to write**. Don't write it on `main`.

Keep the scope small: the C side should be a few hundred lines in total. The C code has to be correct
and tested, but it doesn't need to be fast.

## Repository layout

```
nimbus/
├── .clang-format
├── .editorconfig
├── .gitignore
├── CMakeLists.txt
├── CONTRIBUTING.md          # C and Julia guidelines (see below)
├── EXERCISE.md              # my assignment (see below)
├── README.md                # build + test instructions
├── include/nimbus/
│   ├── nimbus.h             # umbrella header
│   ├── core.h
│   ├── stats.h
│   └── spline.h
├── src/
│   ├── core.c
│   ├── stats.c
│   └── spline.c
├── tests/c/                 # plain C tests run through CTest (no external framework)
│   ├── test_stats.c
│   └── test_spline.c
├── examples/c/spline_demo.c
└── julia/Nimbus/
    ├── Project.toml
    ├── .JuliaFormatter.toml
    ├── gen/                 # Clang.jl generator (generator.jl + generator.toml)
    ├── src/
    │   ├── Nimbus.jl        # module entry: includes, exports
    │   ├── LibNimbus.jl     # generated low-level bindings (committed)
    │   ├── errors.jl        # NimbusError, @check
    │   └── stats.jl         # high-level RunningStats wrapper
    └── test/
        ├── runtests.jl
        ├── test_core.jl
        └── test_stats.jl
```

## C API specification

### core.h

```c
typedef enum {
    NB_OK = 0,
    NB_ERR_NULL_ARG,     /* required pointer argument was NULL */
    NB_ERR_INVALID_ARG,  /* argument out of its valid set (e.g. bad enum, n too small) */
    NB_ERR_ALLOC,        /* allocation failed */
    NB_ERR_DOMAIN,       /* evaluation point outside the valid domain */
    NB_ERR_NOT_SORTED,   /* input abscissae not strictly increasing */
    NB_ERR_SIZE,         /* caller-provided buffer too small */
    NB_ERR_CALLBACK      /* user callback signalled failure */
} nb_status;

const char *nb_status_string(nb_status status);   /* static string, never NULL */
const char *nb_last_error_message(void);          /* thread-local detail message of the last
                                                     failing call on this thread; "" if none */
void nb_version(int *major, int *minor, int *patch);
```

Every failing function sets the thread-local detail message (for example
`"x[3] = 1.5 is not greater than x[2] = 2.0"`).

### stats.h (reference module, already wrapped in Julia)

A running-statistics accumulator using Welford's algorithm:

```c
typedef struct nb_rstats nb_rstats;

nb_status nb_rstats_create(nb_rstats **out);
void      nb_rstats_free(nb_rstats *s);                 /* NULL-safe */
nb_status nb_rstats_push(nb_rstats *s, double x);
nb_status nb_rstats_push_array(nb_rstats *s, const double *x, size_t n);
nb_status nb_rstats_merge(nb_rstats *dst, const nb_rstats *src);   /* parallel Welford merge */
void      nb_rstats_reset(nb_rstats *s);
size_t    nb_rstats_count(const nb_rstats *s);
nb_status nb_rstats_mean(const nb_rstats *s, double *out);         /* NB_ERR_INVALID_ARG if empty */
nb_status nb_rstats_variance(const nb_rstats *s, int ddof, double *out);
nb_status nb_rstats_min(const nb_rstats *s, double *out);
nb_status nb_rstats_max(const nb_rstats *s, double *out);
```

### spline.h (MY module: C and low-level bindings only)

A 1-D cubic spline interpolator.

```c
typedef enum {
    NB_SPLINE_NATURAL = 0,     /* s'' = 0 at both ends */
    NB_SPLINE_CLAMPED = 1,     /* s' given at both ends */
    NB_SPLINE_NOT_A_KNOT = 2
} nb_spline_bc;

typedef enum {
    NB_EXTRAP_ERROR = 0,       /* outside [x0, xn-1] -> NB_ERR_DOMAIN */
    NB_EXTRAP_CONSTANT = 1,    /* hold the end value */
    NB_EXTRAP_LINEAR = 2       /* continue with the end slope */
} nb_extrap;

typedef struct {
    nb_spline_bc bc;
    double deriv_left;          /* used only when bc == NB_SPLINE_CLAMPED */
    double deriv_right;
    nb_extrap extrap;
} nb_spline_options;

typedef struct nb_spline nb_spline;

/* Fills opts with: NOT_A_KNOT, derivs 0.0, EXTRAP_ERROR. */
void nb_spline_options_default(nb_spline_options *opts);

/* x must be strictly increasing; n >= 4 for NOT_A_KNOT, n >= 2 otherwise.
   opts may be NULL (defaults). Data is copied. */
nb_status nb_spline_create(const double *x, const double *y, size_t n,
                           const nb_spline_options *opts, nb_spline **out);

/* Samples f at n equispaced points in [a, b] and builds a spline.
   f returns 0 on success; any nonzero return aborts with NB_ERR_CALLBACK. */
typedef int (*nb_sample_fn)(double x, double *y, void *userdata);
nb_status nb_spline_from_function(nb_sample_fn f, void *userdata, double a, double b, size_t n,
                                  const nb_spline_options *opts, nb_spline **out);

nb_status nb_spline_copy(const nb_spline *s, nb_spline **out);
void      nb_spline_free(nb_spline *s);                 /* NULL-safe */

size_t    nb_spline_size(const nb_spline *s);           /* number of knots n */
nb_status nb_spline_get_options(const nb_spline *s, nb_spline_options *out);

/* Borrowed pointer to the n knots; valid until nb_spline_free(s). Do not free. */
const double *nb_spline_knots(const nb_spline *s);

nb_status nb_spline_eval(const nb_spline *s, double x, double *out);
nb_status nb_spline_eval_array(const nb_spline *s, const double *x, size_t m, double *out);
nb_status nb_spline_deriv(const nb_spline *s, double x, int order, double *out);  /* order 1..3 */
nb_status nb_spline_integrate(const nb_spline *s, double a, double b, double *out);/* a > b allowed */

/* Writes the (n-1) x 4 polynomial coefficients in ROW-MAJOR order:
   out[i*4 + k] is the coefficient of (x - x_i)^k on interval i.
   len must be >= 4*(n-1), otherwise NB_ERR_SIZE. */
nb_status nb_spline_coefficients(const nb_spline *s, double *out, size_t len);
```

`nb_spline_integrate` follows the extrapolation mode: with `NB_EXTRAP_ERROR`, bounds outside the
domain return `NB_ERR_DOMAIN`.

## C requirements

- C11, `-Wall -Wextra -Wpedantic -Werror`, building a **shared library** `libnimbus` with CMake (>= 3.16).
- Export only the public API (`-fvisibility=hidden` plus an `NB_API` macro).
- No global mutable state apart from the thread-local error message (`_Thread_local`).
- Conventions, which also go in CONTRIBUTING.md:
  - Public symbols use the `nb_` prefix, enum constants use `NB_`, and opaque types are `nb_<name>`.
  - A function that can fail returns `nb_status`, and its outputs are pointer parameters placed **last**.
  - Infallible getters return values directly.
  - `*_free` functions accept NULL.
  - Every pointer argument is NULL-checked and returns `NB_ERR_NULL_ARG`.
  - Every borrowed pointer's lifetime is documented in the header.
  - Doxygen `/** ... */` comments on every public declaration.
- C tests cover the happy paths plus every error code the module can return. For the spline, also
  check numerical properties: not-a-knot reproduces a cubic polynomial exactly (within 1e-12), a
  natural spline of `sin` on `[0, π]` integrates to about 2, the derivative is continuous at the
  knots, and the callback abort path works.
- Run under AddressSanitizer at least once (CMake option `NIMBUS_SANITIZE=ON`) and fix whatever it finds.

### .clang-format (use exactly this)

```yaml
---
Language: Cpp
BasedOnStyle: LLVM
IndentWidth: 4
TabWidth: 4
UseTab: Never
ColumnLimit: 100
PointerAlignment: Right
BreakBeforeBraces: Custom
BraceWrapping:
  AfterFunction: true
  AfterStruct: false
  AfterEnum: false
  AfterControlStatement: Never
  BeforeElse: false
AllowShortFunctionsOnASingleLine: None
AllowShortIfStatementsOnASingleLine: Never
AllowShortLoopsOnASingleLine: false
AlwaysBreakAfterReturnType: None
BinPackParameters: false
AlignAfterOpenBracket: Align
AlignConsecutiveMacros: Consecutive
AlignTrailingComments: true
SpaceAfterCStyleCast: true
IncludeBlocks: Regroup
SortIncludes: CaseSensitive
MaxEmptyLinesToKeep: 1
...
```

All C files must pass `clang-format --dry-run --Werror`. Add a CMake target `format-check` that runs it.

Also add an `.editorconfig`: UTF-8, LF, final newline, 4 spaces for C and Julia, 2 for YAML/TOML.

## Julia requirements

- Julia >= 1.10. The package name is `Nimbus`, and its only dependencies are stdlibs (`Libdl`,
  `Statistics`) plus `Aqua` as a test dependency.
- **Low-level layer (`LibNimbus`)**: generate it with Clang.jl from `include/nimbus/nimbus.h`
  using `gen/generator.jl` + `gen/generator.toml`, and commit the result. If Clang.jl can't run in
  your environment, hand-write it in the same style (one Julia function per C function, enums as
  `@cenum`/`@enum` mirroring the C values, structs mirroring the C layout) and say so in README.md.
- Library path: `LibNimbus` uses `ENV["NIMBUS_LIB"]` if it's set, and otherwise
  `<repo>/build/libnimbus.<dlext>`. Resolve it at runtime in `__init__`, not at precompile time.
- **High-level layer**: `errors.jl` and `stats.jl` are the project's reference style. They must
  follow every rule in the Julia section of CONTRIBUTING.md, since I'll learn the conventions from
  them. The `RunningStats` wrapper should provide:
  - a mutable struct holding the handle, with a finalizer and an idempotent `close`;
  - `Base.unsafe_convert` so the wrapper object can be passed straight to `LibNimbus` calls;
  - `push!`, `append!` (any `AbstractVector{<:Real}`; copy to a `Vector{Float64}` only when needed),
    `merge!`, `merge`, `empty!`, `length`, `isempty`, `Statistics.mean`, `Statistics.var(; corrected=true)`,
    `Statistics.std`, `minimum`, `maximum`, `show` (compact and `text/plain`);
  - a constructor `RunningStats(xs)` that accepts any iterable;
  - use after `close` throws a Julia error, never a segfault.
- `errors.jl`: `struct NimbusError <: Exception` holding the status (as the Julia enum) and the
  detail message from `nb_last_error_message()`, a readable `showerror`, and a `@check` macro or
  function that every high-level call goes through.
- Tests (`Pkg.test()`): core and stats behaviour, error paths (`@test_throws NimbusError`), lifetime
  tests (create many objects, call `GC.gc()`, keep using the survivors), double `close`, use after
  close, and `Aqua.test_all(Nimbus)`.
- Format with JuliaFormatter. `.JuliaFormatter.toml` contains `style = "blue"`. All Julia code must
  pass a format check.
- **Do not write `src/spline.jl` or spline tests on `main`.**

## CONTRIBUTING.md

Write it as the project's contributor guide, with a C section and a Julia section. The Julia section
must include at least these rules, each with a short example drawn from `stats.jl`:

1. **Layering**: `ccall`, `Ptr`, `Cint` and C enums appear only in `LibNimbus` and in the private
   internals of the high-level files. The public API never exposes a pointer or a C type.
2. **Naming**: types are `CamelCase` and functions are `lowercase`. Mutating functions end in `!`. No
   `get_`/`set_` prefixes, and no module or type name repeated inside function names.
3. **Extend Base/stdlib generics** (`length`, `push!`, `mean`, `show`, `copy`, `close`, ...) instead of
   inventing new names whenever the meaning matches. Never commit type piracy.
4. **Errors**: every fallible C call goes through `@check`. Throw `NimbusError` for library failures,
   and `ArgumentError`/`DomainError`/`DimensionMismatch` when the check can be done in Julia before
   calling C.
5. **Resource handling**: handle-owning types are `mutable struct`s with a finalizer, an idempotent
   `close`, a do-block constructor where it makes sense, and a guard against use after close. A
   finalizer must not throw, print, or switch tasks.
6. **Memory safety**: use `GC.@preserve` whenever a raw pointer to Julia memory is used outside a
   single `ccall`. A borrowed pointer is either copied or wrapped with a documented lifetime, and a
   wrapper that borrows from a parent keeps a reference to the parent.
7. **Data conventions**: indices are 1-based at the public boundary. Row-major C data is converted
   into a correctly shaped Julia `Matrix`, or exposed as an explicit view, and the choice is
   documented. C enums map to Julia `Symbol`s or Julia-side `@enum`s, and options structs map to
   keyword arguments with defaults.
8. **Generic inputs**: accept `Real`, `AbstractVector{<:Real}`, iterables. Convert to `Float64`
   buffers internally only when necessary.
9. **Callbacks**: use `@cfunction` with a top-level function and pass state through `userdata`. A Julia
   exception must never unwind through C. Catch it, store it, return a failure code, and rethrow it
   after the C call returns.
10. **Type stability**: public functions are type-stable (check with `@inferred` in tests).
11. **Docs**: every exported name has a docstring with a `# Examples` section. State thread-safety
    explicitly (nimbus objects are not thread-safe; independent objects may be used concurrently).
12. **Tests**: each public function gets a happy path, its error paths and a GC/lifetime test, and the
    file ends up included from `runtests.jl`.

## EXERCISE.md

Write my assignment: "Implement the idiomatic Julia interface for the `spline` module in
`src/spline.jl` and `test/test_spline.jl`, following CONTRIBUTING.md." **Do not prescribe function
names or the API design.** Designing it is part of the exercise. Describe the required
*capabilities*, in three tiers with time estimates:

- **Tier 1 (~45 min)**: build a spline from data, with boundary conditions and extrapolation as Julia
  options; correct ownership (finalizer and close); evaluate at a point and over arrays; size and
  knots.
- **Tier 2 (~30 min)**: derivatives, definite integrals, coefficients exposed as a properly shaped
  Julia matrix (note that the C layout is row-major), `copy`, `show`, and error translation.
- **Tier 3 / stretch (~30 min)**: build a spline from a Julia function through the C callback,
  including correct propagation of an exception thrown inside the user's function.

Also include:

- open design questions for me to decide and justify (for example, how vectorized evaluation should
  be exposed, and whether the knots are copied or viewed);
- the numerical properties from the C tests as verification ideas;
- a self-review checklist derived from CONTRIBUTING.md.

## Reference solution (hidden)

After `main` is complete and committed, create a branch `solution` containing a reference
`src/spline.jl` + `test/test_spline.jl` (exported and included) that follow CONTRIBUTING.md and pass
all tests. Then **switch back to `main`**. Don't mention the solution's API in EXERCISE.md.

## Definition of done (verify each item yourself)

1. `cmake -B build && cmake --build build && ctest --test-dir build` passes, including an ASan build.
2. `cmake --build build --target format-check` passes.
3. `NIMBUS_LIB=... julia --project=julia/Nimbus -e 'using Pkg; Pkg.test()'` passes on `main` and on `solution`.
4. The JuliaFormatter check passes on both branches.
5. `examples/c/spline_demo.c` builds and runs.
6. README.md explains the build, the tests, how to point Julia at the library, and how to regenerate
   `LibNimbus.jl`.
7. Make clean, separate git commits on `main` (C library, C tests, Julia low level, Julia high level,
   docs), finishing with `main` checked out.

Finally, give me a short summary of what was built and any deviations from this spec.

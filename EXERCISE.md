# Exercise: an idiomatic Julia interface for `spline`

The C library's `spline` module (`include/nimbus/spline.h`) is built, tested, and already has
low-level bindings in `Nimbus.LibNimbus` (`nb_spline_*`). It has **no high-level Julia
interface** yet.

**Your task:** implement the idiomatic Julia interface for the `spline` module in
`julia/Nimbus/src/spline.jl` and `julia/Nimbus/test/test_spline.jl`, following
[CONTRIBUTING.md](CONTRIBUTING.md). Include the source file from `src/Nimbus.jl`, export your
public names, and include the test file from `test/runtests.jl`.

The API design is part of the exercise. Names, signatures, types and return values are up to
you. `src/stats.jl` and `src/errors.jl` show the house style, and the CONTRIBUTING rules are the
constraints. Read `spline.h` carefully: its comments document ownership, lifetimes, and the
behaviour at the domain edges.

When you're done:

```sh
julia --project=julia/Nimbus -e 'using Pkg; Pkg.test()'
julia --project=julia/Nimbus/format -e 'using JuliaFormatter; exit(format("julia/Nimbus"; overwrite=false) ? 0 : 1)'
```

---

## Required capabilities

### Tier 1 (~45 min): the core object

- Build a spline from data (knots and values), accepting the generic inputs CONTRIBUTING asks
  for.
- Expose the **boundary condition** (natural / clamped with end derivatives / not-a-knot) and
  the **extrapolation mode** (error / constant / linear) as Julia options with sensible
  defaults. No C enum or options struct may leak out.
- Correct ownership: finalizer, idempotent `close`, and a guard against use after close.
- Evaluate at a single point, and over arrays of points.
- Query the number of knots and the knots themselves.

### Tier 2 (~30 min): the rest of the C API

- Derivatives (orders 1 to 3) at a point.
- Definite integrals between two bounds (including reversed bounds).
- The polynomial coefficients as a **properly shaped Julia matrix**. The C layout is
  row-major `(n-1) × 4`; make sure what users get is indexed the way the documentation says.
- `copy`, compact and `text/plain` `show`.
- Error translation: validation done in Julia where possible (with Base exception types), and
  library failures as `NimbusError`.

### Tier 3, stretch (~30 min): callbacks

- Build a spline by sampling a **Julia function** over an interval, through
  `nb_spline_from_function` and its C callback.
- If the user's function throws, that exception (not a generic callback error) must reach the
  caller, and it must never unwind through C.

---

## Open design questions

Decide each of these and justify the choice in a short comment or docstring:

1. **Vectorized evaluation.** How should evaluating at many points look: callable objects and
   broadcasting, a dedicated method, an in-place variant, or several of these? Which one maps to
   the single `nb_spline_eval_array` call, and does that matter?
2. **Knots: copy or view?** `nb_spline_knots` returns a *borrowed* pointer. Copy it into a
   `Vector`, or return a read-only view that keeps the spline alive? What happens to a view
   after `close`?
3. **Options representation.** `Symbol`s, a Julia-side `@enum`, or small types? How are the
   clamped end derivatives passed, and what happens if they're given with a non-clamped boundary
   condition?
4. **Which errors belong in Julia?** Sorting, too few points, length mismatch, domain checks...
   Which do you check before calling C, with which exception type, and which do you leave to
   `NimbusError`?
5. **Coefficient matrix shape.** `(n-1) × 4` or `4 × (n-1)`? Copy or view? Do you index
   polynomial degree from 0 (the C meaning) or 1 (column index), and how do you document it?
6. **Out-of-domain policy.** With the "error" extrapolation mode, should evaluation over an
   array fail as a whole (like the C function does) or per element?
7. **Mutability.** The C object is immutable after creation. Does that change what `copy` should
   do, or whether your type should be `mutable`?
8. **Type of the output.** Should evaluation always return `Float64`, or follow the input's type?
   What does `@inferred` say about your choice?

---

## Verification ideas

The C tests (`tests/c/test_spline.c`) check these properties. Mirror them in Julia, through
*your* API:

- **Not-a-knot reproduces a cubic exactly:** sample any cubic polynomial at ≥ 4 (non-uniform)
  knots; the spline matches it everywhere in the domain within `1e-12`, and its third
  derivative is constant.
- **Natural spline of `sin` on `[0, π]`** integrates to about `2` (`atol ≈ 1e-4` with 21 knots),
  and its second derivative is `0` at both ends.
- **Interpolation:** the spline returns the data values exactly at the knots.
- **Continuity:** value, first and second derivative agree from both sides of every interior
  knot. Check this from the coefficient matrix and through derivative evaluation.
- **Integral properties:** `∫ₐᵇ = -∫ᵦᵃ`, `∫ₐᵃ = 0`, additivity over adjacent intervals.
- **Extrapolation:** constant mode holds the end values (derivative 0 outside), linear mode
  continues with the end slope, and error mode rejects points outside (and `NaN`).
- **Callback abort:** a sampling function that throws propagates *its own* exception, and
  nothing leaks or crashes. Run it in a loop with `GC.gc()` to be sure.
- **Lifetime:** many splines created and dropped, `GC.gc()`, survivors still work; double
  `close`; every operation after `close` throws; a knots view or other borrowed data behaves as
  you documented after the parent is closed or collected.

---

## Self-review checklist (from CONTRIBUTING.md)

- [ ] **Layering:** no `Ptr`, `Cint`, `Cdouble`, `LibNimbus.*` enum or struct appears in a
      public signature, return value, field users are meant to read, or docstring example.
- [ ] **Naming:** `CamelCase` types, `lowercase` functions, `!` on mutators, no `get_`/`set_`,
      and no `spline` repeated inside function names.
- [ ] **Base generics:** existing generics are extended wherever the meaning matches, and there
      is no type piracy (Aqua passes).
- [ ] **Errors:** every fallible C call goes through `@check`. Julia-side checks throw
      `ArgumentError`/`DomainError`/`DimensionMismatch` *before* calling C.
- [ ] **Resources:** `mutable struct` with finalizer, idempotent `close`, use-after-close guard,
      and a finalizer that never throws, prints or yields.
- [ ] **Memory safety:** `GC.@preserve` around every raw pointer used outside a single `ccall`.
      Borrowed pointers are copied, or wrapped with a reference to the parent.
- [ ] **Data conventions:** 1-based indices, row-major coefficients converted or viewed
      correctly (and documented), and options as keyword arguments with defaults.
- [ ] **Generic inputs:** any `Real`, `AbstractVector{<:Real}`, and ranges work, and conversion
      happens only when needed.
- [ ] **Callbacks:** `@cfunction` of a top-level function, state via `userdata`, the exception
      caught inside the callback and rethrown after C returns.
- [ ] **Type stability:** `@inferred` on every public function in the tests.
- [ ] **Docs:** every exported name has a docstring with `# Examples`, and thread-safety is
      stated.
- [ ] **Tests:** happy path, error paths and a GC/lifetime test for every public function;
      `test_spline.jl` is included from `runtests.jl`; formatter check passes.

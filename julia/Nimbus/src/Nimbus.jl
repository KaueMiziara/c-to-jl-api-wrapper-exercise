"""
    Nimbus

Julia interface to the nimbus C library.

- `Nimbus.LibNimbus`: generated, one-to-one low-level bindings for the whole C API.
- High-level, idiomatic wrappers: [`RunningStats`](@ref), [`NimbusError`](@ref),
  [`library_version`](@ref).

Thread safety: nimbus objects are **not** thread-safe. Do not use the same object from several
tasks at once without your own locking; independent objects may be used concurrently.
"""
module Nimbus

using Statistics: Statistics

include("LibNimbus.jl")
using .LibNimbus: LibNimbus

include("errors.jl")
include("stats.jl")

export NimbusError, ErrorCode, library_version
export RunningStats

"""
    library_version() -> VersionNumber

Version of the loaded nimbus C library (queried at run time, not at precompile time).

Thread-safe.

# Examples
```julia
julia> library_version()
v"0.1.0"
```
"""
function library_version()
    major, minor, patch = Ref{Cint}(0), Ref{Cint}(0), Ref{Cint}(0)
    LibNimbus.nb_version(major, minor, patch)
    return VersionNumber(major[], minor[], patch[])
end

end # module Nimbus

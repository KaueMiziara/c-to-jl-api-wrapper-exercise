# Error translation: every fallible C call goes through `@check`, which turns a non-OK
# `nb_status` into a `NimbusError`. The C enum stays private; users see the Julia `ErrorCode`.

"""
    ErrorCode

Kind of failure reported by the nimbus C library, carried by [`NimbusError`](@ref).

Values (not exported, use them qualified): `Nimbus.ERR_NULL_ARG`, `Nimbus.ERR_INVALID_ARG`,
`Nimbus.ERR_ALLOC`, `Nimbus.ERR_DOMAIN`, `Nimbus.ERR_NOT_SORTED`, `Nimbus.ERR_SIZE`,
`Nimbus.ERR_CALLBACK`.

# Examples
```julia
julia> try
           Nimbus.@check Nimbus.LibNimbus.nb_rstats_create(C_NULL)
       catch err
           err.code
       end
ERR_NULL_ARG::ErrorCode = 1
```
"""
@enum ErrorCode::Int32 begin
    ERR_NULL_ARG = 1
    ERR_INVALID_ARG = 2
    ERR_ALLOC = 3
    ERR_DOMAIN = 4
    ERR_NOT_SORTED = 5
    ERR_SIZE = 6
    ERR_CALLBACK = 7
end

"""
    NimbusError(code::ErrorCode, message::String)

Exception thrown when a call into the nimbus C library fails.

- `code`: what went wrong, as an [`ErrorCode`](@ref);
- `message`: the library's detail message for this failure (may be empty).

Errors that can be detected in Julia before calling C are reported with the usual Base
exceptions (`ArgumentError`, `DomainError`, `DimensionMismatch`, ...) instead.

# Examples
```julia
julia> err = NimbusError(Nimbus.ERR_DOMAIN, "x = 4 is outside [0, 3]");

julia> err.code
ERR_DOMAIN::ErrorCode = 4

julia> sprint(showerror, err)
"NimbusError: evaluation point outside the valid domain (ERR_DOMAIN): x = 4 is outside [0, 3]"
```
"""
struct NimbusError <: Exception
    code::ErrorCode
    message::String
end

function Base.showerror(io::IO, err::NimbusError)
    print(io, "NimbusError: ", _description(err.code), " (", err.code, ")")
    isempty(err.message) || print(io, ": ", err.message)
    return nothing
end

# Static description from the C library; the returned pointer is static, so copying it with
# `unsafe_string` is always safe.
function _description(code::ErrorCode)
    status = LibNimbus.nb_status(Integer(code))
    return unsafe_string(LibNimbus.nb_status_string(status))
end

"""
    @check call

Evaluate `call` (a `LibNimbus` function returning `nb_status`) and throw a [`NimbusError`](@ref)
if it did not return `NB_OK`. Evaluates to `nothing`.

Internal; every fallible C call in the high-level layer goes through this macro.

# Examples
```julia
julia> Nimbus.@check Nimbus.LibNimbus.nb_rstats_create(C_NULL)
ERROR: NimbusError: required pointer argument was NULL (ERR_NULL_ARG): nb_rstats_create: argument 'out' is NULL
```
"""
macro check(call)
    return quote
        local status = $(esc(call))
        if status != LibNimbus.NB_OK
            _throw_nimbus_error(status)
        end
        nothing
    end
end

# Reads the thread-local detail message right after the failing call. A task can only migrate
# between threads at a yield point, and there is none between the ccall and this read.
@noinline function _throw_nimbus_error(status::LibNimbus.nb_status)
    message = unsafe_string(LibNimbus.nb_last_error_message())
    throw(NimbusError(ErrorCode(Integer(status)), message))
end

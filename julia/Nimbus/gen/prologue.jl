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

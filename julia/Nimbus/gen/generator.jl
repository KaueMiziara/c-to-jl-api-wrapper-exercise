# Regenerates ../src/LibNimbus.jl from include/nimbus/nimbus.h.
#
# Usage, from the repository root:
#     julia --project=julia/Nimbus/gen -e 'using Pkg; Pkg.instantiate()'
#     julia --project=julia/Nimbus/gen julia/Nimbus/gen/generator.jl
using Clang.Generators

const GEN_DIR = @__DIR__
const INCLUDE_DIR = normpath(joinpath(GEN_DIR, "..", "..", "..", "include"))

# Paths in generator.toml are relative to this directory.
options = cd(() -> load_options(joinpath(GEN_DIR, "generator.toml")), GEN_DIR)
options["general"]["output_file_path"] = normpath(
    joinpath(GEN_DIR, options["general"]["output_file_path"])
)
options["general"]["prologue_file_path"] = normpath(
    joinpath(GEN_DIR, options["general"]["prologue_file_path"])
)

args = get_default_args()
push!(args, "-I$INCLUDE_DIR")

headers = [joinpath(INCLUDE_DIR, "nimbus", "nimbus.h")]

ctx = create_context(headers, args, options)
build!(ctx)

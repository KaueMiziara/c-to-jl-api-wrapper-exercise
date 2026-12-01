using Nimbus
using Test
using Aqua

@testset "Nimbus" begin
    include("test_core.jl")
    include("test_stats.jl")

    @testset "Aqua" begin
        Aqua.test_all(Nimbus)
    end
end

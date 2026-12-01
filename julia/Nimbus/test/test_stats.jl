using Nimbus
using Statistics
using Test

const DATA = [2.0, 4.0, 4.0, 4.0, 5.0, 5.0, 7.0, 9.0]

@testset "RunningStats" begin
    @testset "construction" begin
        s = @inferred RunningStats()
        @test isopen(s)
        @test isempty(s)
        @test length(s) == 0

        @test length(RunningStats(DATA)) == 8
        @test length(RunningStats(1:10)) == 10                  # AbstractVector{Int}
        @test length(RunningStats(x for x in 1:5)) == 5         # generator
        @test length(RunningStats((1, 2.5, 3//2))) == 3         # tuple of mixed Reals
        @test length(RunningStats(Set([1.0, 2.0]))) == 2        # unordered iterable
        @test isempty(RunningStats(Float64[]))
        @test_throws MethodError RunningStats(["a"])
    end

    @testset "statistics match Statistics.jl" begin
        s = RunningStats(DATA)
        @test (@inferred mean(s)) ≈ mean(DATA)
        @test (@inferred var(s)) ≈ var(DATA)
        @test var(s; corrected=false) ≈ var(DATA; corrected=false)
        @test (@inferred std(s)) ≈ std(DATA)
        @test std(s; corrected=false) ≈ 2.0
        @test (@inferred minimum(s)) === 2.0
        @test (@inferred maximum(s)) === 9.0
        @test (@inferred length(s)) === 8

        xs = randn(1000) .* 3 .+ 10
        t = RunningStats(xs)
        @test mean(t) ≈ mean(xs)
        @test var(t) ≈ var(xs)
        @test extrema(xs) == (minimum(t), maximum(t))
    end

    @testset "push! and append!" begin
        s = RunningStats()
        @test push!(s, 1) === s
        push!(s, 2.5f0)
        push!(s, big"3.5")
        push!(s, 1//2)
        @test length(s) == 4
        @test minimum(s) == 0.5

        @test append!(s, [10.0, 20.0]) === s                       # dense Float64: no copy
        append!(s, [1, 2, 3])                                     # converted once
        append!(s, view([0.0, 100.0, 0.0, 200.0], 2:2:4))         # strided view: converted
        append!(s, (x for x in 1:2))                              # plain iterable
        append!(s, Float64[])
        @test length(s) == 4 + 2 + 3 + 2 + 2
        @test maximum(s) == 200.0
        @test_throws MethodError push!(s, 1 + 2im)
    end

    @testset "merge!, merge, copy" begin
        a, b = RunningStats(DATA[1:3]), RunningStats(DATA[4:end])
        all = RunningStats(DATA)

        m = merge(a, b)
        @test m !== a
        @test length(m) == 8 && length(a) == 3 && length(b) == 5
        @test mean(m) ≈ mean(all)
        @test var(m) ≈ var(all)

        @test merge!(a, b) === a
        @test length(a) == 8
        @test minimum(a) == 2.0 && maximum(a) == 9.0

        c = RunningStats([1.0])
        merge!(c, RunningStats([2.0]), RunningStats([3.0]))         # varargs
        @test length(c) == 3 && mean(c) ≈ 2.0
        merge!(c, c)                                              # self-merge
        @test length(c) == 6 && mean(c) ≈ 2.0

        d = copy(b)
        push!(d, 100.0)
        @test length(b) == 5 && length(d) == 6
        @test isempty(copy(RunningStats()))
    end

    @testset "empty!" begin
        s = RunningStats(DATA)
        @test empty!(s) === s
        @test isempty(s)
        push!(s, 3.0)
        @test mean(s) == 3.0
    end

    @testset "errors checked in Julia" begin
        s = RunningStats()
        @test_throws ArgumentError mean(s)
        @test_throws ArgumentError var(s)
        @test_throws ArgumentError var(s; corrected=false)
        @test_throws ArgumentError std(s)
        @test_throws ArgumentError minimum(s)
        @test_throws ArgumentError maximum(s)
        push!(s, 1.0)
        @test_throws ArgumentError var(s)          # n = 1 needs corrected=false
        @test var(s; corrected=false) == 0.0
    end

    @testset "library errors surface as NimbusError" begin
        # The Julia-side checks make these unreachable through the public API, so call the
        # low-level getter directly with the wrapper, as the high-level code does.
        s = RunningStats()
        out = Ref{Cdouble}()
        @test_throws NimbusError Nimbus.@check Nimbus.LibNimbus.nb_rstats_mean(s, out)
        err = try
            Nimbus.@check Nimbus.LibNimbus.nb_rstats_variance(s, Cint(-1), out)
        catch e
            e
        end
        @test err isa NimbusError
        @test err.code == Nimbus.ERR_INVALID_ARG
        @test occursin("ddof", err.message)
    end

    @testset "close and use after close" begin
        s = RunningStats(DATA)
        @test close(s) === nothing
        @test !isopen(s)
        @test close(s) === nothing                # idempotent
        @test !isopen(s)
        @test_throws InvalidStateException length(s)
        @test_throws InvalidStateException isempty(s)
        @test_throws InvalidStateException push!(s, 1.0)
        @test_throws InvalidStateException append!(s, DATA)
        @test_throws InvalidStateException mean(s)
        @test_throws InvalidStateException var(s)
        @test_throws InvalidStateException minimum(s)
        @test_throws InvalidStateException empty!(s)
        @test_throws InvalidStateException copy(s)
        @test_throws InvalidStateException merge!(RunningStats(), s)
        @test_throws InvalidStateException merge!(s, RunningStats())
        @test sprint(show, s) == "RunningStats(<closed>)"
        @test sprint(show, MIME"text/plain"(), s) == "RunningStats(<closed>)"
    end

    @testset "do-block constructor" begin
        result = RunningStats() do s
            append!(s, 1:100)
            mean(s)
        end
        @test result == 50.5

        captured = Ref{Any}(nothing)
        @test_throws ErrorException RunningStats() do s
            captured[] = s
            error("boom")
        end
        @test !isopen(captured[])               # closed even when the block throws
    end

    @testset "GC and lifetime" begin
        survivors = RunningStats[]
        for i in 1:2000
            s = RunningStats(1:i)
            iszero(i % 100) && push!(survivors, s)   # drop most, keep a few
        end
        GC.gc()
        GC.gc()
        for (k, s) in enumerate(survivors)
            n = 100k
            @test length(s) == n
            @test mean(s) ≈ (n + 1) / 2
            push!(s, 0.0)
            @test minimum(s) == 0.0
        end

        # Objects that were closed explicitly are later finalized without double free.
        for _ in 1:500
            close(RunningStats(DATA))
        end
        GC.gc()

        # Wrappers created and used inside a function that allocates heavily.
        function churn()
            total = 0.0
            for _ in 1:200
                s = RunningStats(rand(50))
                GC.gc(false)
                total += mean(s)
            end
            return total
        end
        @test 0 < churn() < 200
    end

    @testset "show" begin
        @test sprint(show, RunningStats()) == "RunningStats(n=0)"
        @test sprint(show, RunningStats([1.0, 3.0])) == "RunningStats(n=2, mean=2.0)"
        plain = sprint(show, MIME"text/plain"(), RunningStats(DATA))
        @test startswith(plain, "RunningStats with 8 observations:")
        @test occursin("mean: 5.0", plain)
        @test occursin("min:  2.0", plain)
        @test occursin("max:  9.0", plain)
        one = sprint(show, MIME"text/plain"(), RunningStats([4.0]))
        @test startswith(one, "RunningStats with 1 observation:")
        @test !occursin("std", one)
        @test sprint(show, MIME"text/plain"(), RunningStats()) == "RunningStats(n=0)"
        # Inside containers the compact form is used.
        @test occursin("RunningStats(n=1, mean=4.0)", sprint(show, [RunningStats([4.0])]))
    end
end

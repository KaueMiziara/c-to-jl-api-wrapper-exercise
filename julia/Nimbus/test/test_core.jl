using Nimbus
using Nimbus: LibNimbus
using Test

@testset "core" begin
    @testset "library loading" begin
        @test isfile(LibNimbus.libnimbus)
        if haskey(ENV, "NIMBUS_LIB")
            @test LibNimbus.libnimbus == ENV["NIMBUS_LIB"]
        end
    end

    @testset "library_version" begin
        v = @inferred library_version()
        @test v isa VersionNumber
        @test v == VersionNumber(
            LibNimbus.NB_VERSION_MAJOR,
            LibNimbus.NB_VERSION_MINOR,
            LibNimbus.NB_VERSION_PATCH,
        )
    end

    @testset "ErrorCode mirrors nb_status" begin
        for code in instances(ErrorCode)
            status = LibNimbus.nb_status(Integer(code))
            @test string(status) == "NB_" * string(code)
        end
        # Every non-OK C status has a Julia counterpart.
        @test length(instances(ErrorCode)) == length(instances(LibNimbus.nb_status)) - 1
    end

    @testset "@check" begin
        @test (Nimbus.@check LibNimbus.NB_OK) === nothing

        err = try
            Nimbus.@check LibNimbus.nb_rstats_create(C_NULL)
            nothing
        catch e
            e
        end
        @test err isa NimbusError
        @test err.code == Nimbus.ERR_NULL_ARG
        @test occursin("nb_rstats_create", err.message)
        @test_throws NimbusError Nimbus.@check LibNimbus.nb_rstats_push(C_NULL, 1.0)
    end

    @testset "NimbusError display" begin
        err = NimbusError(Nimbus.ERR_DOMAIN, "x = 4 is outside [0, 3]")
        msg = sprint(showerror, err)
        @test startswith(msg, "NimbusError: ")
        @test occursin("outside the valid domain", msg)  # status description from C
        @test occursin("ERR_DOMAIN", msg)
        @test endswith(msg, "x = 4 is outside [0, 3]")
        @test sprint(showerror, NimbusError(Nimbus.ERR_SIZE, "")) ==
            "NimbusError: buffer too small (ERR_SIZE)"
    end

    @testset "errors from concurrent tasks keep their own message" begin
        # The C message is thread-local; @check reads it before any yield point, so each task
        # sees the message of its own failing call.
        tasks = map(1:8) do i
            Threads.@spawn try
                Nimbus.@check LibNimbus.nb_rstats_variance(C_NULL, Cint(i), C_NULL)
            catch e
                e
            end
        end
        for t in tasks
            err = fetch(t)
            @test err isa NimbusError
            @test occursin("nb_rstats_variance", err.message)
        end
    end
end

const std = @import("std");

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});

    const kanti = b.addModule("kanti", .{
        .root_source_file = b.path("src/kanti.zig"),
        .target = target,
        .optimize = optimize,
        .link_libc = true,
    });
    kanti.addIncludePath(b.path("vendor"));
    kanti.addCSourceFiles(.{
        .files = &.{ "vendor/kanti_lib.c", "vendor/kt.c", "vendor/g2p.c" },
        .flags = &.{ "-O3", "-std=c99", "-ffp-contract=off", "-fno-sanitize=undefined", "-DKT_WEIGHTS=\"kt_weights.h\"" },
    });

    const example = b.addExecutable(.{
        .name = "kanti_example",
        .root_module = b.createModule(.{
            .root_source_file = b.path("example/main.zig"),
            .target = target,
            .optimize = optimize,
        }),
    });
    example.root_module.addImport("kanti", kanti);
    b.step("example", "Write kanti.wav").dependOn(&b.addRunArtifact(example).step);

    const tests = b.addTest(.{
        .root_module = b.createModule(.{
            .root_source_file = b.path("test/test_kanti.zig"),
            .target = target,
            .optimize = optimize,
        }),
    });
    tests.root_module.addImport("kanti", kanti);
    b.step("test", "Speak 50 sentences and compare every sample").dependOn(&b.addRunArtifact(tests).step);
}

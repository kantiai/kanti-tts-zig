const std = @import("std");
const kanti = @import("kanti");

fn fnv1aPcm(pcm: []const i16, init: u32) u32 {
    var sum = init;
    for (pcm) |s| {
        const v: u16 = @bitCast(s);
        sum = (sum ^ (v & 0xFF)) *% 16777619;
        sum = (sum ^ (v >> 8)) *% 16777619;
    }
    return sum;
}

fn fnv1aBytes(buf: []const u8) u32 {
    var sum: u32 = 2166136261;
    for (buf) |b| {
        sum = (sum ^ b) *% 16777619;
    }
    return sum;
}

test "metadata and error handling" {
    const allocator = std.testing.allocator;
    try std.testing.expectEqual(@as(u32, 24000), kanti.sample_rate);
    try std.testing.expectEqual(@as(u32, 0x5EED1234), kanti.default_seed);
    try std.testing.expectError(error.EmptyText, kanti.say(allocator, "   \t\n", null));

    const AbortCtx = struct { calls: usize = 0 };
    var actx = AbortCtx{};
    const abort_cb = struct {
        fn cb(ctx: *AbortCtx, _: []const i16) bool {
            ctx.calls += 1;
            return false;
        }
    }.cb;
    try std.testing.expectError(error.Aborted, kanti.stream(allocator, "Hello, welcome to Kanti.", null, &actx, abort_cb));
    try std.testing.expectEqual(@as(usize, 1), actx.calls);
}

test "50 sentences match expected sample for sample" {
    const allocator = std.testing.allocator;
    const sent_bytes = @embedFile("sentences.txt");
    const exp_bytes = @embedFile("expected.txt");

    var sent_it = std.mem.tokenizeAny(u8, sent_bytes, "\r\n");
    var exp_it = std.mem.tokenizeAny(u8, exp_bytes, "\r\n");

    var count: usize = 0;
    while (sent_it.next()) |line| {
        const exp_line = exp_it.next() orelse return error.ShortExpectedFile;
        var parts = std.mem.tokenizeScalar(u8, exp_line, ' ');
        _ = parts.next().?;
        const exp_n = try std.fmt.parseInt(usize, parts.next().?, 10);
        const exp_h = try std.fmt.parseInt(u32, parts.next().?, 10);
        count += 1;

        // 1) say
        const pcm = try kanti.say(allocator, line, null);
        defer allocator.free(pcm);
        try std.testing.expectEqual(exp_n, pcm.len);
        try std.testing.expectEqual(exp_h, fnv1aPcm(pcm, 2166136261));

        // 2) stream
        const HashCtx = struct { sum: u32 = 2166136261 };
        var hctx = HashCtx{};
        const hash_cb = struct {
            fn cb(ctx: *HashCtx, chunk: []const i16) bool {
                ctx.sum = fnv1aPcm(chunk, ctx.sum);
                return true;
            }
        }.cb;
        const sn = try kanti.stream(allocator, line, null, &hctx, hash_cb);
        try std.testing.expectEqual(exp_n, sn);
        try std.testing.expectEqual(exp_h, hctx.sum);

        // 3) wav
        const w = try kanti.wav(allocator, line, null);
        defer allocator.free(w);
        try std.testing.expectEqual(44 + exp_n * 2, w.len);
        try std.testing.expectEqualStrings("RIFF", w[0..4]);
        try std.testing.expectEqual(exp_h, fnv1aBytes(w[44..]));
    }

    try std.testing.expectEqual(@as(usize, 50), count);
    std.debug.print("kanti-zig: {d} of {d} sentences match sample for sample\n", .{ count, count });
}

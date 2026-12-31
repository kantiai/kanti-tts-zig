//! A small English voice that speaks offline: text to speech (TTS) in 254 KB, voice included.
//! Hear it at https://kantiai.com/?utm_source=zigistry&utm_medium=listing
const std = @import("std");

const StreamCallback = *const fn ([*c]const i16, usize, ?*anyopaque) callconv(.c) c_int;

const c = struct {
    extern fn kanti_version() [*:0]const u8;
    extern fn kanti_init() c_int;
    extern fn kanti_say(text: [*:0]const u8, seed: u32, out: *?[*]i16, len: *usize) c_int;
    extern fn kanti_wav(text: [*:0]const u8, seed: u32, out: *?[*]u8, len: *usize) c_int;
    extern fn kanti_wav_to_file(text: [*:0]const u8, seed: u32, path: [*:0]const u8) c_int;
    extern fn kanti_stream(text: [*:0]const u8, seed: u32, cb: StreamCallback, user: ?*anyopaque) c_int;
    extern fn kanti_free(ptr: ?*anyopaque) void;

    const KANTI_OK = 0;
    const KANTI_ERR_INVALID_ARG = -1;
    const KANTI_ERR_EMPTY_TEXT = -2;
    const KANTI_ERR_UNSPEAKABLE = -3;
    const KANTI_ERR_OOM = -4;
    const KANTI_ERR_ABORTED = -5;
    const KANTI_ERR_IO = -6;
};

pub const sample_rate: u32 = 24000;
pub const default_seed: u32 = 0x5EED1234;
pub const hop: usize = 192;

pub const Error = error{
    InvalidArg,
    EmptyText,
    Unspeakable,
    OutOfMemory,
    Aborted,
    Io,
    Internal,
};

fn mapError(code: c_int) Error {
    return switch (code) {
        c.KANTI_ERR_INVALID_ARG => error.InvalidArg,
        c.KANTI_ERR_EMPTY_TEXT => error.EmptyText,
        c.KANTI_ERR_UNSPEAKABLE => error.Unspeakable,
        c.KANTI_ERR_OOM => error.OutOfMemory,
        c.KANTI_ERR_ABORTED => error.Aborted,
        c.KANTI_ERR_IO => error.Io,
        else => error.Internal,
    };
}

fn copyZ(allocator: std.mem.Allocator, text: []const u8) Error![:0]u8 {
    const buf = allocator.alloc(u8, text.len + 1) catch return error.OutOfMemory;
    @memcpy(buf[0..text.len], text);
    buf[text.len] = 0;
    return buf[0..text.len :0];
}

pub fn version() []const u8 {
    return std.mem.span(c.kanti_version());
}

pub fn init() Error!void {
    const r = c.kanti_init();
    if (r != c.KANTI_OK) return mapError(r);
}

/// Synthesize 24 kHz mono signed 16-bit PCM samples. Caller owns returned slice.
pub fn say(allocator: std.mem.Allocator, text: []const u8, seed: ?u32) Error![]i16 {
    const ctext = try copyZ(allocator, text);
    defer allocator.free(ctext);

    var raw: ?[*]i16 = null;
    var len: usize = 0;
    const err = c.kanti_say(ctext.ptr, seed orelse 0, &raw, &len);
    if (err != c.KANTI_OK) return mapError(err);
    defer c.kanti_free(raw);

    const out = allocator.alloc(i16, len) catch return error.OutOfMemory;
    if (raw) |ptr| {
        @memcpy(out, ptr[0..len]);
    }
    return out;
}

/// Synthesize a complete 24 kHz mono 16-bit WAV byte buffer. Caller owns returned slice.
pub fn wav(allocator: std.mem.Allocator, text: []const u8, seed: ?u32) Error![]u8 {
    const ctext = try copyZ(allocator, text);
    defer allocator.free(ctext);

    var raw: ?[*]u8 = null;
    var len: usize = 0;
    const err = c.kanti_wav(ctext.ptr, seed orelse 0, &raw, &len);
    if (err != c.KANTI_OK) return mapError(err);
    defer c.kanti_free(raw);

    const out = allocator.alloc(u8, len) catch return error.OutOfMemory;
    if (raw) |ptr| {
        @memcpy(out, ptr[0..len]);
    }
    return out;
}

/// Synthesize speech and write a WAV file atomically.
pub fn wavToFile(allocator: std.mem.Allocator, text: []const u8, path: []const u8, seed: ?u32) Error!void {
    const ctext = try copyZ(allocator, text);
    defer allocator.free(ctext);
    const cpath = try copyZ(allocator, path);
    defer allocator.free(cpath);

    const err = c.kanti_wav_to_file(ctext.ptr, seed orelse 0, cpath.ptr);
    if (err != c.KANTI_OK) return mapError(err);
}

/// Stream up to 192 samples (8 ms) per callback. Return false from callback to abort early.
pub fn stream(
    allocator: std.mem.Allocator,
    text: []const u8,
    seed: ?u32,
    context: anytype,
    comptime callback: fn (@TypeOf(context), []const i16) bool,
) Error!usize {
    const CtxType = @TypeOf(context);
    const State = struct {
        ctx: CtxType,
    };
    const trampoline = struct {
        fn call(pcm: [*c]const i16, count: usize, user: ?*anyopaque) callconv(.c) c_int {
            const st: *State = @ptrCast(@alignCast(user.?));
            const slice = pcm[0..count];
            return if (callback(st.ctx, slice)) 0 else 1;
        }
    }.call;

    const ctext = try copyZ(allocator, text);
    defer allocator.free(ctext);

    var st = State{ .ctx = context };
    const r = c.kanti_stream(ctext.ptr, seed orelse 0, trampoline, &st);
    if (r < 0) return mapError(r);
    return @intCast(r);
}

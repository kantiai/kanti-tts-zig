const std = @import("std");
const kanti = @import("kanti");

pub fn main() !void {
    try kanti.wavToFile(std.heap.page_allocator, "Your coffee is ready.", "kanti.wav", null);
    std.debug.print("Wrote kanti.wav (kanti {s}, {d} Hz)\n", .{ kanti.version(), kanti.sample_rate });
}

# kanti for Zig

**A small English voice that speaks offline, 254 KB.** Text to speech (TTS) for Zig programs with the engine and the voice compiled in. No server, no API key and no download while it runs.

[![Type a sentence and hear it made in your browser](https://raw.githubusercontent.com/kantiai/kanti-tts/main/assets/card.png)](https://kantiai.com/?utm_source=zigistry&utm_medium=listing)

[Hear it at kantiai.com](https://kantiai.com/?utm_source=zigistry&utm_medium=listing) · [All toolkits](https://github.com/kantiai/kanti-sdk) · [A voice of your own](https://kantiai.com/for-products/)

## Install

```sh
zig fetch --save https://github.com/kantiai/kanti-tts-zig/archive/refs/tags/v1.0.1.tar.gz
```

Then import the module in `build.zig`:

```zig
const kanti = b.dependency("kanti_tts", .{ .target = target, .optimize = optimize });
exe.root_module.addImport("kanti", kanti.module("kanti"));
```

It is tested with Zig 0.14.1 and 0.17.1.

## Example

```zig
const std = @import("std");
const kanti = @import("kanti");

pub fn main() !void {
    try kanti.wavToFile(std.heap.page_allocator, "Your coffee is ready.", "kanti.wav", null);
}
```

## Test

```sh
git clone https://github.com/kantiai/kanti-tts-zig
cd kanti-tts-zig
zig build test
```

## API

- `kanti.sample_rate` is `24000`; `kanti.default_seed` is `0x5EED1234`.
- `kanti.say(allocator, text, seed)` returns `[]i16` (24 kHz mono PCM).
- `kanti.stream(allocator, text, seed, ctx, callback)` delivers chunks of up to 192 samples; return `false` to abort early.
- `kanti.wav(allocator, text, seed)` returns WAV `[]u8`.
- `kanti.wavToFile(allocator, text, path, seed)` writes a WAV file atomically.
- Empty or whitespace-only text returns `error.EmptyText`.

## Licence

Apache-2.0. Keep `LICENSE`, `NOTICE`, and `CMUDICT-LICENSE` with every distribution.

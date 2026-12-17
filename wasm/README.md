# HD-0815 in a browser

This MPL-2.0 module runs the HD-0815 C++17 engine (`../dsp`) by ERROR KIT
(swtdr34mz) — its four voices, BBD echo, wobble LFO, bus compressor, the
four-lane sequencer, the five factory kits and four factory patterns. No JUCE
or ARTomOS code is linked. The freestanding headers, allocator and `snprintf`
are adapted from the tomdread/PILSNER-23 and HEXENKESSEL wasm-engine branches.
One audio thread owns each instance.

Use a clang that targets wasm32 (Apple clang 21 or Homebrew LLVM; set `CLANG`
to pick one) and Rust with `wasm32-unknown-unknown` installed. From this
directory run

    RUSTFLAGS="--remap-path-prefix=$HOME=home" cargo build --locked --release --target wasm32-unknown-unknown

Serve `target/wasm32-unknown-unknown/release/hd0815_wasm.wasm` as `hd0815.wasm`.
It takes no imports. Use `web_alloc` and `web_free` for worklet buffers.

The `hd0815_` functions in `bridge.cpp` expose the normalized parameters in
`Params.h` order (13 per lane, then the master section, tempo and pattern).
MIDI events are 8 bytes (little-endian frame, length, three data bytes): notes
36–39 play lanes 1–4, CC 74 moves every TONE around its knob, CC 120/123 stop
and reset. `hd0815_pattern_snapshot` writes 745 bytes: master length, a 20-byte
name, four tracks (last, rate, direction, swing, groove) and 4 × 16 steps
(on, repeat, odds, eight lock bytes). `hd0815_status` writes 64 bytes; the
layout is described above the function.

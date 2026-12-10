# Screens from the real firmware

Builds the firmware as WebAssembly and saves its screens.

    python3 big-beat/emulator/compile.py . /tmp/emu && WASM_LD=wasm-ld sh big-beat/emulator/link.sh /tmp/emu
    node tests/emu/emu.mjs /tmp/emu/bigbeat.wasm bb1-sounds-2.3.bin OUTDIR ./tour.mjs

Needs clang with the wasm32 target, wasm-ld, node and the separately supplied sound library.

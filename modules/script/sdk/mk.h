// Vendored copy of module-script v0.1.0; change it in that repo (tools\module.ps1 update), not here.
// MealKit script SDK: the declarations a script (a wasm32 module) uses. Include this and write the hooks you need.
//   clang --target=wasm32 -nostdlib -O2 -Wl,--no-entry -Wl,--allow-undefined -Wl,-z,stack-size=4096 -fuse-ld=lld -o hud.wasm hud.c
// Put hud.wasm in your game's or mod's assets/scripts/. No C library is linked: use the functions below and plain arithmetic.
// Every host function takes whole numbers: positions and strength are thousandths (1.5 = 1500).
#pragma once

#define MK_IMPORT(name) __attribute__((import_module("mk"), import_name(name)))
#define MK_EXPORT(name) __attribute__((export_name(name)))

MK_IMPORT("log") void mk_log(const char* text, int length);
MK_IMPORT("set_value") void mk_set_value(const char* name, int nameLength, const char* text, int textLength);
MK_IMPORT("play_feedback") void mk_play_feedback(const char* reaction, int length);
MK_IMPORT("play_effect") void mk_play_effect(const char* name, int nameLength, int x, int y, int z, int strength);

// Hooks (all optional):
//   MK_EXPORT("mk_init")        void init(void);                                      once, after loading
//   MK_EXPORT("mk_on_frame")    void on_frame(int dtMicroseconds);                    every frame
//   MK_EXPORT("mk_on_feedback") void on_feedback(const char* kind, int length, int player);   a tick event reached the feedback table
#define MK_STR(s) (s), (int)(sizeof(s) - 1)

// SPDX-License-Identifier: MPL-2.0
// Compiles the HD-0815 C++17 engine (../dsp) and the C ABI bridge for wasm32
// with clang, freestanding: no C or C++ standard library, no JUCE.
use std::{env, path::PathBuf, process::Command};

fn main() {
    let dir = PathBuf::from(env::var_os("OUT_DIR").unwrap());
    let clang = env::var("CLANG").unwrap_or_else(|_| "clang".into());
    for path in ["../dsp", "sysinc", "bridge.cpp", "wasm_libc.c"] {
        println!("cargo:rerun-if-changed={path}");
    }
    println!("cargo:rerun-if-env-changed=CLANG");
    for file in [
        "../dsp/Engine.cpp",
        "../dsp/Fx.cpp",
        "../dsp/Voices.cpp",
        "../dsp/Params.cpp",
        "../dsp/Presets.cpp",
        "bridge.cpp",
        "wasm_libc.c",
    ] {
        let obj = dir
            .join(file.rsplit('/').next().unwrap())
            .with_extension("o");
        let mut cc = Command::new(&clang);
        if file.ends_with(".cpp") {
            cc.args([
                "-std=c++17",
                "-fno-exceptions",
                "-fno-rtti",
                "-fno-threadsafe-statics",
                "-fno-c++-static-destructors",
            ]);
        }
        let status = cc
            .args([
                "--target=wasm32",
                "-O3",
                "-ffreestanding",
                "-fno-builtin",
                "-nostdinc",
                "-ffile-prefix-map=..=hd0815",
                "-Isysinc",
                "-I../dsp",
                "-c",
                file,
                "-o",
            ])
            .arg(&obj)
            .status()
            .expect("clang with wasm32 support required");
        assert!(status.success(), "failed to compile {file}");
        println!("cargo:rustc-link-arg={}", obj.display());
    }
}

use std::env;
use std::path::PathBuf;

fn main() {
    let manifest_dir = PathBuf::from(env::var("CARGO_MANIFEST_DIR").unwrap());
    let edge_core_dir = manifest_dir.join("../edge-cpp-core");
    let header_path = edge_core_dir.join("include/itantra_c_api.h");
    let build_shared_dir = edge_core_dir.join("build-shared");

    println!("cargo:rerun-if-changed={}", header_path.display());
    println!("cargo:rustc-link-search=native={}", build_shared_dir.display());
    println!("cargo:rustc-link-lib=itantra_edge_core");

    let system_includes = [
        r"C:\Program Files\LLVM\lib\clang\23\include",
        r"C:\msys64\ucrt64\include",
        r"C:\msys64\ucrt64\lib\gcc\x86_64-w64-mingw32\15.2.0\include",
    ];

    let mut builder = bindgen::Builder::default()
        .header(header_path.to_string_lossy())
        .clang_arg(format!("-I{}", edge_core_dir.join("include").display()))
        .clang_arg(format!("-I{}", build_shared_dir.display()))
        .clang_arg("--target=x86_64-pc-windows-gnu")
        .parse_callbacks(Box::new(bindgen::CargoCallbacks::new()));

    for dir in system_includes {
        let p = PathBuf::from(dir);
        if p.exists() {
            println!("cargo:rerun-if-changed={}", p.display());
            builder = builder.clang_arg("-isystem").clang_arg(dir);
        }
    }

    let bindings = builder
        .allowlist_function("itantra_.*")
        .allowlist_type("itantra_.*")
        .generate()
        .expect("Failed to generate bindings for itantra_c_api.h");

    let out_path = PathBuf::from(env::var("OUT_DIR").unwrap());
    bindings
        .write_to_file(out_path.join("bindings.rs"))
        .expect("Failed to write bindings.rs");
}
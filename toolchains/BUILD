load("@rules_cc//cc/toolchains:cc_toolchain.bzl", "cc_toolchain")
load(":cc_config.bzl", "cross_gcc_toolchain_config")

# The compiler is installed on the host (apt), not built by Bazel, so the toolchain
# has no files of its own to ship into the sandbox.
filegroup(name = "empty")

# --- Raspberry Pi, 64-bit (arm64 / aarch64) ---------------------------------------
# Needs: sudo apt install g++-aarch64-linux-gnu

cross_gcc_toolchain_config(
    name = "aarch64_config",
    builtin_include_directories = [
        "/usr/aarch64-linux-gnu/include",          # glibc + libstdc++ headers for the target
        "/usr/lib/gcc-cross/aarch64-linux-gnu/",   # gcc's own headers (stddef.h, ...)
    ],
    target_cpu = "aarch64",
    target_triple = "aarch64-linux-gnu",
    tool_prefix = "/usr/bin/aarch64-linux-gnu-",
)

cc_toolchain(
    name = "aarch64_cc_toolchain",
    all_files = ":empty",
    compiler_files = ":empty",
    dwp_files = ":empty",
    linker_files = ":empty",
    objcopy_files = ":empty",
    strip_files = ":empty",
    toolchain_config = ":aarch64_config",
)

# This is what `register_toolchains("//toolchains:all")` in MODULE.bazel picks up.
# Bazel only selects it when the *target* platform is linux + aarch64, i.e. when you
# build with --config=pi. Plain `bazel build` still uses the host x86_64 compiler.
toolchain(
    name = "aarch64_linux_toolchain",
    exec_compatible_with = [
        "@platforms//os:linux",
        "@platforms//cpu:x86_64",
    ],
    target_compatible_with = [
        "@platforms//os:linux",
        "@platforms//cpu:aarch64",
    ],
    toolchain = ":aarch64_cc_toolchain",
    toolchain_type = "@bazel_tools//tools/cpp:toolchain_type",
)

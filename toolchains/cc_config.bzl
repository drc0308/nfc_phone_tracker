"""Minimal C++ toolchain config wrapping Ubuntu's apt cross-GCC (e.g. g++-aarch64-linux-gnu).

The compiler binaries live on the host (/usr/bin/<triple>-gcc); this file only tells Bazel
where they are, which headers are "built in", and which default flags to pass.
"""

load("@rules_cc//cc:action_names.bzl", "ACTION_NAMES")
load("@rules_cc//cc:cc_toolchain_config_lib.bzl", "feature", "flag_group", "flag_set", "tool_path")
load("@rules_cc//cc/common:cc_common.bzl", "cc_common")
load("@rules_cc//cc/toolchains:cc_toolchain_config_info.bzl", "CcToolchainConfigInfo")

_COMPILE_ACTIONS = [
    ACTION_NAMES.assemble,
    ACTION_NAMES.preprocess_assemble,
    ACTION_NAMES.c_compile,
    ACTION_NAMES.cpp_compile,
    ACTION_NAMES.cpp_header_parsing,
    ACTION_NAMES.cpp_module_compile,
]

_LINK_ACTIONS = [
    ACTION_NAMES.cpp_link_executable,
    ACTION_NAMES.cpp_link_dynamic_library,
    ACTION_NAMES.cpp_link_nodeps_dynamic_library,
]

def _flags(actions, flags):
    return flag_set(actions = actions, flag_groups = [flag_group(flags = flags)])

def _impl(ctx):
    # e.g. "/usr/bin/aarch64-linux-gnu-" + "gcc"
    tool_paths = [
        tool_path(name = name, path = ctx.attr.tool_prefix + name)
        for name in ["gcc", "ld", "ar", "cpp", "gcov", "nm", "objdump", "strip", "objcopy"]
    ]

    features = [
        # Always on: warnings. (The C++ standard is pinned in .bazelrc, not here, so host
        # and Pi builds share one setting.)
        feature(
            name = "default_compile_flags",
            enabled = True,
            flag_sets = [
                _flags(_COMPILE_ACTIONS, ["-Wall", "-Wextra", "-fno-omit-frame-pointer"]),
            ],
        ),
        # Always on: link libstdc++/libgcc statically so the binary only depends on the
        # Pi's glibc (2.31, same as this WSL box), not on its exact libstdc++ version.
        feature(
            name = "default_link_flags",
            enabled = True,
            flag_sets = [
                _flags(_LINK_ACTIONS, ["-lstdc++", "-lm", "-static-libstdc++", "-static-libgcc"]),
            ],
        ),
        # Selected by `-c opt` / `-c dbg`.
        feature(name = "opt", flag_sets = [_flags(_COMPILE_ACTIONS, ["-O2", "-DNDEBUG"])]),
        feature(name = "dbg", flag_sets = [_flags(_COMPILE_ACTIONS, ["-g", "-O0"])]),
        feature(name = "supports_pic", enabled = True),
    ]

    return cc_common.create_cc_toolchain_config_info(
        ctx = ctx,
        toolchain_identifier = ctx.attr.target_triple,
        compiler = "gcc",
        features = features,
        tool_paths = tool_paths,
        # Headers the compiler finds on its own (libc, libstdc++). Bazel errors out on any
        # #include it can't attribute to a declared dependency or one of these prefixes.
        cxx_builtin_include_directories = ctx.attr.builtin_include_directories,
        target_system_name = ctx.attr.target_triple,
        target_cpu = ctx.attr.target_cpu,
        target_libc = "glibc",
        abi_version = "gcc",
        abi_libc_version = "glibc",
    )

cross_gcc_toolchain_config = rule(
    implementation = _impl,
    attrs = {
        "tool_prefix": attr.string(mandatory = True),
        "target_triple": attr.string(mandatory = True),
        "target_cpu": attr.string(mandatory = True),
        "builtin_include_directories": attr.string_list(mandatory = True),
    },
    provides = [CcToolchainConfigInfo],
)

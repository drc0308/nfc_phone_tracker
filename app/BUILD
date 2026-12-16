load("@rules_cc//cc:cc_library.bzl", "cc_library")
load("@rules_cc//cc:cc_binary.bzl", "cc_binary")

package(default_visibility = ["//visibility:public"])

# Tests go in app/test/.

cc_library(
    name = "config",
    hdrs = ["config.h"],
)

# Tag database (SQLite).
cc_library(
    name = "sqlite3wrapper",
    srcs = ["sqlite3wrapper.cc"],
    hdrs = ["sqlite3wrapper.h"],
    deps = ["@sqlite3"],
)

cc_library(
    name = "utils",
    srcs = ["utils.cc"],
    hdrs = ["utils.h"],
    deps = [
        "//nci",
        "//pn7160:driver",
    ],
)

cc_library(
    name = "phonenfctracker",
    srcs = ["app.cc"],
    hdrs = ["app.h"],
    deps = [
        ":config",
        ":sqlite3wrapper",
        ":utils",
        "//hal:gpio",
        "//hal:spi",
        "//hal:socket",
        "//nci",
        "//pn7160:driver",
    ],
)

cc_binary(
    name = "nfc_timer_app",
    srcs = ["main.cc"],
    deps = [":phonenfctracker"],
)


load("@rules_cc//cc:cc_library.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

# Pure NCI encode/decode, no I/O: test everything here on the host.
# Tests: nci/test/.
cc_library(
    name = "nci",
    srcs = [
        "messages.cc",
        "packet.cc",
    ],
    hdrs = [
        "messages.h",
        "packet.h",
    ],
)

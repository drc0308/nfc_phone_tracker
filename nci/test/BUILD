load("@rules_cc//cc:cc_test.bzl", "cc_test")

package(default_testonly = True)

cc_test(
    name = "packet_test",
    size = "small",
    srcs = ["packet_test.cc"],
    deps = [
        "//nci",
        "@googletest//:gtest_main",
    ],
)

cc_test(
    name = "messages_test",
    size = "small",
    srcs = ["messages_test.cc"],
    deps = [
        "//nci",
        "@googletest//:gtest_main",
    ],
)

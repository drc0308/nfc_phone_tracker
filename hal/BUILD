load("@rules_cc//cc:cc_library.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

cc_library(
    name = "unique_fd",
    hdrs = ["unique_fd.h"],
)

# Spi interface + LinuxSpi (spidev).
cc_library(
    name = "spi",
    srcs = ["spi.cc"],
    hdrs = ["spi.h"],
    deps = [":unique_fd"],
)

# OutputLine / IrqLine interfaces + LinuxOutputLine / LinuxIrqLine (chardev v1).
cc_library(
    name = "gpio",
    srcs = ["gpio.cc"],
    hdrs = ["gpio.h"],
    deps = [":unique_fd"],
)

# Unix stream socket that answers each client with a string.
cc_library(
    name = "socket",
    srcs = ["socket.cc"],
    hdrs = ["socket.h"],
    deps = [":unique_fd"],
)

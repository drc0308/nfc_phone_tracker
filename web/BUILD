load("@rules_python//python:py_binary.bzl", "py_binary")
load("@rules_python//python:py_library.bzl", "py_library")

# Status web page for the LAN. On WSL: bazel run //web:server
# On the Pi it runs from a venv (tools/web_venv.sh), not from Bazel.

# Dependencies: requirements.txt.

# Host only: the Pi runs these from a venv, so --config=pi //... skips them.
HOST_ONLY = ["@platforms//cpu:x86_64"]

py_library(
    name = "tracker_web",
    target_compatible_with = HOST_ONLY,
    srcs = [
        "__init__.py",
        "app.py",
        "db_func.py",
        "models.py",
        "status.py",
    ],
    data = glob([
        "templates/**",
        "static/**",
    ]),
    deps = [
        "@pypi//flask",
        "@pypi//flask_sqlalchemy",
    ],
)

py_binary(
    name = "server",
    target_compatible_with = HOST_ONLY,
    srcs = ["server.py"],
    deps = [
        ":tracker_web",
        "@pypi//waitress",
    ],
)
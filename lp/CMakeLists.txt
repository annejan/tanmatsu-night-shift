# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
# The LP core's program, a binary of its own inside the app
cmake_minimum_required(VERSION 3.22)
project(${ULP_APP_NAME})
add_executable(${ULP_APP_NAME} band.c)
include(IDFULPProject)
ulp_apply_default_options(${ULP_APP_NAME})
ulp_apply_default_sources(${ULP_APP_NAME})
ulp_add_build_binary_targets(${ULP_APP_NAME})
target_compile_options(${ULP_APP_NAME} PRIVATE -O2 -Wno-parentheses)

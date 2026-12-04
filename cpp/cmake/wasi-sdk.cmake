# Toolchain for the WebAssembly module: wasi-sdk (clang, wasm-ld, wasi-libc and libc++'s
# headers). WASI_SDK_PREFIX (a cache variable or environment variable) names an installed
# SDK; without one, the release below is fetched for this host (FetchContent, checked by
# hash) into the build directory, once.
#
#   cmake --preset wasm && cmake --build --preset wasm      (CMakePresets.json)
set(VERDANT_WASI_SDK_VERSION 25.0)

if(NOT WASI_SDK_PREFIX AND DEFINED ENV{WASI_SDK_PREFIX})
  set(WASI_SDK_PREFIX "$ENV{WASI_SDK_PREFIX}")
endif()

if(NOT WASI_SDK_PREFIX)
  # the release for this host
  if(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
    set(_arch arm64)
  else()
    set(_arch x86_64)
  endif()
  if(CMAKE_HOST_WIN32)
    set(_os windows)
  elseif(CMAKE_HOST_APPLE)
    set(_os macos)
  else()
    set(_os linux)
  endif()
  set(_hash_x86_64-linux 52640dde13599bf127a95499e61d6d640256119456d1af8897ab6725bcf3d89c)
  set(_hash_arm64-linux 47fccad8b2498f2239e05e1115c3ffc652bf37e7de2f88fb64b2d663c976ce2d)
  set(_hash_x86_64-macos 55e3ff3fee1a15678a16eeccba0129276c9f6be481bc9c283e7f9f65bf055c11)
  set(_hash_arm64-macos e1e529ea226b1db0b430327809deae9246b580fa3cae32d31c82dfe770233587)
  set(_hash_x86_64-windows ebd4868f95a6e764bf29283e3bdf54df0df3902a29737176da9c17da218b939b)
  if(NOT DEFINED _hash_${_arch}-${_os})
    message(FATAL_ERROR "No wasi-sdk ${VERDANT_WASI_SDK_VERSION} release for ${_arch}-${_os}: install one and set WASI_SDK_PREFIX")
  endif()
  string(REGEX REPLACE "\\..*" "" _major ${VERDANT_WASI_SDK_VERSION})
  set(_name wasi-sdk-${VERDANT_WASI_SDK_VERSION}-${_arch}-${_os})

  include(FetchContent)
  FetchContent_Populate(wasi_sdk
    URL https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-${_major}/${_name}.tar.gz
    URL_HASH SHA256=${_hash_${_arch}-${_os}}
    SOURCE_DIR ${CMAKE_BINARY_DIR}/_deps/${_name}
    SUBBUILD_DIR ${CMAKE_BINARY_DIR}/_deps/wasi_sdk-subbuild
    BINARY_DIR ${CMAKE_BINARY_DIR}/_deps/wasi_sdk-build
    QUIET)
  set(WASI_SDK_PREFIX ${CMAKE_BINARY_DIR}/_deps/${_name} CACHE PATH "wasi-sdk" FORCE)
endif()

# try_compile projects read this file again: they get the prefix rather than fetching
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES WASI_SDK_PREFIX)
include(${WASI_SDK_PREFIX}/share/cmake/wasi-sdk.cmake)

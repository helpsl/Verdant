# Linux on 64-bit ARM, cross-compiled with the GNU toolchain (apt: g++-aarch64-linux-gnu).
# Run what it builds with qemu-user: RUNNER='qemu-aarch64 -L /usr/aarch64-linux-gnu'.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(CMAKE_C_COMPILER aarch64-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++)

# verdant-gen: the definition files' generator (cpp/cmake/VerdantGenerate.cmake runs it). A
# program for the machine that builds, so a cross build (WebAssembly, Android) builds it on
# its own, with the host's compiler.
cmake_minimum_required(VERSION 3.24)
project(verdant-gen LANGUAGES CXX)

add_executable(verdant-gen Main.cpp Definition.cpp Emit.cpp EmitRecords.cpp EmitApi.cpp Json.cpp Layout.cpp)
target_compile_features(verdant-gen PRIVATE cxx_std_20)
set_target_properties(verdant-gen PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
  target_compile_options(verdant-gen PRIVATE /W3 /utf-8 /permissive-)
else()
  target_compile_options(verdant-gen PRIVATE -Wall -Wextra)
endif()
install(TARGETS verdant-gen RUNTIME DESTINATION bin)

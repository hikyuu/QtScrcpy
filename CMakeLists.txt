cmake_minimum_required(VERSION 3.19 FATAL_ERROR)
project(all)

add_subdirectory(QtScrcpy)

# NOTE: If sources are explicitly listed for QtScrcpyCore, ensure the new adapter is compiled.
# This is a no-op if the project uses file(GLOB ...) or auto source discovery.

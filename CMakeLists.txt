cmake_minimum_required(VERSION 3.24)
project(GraphingCalculator LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# LunarG Vulkan SDK: headers, vulkan-1.lib and shaderc (the runtime GLSL -> SPIR-V compiler).
find_package(Vulkan REQUIRED COMPONENTS shaderc_combined)

include(FetchContent)
set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glfw  GIT_REPOSITORY https://github.com/glfw/glfw.git     GIT_TAG 3.4)
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.91.9)
FetchContent_MakeAvailable(glfw imgui)

# Dear ImGui has no CMake project of its own.
add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp)
target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC glfw Vulkan::Vulkan)

# The math engine: LaTeX parser, CPU evaluator, analysis, GLSL generator (no GUI/Vulkan dependency).
add_library(calc STATIC src/latex.cpp src/anim.cpp src/calculus.cpp src/contour.cpp src/eval.cpp src/lists.cpp src/fit.cpp src/systems.cpp src/drag.cpp src/series.cpp src/flow.cpp src/integrals.cpp src/special.cpp src/exact.cpp src/trace.cpp src/seriestools.cpp src/analyze.cpp src/codegen.cpp src/mathedit.cpp src/settings.cpp src/graphfile.cpp src/complexanalysis.cpp)
target_include_directories(calc PUBLIC src)

add_executable(graphcalc src/main.cpp src/typeset.cpp src/mathview.cpp src/widgets.cpp src/filedialog.cpp)
target_link_libraries(graphcalc PRIVATE calc imgui glfw Vulkan::Vulkan Vulkan::shaderc_combined)

# Bundled fonts are copied next to the executable: Lato + STIX Two Text (SIL OFL) and optionally Latin Modern Math (GUST Font License;
# any .otf/.ttf in fonts/ whose name contains "latin" and "math" is picked up automatically).
add_custom_command(TARGET graphcalc POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/fonts $<TARGET_FILE_DIR:graphcalc>/fonts)

# Optional: parser/evaluator tests  (cmake --build build --target calc_tests && build/Release/calc_tests)
add_executable(calc_tests EXCLUDE_FROM_ALL tests/calc_tests.cpp)
target_link_libraries(calc_tests PRIVATE calc)
add_executable(mathedit_tests EXCLUDE_FROM_ALL tests/mathedit_tests.cpp)
target_link_libraries(mathedit_tests PRIVATE calc)

# Optional: offscreen GPU-vs-CPU agreement test (needs a Vulkan driver; software drivers such as lavapipe work)
add_executable(gpu_probe_tests EXCLUDE_FROM_ALL tests/gpu_probe_tests.cpp)
target_link_libraries(gpu_probe_tests PRIVATE calc Vulkan::Vulkan Vulkan::shaderc_combined)

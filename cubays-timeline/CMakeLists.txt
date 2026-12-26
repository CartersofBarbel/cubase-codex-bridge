cmake_minimum_required(VERSION 3.21)
project(CubaseBridge LANGUAGES CXX)
if(NOT CUBAYS_ROOT)
  set(CUBAYS_ROOT "${CMAKE_CURRENT_LIST_DIR}/cubays-sdk")
endif()
include("${CUBAYS_ROOT}/cmake/CubaysMod.cmake")
# Optional service headers added after 1.0 are used only with typed runtime guards.
# Keep the selected clone first for the actual CuHost layout.
target_include_directories(cubays_sdk INTERFACE "${CMAKE_CURRENT_LIST_DIR}/cubays-sdk/sdk/include")
option(BRIDGE_CLASSIC "Build the private 16.0.5.174 development adapter" OFF)
if(BRIDGE_CLASSIC)
  if(CUBAYS_MODS_DIST STREQUAL "${CMAKE_SOURCE_DIR}/dist")
    message(FATAL_ERROR "Use a separate -DCUBAYS_MODS_DIST for the classic build")
  endif()
  add_subdirectory(classic)
else()
  cubays_add_mod(cubays_bridge SOURCES src/mod.cpp src/pipe.cpp src/model.cpp LIBS advapi32 bcrypt)
endif()
target_sources(cubays_bridge PRIVATE src/panel.cpp)
target_compile_options(cubays_bridge PRIVATE /EHsc /guard:cf)
target_link_options(cubays_bridge PRIVATE /guard:cf)
set(stage "${CUBAYS_MODS_DIST}/cubays_bridge")
add_custom_target(bridge-client
  COMMAND ${CMAKE_COMMAND} -E make_directory "${stage}/client"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/client/cubays_mcp.py" "${CMAKE_CURRENT_SOURCE_DIR}/client/cunductor.py" "${CMAKE_CURRENT_SOURCE_DIR}/client/local_events.py" "${CMAKE_CURRENT_SOURCE_DIR}/client/timeline.py" "${CMAKE_CURRENT_SOURCE_DIR}/client/return_midi.py" "${stage}/client/")
if(BRIDGE_CLASSIC)
  add_custom_command(TARGET bridge-client POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/classic/README.md" "${CMAKE_CURRENT_SOURCE_DIR}/CHANGELOG.md" "${CMAKE_CURRENT_SOURCE_DIR}/CHANGELOG.zh-CN.md" "${stage}/")
endif()
if(NOT BRIDGE_CLASSIC)
  add_custom_command(TARGET bridge-client POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/README.en.md" "${stage}/")
endif()
add_dependencies(bridge-client cubays_bridge-stage-prep)
add_dependencies(cubays_bridge-stage bridge-client)
add_executable(bridge-test tests/native_test.cpp src/model.cpp src/panel.cpp)
target_link_libraries(bridge-test PRIVATE cubays_sdk bcrypt)
target_compile_features(bridge-test PRIVATE cxx_std_20)
target_compile_definitions(bridge-test PRIVATE BRIDGE_TESTING BRIDGE_CLASSIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
target_compile_options(bridge-test PRIVATE /utf-8 /W4 /EHsc)
add_dependencies(cubays_bridge bridge-test)

# Opt-in installation only. Never staged in the mod zip.
if(BRIDGE_CLASSIC)
add_library(CubaseBridgeProvider SHARED provider/provider.cpp)
target_include_directories(CubaseBridgeProvider PRIVATE "../cubays-context/third_party")
target_compile_features(CubaseBridgeProvider PRIVATE cxx_std_20)
target_compile_definitions(CubaseBridgeProvider PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(CubaseBridgeProvider PRIVATE /utf-8 /EHsc /guard:cf)
target_link_options(CubaseBridgeProvider PRIVATE /guard:cf /PDBALTPATH:CubaseBridgeProvider.pdb)
target_link_libraries(CubaseBridgeProvider PRIVATE version)

endif()

# No SDK include path is granted to the pure timing checks.
add_executable(clock-test tests/clock_test.cpp)
target_compile_features(clock-test PRIVATE cxx_std_20)
target_compile_options(clock-test PRIVATE /utf-8 /W4 /EHsc)
add_custom_target(bridge-checks ALL COMMAND $<TARGET_FILE:clock-test>
  COMMAND $<TARGET_FILE:bridge-test> DEPENDS bridge-test clock-test)
add_dependencies(cubays_bridge bridge-checks)

# Explicitly opt in to the renderer fixture. This DLL is never staged or shipped.
add_library(bridge-scene SHARED EXCLUDE_FROM_ALL tests/scene.cpp src/panel.cpp)
target_link_libraries(bridge-scene PRIVATE cubays_sdk)
target_compile_features(bridge-scene PRIVATE cxx_std_20)
target_compile_definitions(bridge-scene PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(bridge-scene PRIVATE /utf-8 /EHsc /W4)

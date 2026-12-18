cmake_minimum_required(VERSION 3.22)
project(rigExecGodot VERSION 3.0.0 LANGUAGES C CXX)

# The rigExec GDExtension, built against installed SDKs instead of sibling
# sources:
#
#   cmake -S . -B build -G Ninja \
#         -DCMAKE_PREFIX_PATH="<rigexec-prefix>;<usdbrain-prefix>"
#   cmake --build build
#
# rigExec      the usdRig SDK (cmake --install of a USD-free usdRig build).
#              Reads .rigexec format 77, op registry ABI 16 (usdRig 590ed15).
# usdBrain     the usdCharBehaviors package built with USDBRAIN_WITH_RIGEXEC
#              against that same rigExec. Gives RigExecBrain its runtime:
#              .brainexec reading (brainBinary), the tick (brainRuntime),
#              the rig host and taps (brainRig) and the blend ops
#              (brainRigOps). Optional: RIGEXEC_GODOT_WITH_BRAIN=OFF builds
#              the player alone.
#
# The extension lands in addons/rigexec/bin with the two shared rigExec
# libraries it loads (rigExecBuiltins, rigExecOpCore) beside it.

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(RIGEXEC_GODOT_WITH_BRAIN "Build RigExecBrain (.brainexec execution)" ON)
set(GODOT_CPP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/godot-cpp" CACHE PATH
    "The godot-cpp checkout to build against")
set(RIGEXEC_GODOT_API_VERSION "4.7" CACHE STRING
    "The Godot API the extension targets (godot-cpp GODOTCPP_API_VERSION)")
set(RIGEXEC_GODOT_ADDON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/addons/rigexec" CACHE PATH
    "The addon folder the library and its shared rigExec libraries go to")

find_package(rigExec CONFIG REQUIRED)
if (RIGEXEC_GODOT_WITH_BRAIN)
    find_package(usdBrain CONFIG REQUIRED)
    foreach (_target brainBinary brainRuntime brainRig brainRigOps)
        if (NOT TARGET usdBrain::${_target})
            message(FATAL_ERROR "the usdBrain package has no ${_target} target: "
                                "build it with USDBRAIN_WITH_RIGEXEC=ON")
        endif()
    endforeach()
endif()

if (MSVC)
    # The rigExec and usdBrain packages build with the DLL C++ runtime
    # (/MD), and rigExecOpCore is itself a DLL; godot-cpp defaults to the
    # static runtime (/MT). Everything linked into one DLL must agree.
    set(GODOTCPP_USE_STATIC_CPP OFF CACHE BOOL "" FORCE)
endif()
set(GODOTCPP_API_VERSION "${RIGEXEC_GODOT_API_VERSION}" CACHE STRING "" FORCE)
set(GODOTCPP_SYSTEM_HEADERS ON CACHE BOOL "" FORCE)
# Only the Godot classes the extension uses are generated and compiled.
set(GODOTCPP_BUILD_PROFILE "${CMAKE_CURRENT_SOURCE_DIR}/build_profile.json"
    CACHE PATH "" FORCE)
add_subdirectory("${GODOT_CPP_DIR}" godot-cpp EXCLUDE_FROM_ALL)

set(RIGEXEC_GODOT_SOURCES
    addons/rigexec/src/register_types.cpp
    addons/rigexec/src/rigexec_character.cpp
    addons/rigexec/src/rigexec_player.cpp
    addons/rigexec/src/rigexec_presentation.cpp
    addons/rigexec/src/rigexec_registry.cpp)
if (RIGEXEC_GODOT_WITH_BRAIN)
    list(APPEND RIGEXEC_GODOT_SOURCES
        addons/rigexec/src/brainexec_program.cpp
        addons/rigexec/src/rigexec_brain.cpp)
endif()

add_library(rigexec SHARED ${RIGEXEC_GODOT_SOURCES})
target_link_libraries(rigexec PRIVATE
    godot-cpp rigExec::rigExecRuntime rigExec::rigExecBinary
    rigExec::rigExecFlatBuffers rigExec::rigExecBuiltins rigExec::rigExecOpCore)
if (RIGEXEC_GODOT_WITH_BRAIN)
    target_link_libraries(rigexec PRIVATE
        usdBrain::brainRig usdBrain::brainRigOps usdBrain::brainRuntime
        usdBrain::brainBinary usdBrain::brainOps)
    target_compile_definitions(rigexec PRIVATE RIGEXEC_GODOT_WITH_BRAIN=1)
endif()
# Bitwise parity with the baked path: no reassociation, no FMA contraction.
if (MSVC)
    target_compile_options(rigexec PRIVATE /fp:precise)
else()
    target_compile_options(rigexec PRIVATE -fno-fast-math -ffp-contract=off)
endif()

get_target_property(RIGEXEC_GODOT_SUFFIX godot-cpp GODOTCPP_SUFFIX)
set(RIGEXEC_GODOT_BIN "${RIGEXEC_GODOT_ADDON_DIR}/bin")
set_target_properties(rigexec PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    PREFIX "lib"
    OUTPUT_NAME "rigexec${RIGEXEC_GODOT_SUFFIX}"
    LIBRARY_OUTPUT_DIRECTORY "$<1:${RIGEXEC_GODOT_BIN}>"
    RUNTIME_OUTPUT_DIRECTORY "$<1:${RIGEXEC_GODOT_BIN}>"
    BUILD_RPATH_USE_ORIGIN ON
    BUILD_WITH_INSTALL_RPATH ON
    INSTALL_RPATH "$<IF:$<PLATFORM_ID:Darwin>,@loader_path,$ORIGIN>")
if (UNIX AND NOT APPLE)
    # Only the entry symbol leaves the library.
    target_link_options(rigexec PRIVATE "LINKER:--exclude-libs,ALL")
endif()

# The shared rigExec libraries go beside the extension, where $ORIGIN (or
# the DLL's own folder) finds them.
foreach (_lib rigExec::rigExecBuiltins rigExec::rigExecOpCore)
    add_custom_command(TARGET rigexec POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:${_lib}>" "${RIGEXEC_GODOT_BIN}/"
        VERBATIM)
endforeach()

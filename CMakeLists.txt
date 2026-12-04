cmake_minimum_required(VERSION 3.24)
project(CyPhonyr VERSION 0.2.3 LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# ---------------------------------------------------------------------------
# Options (validation is strictly opt-in)
# ---------------------------------------------------------------------------
option(CYPHONYR_BUILD_DEVICE "Build CyPhonyr::Device (CyAudioCore::Devices + CyAudioCore::Files)" ON)
option(CYPHONYR_BUILD_TESTS "Build the offline deterministic regression executables" OFF)
option(CYPHONYR_BUILD_MEASUREMENTS "Build the explicit CPU measurement executable" OFF)
option(CYPHONYR_BUILD_EXAMPLES "Build the examples" OFF)
option(CYPHONYR_SANITIZE_ADDRESS "Instrument validation builds with AddressSanitizer (+ UBSan except with cl)" OFF)
option(CYPHONYR_TRACE "Instrument CyPhonyr with the application's shared CyInsightLib runtime" OFF)
option(CYPHONYR_TRACE_CYDSP "With CYPHONYR_TRACE, also instrument CyDSP when it is built from CYPHONYR_CYDSP_SOURCE_DIR" ON)
option(CYPHONYR_TRACE_CYAUDIOCORE "With CYPHONYR_TRACE, also instrument CyAudioCore when it is built from CYPHONYR_CYAUDIOCORE_SOURCE_DIR" ON)
include(cmake/Tracing.cmake)
# Future optional bridges: kept OFF until CyKive / CyFold / Cyphys are finalised.
option(CYPHONYR_ENABLE_CYKIVE "Build CyPhonyr::CyKive (SoundBank serialisation through CyKive)" OFF)
option(CYPHONYR_ENABLE_CYFOLD "Build CyPhonyr::CyFold (payload compression through CyFold)" OFF)
option(CYPHONYR_ENABLE_CYPHYS "Build CyPhonyr::CyphysBridge (Visibility raycasts + contacts)" OFF)

set(CYPHONYR_CYDSP_SOURCE_DIR "" CACHE PATH "Optional CyDSP source checkout (otherwise find_package(CyDSP))")
set(CYPHONYR_CYAUDIOCORE_SOURCE_DIR "" CACHE PATH "Optional CyAudioCore source checkout (otherwise find_package(CyAudioCore))")

# ---------------------------------------------------------------------------
# Dependencies: CySkalyr (math), CyDSP (required) and CyAudioCore Devices/Files (Device target)
# ---------------------------------------------------------------------------
# CySkalyr is always an installed package (static or shared, never both in one process); it brings
# CySokl itself. Point CMAKE_PREFIX_PATH at both prefixes (scripts/deps.py builds them from the
# last commit of each library).
find_package(CySkalyr 0.12.0 CONFIG REQUIRED)

if(CYPHONYR_SANITIZE_ADDRESS)
    # Every library of the process is instrumented alike (MSVC's STL annotations must match).
    set(CYDSP_SANITIZE_ADDRESS ON CACHE BOOL "" FORCE)
    set(CYAUDIOCORE_SANITIZE_ADDRESS ON CACHE BOOL "" FORCE)
    if(MSVC)
        # /RTCx (default in Debug) is incompatible with ASan.
        foreach(cfg IN ITEMS CMAKE_CXX_FLAGS_DEBUG CMAKE_CXX_FLAGS_RELWITHDEBINFO)
            string(REGEX REPLACE "/RTC[1csu]+" "" ${cfg} "${${cfg}}")
        endforeach()
    endif()
    if(MSVC AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        # clang-cl links through link.exe: name the dynamic ASan runtime (UBSan lives in it).
        get_filename_component(_cyphonyr_llvm_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
        file(GLOB _cyphonyr_clang_rt_dirs "${_cyphonyr_llvm_bin}/../lib/clang/*/lib/windows")
        list(GET _cyphonyr_clang_rt_dirs 0 CYPHONYR_CLANG_RT_DIR)
        get_filename_component(CYPHONYR_CLANG_RT_DIR "${CYPHONYR_CLANG_RT_DIR}" ABSOLUTE)
    endif()
endif()

if(NOT TARGET CyDSP::CyDSP)
    if(CYPHONYR_CYDSP_SOURCE_DIR)
        set(CYDSP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(CYDSP_BUILD_MEASUREMENTS OFF CACHE BOOL "" FORCE)
        set(CYDSP_COMPILE_CHECKS OFF CACHE BOOL "" FORCE)
        # CyDSP >= 0.4.7 traces Gain, Biquad, RealFft and TimeStretch into the same session.
        if(CYPHONYR_TRACE AND CYPHONYR_TRACE_CYDSP)
            set(CYDSP_ENABLE_INSIGHT ON CACHE BOOL "" FORCE)
        else()
            set(CYDSP_ENABLE_INSIGHT OFF CACHE BOOL "" FORCE)
        endif()
        add_subdirectory("${CYPHONYR_CYDSP_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/_deps/cydsp")
    else()
        find_package(CyDSP 0.4.7 CONFIG REQUIRED)
    endif()
endif()

if(CYPHONYR_BUILD_DEVICE AND NOT TARGET CyAudioCore::Devices)
    if(CYPHONYR_CYAUDIOCORE_SOURCE_DIR)
        # Game-engine profile: zero plugin host, zero worker process, zero read-ahead DAW sources.
        set(CYAUDIOCORE_BUILD_PLUGINS OFF CACHE BOOL "" FORCE)
        set(CYAUDIOCORE_BUILD_PLUGIN_WORKER OFF CACHE BOOL "" FORCE)
        set(CYAUDIOCORE_BUILD_SOURCES OFF CACHE BOOL "" FORCE)
        set(CYAUDIOCORE_BUILD_DEVICES ON CACHE BOOL "" FORCE)
        set(CYAUDIOCORE_BUILD_FILES ON CACHE BOOL "" FORCE)
        set(CYAUDIOCORE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(CYAUDIOCORE_COMPILE_CHECKS OFF CACHE BOOL "" FORCE)
        # CyAudioCore >= 0.2.1 traces its file reader/writer (and device adapter) into the same session.
        if(CYPHONYR_TRACE AND CYPHONYR_TRACE_CYAUDIOCORE)
            set(CYAUDIOCORE_ENABLE_INSIGHT ON CACHE BOOL "" FORCE)
        else()
            set(CYAUDIOCORE_ENABLE_INSIGHT OFF CACHE BOOL "" FORCE)
        endif()
        add_subdirectory("${CYPHONYR_CYAUDIOCORE_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/_deps/cyaudiocore")
    else()
        find_package(CyAudioCore 0.2.1 CONFIG REQUIRED COMPONENTS Devices Files)
    endif()
endif()
find_package(Threads REQUIRED)

# ---------------------------------------------------------------------------
# Warnings
# ---------------------------------------------------------------------------
function(cyphonyr_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /EHsc /Zc:__cplusplus)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    if(CYPHONYR_SANITIZE_ADDRESS)
        if(MSVC AND NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang") # cl: ASan only (no UBSan)
            target_compile_options(${target} PRIVATE /fsanitize=address /Zi)
            target_link_options(${target} PRIVATE /DEBUG /INCREMENTAL:NO)
        elseif(MSVC) # clang-cl: ASan + UBSan, needs the release CRT (Release / RelWithDebInfo)
            target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=all /Oy-)
            target_link_options(${target} PRIVATE "/LIBPATH:${CYPHONYR_CLANG_RT_DIR}" clang_rt.asan_dynamic-x86_64.lib
                                /wholearchive:clang_rt.asan_dynamic_runtime_thunk-x86_64.lib)
        else() # GCC / Clang: ASan + UBSan, the first UB report fails the test
            target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=all
                                   -fno-omit-frame-pointer)
            target_link_options(${target} PRIVATE -fsanitize=address,undefined)
        endif()
    endif()
endfunction()

# ---------------------------------------------------------------------------
# CyPhonyr::Core
# ---------------------------------------------------------------------------
set(CYPHONYR_CORE_SOURCES
    src/core/Status.cpp
    src/engine/AudioEngine.cpp
)
include(cmake/Sources.cmake OPTIONAL)

add_library(CyPhonyrCore STATIC ${CYPHONYR_CORE_SOURCES})
add_library(CyPhonyr::Core ALIAS CyPhonyrCore)
set_target_properties(CyPhonyrCore PROPERTIES EXPORT_NAME Core CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)
target_compile_features(CyPhonyrCore PUBLIC cxx_std_20)
target_include_directories(CyPhonyrCore
    PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(CyPhonyrCore PUBLIC CySkalyr::CySkalyr CyDSP::CyDSP PRIVATE Threads::Threads)
cyphonyr_warnings(CyPhonyrCore)
cyphonyr_trace_target(CyPhonyrCore)

# ---------------------------------------------------------------------------
# CyPhonyr::Device (hardware output + audio files, never plugins/MIDI)
# ---------------------------------------------------------------------------
set(CYPHONYR_EXPORTED_TARGETS CyPhonyrCore)
if(CYPHONYR_BUILD_DEVICE)
    add_library(CyPhonyrDevice STATIC ${CYPHONYR_DEVICE_SOURCES} src/device/AudioDeviceHost.cpp)
    add_library(CyPhonyr::Device ALIAS CyPhonyrDevice)
    set_target_properties(CyPhonyrDevice PROPERTIES EXPORT_NAME Device CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)
    target_include_directories(CyPhonyrDevice PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(CyPhonyrDevice PUBLIC CyPhonyr::Core CyAudioCore::Devices CyAudioCore::Files)
    target_compile_definitions(CyPhonyrDevice PUBLIC CYPHONYR_HAS_DEVICE=1)
    cyphonyr_warnings(CyPhonyrDevice)
    cyphonyr_trace_target(CyPhonyrDevice)
    list(APPEND CYPHONYR_EXPORTED_TARGETS CyPhonyrDevice)
endif()

# ---------------------------------------------------------------------------
# Optional future bridges (OFF: never compiled or linked by default)
# ---------------------------------------------------------------------------
include(cmake/Bridges.cmake OPTIONAL)

# ---------------------------------------------------------------------------
# CyPhonyr::CyPhonyr (Core + Device)
# ---------------------------------------------------------------------------
add_library(CyPhonyr INTERFACE)
add_library(CyPhonyr::CyPhonyr ALIAS CyPhonyr)
target_link_libraries(CyPhonyr INTERFACE CyPhonyr::Core)
if(CYPHONYR_BUILD_DEVICE)
    target_link_libraries(CyPhonyr INTERFACE CyPhonyr::Device)
endif()
list(APPEND CYPHONYR_EXPORTED_TARGETS CyPhonyr)

# ---------------------------------------------------------------------------
# Install / package export
# ---------------------------------------------------------------------------
install(TARGETS ${CYPHONYR_EXPORTED_TARGETS} EXPORT CyPhonyrTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT CyPhonyrTargets NAMESPACE CyPhonyr:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/CyPhonyr)
set(CYPHONYR_PACKAGE_DEVICE ${CYPHONYR_BUILD_DEVICE})
configure_package_config_file(cmake/CyPhonyrConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/CyPhonyrConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/CyPhonyr)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/CyPhonyrConfigVersion.cmake
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMinorVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/CyPhonyrConfig.cmake ${CMAKE_CURRENT_BINARY_DIR}/CyPhonyrConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/CyPhonyr)
install(FILES LICENSE third_party/manifest.json DESTINATION ${CMAKE_INSTALL_DATADIR}/CyPhonyr)
install(DIRECTORY docs/ DESTINATION ${CMAKE_INSTALL_DATADIR}/CyPhonyr/docs)
install(DIRECTORY Documentation/ DESTINATION ${CMAKE_INSTALL_DATADIR}/CyPhonyr/Documentation)

# ---------------------------------------------------------------------------
# Validation
# ---------------------------------------------------------------------------
if(CYPHONYR_BUILD_TESTS)
    enable_testing()
    include(cmake/Tests.cmake)
endif()
if(CYPHONYR_BUILD_MEASUREMENTS AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/Measurements.cpp)
    add_executable(cyphonyr_measurements tests/Measurements.cpp)
    target_link_libraries(cyphonyr_measurements PRIVATE CyPhonyr::Core)
    target_include_directories(cyphonyr_measurements PRIVATE tests)
    cyphonyr_warnings(cyphonyr_measurements)
    cyphonyr_trace_runtime(cyphonyr_measurements)
    if(CYPHONYR_NEURAL_MODEL AND EXISTS "${CYPHONYR_NEURAL_MODEL}")
        target_compile_definitions(cyphonyr_measurements PRIVATE CYPHONYR_TEST_NEURAL_MODEL="${CYPHONYR_NEURAL_MODEL}")
    endif()
endif()
if(CYPHONYR_BUILD_EXAMPLES)
    include(cmake/Examples.cmake OPTIONAL)
endif()

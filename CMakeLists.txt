cmake_minimum_required(VERSION 3.20)

# A parent project may already have configured libplatform from a shared source
# tree.  CMake targets are global, so a second FetchContent evaluation must be
# a no-op instead of attempting to recreate the library targets.
if(TARGET libplatform OR TARGET libplatform-objects OR TARGET libplatform::libplatform)
  return()
endif()

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  include("${CMAKE_CURRENT_SOURCE_DIR}/deps/cmake-utils/build_system/Multiple.cmake")
  cmake_utils_select_build_system()
endif()

project(libplatform VERSION 0.4.0 LANGUAGES C)

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR
    AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/deps/cmake-utils/CacheLauncher.cmake")
  include("${CMAKE_CURRENT_SOURCE_DIR}/deps/cmake-utils/CacheLauncher.cmake")
  cmake_utils_configure_cache_launcher()
endif()

option(BUILD_TESTS "Build tests" OFF)
option(LIBPLATFORM_BUILD_SHARED "Build libplatform as a shared library" ${BUILD_SHARED_LIBS})
option(LIBPLATFORM_WASM_APPLICATION_ADAPTERS
  "The embedding application supplies the WASM system, terminal and application adapters" OFF)
# LIBPLATFORM_PRIVATE_LINK_LIBRARIES supplies private dependencies from an embedder.
set(LIBPLATFORM_UTF8PROC_TARGET "" CACHE STRING
  "Existing CMake target providing utf8proc; consumers should pass their shared target")
set(LIBPLATFORM_UTF8PROC_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/deps/utf8proc" CACHE PATH
  "utf8proc source directory used when LIBPLATFORM_UTF8PROC_TARGET is not supplied")
include("${CMAKE_CURRENT_SOURCE_DIR}/deps/cmake-utils/CxxApi.cmake")
if(NOT CMAKE_BUILD_TYPE)
  set(_libplatform_unset_build_type TRUE)
  set(CMAKE_BUILD_TYPE Release)
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/deps/cmake-utils/DependencyCache.cmake")
if(_libplatform_unset_build_type)
  unset(CMAKE_BUILD_TYPE)
  unset(_libplatform_unset_build_type)
endif()
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

if(CMAKE_C_COMPILER MATCHES "musl" OR CMAKE_C_COMPILER_TARGET MATCHES "musl")
  set(USE_MUSL ON)
endif()

if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN AND NOT USE_MUSL)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(LIBPLATFORM_FONTCONFIG REQUIRED IMPORTED_TARGET fontconfig)
endif()

if(NOT LIBPLATFORM_UTF8PROC_TARGET)
  if(TARGET utf8proc::utf8proc)
    set(LIBPLATFORM_UTF8PROC_TARGET utf8proc::utf8proc)
  elseif(TARGET utf8proc)
    set(LIBPLATFORM_UTF8PROC_TARGET utf8proc)
  elseif(EXISTS "${LIBPLATFORM_UTF8PROC_SOURCE_DIR}/CMakeLists.txt")
    set(UTF8PROC_ENABLE_TESTING OFF CACHE BOOL "Disable utf8proc tests" FORCE)
    set(UTF8PROC_INSTALL OFF CACHE BOOL "Disable utf8proc installation" FORCE)
    add_subdirectory("${LIBPLATFORM_UTF8PROC_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/utf8proc" EXCLUDE_FROM_ALL)
    if(TARGET utf8proc::utf8proc)
      set(LIBPLATFORM_UTF8PROC_TARGET utf8proc::utf8proc)
    elseif(TARGET utf8proc)
      set(LIBPLATFORM_UTF8PROC_TARGET utf8proc)
    endif()
  elseif(EXISTS "${LIBPLATFORM_UTF8PROC_SOURCE_DIR}/utf8proc.c")
    add_library(utf8proc STATIC
      "${LIBPLATFORM_UTF8PROC_SOURCE_DIR}/utf8proc.c")
    target_include_directories(utf8proc PRIVATE "${LIBPLATFORM_UTF8PROC_SOURCE_DIR}")
    target_compile_definitions(utf8proc PRIVATE UTF8PROC_STATIC=1)
    set(LIBPLATFORM_UTF8PROC_TARGET utf8proc)
  endif()
endif()
if(NOT LIBPLATFORM_UTF8PROC_TARGET OR NOT TARGET "${LIBPLATFORM_UTF8PROC_TARGET}")
  message(FATAL_ERROR
    "libplatform requires utf8proc. Pass -DLIBPLATFORM_UTF8PROC_TARGET=<target> "
    "or initialize the libplatform deps/utf8proc submodule.")
endif()

add_library(libplatform-objects OBJECT)
cmake_utils_set_explicit_api(libplatform-objects)
set_target_properties(libplatform-objects PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(LIBPLATFORM_BUILD_SHARED)
  add_library(libplatform SHARED $<TARGET_OBJECTS:libplatform-objects>)
else()
  add_library(libplatform STATIC $<TARGET_OBJECTS:libplatform-objects>)
endif()
add_library(libplatform::libplatform ALIAS libplatform)
if(TARGET PkgConfig::LIBPLATFORM_FONTCONFIG AND NOT USE_MUSL)
  target_link_libraries(libplatform PUBLIC PkgConfig::LIBPLATFORM_FONTCONFIG)
endif()
target_compile_definitions(libplatform-objects PRIVATE LIBPLATFORM_STANDALONE=1)
# Embedders configure tracking alongside their own allocator calls.
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR AND NOT EMSCRIPTEN)
  target_compile_definitions(libplatform-objects PRIVATE "$<$<CONFIG:Debug>:DEBUG_MEMORY>")
endif()
if(USE_MUSL)
  target_compile_definitions(libplatform-objects PRIVATE USE_MUSL=1)
endif()
if(NDEBUG)
  target_compile_definitions(libplatform-objects PRIVATE NDEBUG)
endif()
set(_libplatform_effective_c_flags "${CMAKE_C_FLAGS}")
if(CMAKE_BUILD_TYPE)
  string(TOUPPER "${CMAKE_BUILD_TYPE}" _libplatform_build_type_upper)
  if(DEFINED CMAKE_C_FLAGS_${_libplatform_build_type_upper})
    string(APPEND _libplatform_effective_c_flags " ${CMAKE_C_FLAGS_${_libplatform_build_type_upper}}")
  endif()
endif()
if(NDEBUG OR _libplatform_effective_c_flags MATCHES "(^|[ \t])[-/]DNDEBUG([= \t]|$)")
  set(LIBPLATFORM_DEBUG_SYNC 0)
else()
  set(LIBPLATFORM_DEBUG_SYNC 1)
endif()
unset(_libplatform_effective_c_flags)
unset(_libplatform_build_type_upper)
set(LIBPLATFORM_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/include")
configure_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/include/libplatform/abi_config.h.in"
  "${LIBPLATFORM_GENERATED_INCLUDE_DIR}/libplatform/abi_config.h"
  @ONLY)
if(LIBPLATFORM_BUILD_SHARED)
  target_compile_definitions(libplatform-objects PRIVATE PLATFORM_BUILDING_DLL)
else()
  target_compile_definitions(libplatform-objects PRIVATE PLATFORM_STATIC)
  target_compile_definitions(libplatform INTERFACE PLATFORM_STATIC)
endif()
target_sources(libplatform-objects PRIVATE
  lib/symbols.c
  lib/filesystem_common.c
  lib/application.c
  lib/app_callbacks.c
  lib/lifecycle.c
  lib/mutex.c
  lib/rwlock.c
  lib/cond.c
  lib/system_common.c
  lib/keyboard.c
  lib/terminal.c
  lib/socket.c
  lib/socket_io.c
  lib/question.c
  lib/frame_flush.c
  lib/process.c
  lib/time.c
  lib/atomic.c
  lib/named.c
  lib/cpu.c
  lib/font.c
)
target_sources(libplatform-objects PRIVATE
  lib/util/path.c
  lib/util/string.c
  lib/util/format.c
  lib/util/size.c
  lib/util/size.c
  lib/util/ip.c
)
if(PROJECT_IS_TOP_LEVEL)
  target_sources(libplatform-objects PRIVATE lib/util/utf8.c)
endif()
target_sources(libplatform-objects PRIVATE
  lib/debug/atomic.c
  lib/debug/memory.c
  lib/debug/sync.c
  lib/debug/backtrace.c
  lib/debug/helpers.c
  lib/debug/mutex.c
)
if(WIN32)
  target_link_libraries(libplatform PUBLIC ws2_32)
  target_link_libraries(libplatform PRIVATE crypt32 advapi32)
  target_sources(libplatform-objects PRIVATE
    lib/keyboard.c
    lib/windows/thread.c
    lib/windows/backtrace.c
    lib/backtrace.c
    lib/windows/string.c
    lib/windows/filesystem.c
    lib/windows/terminal.c
    lib/windows/agent.c
    lib/windows/socket.c
    lib/windows/process.c
    lib/windows/rwlock.c
    lib/windows/mutex.c
    lib/windows/cond.c
    lib/windows/system.c
    lib/windows/wakeup.c
    lib/windows/pipe.c
    lib/windows/keyboard.c
    lib/windows/errno.c
    lib/windows/getopt.c
    lib/windows/memory.c
    lib/windows/mmap.c
    lib/windows/keepawake.c
    lib/windows/signal.c
    lib/windows/clipboard.c
    lib/windows/font.c
    lib/windows/question.c
    lib/windows/frame_flush.c
  )
elseif(APPLE)
  enable_language(OBJC)
  target_sources(libplatform-objects PRIVATE
    lib/posix/thread.c
    lib/posix/string.c
    lib/posix/filesystem.c
    lib/posix/clipboard.c
    lib/posix/keepawake.c
    lib/posix/terminal.c
    lib/posix/agent.c
    lib/posix/socket.c
    lib/posix/process.c
    lib/posix/rwlock.c
    lib/posix/mutex.c
    lib/posix/cond.c
    lib/posix/errno.c
    lib/posix/memory.c
    lib/posix/mmap.c
    lib/posix/backtrace.c
    lib/posix/frame_flush.c
    lib/posix/pipe.c
    lib/posix/keyboard.c
    lib/posix/question.c
    lib/posix/wakeup.c
    lib/macos/filesystem.m
    lib/macos/system.c
    lib/macos/font.c
    lib/macos/process.c
  )
  target_sources(libplatform-objects PRIVATE lib/posix/system.c)
  if(PLATFORM_IOS)
    target_sources(libplatform-objects PRIVATE lib/ios/system.m)
  endif()
elseif(UNIX AND NOT APPLE AND NOT EMSCRIPTEN)
  target_sources(libplatform-objects PRIVATE
    lib/keyboard.c
    lib/posix/thread.c
    lib/posix/string.c
    lib/posix/filesystem.c
    lib/posix/clipboard.c
    lib/posix/keepawake.c
    lib/posix/terminal.c
    lib/posix/agent.c
    lib/posix/socket.c
    lib/posix/process.c
    lib/posix/rwlock.c
    lib/posix/mutex.c
    lib/posix/cond.c
    lib/posix/errno.c
    lib/posix/memory.c
    lib/posix/mmap.c
    lib/posix/backtrace.c
    lib/posix/frame_flush.c
    lib/posix/pipe.c
    lib/posix/keyboard.c
    lib/posix/question.c
    lib/posix/wakeup.c
    lib/posix/system.c
    lib/linux/filesystem.c
    lib/linux/system.c
    lib/linux/systemd.c
    lib/linux/font.c
    lib/linux/process.c
  )
elseif(EMSCRIPTEN)
  # The browser replacements below intentionally supersede generic helpers
  # that are added by the common source list above.  Keeping both object files
  # in this static archive creates duplicate symbols (and, more importantly,
  # lets terminal/system code accidentally bypass the browser implementation).
  get_target_property(_libplatform_common_sources libplatform-objects SOURCES)
  foreach(_wasm_replaced_source
    lib/filesystem_common.c
    lib/keyboard.c
    lib/lifecycle.c
    lib/system_common.c
    lib/terminal.c
    lib/backtrace.c
    lib/wasm/stubs/backtrace.c)
    list(REMOVE_ITEM _libplatform_common_sources
      ${_wasm_replaced_source}
      ${CMAKE_CURRENT_SOURCE_DIR}/${_wasm_replaced_source})
  endforeach()
  set_property(TARGET libplatform-objects PROPERTY SOURCES ${_libplatform_common_sources})
  unset(_libplatform_common_sources)
  unset(_wasm_replaced_source)
  target_sources(libplatform-objects PRIVATE
    lib/wasm/lifecycle.c
    lib/wasm/thread.c
    lib/wasm/time.c
    lib/wasm/stubs/initializers.c
  )
  if(NOT LIBPLATFORM_WASM_APPLICATION_ADAPTERS)
    target_sources(libplatform-objects PRIVATE
      lib/wasm/backtrace.c
      lib/wasm/filesystem.c
      lib/wasm/init.c
      lib/wasm/string.c
      lib/wasm/system.c
      lib/wasm/terminal.c
      lib/wasm/stubs/filesystem.c
      lib/wasm/stubs/network.c
      lib/wasm/stubs/util.c
    )
  endif()
endif()

target_include_directories(libplatform-objects PUBLIC
  $<BUILD_INTERFACE:${LIBPLATFORM_GENERATED_INCLUDE_DIR}>
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_include_directories(libplatform-objects PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/lib)
target_include_directories(libplatform-objects PRIVATE ${LIBPLATFORM_UTF8PROC_SOURCE_DIR})
if(DEFINED KERNEL_HEADERS_DIR AND EXISTS "${KERNEL_HEADERS_DIR}")
  target_include_directories(libplatform-objects PRIVATE "${KERNEL_HEADERS_DIR}")
endif()
if(LIBEXECINFO_INCLUDE_DIRS)
  target_include_directories(libplatform-objects PRIVATE ${LIBEXECINFO_INCLUDE_DIRS})
endif()
target_include_directories(libplatform PUBLIC
  $<BUILD_INTERFACE:${LIBPLATFORM_GENERATED_INCLUDE_DIR}>
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_link_libraries(libplatform-objects PRIVATE "${LIBPLATFORM_UTF8PROC_TARGET}")
target_link_libraries(libplatform PRIVATE "${LIBPLATFORM_UTF8PROC_TARGET}")
if(LIBPLATFORM_PRIVATE_LINK_LIBRARIES)
  target_link_libraries(libplatform-objects PRIVATE ${LIBPLATFORM_PRIVATE_LINK_LIBRARIES})
  target_link_libraries(libplatform PRIVATE ${LIBPLATFORM_PRIVATE_LINK_LIBRARIES})
endif()
target_compile_features(libplatform-objects PUBLIC c_std_11)
target_compile_features(libplatform PUBLIC c_std_11)
target_compile_definitions(libplatform-objects PRIVATE UTF8PROC_STATIC=1)
if(NOT LIBPLATFORM_BUILD_SHARED)
  target_compile_definitions(libplatform-objects PRIVATE UTF8PROC_STATIC=1)
endif()
if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN)
  target_compile_definitions(libplatform-objects PRIVATE _GNU_SOURCE)
endif()
if(LIBPLATFORM_BUILD_SHARED AND (
    CMAKE_C_FLAGS MATCHES "(^| )(--coverage|-fprofile-arcs|-ftest-coverage|-fprofile-instr-generate)( |$)"
    OR CMAKE_CXX_FLAGS MATCHES "(^| )(--coverage|-fprofile-arcs|-ftest-coverage|-fprofile-instr-generate)( |$)"
    OR CMAKE_SHARED_LINKER_FLAGS MATCHES "(^| )(--coverage|-fprofile-arcs|-ftest-coverage|-fprofile-instr-generate)( |$)"
    OR CMAKE_EXE_LINKER_FLAGS MATCHES "(^| )(--coverage|-fprofile-arcs|-ftest-coverage|-fprofile-instr-generate)( |$)"))
  target_compile_options(libplatform-objects PRIVATE
          -fno-profile-instr-generate
    -fno-profile-arcs
    -fno-test-coverage)
  target_link_options(libplatform PRIVATE
          -fno-profile-instr-generate
    -fno-profile-arcs
    -fno-test-coverage)
endif()
if(WIN32)
  target_compile_definitions(libplatform-objects PRIVATE _WINSOCKAPI_)
  if(MSVC)
    # MSVC gates the C11 atomic types used by public headers behind this flag.
    target_compile_options(libplatform-objects PRIVATE /experimental:c11atomics)
    target_compile_options(libplatform INTERFACE "$<$<COMPILE_LANGUAGE:C>:/experimental:c11atomics>")
    target_compile_definitions(libplatform-objects PRIVATE _CRT_SECURE_NO_WARNINGS)
  else()
    target_compile_options(libplatform-objects PRIVATE -Wno-deprecated-declarations)
  endif()
endif()
set_target_properties(libplatform PROPERTIES OUTPUT_NAME platform)
cmake_utils_set_explicit_api(libplatform)
if(BUILD_SHARED_LIBS AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_options(libplatform PRIVATE "LINKER:--exclude-libs,ALL")
endif()
if(APPLE)
  target_link_libraries(libplatform PUBLIC "-framework Foundation")
  if(PLATFORM_IOS)
    target_link_libraries(libplatform PUBLIC "-framework Security")
  endif()
endif()
if(WIN32)
  target_link_libraries(libplatform PUBLIC dbghelp)
elseif(NOT EMSCRIPTEN)
  target_link_libraries(libplatform PUBLIC ${CMAKE_DL_LIBS})
endif()

if(PROJECT_IS_TOP_LEVEL)
  install(TARGETS libplatform EXPORT libplatformTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  if(TARGET utf8proc)
    install(TARGETS utf8proc EXPORT libplatformTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES "${LIBPLATFORM_UTF8PROC_SOURCE_DIR}/utf8proc.h" DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
  endif()
  install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    PATTERN "*.h.in" EXCLUDE)
  install(FILES "${LIBPLATFORM_GENERATED_INCLUDE_DIR}/libplatform/abi_config.h"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/libplatform")
  install(EXPORT libplatformTargets NAMESPACE libplatform:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libplatform)
  configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/libplatformConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/libplatformConfig.cmake"
    INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/libplatform")
  write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/libplatformConfigVersion.cmake"
    COMPATIBILITY SameMajorVersion)
  install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/libplatformConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/libplatformConfigVersion.cmake"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/libplatform")
  install(FILES LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/libplatform")
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/pkgconfig/libplatform.pc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/libplatform.pc" @ONLY)
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/libplatform.pc"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig")
endif()

if(BUILD_TESTS AND PROJECT_IS_TOP_LEVEL)
  enable_language(CXX)
  set(BUILD_TESTING ON)
  include(CTest)
  dependency_cache_declare(catch2 GIT_REPOSITORY https://github.com/catchorg/Catch2.git GIT_TAG v3.12.0 GIT_SHALLOW TRUE EXCLUDE_FROM_ALL)
  dependency_cache_makeavailable(catch2)
  list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
  include(Catch)
  add_executable(libplatform-shared-exports-test tests/test_shared_exports.c)
  target_link_libraries(libplatform-shared-exports-test PRIVATE libplatform)
  add_test(NAME libplatform-shared-exports-test COMMAND libplatform-shared-exports-test)
  add_executable(libplatform-config-list-test tests/test_config_list.c)
  target_link_libraries(libplatform-config-list-test PRIVATE libplatform)
  add_test(NAME libplatform-config-list-test COMMAND libplatform-config-list-test)
  add_executable(libplatform-test tests/test_backtrace.c tests/test_ndebug_abi.cpp tests/test_question_retry.cpp tests/test_symbols.cpp lib/question.c)
  target_compile_definitions(libplatform-test PRIVATE PLATFORM_STATIC)
  target_link_libraries(libplatform-test PRIVATE libplatform Catch2::Catch2WithMain)
  catch_discover_tests(libplatform-test)
  add_executable(libplatform-cross-abi-test tests/test_ndebug_abi.cpp)
  target_compile_definitions(libplatform-cross-abi-test PRIVATE PLATFORM_STATIC)
  if(LIBPLATFORM_DEBUG_SYNC EQUAL 0)
    # Exercise a Debug consumer (NDEBUG undefined) linked against a Release libplatform.
    if(MSVC)
      target_compile_options(libplatform-cross-abi-test PRIVATE /UNDEBUG)
    else()
      target_compile_options(libplatform-cross-abi-test PRIVATE -UNDEBUG)
    endif()
    target_compile_definitions(libplatform-cross-abi-test PRIVATE LIBPLATFORM_TEST_EXPECT_CONSUMER_NDEBUG=0)
  else()
    # Exercise a Release consumer (NDEBUG defined) linked against a Debug libplatform.
    target_compile_definitions(libplatform-cross-abi-test PRIVATE NDEBUG LIBPLATFORM_TEST_EXPECT_CONSUMER_NDEBUG=1)
  endif()
  target_link_libraries(libplatform-cross-abi-test PRIVATE libplatform Catch2::Catch2WithMain)
  catch_discover_tests(libplatform-cross-abi-test TEST_PREFIX "cross-abi: ")
  if(NOT WIN32)
    add_executable(libplatform-subprocess-gate-test tests/test_subprocess_gate.c)
    target_link_libraries(libplatform-subprocess-gate-test PRIVATE libplatform)
    add_test(NAME libplatform-subprocess-gate-test COMMAND libplatform-subprocess-gate-test)
  endif()
  if(WIN32)
    add_executable(libplatform-subprocess-test tests/test_subprocess.c)
    target_link_libraries(libplatform-subprocess-test PRIVATE libplatform)
    add_test(NAME libplatform-subprocess-test COMMAND libplatform-subprocess-test)
  endif()
endif()

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR
    AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/deps/cmake-utils/build_system/LinkerSummary.cmake")
  include("${CMAKE_CURRENT_SOURCE_DIR}/deps/cmake-utils/build_system/LinkerSummary.cmake")
  cmake_utils_log_toolchain_summary()
endif()

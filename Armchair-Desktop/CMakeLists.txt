cmake_minimum_required(VERSION 3.21)
project(ArmchairIPTV VERSION 0.1 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Without a build type the compiler adds no optimisation at all, which made every list load, guide read and search several times slower.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# The data core: plain C++17, no Qt. Builds and tests anywhere.
add_library(armchair_core INTERFACE)
target_include_directories(armchair_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/core)

find_package(Threads REQUIRED)

# The tests (turn off with -DARMCHAIR_TESTS=OFF, as the Windows build does)
option(ARMCHAIR_TESTS "Build the tests" ON)
if(ARMCHAIR_TESTS)
enable_testing()
find_package(Threads REQUIRED)
add_executable(test_core tests/test_core.cpp)
target_link_libraries(test_core armchair_core)
target_compile_options(test_core PRIVATE -Wall -Wextra)
add_test(NAME core COMMAND test_core)

add_executable(bench_lists tests/bench_lists.cpp)
target_link_libraries(bench_lists armchair_core)
add_executable(bench_guide tests/bench_guide.cpp)
target_link_libraries(bench_guide armchair_core)

add_executable(test_guide_files tests/test_guide_files.cpp)
target_link_libraries(test_guide_files PRIVATE ZLIB::ZLIB)
add_test(NAME guide_files COMMAND test_guide_files)
add_executable(test_app_source tests/test_app_source.cpp)
add_test(NAME app_source COMMAND test_app_source)
add_executable(test_imdb tests/test_imdb.cpp)
target_link_libraries(test_imdb PRIVATE armchair_core ZLIB::ZLIB PkgConfig::PCRE2 Threads::Threads)
add_test(NAME imdb COMMAND test_imdb)
add_executable(test_demo tests/test_demo.cpp)
target_link_libraries(test_demo PRIVATE armchair_core ZLIB::ZLIB PkgConfig::PCRE2 Threads::Threads)
add_test(NAME demo COMMAND test_demo)
add_executable(test_update tests/test_update.cpp)
target_link_libraries(test_update PRIVATE armchair_core ZLIB::ZLIB PkgConfig::PCRE2 Threads::Threads)
add_test(NAME update COMMAND test_update)
find_package(ZLIB REQUIRED)
# Nerd's rewrite rules match with PCRE2 (hard match/depth/heap limits): libpcre2-dev, pcre2-devel, or vcpkg pcre2.
find_package(PkgConfig REQUIRED)
pkg_check_modules(PCRE2 REQUIRED IMPORTED_TARGET libpcre2-8)

# The application (Qt 6 + libmpv + the existing QML) is the next stage and is not written yet.
# option(ARMCHAIR_APP "Build the Qt application" OFF)

# make_client's differential test needs PCRE2 (the rewrite rules)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(PCRE2 QUIET libpcre2-8)
  if(PCRE2_FOUND)
    add_executable(test_saved_lists tests/test_saved_lists.cpp)
    target_link_libraries(test_saved_lists armchair_core ${PCRE2_LIBRARIES} ZLIB::ZLIB Threads::Threads)
    add_test(NAME saved_lists COMMAND test_saved_lists)
  endif()
endif()
endif()

# ---- the application (needs Qt 6 and libmpv 2) -----------------------------------------------------------------------
# cmake -S . -B build -DARMCHAIR_APP=ON && cmake --build build -j && build/armchairiptv --demo
option(ARMCHAIR_APP "Build the application (needs Qt 6 and libmpv)" OFF)
if(ARMCHAIR_APP)
  set(ARMCHAIR_QT_COMPONENTS Core Gui Qml Quick Network OpenGL)
  if(NOT WIN32)
    list(APPEND ARMCHAIR_QT_COMPONENTS DBus)          # the desktop's keep-awake request (Windows has its own call)
  endif()
  find_package(Qt6 6.5 REQUIRED COMPONENTS ${ARMCHAIR_QT_COMPONENTS})
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv)
  pkg_check_modules(PCRE2APP REQUIRED IMPORTED_TARGET libpcre2-8)
  if(WIN32)
    # MSYS2's pkg-config can hand back MSYS-style folders such as /ucrt64/include that CMake cannot find; they are the compiler's own
    # default folders anyway, so any include folder that does not exist is dropped.
    foreach(t PkgConfig::MPV PkgConfig::PCRE2APP)
      get_target_property(_inc ${t} INTERFACE_INCLUDE_DIRECTORIES)
      set(_ok "")
      foreach(d IN LISTS _inc)
        if(EXISTS "${d}")
          list(APPEND _ok "${d}")
        endif()
      endforeach()
      set_target_properties(${t} PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${_ok}")
    endforeach()
  endif()
  find_package(ZLIB REQUIRED)
  set(CMAKE_AUTOMOC ON)
  set(ARMCHAIR_SOURCES app/main.cpp qt/backend.h qt/models.h qt/player.h qt/mpv_video.h)   # the headers with Q_OBJECT must be listed for AUTOMOC
  if(WIN32)
    # the version comes from core/prefs_data.h, the one place it is written: the exe's properties and the installer follow it
    file(STRINGS core/prefs_data.h _ver_line REGEX "VERSION = \"[0-9.]+\"")
    string(REGEX REPLACE ".*VERSION = \"([0-9.]+)\".*" "\\1" ARM_VER "${_ver_line}")
    string(REPLACE "." ";" _v "${ARM_VER}")
    list(LENGTH _v _n)
    while(_n LESS 4)
      list(APPEND _v 0)
      list(LENGTH _v _n)
    endwhile()
    list(JOIN _v "," ARM_VER_COMMA)
    set(ARM_WIN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/app/windows")
    configure_file(app/windows/armchairiptv.rc.in ${CMAKE_CURRENT_BINARY_DIR}/armchairiptv.rc @ONLY)
    list(APPEND ARMCHAIR_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/armchairiptv.rc)       # icon, UTF-8 file names, version
    add_executable(armchairiptv WIN32 ${ARMCHAIR_SOURCES})           # no console window
  else()
    add_executable(armchairiptv ${ARMCHAIR_SOURCES})
  endif()
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT WIN32)
    target_link_options(armchairiptv PRIVATE -rdynamic)         # so a crash note in the log names the functions
  endif()
  target_compile_definitions(armchairiptv PRIVATE ARM_DEMO_ART_DIR="${CMAKE_CURRENT_SOURCE_DIR}/demo/art")  # where --demo finds its pictures when run from the build
  target_link_libraries(armchairiptv PRIVATE armchair_core Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network Qt6::OpenGL
                        PkgConfig::MPV PkgConfig::PCRE2APP ZLIB::ZLIB Threads::Threads)
  if(NOT WIN32)
    target_link_libraries(armchairiptv PRIVATE Qt6::DBus)
  else()
    target_link_libraries(armchairiptv PRIVATE psapi winmm iphlpapi ws2_32)                # the memory figures in the log
  endif()
  if(ARMCHAIR_TESTS)
    add_executable(test_http tests/test_http.cpp)
    target_link_libraries(test_http PRIVATE armchair_core Qt6::Core Qt6::Network Threads::Threads)
    add_test(NAME http COMMAND test_http)
  endif()
  target_compile_options(armchairiptv PRIVATE -Wall -Wextra -Wno-unused-parameter)
  # The screens go into the program. The URI is not "Armchair": main.cpp registers MpvVideo under that one.
  file(GLOB ARMCHAIR_SCREENS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS qml/*.qml)
  foreach(f IN LISTS ARMCHAIR_SCREENS ITEMS qml/round.frag.qsb)
    get_filename_component(name ${f} NAME)
    set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${name})
  endforeach()
  # Bindings turned into C++ cut a text size of 17.6 to 17, where the QML engine rounds it to 18.
  set_target_properties(armchairiptv PROPERTIES QT_QMLCACHEGEN_ARGUMENTS "--only-bytecode")
  qt_add_qml_module(armchairiptv URI ArmchairScreens VERSION 1.0 RESOURCE_PREFIX /
                    QML_FILES ${ARMCHAIR_SCREENS} RESOURCES qml/round.frag.qsb)
  add_custom_command(TARGET armchairiptv POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/fonts $<TARGET_FILE_DIR:armchairiptv>/fonts)
endif()

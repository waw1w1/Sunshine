cmake_minimum_required(VERSION 3.21)
project(hid_keyboard_probe LANGUAGES CXX)
if(NOT WIN32)
  message(FATAL_ERROR "The VHF probe requires Windows")
endif()
include(FetchContent)
FetchContent_Declare(lvg
  GIT_REPOSITORY https://github.com/Nonary/libvirtualgamepad.git
  GIT_TAG 5a3e4d222dd0b87556d4c564eb58b450ab579fb0
  SOURCE_SUBDIR client)
FetchContent_MakeAvailable(lvg)
add_executable(hid_keyboard_probe probe.cpp)
target_link_libraries(hid_keyboard_probe PRIVATE libvirtualgamepad::client user32)
if(MINGW)
  target_link_options(hid_keyboard_probe PRIVATE -static)
endif()
include(CTest)
if(BUILD_TESTING)
  add_executable(hid_keyboard_core_test
    ${lvg_SOURCE_DIR}/driver/tests/test_keyboard_mouse.cpp
    ${lvg_SOURCE_DIR}/driver/src/keyboard_mouse.cpp)
  target_include_directories(hid_keyboard_core_test PRIVATE
    ${lvg_SOURCE_DIR}/driver/src ${lvg_SOURCE_DIR}/include)
  target_compile_features(hid_keyboard_core_test PRIVATE cxx_std_20)
  add_test(NAME hid_keyboard_core COMMAND hid_keyboard_core_test)
  add_test(NAME hid_keyboard_observer COMMAND hid_keyboard_probe --self-test)
endif()

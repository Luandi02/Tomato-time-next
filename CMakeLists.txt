cmake_minimum_required(VERSION 3.20)
project(TomatoClock LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(pomodoro_test tests/pomodoro_test.cpp src/pomodoro.cpp)

add_executable(TomatoClock WIN32 src/main.cpp src/view.cpp src/tray.cpp app.rc)
target_compile_definitions(TomatoClock PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00 NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(TomatoClock PRIVATE user32 gdi32 imm32)

if(MSVC)
    target_compile_options(pomodoro_test PRIVATE /utf-8 /W4)
    target_compile_options(TomatoClock PRIVATE /utf-8 /W4 $<$<CONFIG:Release>:/O1>)
    target_link_libraries(TomatoClock PRIVATE OneCore_apiset)
    target_link_options(TomatoClock PRIVATE noarg.obj noenv.obj $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)
    set_property(TARGET TomatoClock PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_sources(TomatoClock PRIVATE app.manifest)
else()
    target_link_libraries(TomatoClock PRIVATE advapi32)
endif()

enable_testing()
add_test(NAME pomodoro_test COMMAND pomodoro_test)

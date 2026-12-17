cmake_minimum_required(VERSION 3.22)
project(hypr_android_bridge LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(hypr_android_bridge SHARED
    src/bridge_state.cpp
    src/jni_bridge.cpp
)

target_include_directories(hypr_android_bridge PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_options(hypr_android_bridge PRIVATE
    -Wall -Wextra -Wno-unused-parameter -O2
)

# Link against Android system libandroid (ANativeWindow_fromSurface / acquire / release) and dl
target_link_libraries(hypr_android_bridge PRIVATE
    android
    dl
    pthread
)

install(TARGETS hypr_android_bridge LIBRARY DESTINATION lib)
install(FILES include/hypr_android_bridge.h DESTINATION include)

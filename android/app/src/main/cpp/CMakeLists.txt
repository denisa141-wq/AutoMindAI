cmake_minimum_required(VERSION 3.22.1)
project(automindai_native LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(LLAMA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LLAMA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(LLAMA_BUILD_SERVER OFF CACHE BOOL "" FORCE)
set(LLAMA_CURL OFF CACHE BOOL "" FORCE)
set(GGML_OPENMP OFF CACHE BOOL "" FORCE)
set(GGML_LLAMAFILE OFF CACHE BOOL "" FORCE)
set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
set(GGML_VULKAN OFF CACHE BOOL "" FORCE)
set(GGML_OPENCL OFF CACHE BOOL "" FORCE)
set(GGML_SYCL OFF CACHE BOOL "" FORCE)
set(GGML_METAL OFF CACHE BOOL "" FORCE)
set(GGML_CUDA OFF CACHE BOOL "" FORCE)

# Offline-capable builds may point this at a verified llama.cpp checkout.
# The bundled source is auto-detected; FetchContent is only the fallback.
set(AUTOMINDAI_LLAMA_CPP_SOURCE_DIR "" CACHE PATH
    "Path to a local llama.cpp source checkout (offline build mode)")

# Prefer the verified vendored source tree automatically. This keeps normal
# Android/Gradle builds offline-capable without a machine-specific argument.
if(NOT AUTOMINDAI_LLAMA_CPP_SOURCE_DIR)
    get_filename_component(_automindai_project_root
        "${CMAKE_CURRENT_LIST_DIR}/../../../../../" ABSOLUTE)
    set(_automindai_bundled_llama
        "${_automindai_project_root}/third_party/llama.cpp")
    if(EXISTS "${_automindai_bundled_llama}/CMakeLists.txt" AND
       EXISTS "${_automindai_bundled_llama}/include/llama.h")
        set(AUTOMINDAI_LLAMA_CPP_SOURCE_DIR
            "${_automindai_bundled_llama}" CACHE PATH
            "Path to a local llama.cpp source checkout (offline build mode)" FORCE)
    endif()
endif()

if(AUTOMINDAI_LLAMA_CPP_SOURCE_DIR)
    if(NOT EXISTS "${AUTOMINDAI_LLAMA_CPP_SOURCE_DIR}/CMakeLists.txt" OR
       NOT EXISTS "${AUTOMINDAI_LLAMA_CPP_SOURCE_DIR}/include/llama.h")
        message(FATAL_ERROR
            "AUTOMINDAI_LLAMA_CPP_SOURCE_DIR must point to a complete llama.cpp source checkout")
    endif()
    add_subdirectory("${AUTOMINDAI_LLAMA_CPP_SOURCE_DIR}"
                     "${CMAKE_BINARY_DIR}/llama.cpp" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(
        llama_cpp
        GIT_REPOSITORY https://github.com/ggml-org/llama.cpp.git
        GIT_TAG bc098c3cf0aac93e57e9bda9d95e2456acf88894
        GIT_SHALLOW FALSE
    )
    FetchContent_MakeAvailable(llama_cpp)
endif()

add_library(automindai_native SHARED automindai_llama_jni.cpp)

# Host-side JNI smoke builds are useful for validating the bridge without an
# Android SDK. Android NDK builds provide jni.h from the NDK sysroot instead.
if(NOT ANDROID)
    find_package(JNI REQUIRED)
    target_include_directories(automindai_native PRIVATE ${JNI_INCLUDE_DIRS})
endif()

if(AUTOMINDAI_LLAMA_CPP_SOURCE_DIR)
    target_include_directories(automindai_native PRIVATE
        "${AUTOMINDAI_LLAMA_CPP_SOURCE_DIR}/include")
else()
    target_include_directories(automindai_native PRIVATE ${llama_cpp_SOURCE_DIR}/include)
endif()
target_link_libraries(automindai_native PRIVATE llama)
if(ANDROID)
    find_library(log-lib log REQUIRED)
    target_link_libraries(automindai_native PRIVATE ${log-lib})
endif()

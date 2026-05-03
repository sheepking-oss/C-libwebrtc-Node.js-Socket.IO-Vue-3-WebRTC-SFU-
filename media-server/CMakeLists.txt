cmake_minimum_required(VERSION 3.15)
project(WebRTC_SFU)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# WebRTC 路径设置
set(WEBRTC_INCLUDE_DIR "" CACHE PATH "Path to WebRTC include directory")
set(WEBRTC_LIBRARY_DIR "" CACHE PATH "Path to WebRTC library directory")
set(WEBRTC_LIBRARIES "" CACHE STRING "List of WebRTC libraries to link")

# 源文件
set(SOURCES
    src/main.cpp
    src/sfu_server.cpp
    src/peer_connection.cpp
    src/media_router.cpp
    src/signaling_client.cpp
)

set(HEADERS
    src/sfu_server.h
    src/peer_connection.h
    src/media_router.h
    src/signaling_client.h
)

# 可执行文件
add_executable(sfu_server ${SOURCES} ${HEADERS})

# 包含目录
target_include_directories(sfu_server PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${WEBRTC_INCLUDE_DIR}
    ${WEBRTC_INCLUDE_DIR}/third_party/abseil-cpp
    ${WEBRTC_INCLUDE_DIR}/third_party/libyuv/include
)

# 库目录
if(WEBRTC_LIBRARY_DIR)
    target_link_directories(sfu_server PRIVATE ${WEBRTC_LIBRARY_DIR})
endif()

# 链接库
if(WEBRTC_LIBRARIES)
    target_link_libraries(sfu_server PRIVATE ${WEBRTC_LIBRARIES})
endif()

# 平台特定配置
if(WIN32)
    target_compile_definitions(sfu_server PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _WINSOCK_DEPRECATED_NO_WARNINGS
    )
    
    target_link_libraries(sfu_server PRIVATE
        ws2_32
        advapi32
        secur32
        winmm
        dmoguids
        wmcodecdspuuid
        msdmo
        strmiids
    )
elseif(UNIX)
    target_compile_options(sfu_server PRIVATE -pthread)
    target_link_libraries(sfu_server PRIVATE pthread dl)
endif()

# 宏定义
target_compile_definitions(sfu_server PRIVATE
    WEBRTC_WIN
    RTC_ENABLE_VP9
    WEBRTC_ENABLE_PROTOBUF
    WEBRTC_USE_BUILTIN_AEC
    WEBRTC_INCLUDE_INTERNAL_AUDIO_DEVICE
)

# 输出目录设置
set_target_properties(sfu_server PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib
)

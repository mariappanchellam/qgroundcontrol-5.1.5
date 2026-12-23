# ============================================================================
# Dhaksha Gimbal Camera
# Skydroid (Topotek protocol) and SIYI ZR10 / ZT6 camera control over the RC's network
# ============================================================================

target_sources(${CMAKE_PROJECT_NAME}
    PRIVATE
        DhakshaCameraManager.cc
        DhakshaCameraManager.h
        DhakshaGimbalCamera.cc
        DhakshaGimbalCamera.h
        DhakshaObjectDetector.cc
        DhakshaObjectDetector.h
        DhakshaTargetTracker.cc
        DhakshaTargetTracker.h
        DhakshaTrackerCore.cc
        DhakshaTrackerCore.h
        SiyiGimbalCamera.cc
        SiyiGimbalCamera.h
        SiyiZt6GimbalCamera.cc
        SiyiZt6GimbalCamera.h
        SkydroidGimbalCamera.cc
        SkydroidGimbalCamera.h
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# Object recognition for AI follow (NanoDet-m model run with ncnn). Built in when DHAKSHA_NCNN_DIR (CMake
# or environment variable) is an ncnn install made by tools/dhaksha/build_ncnn.sh; without it the app
# builds as before and offers no object categories.
if(NOT DHAKSHA_NCNN_DIR AND DEFINED ENV{DHAKSHA_NCNN_DIR})
    set(DHAKSHA_NCNN_DIR "$ENV{DHAKSHA_NCNN_DIR}")
endif()
if(DHAKSHA_NCNN_DIR)
    if(NOT EXISTS "${DHAKSHA_NCNN_DIR}/include/ncnn/net.h" OR NOT EXISTS "${DHAKSHA_NCNN_DIR}/lib/libncnn.a")
        message(FATAL_ERROR "DHAKSHA_NCNN_DIR is set to ${DHAKSHA_NCNN_DIR} but ncnn is not installed there")
    endif()
    message(STATUS "Object recognition: ncnn at ${DHAKSHA_NCNN_DIR}")
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE DHAKSHA_NCNN)
    # SYSTEM: the library's own headers are not held to this project's warnings
    target_include_directories(${CMAKE_PROJECT_NAME} SYSTEM PRIVATE "${DHAKSHA_NCNN_DIR}/include")
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE "${DHAKSHA_NCNN_DIR}/lib/libncnn.a")
    if(ANDROID)
        target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE android log)
    endif()
    qt_add_resources(${CMAKE_PROJECT_NAME} "dhaksha_detect"
        PREFIX "/DhakshaDetect"
        BASE "${CMAKE_SOURCE_DIR}/resources/DhakshaDetect"
        FILES
            "${CMAKE_SOURCE_DIR}/resources/DhakshaDetect/nanodet_m.param"
            "${CMAKE_SOURCE_DIR}/resources/DhakshaDetect/nanodet_m.bin"
    )
endif()

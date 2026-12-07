# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later

# ONNX Runtime (MIT) runs small vision models on the CPU; YuNet (MIT, OpenCV Zoo) finds faces. Both are fetched
# pinned and checked by hash: Microsoft's prebuilt runtime, and the 230 KB model, which ships in bin/models.
# Without AWESOMECAM_WITH_ONNX the vision library builds a stub that says face finding is not in this build.
set(AWESOMECAM_ONNX_VERSION 1.32.0)
set(AWESOMECAM_YUNET_FILE face_detection_yunet_2023mar.onnx)

function(awesomecam_setup_onnx)
    include(FetchContent)
    if(WIN32)
        set(_url https://github.com/microsoft/onnxruntime/releases/download/v${AWESOMECAM_ONNX_VERSION}/onnxruntime-win-x64-${AWESOMECAM_ONNX_VERSION}.zip)
        set(_hash aaa1d04fcf86bd31e84b90bc0cbde80e632bd0720dcc5d8ba05c4fe45c09d127)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
        set(_url https://github.com/microsoft/onnxruntime/releases/download/v${AWESOMECAM_ONNX_VERSION}/onnxruntime-linux-x64-${AWESOMECAM_ONNX_VERSION}.tgz)
        set(_hash bb169b7e374731730d2ae406fb39de7be4b315f413a9132efe896261c31bb503)
    else()
        message(FATAL_ERROR "AWESOMECAM_WITH_ONNX: no prebuilt ONNX Runtime pinned for this platform")
    endif()
    FetchContent_Declare(onnxruntime_prebuilt URL ${_url} URL_HASH SHA256=${_hash} DOWNLOAD_EXTRACT_TIMESTAMP ON)
    FetchContent_GetProperties(onnxruntime_prebuilt)
    if(NOT onnxruntime_prebuilt_POPULATED)
        FetchContent_Populate(onnxruntime_prebuilt)
    endif()
    set(_root ${onnxruntime_prebuilt_SOURCE_DIR})
    add_library(awesomecam_onnxruntime SHARED IMPORTED GLOBAL)
    if(WIN32)
        set_target_properties(awesomecam_onnxruntime PROPERTIES IMPORTED_LOCATION "${_root}/lib/onnxruntime.dll"
                                                                IMPORTED_IMPLIB "${_root}/lib/onnxruntime.lib")
        set(AWESOMECAM_ONNX_RUNTIME_FILES "${_root}/lib/onnxruntime.dll" "${_root}/lib/onnxruntime_providers_shared.dll" PARENT_SCOPE)
    else()
        file(GLOB _so "${_root}/lib/libonnxruntime.so*")
        set_target_properties(awesomecam_onnxruntime PROPERTIES IMPORTED_LOCATION "${_root}/lib/libonnxruntime.so")
        set(AWESOMECAM_ONNX_RUNTIME_FILES ${_so} PARENT_SCOPE)
    endif()
    set_target_properties(awesomecam_onnxruntime PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${_root}/include")

    set(_model "${CMAKE_BINARY_DIR}/models/${AWESOMECAM_YUNET_FILE}")
    if(NOT EXISTS "${_model}")
        file(DOWNLOAD https://huggingface.co/opencv/face_detection_yunet/resolve/main/${AWESOMECAM_YUNET_FILE} "${_model}"
             EXPECTED_HASH SHA256=8f2383e4dd3cfbb4553ea8718107fc0423210dc964f9f4280604804ed2552fa4 TLS_VERIFY ON)
    endif()
    set(AWESOMECAM_YUNET_MODEL "${_model}" PARENT_SCOPE)
    set(AWESOMECAM_ONNX_NOTICES "${_root}/ThirdPartyNotices.txt" PARENT_SCOPE)
endfunction()

# Puts the runtime and the model next to `target` after each build, as an install does.
function(awesomecam_copy_onnx target)
    if(NOT AWESOMECAM_WITH_ONNX)
        return()
    endif()
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${AWESOMECAM_ONNX_RUNTIME_FILES} "$<TARGET_FILE_DIR:${target}>"
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${target}>/models"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${AWESOMECAM_YUNET_MODEL}" "$<TARGET_FILE_DIR:${target}>/models")
endfunction()

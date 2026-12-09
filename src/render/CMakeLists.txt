# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# render: the GPU compositor (Qt RHI: Direct3D 11/12 on Windows, Vulkan or OpenGL on Linux). Shared by the
# editor's preview and, later, the headless render worker.
qt_add_library(canawesome_render STATIC src/Accumulator.cpp src/Compositor.cpp src/Effects.cpp src/Models.cpp src/ShapeRenderer.cpp)
add_library(CanAwesome::render ALIAS canawesome_render)

target_include_directories(canawesome_render PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
# QRhi's headers ship with Qt's private ones (semi-public API with limited compatibility promises).
target_link_libraries(canawesome_render PUBLIC CanAwesome::core CanAwesome::media CanAwesome::plugins Qt6::Gui Qt6::GuiPrivate)
# Users' own shaders are compiled while the app runs (glslang and SPIRV-Cross, inside Qt Shader Tools).
target_link_libraries(canawesome_render PRIVATE Qt6::ShaderToolsPrivate)
canawesome_set_warnings(canawesome_render)

# GLSL compiled at build time to SPIR-V, HLSL, MSL and GLSL variants packed in .qsb files.
qt_add_shaders(canawesome_render "canawesome_render_shaders"
    PREFIX "/canawesome/render"
    FILES shaders/blit.vert shaders/blit.frag shaders/filter.vert shaders/filter.frag shaders/particles.frag shaders/layer.vert shaders/layer.frag shaders/shape.vert shaders/shape.frag shaders/text.vert shaders/text.frag)

# Export: the compositor on a headless device, feeding the hardware encoder (Windows only so far).
target_sources(canawesome_render PRIVATE src/Exporter.cpp)
if(WIN32)
    target_compile_definitions(canawesome_render PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(canawesome_render PRIVATE d3d11 windowsapp)
endif()

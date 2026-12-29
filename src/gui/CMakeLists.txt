find_package(
    imgui
    CONFIG
    REQUIRED
)

target_sources(
    ${CORE_TARGET_NAME}
    PRIVATE console_takeover_win32.cpp
            log_buffer.cpp
            log_file.cpp
            log_selection.cpp
            log_sink.cpp
            server_actions.cpp
            server_gui.cpp
            server_snapshot.cpp
            server_window.cpp
            settings.cpp
            text_encoding.cpp
            theme.cpp
            translations.cpp
            widgets.cpp
            window_backend_win32.cpp
)

# These files include the Win32, Direct3D or Dear ImGui headers, whose macros
# must not reach the gameplay sources of the same unity file.
set_source_files_properties(
    console_takeover_win32.cpp
    server_window.cpp
    theme.cpp
    widgets.cpp
    window_backend_win32.cpp
    TARGET_DIRECTORY
    ${CORE_TARGET_NAME}
    PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON
)

target_compile_definitions(
    ${CORE_TARGET_NAME}
    PUBLIC FEATURE_GUI
)

target_link_libraries(
    ${CORE_TARGET_NAME}
    PUBLIC imgui::imgui
           d3d11
           dxgi
           d3dcompiler
           dwmapi
           shell32
)

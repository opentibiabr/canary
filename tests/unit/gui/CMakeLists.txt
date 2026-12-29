target_sources(
    canary_ut
    PRIVATE log_buffer_test.cpp
            log_file_test.cpp
            log_selection_test.cpp
            server_snapshot_test.cpp
            settings_test.cpp
            text_encoding_test.cpp
)

# These sources need neither Dear ImGui nor Windows. Compiling them here keeps
# the tests running in builds without the server window.
if(NOT FEATURE_GUI)
    target_sources(
        canary_ut
        PRIVATE ${CMAKE_SOURCE_DIR}/src/gui/log_buffer.cpp
                ${CMAKE_SOURCE_DIR}/src/gui/log_file.cpp
                ${CMAKE_SOURCE_DIR}/src/gui/log_selection.cpp
                ${CMAKE_SOURCE_DIR}/src/gui/server_snapshot.cpp
                ${CMAKE_SOURCE_DIR}/src/gui/settings.cpp
                ${CMAKE_SOURCE_DIR}/src/gui/text_encoding.cpp
                ${CMAKE_SOURCE_DIR}/src/gui/translations.cpp
    )
endif()

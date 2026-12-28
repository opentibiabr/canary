# Extensions: every folder under extensions/ that has a src/ directory is
# compiled into the core target, and a generated loader calls its entry point
# AddExtension_<name>(ExtensionContext &) at startup ('-' in the folder name
# becomes '_'). Only processed when FEATURE_EXTENSIONS is ON (see
# src/CMakeLists.txt). Folders named in EXTENSIONS_DISABLED are left out.

set(EXTENSIONS_DISABLED
    "ext-example"
    CACHE STRING
          "Extension folders that are not compiled (semicolon separated)"
)

set(EXTENSIONS_DECLARATIONS
    ""
)
set(EXTENSIONS_CALLS
    ""
)
set(EXTENSIONS_NAMES
    ""
)
set(EXTENSIONS_SYMBOLS
    ""
)
set(EXTENSIONS_SKIPPED
    ""
)

file(
    GLOB EXTENSION_FOLDERS
    LIST_DIRECTORIES true
    CONFIGURE_DEPENDS
    RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/*
)
list(SORT EXTENSION_FOLDERS)

foreach(
    EXTENSION_FOLDER IN
    LISTS EXTENSION_FOLDERS
)
    if(EXTENSION_FOLDER
       IN_LIST
       EXTENSIONS_DISABLED
    )
        list(
            APPEND
            EXTENSIONS_SKIPPED
            ${EXTENSION_FOLDER}
        )
        continue()
    endif()

    set(EXTENSION_PATH
        ${CMAKE_CURRENT_SOURCE_DIR}/${EXTENSION_FOLDER}
    )
    if(NOT
       IS_DIRECTORY
       ${EXTENSION_PATH}/src
    )
        # Watch the folder, so a src/ created later re-runs CMake by itself.
        if(IS_DIRECTORY ${EXTENSION_PATH})
            file(
                GLOB EXTENSION_ENTRIES
                LIST_DIRECTORIES true
                CONFIGURE_DEPENDS ${EXTENSION_PATH}/*
            )
        endif()
        continue()
    endif()

    if(NOT
       EXTENSION_FOLDER
       MATCHES
       "^[A-Za-z][A-Za-z0-9_-]*$"
    )
        message(
            FATAL_ERROR
                "Native extension folder '${EXTENSION_FOLDER}': use letters, digits, '-' and '_' only."
        )
    endif()

    string(
        REPLACE "-"
                "_"
                EXTENSION_SYMBOL
                ${EXTENSION_FOLDER}
    )
    # 'mod-a' and 'mod_a' would both define AddExtension_mod_a: refuse here
    # instead of failing at link time without naming the folders.
    list(
        FIND
        EXTENSIONS_SYMBOLS
        ${EXTENSION_SYMBOL}
        EXTENSION_SYMBOL_INDEX
    )
    if(NOT
       EXTENSION_SYMBOL_INDEX
       EQUAL
       -1
    )
        list(
            GET
            EXTENSIONS_NAMES
            ${EXTENSION_SYMBOL_INDEX}
            EXTENSION_SYMBOL_OWNER
        )
        message(
            FATAL_ERROR
                "Native extension folders '${EXTENSION_SYMBOL_OWNER}' and '${EXTENSION_FOLDER}' both map to the entry point AddExtension_${EXTENSION_SYMBOL}; rename one of them."
        )
    endif()
    list(
        APPEND
        EXTENSIONS_SYMBOLS
        ${EXTENSION_SYMBOL}
    )

    file(
        GLOB_RECURSE
        EXTENSION_SOURCES
        CONFIGURE_DEPENDS
        ${EXTENSION_PATH}/src/*.cpp
    )
    target_sources(
        ${CORE_TARGET_NAME}
        PRIVATE ${EXTENSION_SOURCES}
    )
    # Extension sources are not merged into the core unity batches, so an
    # extension's file-local names can never collide with the core's.
    set_source_files_properties(
        ${EXTENSION_SOURCES}
        TARGET_DIRECTORY
        ${CORE_TARGET_NAME}
        PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON
    )

    # Optional per-extension build settings (extra libraries, definitions).
    if(EXISTS ${EXTENSION_PATH}/extension.cmake)
        include(${EXTENSION_PATH}/extension.cmake)
    endif()

    string(
        APPEND
        EXTENSIONS_DECLARATIONS
        "void AddExtension_${EXTENSION_SYMBOL}(ExtensionContext &context);\n"
    )
    string(
        APPEND
        EXTENSIONS_CALLS
        "\textensions.add(\"${EXTENSION_FOLDER}\", &AddExtension_${EXTENSION_SYMBOL});\n"
    )
    list(
        APPEND
        EXTENSIONS_NAMES
        ${EXTENSION_FOLDER}
    )
endforeach()

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/ExtensionsLoader.cpp.in
    ${CMAKE_CURRENT_BINARY_DIR}/ExtensionsLoader.cpp
    @ONLY
)
target_sources(
    ${CORE_TARGET_NAME}
    PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/ExtensionsLoader.cpp
)
set_source_files_properties(
    ${CMAKE_CURRENT_BINARY_DIR}/ExtensionsLoader.cpp
    TARGET_DIRECTORY
    ${CORE_TARGET_NAME}
    PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON
)

target_compile_definitions(
    ${CORE_TARGET_NAME}
    PUBLIC FEATURE_EXTENSIONS
)

if(EXTENSIONS_NAMES)
    string(
        JOIN
        ", "
        EXTENSIONS_LIST
        ${EXTENSIONS_NAMES}
    )
    message(STATUS "Extensions: ${EXTENSIONS_LIST}")
else()
    message(STATUS "Extensions: none")
endif()
if(EXTENSIONS_SKIPPED)
    string(
        JOIN
        ", "
        EXTENSIONS_LIST
        ${EXTENSIONS_SKIPPED}
    )
    message(
        STATUS "Extensions left out (EXTENSIONS_DISABLED): ${EXTENSIONS_LIST}"
    )
endif()

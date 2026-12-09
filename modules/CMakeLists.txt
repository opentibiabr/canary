# Native modules: every folder under modules/ that has a src/ directory is
# compiled into the core target, and a generated loader calls its entry point
# AddModule_<name>(ModuleContext &) at startup ('-' in the folder name becomes
# '_'). Only processed when FEATURE_MODULES is ON (see src/CMakeLists.txt).

set(NATIVE_MODULES_DECLARATIONS
    ""
)
set(NATIVE_MODULES_CALLS
    ""
)
set(NATIVE_MODULES_NAMES
    ""
)
set(NATIVE_MODULES_SYMBOLS
    ""
)

file(
    GLOB NATIVE_MODULE_FOLDERS
    LIST_DIRECTORIES true
    CONFIGURE_DEPENDS
    RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/*
)
list(SORT NATIVE_MODULE_FOLDERS)

foreach(
    MODULE_FOLDER IN
    LISTS NATIVE_MODULE_FOLDERS
)
    set(MODULE_PATH
        ${CMAKE_CURRENT_SOURCE_DIR}/${MODULE_FOLDER}
    )
    if(NOT
       IS_DIRECTORY
       ${MODULE_PATH}/src
    )
        continue()
    endif()

    if(NOT
       MODULE_FOLDER
       MATCHES
       "^[A-Za-z][A-Za-z0-9_-]*$"
    )
        message(
            FATAL_ERROR
                "Native module folder '${MODULE_FOLDER}': use letters, digits, '-' and '_' only."
        )
    endif()

    string(
        REPLACE "-"
                "_"
                MODULE_SYMBOL
                ${MODULE_FOLDER}
    )
    # 'mod-a' and 'mod_a' would both define AddModule_mod_a: refuse here instead
    # of failing at link time without naming the folders.
    list(
        FIND
        NATIVE_MODULES_SYMBOLS
        ${MODULE_SYMBOL}
        MODULE_SYMBOL_INDEX
    )
    if(NOT
       MODULE_SYMBOL_INDEX
       EQUAL
       -1
    )
        list(
            GET
            NATIVE_MODULES_NAMES
            ${MODULE_SYMBOL_INDEX}
            MODULE_SYMBOL_OWNER
        )
        message(
            FATAL_ERROR
                "Native module folders '${MODULE_SYMBOL_OWNER}' and '${MODULE_FOLDER}' both map to the entry point AddModule_${MODULE_SYMBOL}; rename one of them."
        )
    endif()
    list(
        APPEND
        NATIVE_MODULES_SYMBOLS
        ${MODULE_SYMBOL}
    )

    file(
        GLOB_RECURSE
        MODULE_SOURCES
        CONFIGURE_DEPENDS
        ${MODULE_PATH}/src/*.cpp
    )
    target_sources(
        ${CORE_TARGET_NAME}
        PRIVATE ${MODULE_SOURCES}
    )
    # Module sources are not merged into the core unity batches, so a module's
    # file-local names can never collide with the core's.
    set_source_files_properties(
        ${MODULE_SOURCES}
        TARGET_DIRECTORY
        ${CORE_TARGET_NAME}
        PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON
    )

    # Optional per-module build settings (extra libraries, definitions).
    if(EXISTS ${MODULE_PATH}/module.cmake)
        include(${MODULE_PATH}/module.cmake)
    endif()

    string(
        APPEND
        NATIVE_MODULES_DECLARATIONS
        "void AddModule_${MODULE_SYMBOL}(ModuleContext &context);\n"
    )
    string(
        APPEND
        NATIVE_MODULES_CALLS
        "\tmodules.add(\"${MODULE_FOLDER}\", &AddModule_${MODULE_SYMBOL});\n"
    )
    list(
        APPEND
        NATIVE_MODULES_NAMES
        ${MODULE_FOLDER}
    )
endforeach()

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/ModulesLoader.cpp.in
    ${CMAKE_CURRENT_BINARY_DIR}/ModulesLoader.cpp
    @ONLY
)
target_sources(
    ${CORE_TARGET_NAME}
    PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/ModulesLoader.cpp
)
set_source_files_properties(
    ${CMAKE_CURRENT_BINARY_DIR}/ModulesLoader.cpp
    TARGET_DIRECTORY
    ${CORE_TARGET_NAME}
    PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON
)

target_compile_definitions(
    ${CORE_TARGET_NAME}
    PUBLIC FEATURE_MODULES
)

if(NATIVE_MODULES_NAMES)
    string(
        JOIN
        ", "
        NATIVE_MODULES_LIST
        ${NATIVE_MODULES_NAMES}
    )
    message(STATUS "Native modules: ${NATIVE_MODULES_LIST}")
else()
    message(STATUS "Native modules: none found under modules/")
endif()

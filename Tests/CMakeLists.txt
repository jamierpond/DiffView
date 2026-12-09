# One test binary per library under Lib/.
add_executable(DiffViewTests
        AnnotationsTests.cpp
        ChangeTrackerTests.cpp
        CommandHintTests.cpp
        DiffRowsTests.cpp
        DiffTests.cpp
        FileTreeTests.cpp
        GitTests.cpp
        HighlightTests.cpp
        IntraLineTests.cpp
        KeymapTests.cpp
        NarrowLayoutTests.cpp
        NarrowPaletteTests.cpp
        PathFilterTests.cpp
        ReviewMarkdownTests.cpp
        ReviewTests.cpp
        SearchTests.cpp
        StoreTests.cpp
        TextTests.cpp
        YankTests.cpp)
target_link_libraries(DiffViewTests PRIVATE NanoTest NanoTestMain DiffViewCore)
target_compile_definitions(DiffViewTests PRIVATE
        DIFFVIEW_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Golden")
set_strict_warnings_level(DiffViewTests)
nano_discover_tests(DiffViewTests)

add_executable(TelescopeTests TelescopeTests.cpp)
target_link_libraries(TelescopeTests PRIVATE NanoTest NanoTestMain Telescope)
set_strict_warnings_level(TelescopeTests)
nano_discover_tests(TelescopeTests)

pond_add_version_test(DiffView dv)

add_test(NAME DiffViewPrintsItsAgentDocs
        COMMAND "${CMAKE_COMMAND}"
                "-DTESTED_EXECUTABLE=$<TARGET_FILE:DiffView>"
                "-DTOOL_NAME=dv"
                "-DAGENT_DOCS=${PROJECT_SOURCE_DIR}/docs/AgentDocs.md"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/CheckAgentDocs.cmake")

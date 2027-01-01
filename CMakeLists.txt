cmake_minimum_required(VERSION 3.21)

if(WIN32)
    project(Arkiv VERSION 1.8.0 LANGUAGES CXX RC)
else()
    project(Arkiv VERSION 1.8.0 LANGUAGES CXX)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/utf-8 /W4 /permissive- /MP)

    if(VCPKG_TARGET_TRIPLET MATCHES "-static$")
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
    add_compile_options("$<$<CONFIG:Release>:/O1;/GL;/Gy;/Gw;/GS;/guard:cf;/sdl>")
    add_link_options("$<$<CONFIG:Release>:/LTCG;/OPT:REF;/OPT:ICF;/DYNAMICBASE;/NXCOMPAT;/HIGHENTROPYVA;/guard:cf>")
    add_link_options("$<$<CONFIG:Debug>:/FORCE:MULTIPLE>")
else()
    add_compile_options("$<$<CONFIG:Release>:-O2;-fstack-protector-strong;-D_FORTIFY_SOURCE=2>")
    if(UNIX AND NOT APPLE)
        add_link_options("$<$<CONFIG:Release>:-Wl,-z,relro,-z,now>")
    endif()
endif()

if(WIN32)
    find_package(wxWidgets CONFIG REQUIRED COMPONENTS core base)
    set(ARKIV_WX_LIBS wx::core wx::base)
    find_package(zstd CONFIG REQUIRED)
    set(ARKIV_ZSTD_LIB $<IF:$<TARGET_EXISTS:zstd::libzstd_static>,zstd::libzstd_static,zstd::libzstd_shared>)
else()
    find_package(wxWidgets REQUIRED COMPONENTS core base)
    include(${wxWidgets_USE_FILE})
    set(ARKIV_WX_LIBS ${wxWidgets_LIBRARIES})
    find_package(zstd CONFIG QUIET)
    if(TARGET zstd::libzstd_static)
        set(ARKIV_ZSTD_LIB zstd::libzstd_static)
    elseif(TARGET zstd::libzstd_shared)
        set(ARKIV_ZSTD_LIB zstd::libzstd_shared)
    else()
        find_library(ZSTD_LIBRARY NAMES zstd REQUIRED)
        set(ARKIV_ZSTD_LIB ${ZSTD_LIBRARY})
    endif()
endif()

set(ARKIV_SOURCES
    Arkiv.cpp
    main.cpp
    Arkiv.h
    ArkivTheme.h
    ArkivControls.h
    ArkivDialogs.h
    ArkivQuickJob.h
    ArkivFormats.h
    AdaptiveEngine.h
    ZstdEngine.h
    EngineUpdater.h
    ArkivGuard.h
    ArkivTrust.h
)


if(WIN32)
    list(APPEND ARKIV_SOURCES Arkiv.rc)
    file(GLOB ARKIV_RC_DEPENDENCIES
        "${CMAKE_CURRENT_SOURCE_DIR}/Assets/filetypes/ico/*.ico"
        "${CMAKE_CURRENT_SOURCE_DIR}/Assets/ui/*.png"
        "${CMAKE_CURRENT_SOURCE_DIR}/Assets/windows/arkiv.ico"
    )
    set_source_files_properties(Arkiv.rc PROPERTIES OBJECT_DEPENDS "${ARKIV_RC_DEPENDENCIES}")
    add_executable(Arkiv WIN32 ${ARKIV_SOURCES}  "ArkivSession.h" "ArkivProgressDialog.h" "ArkivIntegrity.h" "ArkivPasswordSuite.h" "ArkivPowerTools.h")
    target_link_libraries(Arkiv PRIVATE
        ${ARKIV_WX_LIBS}
        ${ARKIV_ZSTD_LIB}
        shell32
        shlwapi
        advapi32
        crypt32
        wintrust
    )
elseif(APPLE)
    set(MACOSX_BUNDLE_ICON_FILE "arkiv.icns")
    set(ARKIV_MAC_ICON "${CMAKE_CURRENT_SOURCE_DIR}/Assets/macos/arkiv.icns")
    set_source_files_properties(${ARKIV_MAC_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
    add_executable(Arkiv MACOSX_BUNDLE ${ARKIV_SOURCES} ${ARKIV_MAC_ICON})
    set_target_properties(Arkiv PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "Arkiv"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.arkivstudio.arkiv"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_ICON_FILE "arkiv.icns"
    )
    target_link_libraries(Arkiv PRIVATE ${ARKIV_WX_LIBS} ${ARKIV_ZSTD_LIB})
else()
    # Linux / Unix
    add_executable(Arkiv ${ARKIV_SOURCES})
    target_link_libraries(Arkiv PRIVATE ${ARKIV_WX_LIBS} ${ARKIV_ZSTD_LIB})
endif()


# Windows 11 context-menu handler (sparse package). Built on Windows only.
if(WIN32)
    option(ARKIV_BUILD_SHELL_EXTENSION "Build the Windows 11 Explorer context-menu DLL" ON)
    if(ARKIV_BUILD_SHELL_EXTENSION)
        add_library(ArkivShell SHARED
            ArkivShell.cpp
            ArkivFormats.h
            ArkivShell.def
          "ArkivSession.h" "ArkivProgressDialog.h" "ArkivIntegrity.h" "ArkivPasswordSuite.h" "ArkivPowerTools.h")
        target_compile_features(ArkivShell PRIVATE cxx_std_17)
        target_link_libraries(ArkivShell PRIVATE shell32 shlwapi ole32)
        add_dependencies(Arkiv ArkivShell)
    endif()
endif()

if(APPLE)
    add_custom_command(TARGET Arkiv POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/Assets"
            "$<TARGET_BUNDLE_CONTENT_DIR:Arkiv>/Resources/Assets"
        COMMENT "Copying Arkiv macOS bundle resources"
    )
else()
    add_custom_command(TARGET Arkiv POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/Assets"
            "$<TARGET_FILE_DIR:Arkiv>/Assets"
        COMMENT "Copying Arkiv runtime assets"
    )
endif()

if(WIN32)
    install(TARGETS Arkiv RUNTIME DESTINATION .)
    if(ARKIV_BUILD_SHELL_EXTENSION)
        install(TARGETS ArkivShell RUNTIME DESTINATION .)
        install(FILES AppxManifest.xml DESTINATION .)
    endif()
    install(DIRECTORY Assets/ DESTINATION Assets
        PATTERN "macos" EXCLUDE
        PATTERN "linux" EXCLUDE
        PATTERN "source" EXCLUDE
    )
elseif(APPLE)
    install(TARGETS Arkiv BUNDLE DESTINATION .)
else()
    # Linux standard FHS installation + hicolor icons + desktop entry
    install(TARGETS Arkiv RUNTIME DESTINATION bin)
    install(DIRECTORY Assets/ui/ DESTINATION share/arkiv/Assets/ui)
    install(DIRECTORY Assets/linux/hicolor/ DESTINATION share/icons/hicolor)
    install(FILES packaging/linux/arkiv.desktop DESTINATION share/applications)
    install(FILES LICENSE ATTRIBUTION.md DESTINATION share/doc/arkiv)
endif()







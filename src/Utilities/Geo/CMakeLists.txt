# ============================================================================
# Geo Subsystem
# Geographic data handling (GeoJSON, KML, Shapefiles)
# ============================================================================

target_sources(${CMAKE_PROJECT_NAME}
    PRIVATE
        GeoJsonHelper.cc
        GeoJsonHelper.h
        KMLDomDocument.cc
        KMLDomDocument.h
        KMLHelper.cc
        KMLHelper.h
        KMLSchemaValidator.cc
        KMLSchemaValidator.h
        QGCGeo.cc
        QGCGeo.h
        ShapeFileHelper.cc
        ShapeFileHelper.h
        SHPFileHelper.cc
        SHPFileHelper.h
)

# MinGW: provide math symbols (cbrt, round, fmin, etc.) for static GeographicLib when libm is empty
if(MINGW)
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/mingw_math_shim.c)
endif()

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# KML Schema Resources (OGC KML 2.2 XSD for validation)
qt_add_resources(${CMAKE_PROJECT_NAME} "kml_schema"
    PREFIX "/kml"
    FILES
        ogckml22.xsd
)

# ============================================================================
# GeographicLib Integration
# ============================================================================

# Try to use local GeographicLib first, fallback to GitHub download
set(geographiclib_local_path "${CMAKE_SOURCE_DIR}/external/geographiclib")
if(EXISTS "${geographiclib_local_path}/CMakeLists.txt")
    message(STATUS "Using local geographiclib from ${geographiclib_local_path}")
    # Don't apply patch for local copy - it's already patched or doesn't need patching
    CPMAddPackage(
        NAME geographiclib
        SOURCE_DIR ${geographiclib_local_path}
        OPTIONS
            "BUILD_BOTH_LIBS OFF"
            "BUILD_DOCUMENTATION OFF"
            "BUILD_MANPAGES OFF"
            "PACKAGE_DEBUG_LIBS OFF"
            "APPLE_MULTIPLE_ARCHITECTURES OFF"
            "INCDIR OFF"
            "BINDIR OFF"
            "SBINDIR OFF"
            "LIBDIR ${CMAKE_INSTALL_LIBDIR}"
            "DLLDIR ${CMAKE_INSTALL_BINDIR}"
            "MANDIR OFF"
            "CMAKEDIR OFF"
            "PKGDIR OFF"
            "DOCDIR OFF"
            "EXAMPLEDIR OFF"
            "CMAKE_CXX_FLAGS_DEBUG=-g -O1"
    )
else()
    message(STATUS "Downloading geographiclib from GitHub...")
    CPMAddPackage(
        NAME geographiclib
        VERSION 2.7
        GITHUB_REPOSITORY geographiclib/geographiclib
        GIT_TAG r2.7
        OPTIONS
            "BUILD_BOTH_LIBS OFF"
            "BUILD_DOCUMENTATION OFF"
            "BUILD_MANPAGES OFF"
            "PACKAGE_DEBUG_LIBS OFF"
            "APPLE_MULTIPLE_ARCHITECTURES OFF"
            "INCDIR OFF"
            "BINDIR OFF"
            "SBINDIR OFF"
            "LIBDIR ${CMAKE_INSTALL_LIBDIR}"
            "DLLDIR ${CMAKE_INSTALL_BINDIR}"
            "MANDIR OFF"
            "CMAKEDIR OFF"
            "PKGDIR OFF"
            "DOCDIR OFF"
            "EXAMPLEDIR OFF"
            "CMAKE_CXX_FLAGS_DEBUG=-g -O1"
        PATCHES geographiclib.patch
    )
endif()

target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE GeographicLib::GeographicLib)

# ============================================================================
# Shapelib Integration
# ============================================================================

# Try to use local Shapelib first, fallback to GitHub download
set(shapelib_local_path "${CMAKE_SOURCE_DIR}/external/Shapelib")
if(EXISTS "${shapelib_local_path}/CMakeLists.txt")
    message(STATUS "Using local Shapelib from ${shapelib_local_path}")
    CPMAddPackage(
        NAME Shapelib
        SOURCE_DIR ${shapelib_local_path}
        OPTIONS
            "BUILD_SHAPELIB_CONTRIB OFF"
            "BUILD_APPS OFF"
            "BUILD_TESTING OFF"
    )
else()
    message(STATUS "Downloading Shapelib from GitHub...")
    CPMAddPackage(
        NAME Shapelib
        VERSION 1.6.2
        GITHUB_REPOSITORY OSGeo/shapelib
        OPTIONS
            "BUILD_SHAPELIB_CONTRIB OFF"
            "BUILD_APPS OFF"
            "BUILD_TESTING OFF"
    )
endif()

target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE shp)

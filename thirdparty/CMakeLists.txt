# TODO: look into using FetchContent's FIND_PACKAGE_ARGS when next increasing CMake version
find_package(yaml-cpp QUIET)
if ( NOT yaml-cpp_FOUND )
    ## yaml-cpp
    # Get rid of yaml uninstall target
    add_library(uninstall INTERFACE)
    set(YAML_CPP_BUILD_TESTS OFF CACHE BOOL "")
    set(YAML_CPP_BUILD_TOOLS OFF CACHE BOOL "")
    set(YAML_CPP_BUILD_CONTRIB OFF CACHE BOOL "")
    set(YAML_BUILD_SHARED_LIBS OFF CACHE BOOL "")
    set(YAML_CPP_INSTALL OFF CACHE BOOL "")
    set(YAML_CPP_FORMAT_SOURCE OFF CACHE BOOL "")

    FetchContent_Declare(
        yaml-cpp
        GIT_REPOSITORY      https://github.com/jbeder/yaml-cpp
        GIT_TAG             yaml-cpp-0.9.0
    )
    FetchContent_MakeAvailable(yaml-cpp)

    # Group all the ThirdParty items under a ThirdParty folder in IDEs
    set_target_properties(yaml-cpp PROPERTIES FOLDER "ThirdParty")
else()
    if (NOT TARGET yaml-cpp::yaml-cpp)
        # Some system versions of yaml-cpp don't have the proper target
        # so we are defining it so we can follow yaml-cpp's conventions
        add_library(yaml-cpp::yaml-cpp ALIAS yaml-cpp)
    endif()
endif()

if (${OPENLOCO_BUILD_TESTS})
    find_package(GTest REQUIRED)
endif()

find_package(SDL3 REQUIRED CONFIG)
find_package(SDL3_ttf CONFIG QUIET)
if (NOT SDL3_ttf_FOUND)
    # Some Linux distributions and cross-compilation containers do not ship
    # SDL3_ttf yet. Build it from source with its vendored FreeType instead.
    set(SDLTTF_SAMPLES OFF CACHE BOOL "" FORCE)
    set(SDLTTF_INSTALL OFF CACHE BOOL "" FORCE)
    set(SDLTTF_VENDORED ON CACHE BOOL "" FORCE)
    set(SDLTTF_HARFBUZZ OFF CACHE BOOL "" FORCE)
    set(SDLTTF_PLUTOSVG OFF CACHE BOOL "" FORCE)

    # SDL_ttf uses BUILD_SHARED_LIBS to choose its target; force a static
    # build so it links against the static SDL3 target we already found.
    if (DEFINED BUILD_SHARED_LIBS)
        set(OPENLOCO_SDLTTF_SAVED_BUILD_SHARED_LIBS "${BUILD_SHARED_LIBS}")
        set(OPENLOCO_SDLTTF_HAD_BUILD_SHARED_LIBS TRUE)
    else()
        set(OPENLOCO_SDLTTF_HAD_BUILD_SHARED_LIBS FALSE)
    endif()
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(
        SDL3_ttf
        GIT_REPOSITORY https://github.com/libsdl-org/SDL_ttf.git
        GIT_TAG        release-3.2.2
        GIT_SUBMODULES "external/freetype"
        GIT_SUBMODULES_RECURSE TRUE
    )
    FetchContent_MakeAvailable(SDL3_ttf)

    if (OPENLOCO_SDLTTF_HAD_BUILD_SHARED_LIBS)
        set(BUILD_SHARED_LIBS "${OPENLOCO_SDLTTF_SAVED_BUILD_SHARED_LIBS}" CACHE BOOL "" FORCE)
    else()
        unset(BUILD_SHARED_LIBS CACHE)
    endif()
    unset(OPENLOCO_SDLTTF_SAVED_BUILD_SHARED_LIBS)
    unset(OPENLOCO_SDLTTF_HAD_BUILD_SHARED_LIBS)
endif()

find_package(PNG REQUIRED)
find_package(ZLIB REQUIRED) # Dependency of PNG not really required but vcpkg not mapping static png dependencies
if (NOT APPLE AND NOT MSVC)
    find_package(OpenAL CONFIG)
    if (OpenAL_FOUND)
        set(OPENAL_LIBRARIES OpenAL::OpenAL)
    else()
        pkg_check_modules(OPENAL REQUIRED openal)
    endif()
else()
    find_package(OpenAL CONFIG REQUIRED)
    set(OPENAL_LIBRARIES OpenAL::OpenAL)
endif()

# breakpad is also required
if (MSVC)
    find_package(unofficial-breakpad CONFIG REQUIRED)
    set(BREAKPAD_LIBRARIES unofficial::breakpad::libbreakpad unofficial::breakpad::libbreakpad_client)
endif()

find_package(fmt QUIET)
if ( NOT fmt_FOUND )	
    ## fmt	
    FetchContent_Declare(	
        fmt	
        GIT_REPOSITORY      https://github.com/fmtlib/fmt	
        GIT_TAG             11.1.4	
        GIT_SHALLOW         ON	
    )	
    FetchContent_MakeAvailable(fmt)	

    # Group all the ThirdParty items under a ThirdParty folder in IDEs	
    set_target_properties(fmt PROPERTIES FOLDER "ThirdParty")	
endif()

find_package(sfl QUIET)
if ( NOT sfl_FOUND )
    ## sfl
    FetchContent_Declare(
        sfl
        GIT_REPOSITORY      https://github.com/slavenf/sfl-library
        GIT_TAG             2.2.1
        GIT_SHALLOW         ON
        EXCLUDE_FROM_ALL
    )
    FetchContent_MakeAvailable(sfl)
endif()

if (HAS_LIBSTDCPP)
    find_package(TBB)
    if (NOT TBB_FOUND )
        message(WARNING "TBB could not be found but using libstdc++ multithreding may be broken")
    endif()
endif()



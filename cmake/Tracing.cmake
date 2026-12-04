# Instrument only CyPhonyr translation units. Reuse an application-owned runtime,
# otherwise prefer a package, then the revision documented by CyInsightLib.
if(CYPHONYR_TRACE AND NOT TARGET CyInsightLib::CyInsightLib)
    find_package(CyInsightLib 0.1.1 CONFIG QUIET)
    if(NOT TARGET CyInsightLib::CyInsightLib)
        include(FetchContent)
        FetchContent_Declare(CyInsightLib
            GIT_REPOSITORY https://github.com/MrMybal/CyInsightLib.git
            GIT_TAG bc844721f2c1be0d037cc506be4f7d0d921329a4 # v0.1.1
            UPDATE_DISCONNECTED TRUE
            GIT_SUBMODULES ""
            # CyDSP / CyAudioCore built from source look CyInsightLib up with find_package: give them this copy.
            OVERRIDE_FIND_PACKAGE)
        function(cyphonyr_provide_insight)
            set(BUILD_SHARED_LIBS ON)
            set(CYINSIGHTLIB_ENABLED ON)
            set(CYINSIGHTLIB_BUILD_TESTS OFF)
            set(CYINSIGHTLIB_BUILD_EXAMPLE OFF)
            set(CYINSIGHTLIB_BUILD_BENCHMARK OFF)
            # Installed Core/Device archives retain a runtime link.
            set(CYINSIGHTLIB_INSTALL ON)
            FetchContent_MakeAvailable(CyInsightLib)
        endfunction()
        cyphonyr_provide_insight()
    endif()
endif()

function(cyphonyr_trace_target target)
    target_compile_definitions(${target} PRIVATE CYPHONYR_TRACE=$<BOOL:${CYPHONYR_TRACE}>)
    if(CYPHONYR_TRACE)
        # A parent may deliberately leave its runtime out of its install exports.
        # The installed Core link is restored by CyPhonyrConfig after find_dependency.
        target_link_libraries(${target} PRIVATE $<BUILD_INTERFACE:CyInsightLib::CyInsightLib>)
    endif()
endfunction()

function(cyphonyr_trace_runtime target)
    if(WIN32 AND CYPHONYR_TRACE)
        get_target_property(runtime_type CyInsightLib::CyInsightLib TYPE)
        if(runtime_type STREQUAL "SHARED_LIBRARY")
            add_custom_command(TARGET ${target} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_FILE:CyInsightLib::CyInsightLib> $<TARGET_FILE_DIR:${target}>
                VERBATIM)
        endif()
    endif()
endfunction()

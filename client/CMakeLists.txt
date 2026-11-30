# If not stated otherwise in this file or this component's LICENSE file the
# following copyright and licenses apply:
#
# Copyright 2020 Metrological
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

cmake_minimum_required(VERSION 3.3)

find_package(WPEFramework)

project(ocdm)

project_version(4.4.1)

set(TARGET ${PROJECT_NAME})

message("Setup ${TARGET} v${PROJECT_VERSION}")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/cmake")

find_package(CompileSettingsDebug CONFIG REQUIRED)
find_package(${NAMESPACE}Core REQUIRED)
find_package(${NAMESPACE}COM REQUIRED)
find_package(${NAMESPACE}Messaging REQUIRED)

if (ENABLE_FANDANGO_WORKAROUND STREQUAL "1")
    add_definitions(-DENABLE_FANDANGO_WORKAROUND)
endif()
if (ENABLE_AMAZON_WORKAROUND STREQUAL "1")
    add_definitions(-DENABLE_AMAZON_WORKAROUND)
endif()
if (ENABLE_MULTI_DECRYPT STREQUAL "1")
    add_definitions(-DENABLE_MULTI_DECRYPT)
endif()

find_package(GSTREAMER REQUIRED)
find_package(GSTREAMER_BASE REQUIRED)

option(CDMI_ADAPTER_IMPLEMENTATION "Defines which implementation is used." "None")


add_library(${TARGET} SHARED
        ../helpers/OpenCDMLogger.cpp
        CapsParser.cpp
        open_cdm.cpp
        open_cdm_ext.cpp
        open_cdm_impl.cpp
        )

# Alias so plugin/ can link against ocdm::ocdm without find_package when built together
add_library(ocdm::ocdm ALIAS ${TARGET})

set(PUBLIC_HEADERS
        open_cdm.h
        adapter/open_cdm_adapter.h
        open_cdm_ext.h
        CapsParser.h
        Module.h
        )

target_compile_options (${TARGET} PRIVATE -Wno-psabi)

target_link_libraries(${TARGET}
        PRIVATE
          ${NAMESPACE}Core::${NAMESPACE}Core
          ${NAMESPACE}COM::${NAMESPACE}COM
          ${NAMESPACE}Messaging::${NAMESPACE}Messaging
          CompileSettingsDebug::CompileSettingsDebug
        )

target_include_directories( ${TARGET}
        PUBLIC
          $<INSTALL_INTERFACE:include/opencdm>
          $<INSTALL_INTERFACE:include>
          $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/..>
        )

target_include_directories( ${TARGET}
        PRIVATE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/adapter>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}>
        )

if(("${CDMI_ADAPTER_IMPLEMENTATION}" STREQUAL "broadcom-svp") OR ("${CDMI_ADAPTER_IMPLEMENTATION}" STREQUAL "broadcom-svp-secbuf"))
    if (OCDM_IMPLEMENTATION_PATH)
        target_sources(${TARGET} PRIVATE ${OCDM_IMPLEMENTATION_PATH}/open_cdm_adapter.cpp)
    else()
        include(GetExternalCode)
        set(OCDM_IMPLEMENTATION_VERSION "master" CACHE STRING "ocdmadapter implementation version: commit_id_or_tag_or_branch_name")
        set(OCDM_IMPLEMENTATION_REPOSITORY "https://code.rdkcentral.com/r/soc/broadcom/components/rdkcentral/thunder/ocdmadapter" CACHE STRING "ocdmadapter implementation repository")
        GetExternalCode(
            GIT_REPOSITORY ${OCDM_IMPLEMENTATION_REPOSITORY}
            GIT_VERSION ${OCDM_IMPLEMENTATION_VERSION}
            SOURCE_DIR "adapter/broadcom-svp"
        )
        if("${CDMI_ADAPTER_IMPLEMENTATION}" STREQUAL "broadcom-svp")
            target_sources(${TARGET} PRIVATE adapter/broadcom-svp/open_cdm_adapter.cpp)
        else()
            target_sources(${TARGET} PRIVATE adapter/broadcom-svp/open_cdm_adapter-secbuf.cpp)
        endif()
    endif()
elseif("${CDMI_ADAPTER_IMPLEMENTATION}" STREQUAL "rdk")
    target_sources(${TARGET} PRIVATE
        adapter/${CDMI_ADAPTER_IMPLEMENTATION}/open_cdm_adapter.cpp
        adapter/${CDMI_ADAPTER_IMPLEMENTATION}/open_cdm_decrypt.cpp)
else()
    target_sources(${TARGET} PRIVATE adapter/${CDMI_ADAPTER_IMPLEMENTATION}/open_cdm_adapter.cpp)
endif()

target_link_libraries(${TARGET}
        PRIVATE
        ${GSTREAMER_LIBRARIES}
        ${GSTREAMER_BASE_LIBRARIES}
        CompileSettingsDebug::CompileSettingsDebug
        )

target_include_directories( ${TARGET}
        PRIVATE
        ${GSTREAMER_INCLUDES}
        ${GSTREAMER_BASE_INCLUDES}
        )

if (${CDMI_ADAPTER_IMPLEMENTATION} STREQUAL "broadcom-svp")
    find_package(NEXUS REQUIRED)
    target_link_libraries(${TARGET}
            PRIVATE
            NEXUS::NEXUS
            -lbrcmsvpmeta
            )
endif()

if (${CDMI_ADAPTER_IMPLEMENTATION} STREQUAL "broadcom-svp-secbuf")
    target_link_libraries(${TARGET}
            PRIVATE
            -lb_secbuf
            -lgstsvpext
            )
endif()

if (${CDMI_ADAPTER_IMPLEMENTATION} STREQUAL "rdk")
    target_link_libraries(${TARGET}
            PRIVATE
            -lgstsvpext
            )
endif()

option(ENABLE_OCDM_RDKPERF "Instrument latency-critical OCDM client APIs with RDKPerf" OFF)
if (ENABLE_OCDM_RDKPERF)
    find_path(RDKPERF_INCLUDE_DIR rdk_perf.h PATH_SUFFIXES rdkperf)
    find_library(RDKPERF_LIBRARY rdkperf)
    if (NOT RDKPERF_INCLUDE_DIR OR NOT RDKPERF_LIBRARY)
        message(FATAL_ERROR "ENABLE_OCDM_RDKPERF=ON but rdkperf was not found (rdk_perf.h: ${RDKPERF_INCLUDE_DIR}, librdkperf: ${RDKPERF_LIBRARY})")
    endif()
    message(STATUS "OCDM RDKPerf instrumentation enabled (${RDKPERF_LIBRARY})")
    target_compile_definitions(${TARGET} PRIVATE ENABLE_OCDM_RDKPERF)
    target_include_directories(${TARGET} PRIVATE ${RDKPERF_INCLUDE_DIR})
    target_link_libraries(${TARGET} PRIVATE ${RDKPERF_LIBRARY})
endif()

set_target_properties(${TARGET} PROPERTIES
        CXX_STANDARD 11
        CXX_STANDARD_REQUIRED YES
        FRAMEWORK FALSE
        PUBLIC_HEADER "${PUBLIC_HEADERS}" # specify the public headers
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
        )


install(
        TARGETS ${TARGET}  EXPORT ${TARGET}Targets  # for downstream dependencies
        ARCHIVE DESTINATION lib COMPONENT libs      # static lib
        LIBRARY DESTINATION lib COMPONENT libs      # shared lib
        RUNTIME DESTINATION bin COMPONENT libs      # binaries
        FRAMEWORK DESTINATION bin COMPONENT libs    # for mac
        PUBLIC_HEADER DESTINATION include/${NAMESPACE}/ocdm COMPONENT devel   # headers for mac (note the different component -> different package)
        INCLUDES DESTINATION include/${NAMESPACE}/ocdm   # default include path
)

#FIXME: This needs to become a sysmlink.
install(
        FILES ${PUBLIC_HEADERS}
        DESTINATION include/opencdm
)

install(
        FILES ../helpers/OpenCDMLogger.h
        DESTINATION include/helpers
)

# Installed Module.h includes <helpers/OpenCDMLogger.h>; provide it in both public include layouts
install(
        FILES ../helpers/OpenCDMLogger.h
        DESTINATION include/opencdm/helpers
)
install(
        FILES ../helpers/OpenCDMLogger.h
        DESTINATION include/${NAMESPACE}/ocdm/helpers COMPONENT devel
)

InstallCMakeConfig(
        TARGETS ${TARGET})

InstallPackageConfig(
        TARGETS ${TARGET} 
        DESCRIPTION "OCDM library")

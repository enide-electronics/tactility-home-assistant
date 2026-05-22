cmake_minimum_required(VERSION 3.20)

# Expected ESP-IDF version: v5.5.x
#
# Note: ESP-IDF v6.0.1 is the latest upstream release at the time of writing,
# but the Tactility SDK (sdk=0.7.0-dev in manifest.properties) is currently
# built against ESP-IDF v5.5 (see Tactility's .github/actions/build-sdk/action.yml).
# Building this app against a different ESP-IDF major version than the SDK was
# built with will produce ABI/header mismatches at link or load time.
# Bump this when (and only when) Tactility itself switches to a newer ESP-IDF.
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

if (DEFINED ENV{TACTILITY_SDK_PATH})
    set(TACTILITY_SDK_PATH $ENV{TACTILITY_SDK_PATH})
else()
    set(TACTILITY_SDK_PATH "../../release/TactilitySDK")
    message(WARNING "TACTILITY_SDK_PATH environment variable is not set, defaulting to ${TACTILITY_SDK_PATH}")
endif()

include("${TACTILITY_SDK_PATH}/TactilitySDK.cmake")
set(EXTRA_COMPONENT_DIRS ${TACTILITY_SDK_PATH})

project(HaClient)
tactility_project(HaClient)

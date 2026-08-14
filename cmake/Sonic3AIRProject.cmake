include_guard(GLOBAL)

set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
if (NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Release CACHE STRING "Build configuration" FORCE)
endif()

get_filename_component(S3AIR_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(WORKSPACE_DIR "${S3AIR_ROOT_DIR}")
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(ProjectOptions)
include(Dependencies)
include(EngineTargets)
include(ApplicationTargets)

message(STATUS "Sonic 3 A.I.R. output: ${S3AIR_RUNTIME_OUTPUT_DIR}")

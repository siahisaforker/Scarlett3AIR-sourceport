cmake_minimum_required(VERSION 3.20)

if (DEFINED ENV{DEVKITPRO} AND NOT "$ENV{DEVKITPRO}" STREQUAL "")
	file(TO_CMAKE_PATH "$ENV{DEVKITPRO}" _s3air_devkitpro)
elseif (EXISTS "/opt/devkitpro/cmake/WiiU.cmake")
	set(_s3air_devkitpro "/opt/devkitpro")
else()
	message(FATAL_ERROR "Set DEVKITPRO to your devkitPro installation before using the Wii U preset")
endif()

set(ENV{DEVKITPRO} "${_s3air_devkitpro}")
set(DEVKITPRO "${_s3air_devkitpro}" CACHE PATH "devkitPro installation" FORCE)
include("${_s3air_devkitpro}/cmake/WiiU.cmake")

find_package(Threads REQUIRED)
if (NOT S3AIR_NATIVE_CONSOLE_BUILD)
	find_package(OpenGL QUIET)
	if (NOT TARGET OpenGL::GL)
		find_file(S3AIR_OPENGL_LIBRARY NAMES libGL.so.1 PATHS /usr/lib/x86_64-linux-gnu /usr/lib64 /usr/lib)
		if (NOT S3AIR_OPENGL_LIBRARY)
			message(FATAL_ERROR "OpenGL development files are missing")
		endif()
		add_library(OpenGL::GL UNKNOWN IMPORTED)
		set_target_properties(OpenGL::GL PROPERTIES IMPORTED_LOCATION "${S3AIR_OPENGL_LIBRARY}")
		message(STATUS "Using runtime OpenGL library: ${S3AIR_OPENGL_LIBRARY}")
	endif()
endif()

if (PLATFORM_WIIU_BUILD)
	add_library(s3air_sdl INTERFACE)
	set(S3AIR_DEVKITPRO_ROOT "$ENV{DEVKITPRO}" CACHE PATH "devkitPro installation")
	target_include_directories(s3air_sdl INTERFACE
		"${S3AIR_DEVKITPRO_ROOT}/portlibs/wiiu/include"
		"${S3AIR_DEVKITPRO_ROOT}/portlibs/wiiu/include/SDL2")
	target_link_directories(s3air_sdl INTERFACE
		"${S3AIR_DEVKITPRO_ROOT}/portlibs/wiiu/lib"
		"${S3AIR_DEVKITPRO_ROOT}/portlibs/ppc/lib")
	target_link_libraries(s3air_sdl INTERFACE SDL2 m wut)
elseif (PLATFORM_WII_BUILD)
	add_library(s3air_sdl INTERFACE)
	set(S3AIR_DEVKITPRO_ROOT "$ENV{DEVKITPRO}" CACHE PATH "devkitPro installation")
	target_include_directories(s3air_sdl INTERFACE
		"${S3AIR_DEVKITPRO_ROOT}/portlibs/wii/include"
		"${S3AIR_DEVKITPRO_ROOT}/portlibs/wii/include/SDL2"
		"${S3AIR_DEVKITPRO_ROOT}/portlibs/ppc/include"
		"${S3AIR_DEVKITPRO_ROOT}/libogc/include")
	target_link_directories(s3air_sdl INTERFACE
		"${S3AIR_DEVKITPRO_ROOT}/portlibs/wii/lib"
		"${S3AIR_DEVKITPRO_ROOT}/portlibs/ppc/lib"
		"${S3AIR_DEVKITPRO_ROOT}/libogc/lib/wii")
	target_link_libraries(s3air_sdl INTERFACE SDL2 m fat wiiuse bte wiikeyboard aesnd ogc)
else()
	set(SDL_STATIC ${BUILD_SDL_STATIC})
	if (BUILD_SDL_STATIC)
		set(SDL_SHARED OFF)
	else()
		set(SDL_SHARED ON)
	endif()
	add_subdirectory("${S3AIR_ROOT_DIR}/framework/external/sdl/SDL2" "${CMAKE_BINARY_DIR}/third_party/SDL")
	add_library(s3air_sdl INTERFACE)
	if (BUILD_SDL_STATIC)
		target_link_libraries(s3air_sdl INTERFACE SDL2-static ${SDL2_STATIC_LIBRARIES})
		target_link_options(s3air_sdl INTERFACE ${SDL2_STATIC_LDLIBS_OTHER})
		target_compile_options(s3air_sdl INTERFACE ${SDL2_STATIC_CFLAGS})
	else()
		target_link_libraries(s3air_sdl INTERFACE SDL2)
	endif()
endif()

if (S3AIR_NATIVE_CONSOLE_BUILD AND POLICY CMP0164)
	set(CMAKE_POLICY_DEFAULT_CMP0164 OLD)
endif()
add_subdirectory("${S3AIR_ROOT_DIR}/framework/external/zlib/zlib" "${CMAKE_BINARY_DIR}/third_party/zlib")

set(_ogg "${S3AIR_ROOT_DIR}/framework/external/ogg-vorbis")
set(OGGVORBIS_SOURCES
	${_ogg}/libogg/src/bitwise.c ${_ogg}/libogg/src/framing.c
	${_ogg}/libvorbis/lib/analysis.c ${_ogg}/libvorbis/lib/bitrate.c
	${_ogg}/libvorbis/lib/block.c ${_ogg}/libvorbis/lib/codebook.c
	${_ogg}/libvorbis/lib/envelope.c ${_ogg}/libvorbis/lib/floor0.c
	${_ogg}/libvorbis/lib/floor1.c ${_ogg}/libvorbis/lib/info.c
	${_ogg}/libvorbis/lib/lookup.c ${_ogg}/libvorbis/lib/lpc.c
	${_ogg}/libvorbis/lib/lsp.c ${_ogg}/libvorbis/lib/mapping0.c
	${_ogg}/libvorbis/lib/mdct.c ${_ogg}/libvorbis/lib/psy.c
	${_ogg}/libvorbis/lib/registry.c ${_ogg}/libvorbis/lib/res0.c
	${_ogg}/libvorbis/lib/sharedbook.c ${_ogg}/libvorbis/lib/smallft.c
	${_ogg}/libvorbis/lib/synthesis.c ${_ogg}/libvorbis/lib/vorbisenc.c
	${_ogg}/libvorbis/lib/vorbisfile.c ${_ogg}/libvorbis/lib/window.c)
add_library(oggvorbis STATIC ${OGGVORBIS_SOURCES})
target_include_directories(oggvorbis PUBLIC ${_ogg}/libogg/include ${_ogg}/libvorbis/include)
target_include_directories(oggvorbis PRIVATE ${_ogg}/libvorbis/lib)

set(_minizip "${S3AIR_ROOT_DIR}/framework/external/zlib/zlib/contrib/minizip")
add_library(minizip STATIC ${_minizip}/ioapi.c ${_minizip}/unzip.c ${_minizip}/zip.c)
target_include_directories(minizip PUBLIC ${_minizip})
target_link_libraries(minizip PUBLIC zlibstatic)
if (S3AIR_NATIVE_CONSOLE_BUILD)
	target_compile_definitions(minizip PRIVATE USE_FILE32API)
endif()
if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
	target_compile_options(minizip PRIVATE -Wno-implicit-function-declaration -Wno-int-conversion)
endif()

if (USE_IMGUI)
	set(_imgui "${S3AIR_ROOT_DIR}/framework/external/imgui/imgui")
	file(GLOB IMGUI_CORE CONFIGURE_DEPENDS "${_imgui}/*.cpp")
	add_library(imgui STATIC ${IMGUI_CORE} ${_imgui}/backends/imgui_impl_opengl3.cpp ${_imgui}/backends/imgui_impl_sdl2.cpp)
	target_include_directories(imgui PUBLIC ${_imgui})
	target_link_libraries(imgui PUBLIC s3air_sdl)
	if (USE_GLES)
		target_link_libraries(imgui PUBLIC GLESv2)
	else()
		target_link_libraries(imgui PUBLIC OpenGL::GL)
	endif()
endif()

add_library(s3air_includes INTERFACE)
target_include_directories(s3air_includes INTERFACE
	"${S3AIR_ROOT_DIR}/framework/external/zlib/zlib"
	"${S3AIR_ROOT_DIR}/framework/external/curl/curl/include"
	"${CMAKE_BINARY_DIR}/third_party/zlib"
	"${S3AIR_ROOT_DIR}/librmx/source"
	"${S3AIR_ROOT_DIR}/Oxygen/lemonscript/source"
	"${S3AIR_ROOT_DIR}/Oxygen/oxygenengine/source"
	"${S3AIR_ROOT_DIR}/Oxygen/oxygenserver/source"
	"${S3AIR_ROOT_DIR}/Oxygen/sonic3air/source"
	"${S3AIR_ROOT_DIR}/Oxygen/sonic3air/source/external")
if (NOT S3AIR_NATIVE_CONSOLE_BUILD)
	target_include_directories(s3air_includes INTERFACE "${S3AIR_ROOT_DIR}/librmx/source/rmxmedia/_glew")
endif()

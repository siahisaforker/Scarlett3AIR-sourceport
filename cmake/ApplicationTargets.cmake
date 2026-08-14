if (BUILD_OXYGEN_ENGINEAPP)
	file(GLOB_RECURSE ENGINEAPP_SOURCES CONFIGURE_DEPENDS "${S3AIR_ROOT_DIR}/Oxygen/oxygenengine/source/engineapp/*.cpp")
	add_executable(OxygenApp ${ENGINEAPP_SOURCES})
	target_link_libraries(OxygenApp PRIVATE Threads::Threads oxygen)
	s3air_enable_pch(OxygenApp "${S3AIR_ROOT_DIR}/Oxygen/oxygenengine/source/engineapp/pch.h")
	if (UNIX AND NOT APPLE)
		set_target_properties(OxygenApp PROPERTIES OUTPUT_NAME oxygenapp_linux)
	endif()
endif()

if (BUILD_OXYGEN_SERVER)
	file(GLOB_RECURSE SERVER_SOURCES CONFIGURE_DEPENDS "${S3AIR_ROOT_DIR}/Oxygen/oxygenserver/source/oxygenserver/*.cpp")
	add_executable(OxygenServer ${SERVER_SOURCES})
	set_target_properties(OxygenServer PROPERTIES OUTPUT_NAME oxygenserver)
	target_link_libraries(OxygenServer PRIVATE oxygen_netcore)
	s3air_enable_pch(OxygenServer "${S3AIR_ROOT_DIR}/Oxygen/oxygenserver/source/oxygenserver/pch.h")
endif()

if (USE_DISCORD)
	file(GLOB_RECURSE DISCORD_SOURCES CONFIGURE_DEPENDS
		"${S3AIR_ROOT_DIR}/Oxygen/sonic3air/source/external/discord_game_sdk/cpp/*.cpp")
	add_library(discord_game_sdk_source STATIC ${DISCORD_SOURCES})
	target_link_directories(discord_game_sdk_source PUBLIC
		"${S3AIR_ROOT_DIR}/Oxygen/sonic3air/source/external/discord_game_sdk/lib/x86_64")
	target_link_libraries(discord_game_sdk_source PUBLIC discord_game_sdk)
endif()

file(GLOB_RECURSE SONIC3AIR_SOURCES CONFIGURE_DEPENDS
	"${S3AIR_ROOT_DIR}/Oxygen/sonic3air/source/sonic3air/*.cpp")
add_executable(Sonic3AIR ${SONIC3AIR_SOURCES})
target_link_libraries(Sonic3AIR PRIVATE Threads::Threads oxygen)
s3air_enable_pch(Sonic3AIR "${S3AIR_ROOT_DIR}/Oxygen/sonic3air/source/sonic3air/pch.h")
if (USE_DISCORD)
	target_link_libraries(Sonic3AIR PRIVATE discord_game_sdk_source)
endif()

if (PLATFORM_WIIU_BUILD)
	include(WiiUPackage)
	s3air_add_wiiu_package(Sonic3AIR)
elseif (PLATFORM_WII_BUILD)
	include(WiiPackage)
	s3air_add_wii_package(Sonic3AIR)
elseif (UNIX AND NOT APPLE)
	set_target_properties(Sonic3AIR PROPERTIES OUTPUT_NAME sonic3air_linux)
	add_custom_target(run-sonic3air
		COMMAND "$<TARGET_FILE:Sonic3AIR>"
		WORKING_DIRECTORY "${S3AIR_ROOT_DIR}/Oxygen/sonic3air"
		DEPENDS Sonic3AIR USES_TERMINAL)
endif()

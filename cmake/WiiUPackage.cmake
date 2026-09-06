function(s3air_validate_cafe_rpl path)
	if (NOT EXISTS "${path}")
		message(FATAL_ERROR
			"CafeGLSL is missing: ${path}\n"
			"Run: python3 ${S3AIR_ROOT_DIR}/tools/bootstrap_wiiu.py")
	endif()
	file(SIZE "${path}" _rpl_size)
	file(READ "${path}" _rpl_header OFFSET 0 LIMIT 20 HEX)
	string(TOLOWER "${_rpl_header}" _rpl_header)
	string(SUBSTRING "${_rpl_header}" 0 12 _rpl_ident)
	string(SUBSTRING "${_rpl_header}" 36 4 _rpl_machine)
	if (_rpl_size LESS 65536 OR NOT _rpl_ident STREQUAL "7f454c460102" OR
		NOT _rpl_machine STREQUAL "0014")
		message(FATAL_ERROR
			"CafeGLSL is not a Wii U PowerPC RPL: ${path}\n"
			"Run: python3 ${S3AIR_ROOT_DIR}/tools/bootstrap_wiiu.py --force")
	endif()
endfunction()

function(s3air_validate_script_cache path)
	if (NOT EXISTS "${path}")
		message(FATAL_ERROR
			"The compiled LemonScript cache is missing: ${path}\n"
			"Run: python3 ${S3AIR_ROOT_DIR}/tools/bootstrap_wiiu.py")
	endif()
	file(SIZE "${path}" _script_size)
	file(READ "${path}" _script_header OFFSET 0 LIMIT 4 HEX)
	string(TOLOWER "${_script_header}" _script_header)
	if (_script_size LESS 1024 OR NOT _script_header STREQUAL "4c4d447c")
		message(FATAL_ERROR
			"The LemonScript cache is invalid: ${path}\n"
			"Run: python3 ${S3AIR_ROOT_DIR}/tools/bootstrap_wiiu.py --force-scripts")
	endif()
endfunction()

function(s3air_add_wiiu_package target)
	set(S3AIR_WIIU_GLSLCOMPILER_RPL
		"${S3AIR_ROOT_DIR}/third_party/wiiu/glslcompiler.rpl" CACHE FILEPATH "CafeGLSL runtime RPL")
	set(S3AIR_WIIU_SCRIPT_CACHE
		"${S3AIR_ROOT_DIR}/Oxygen/sonic3air/saves/scripts.bin" CACHE FILEPATH "Compiled LemonScript cache")
	set(S3AIR_WIIU_PACKAGE_DIR "${CMAKE_BINARY_DIR}/package" CACHE PATH "Wii U package output directory")
	set(_content "${CMAKE_BINARY_DIR}/wuhb-content")
	set(_sd_app "${S3AIR_WIIU_PACKAGE_DIR}/sd/wiiu/apps/sonic3air")
	set(_sd_lib "${S3AIR_WIIU_PACKAGE_DIR}/sd/wiiu/libs")
	set(_assets "${S3AIR_ROOT_DIR}/assets/wiiu")
	set(_engine_data "${S3AIR_ROOT_DIR}/Oxygen/oxygenengine/data")
	set(_game_data "${S3AIR_ROOT_DIR}/Oxygen/sonic3air/data")
	set(_plus_audio "${S3AIR_ROOT_DIR}/Oxygen/sonic3air/data/audio/plus")
	set(_config "${S3AIR_ROOT_DIR}/Oxygen/sonic3air/config.json")
	set(_injector "${S3AIR_ROOT_DIR}/tools/wiiu_inject_wuhb_bootsound.py")
	set(_wuhb "${S3AIR_WIIU_PACKAGE_DIR}/sonic3air.wuhb")

	s3air_validate_cafe_rpl("${S3AIR_WIIU_GLSLCOMPILER_RPL}")
	s3air_validate_script_cache("${S3AIR_WIIU_SCRIPT_CACHE}")
	foreach(_asset wuhb_icon.png wuhb_tv.png wuhb_drc.png boot.btsnd)
		if (NOT EXISTS "${_assets}/${_asset}")
			message(FATAL_ERROR "Missing Wii U package asset: ${_assets}/${_asset}")
		endif()
	endforeach()
	find_package(Python3 REQUIRED COMPONENTS Interpreter)
	file(MAKE_DIRECTORY "${_content}")

	file(GLOB_RECURSE _script_sources CONFIGURE_DEPENDS
		"${S3AIR_ROOT_DIR}/Oxygen/sonic3air/scripts/*")
	file(GLOB_RECURSE _engine_data_sources CONFIGURE_DEPENDS "${_engine_data}/*")
	file(GLOB_RECURSE _game_data_sources CONFIGURE_DEPENDS "${_game_data}/*")
	file(GLOB_RECURSE _plus_audio_sources CONFIGURE_DEPENDS "${_plus_audio}/*")
	set(_asset_stamp "${CMAKE_BINARY_DIR}/wiiu-runtime-assets.stamp")
	add_custom_command(OUTPUT "${_asset_stamp}"
		COMMAND ${CMAKE_COMMAND} -E make_directory "${_content}/data/audio" "${_sd_app}/data/audio" "${_sd_app}/savedata" "${_sd_lib}"
		COMMAND ${CMAKE_COMMAND} -E rm -rf "${_content}/scripts" "${_sd_app}/scripts"
		COMMAND ${CMAKE_COMMAND} -E rm -rf "${_content}/data/audio/plus" "${_sd_app}/data/audio/plus"
		COMMAND ${CMAKE_COMMAND} -E rm -rf "${_sd_app}/data"
		COMMAND ${CMAKE_COMMAND} -E make_directory "${_sd_app}/data"
		COMMAND ${CMAKE_COMMAND} -E copy_directory "${_engine_data}" "${_sd_app}/data"
		COMMAND ${CMAKE_COMMAND} -E copy_directory "${_game_data}" "${_sd_app}/data"
		COMMAND ${CMAKE_COMMAND} -E copy_directory "${S3AIR_ROOT_DIR}/Oxygen/sonic3air/scripts" "${_content}/scripts"
		COMMAND ${CMAKE_COMMAND} -E copy_directory "${S3AIR_ROOT_DIR}/Oxygen/sonic3air/scripts" "${_sd_app}/scripts"
		COMMAND ${CMAKE_COMMAND} -E copy_directory "${_plus_audio}" "${_content}/data/audio/plus"
		COMMAND ${CMAKE_COMMAND} -E copy_directory "${_plus_audio}" "${_sd_app}/data/audio/plus"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_config}" "${_sd_app}/config.json"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "${S3AIR_WIIU_GLSLCOMPILER_RPL}" "${_content}/glslcompiler.rpl"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "${S3AIR_WIIU_GLSLCOMPILER_RPL}" "${_sd_lib}/glslcompiler.rpl"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "${S3AIR_WIIU_SCRIPT_CACHE}" "${_content}/data/scripts.bin"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "${S3AIR_WIIU_SCRIPT_CACHE}" "${_sd_app}/data/scripts.bin"
		COMMAND ${CMAKE_COMMAND} -E touch "${_asset_stamp}"
		DEPENDS "${S3AIR_WIIU_GLSLCOMPILER_RPL}" "${S3AIR_WIIU_SCRIPT_CACHE}" "${_config}" ${_script_sources} ${_engine_data_sources} ${_game_data_sources} ${_plus_audio_sources}
		COMMENT "Staging Wii U runtime assets" VERBATIM)
	add_custom_target(wiiu_runtime_assets DEPENDS "${_asset_stamp}")
	set_target_properties(wiiu_runtime_assets PROPERTIES
		DKP_ASSET_FOLDER "${_content}"
		DKP_ASSET_FILES "${_asset_stamp}")

	target_link_libraries(${target} PRIVATE wut)
	set_target_properties(${target} PROPERTIES OUTPUT_NAME sonic3air)
	wut_create_rpx(${target})
	wut_create_wuhb(Sonic3AIR_WUHB TARGET ${target}
		OUTPUT "${_wuhb}"
		CONTENT wiiu_runtime_assets
		NAME "Sonic 3 A.I.R." SHORTNAME "Sonic 3 A.I.R." AUTHOR "Eukaryot / Act-One"
		ICON "${_assets}/wuhb_icon.png" TVSPLASH "${_assets}/wuhb_tv.png" DRCSPLASH "${_assets}/wuhb_drc.png")
	add_dependencies(Sonic3AIR_WUHB wiiu_runtime_assets)

	add_custom_command(TARGET ${target} POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory "${_sd_app}"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_BINARY_DIR}/sonic3air.rpx" "${_sd_app}/sonic3air.rpx"
		VERBATIM)
	set(_package_stamp "${CMAKE_BINARY_DIR}/sonic3air-wuhb-ready.stamp")
	add_custom_command(OUTPUT "${_package_stamp}"
		COMMAND "${Python3_EXECUTABLE}" "${_injector}" "${_wuhb}" "${_assets}/boot.btsnd"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_wuhb}" "${_sd_app}/sonic3air.wuhb"
		COMMAND ${CMAKE_COMMAND} -E touch "${_package_stamp}"
		DEPENDS Sonic3AIR_WUHB "${_wuhb}" "${_assets}/boot.btsnd" "${_injector}"
		VERBATIM)
	add_custom_target(sonic3air_wuhb DEPENDS "${_package_stamp}")
	message(STATUS "Wii U WUHB: ${_wuhb}")
endfunction()

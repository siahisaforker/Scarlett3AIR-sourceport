function(s3air_add_wii_package target)
	set(S3AIR_WII_SD_APP_DIR "${CMAKE_BINARY_DIR}/package/sd/apps/sonic3air" CACHE PATH "Wii package directory")
	set_target_properties(${target} PROPERTIES OUTPUT_NAME sonic3air)
	ogc_create_dol(${target})
	add_custom_command(TARGET ${target} POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory "${S3AIR_WII_SD_APP_DIR}/data"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_BINARY_DIR}/sonic3air.dol" "${S3AIR_WII_SD_APP_DIR}/boot.dol"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			"${S3AIR_ROOT_DIR}/Oxygen/sonic3air/saves/scripts.bin" "${S3AIR_WII_SD_APP_DIR}/data/scripts.bin"
		COMMENT "Staging Wii Homebrew Channel package" VERBATIM)
endfunction()

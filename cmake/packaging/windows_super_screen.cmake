# Keep the Windows catalog and the files it signs byte-for-byte identical to the upstream release.
set(CPACK_PACKAGE_VENDOR "${SUNSHINE_PUBLISHER_NAME}")
set(MTT_DRIVER_ARCHIVE "${CMAKE_BINARY_DIR}/_deps/VirtualDisplayDriver-x86.Driver.Only.zip"
        CACHE FILEPATH "Location of the pinned Virtual Display Driver 25.7.23 release archive.")
set(_mtt_sha256 "e24210692b442b39af763536330ce78b423f19342b7a7792c26de3944e418b3a")
if(NOT EXISTS "${MTT_DRIVER_ARCHIVE}")
    set(_mtt_release "https://github.com/VirtualDrivers/Virtual-Display-Driver/releases/download/25.7.23")
    file(DOWNLOAD
            "${_mtt_release}/VirtualDisplayDriver-x86.Driver.Only.zip"
            "${MTT_DRIVER_ARCHIVE}" EXPECTED_HASH "SHA256=${_mtt_sha256}" TLS_VERIFY ON)
endif()
file(SHA256 "${MTT_DRIVER_ARCHIVE}" _mtt_actual)
if(NOT _mtt_actual STREQUAL _mtt_sha256)
    message(FATAL_ERROR "The Virtual Display Driver archive does not match the signed release.")
endif()
set(_mtt_payload "${CMAKE_BINARY_DIR}/_deps/mtt-25.7.23")
file(ARCHIVE_EXTRACT  # cmake-lint: disable=E1126
        INPUT "${MTT_DRIVER_ARCHIVE}" DESTINATION "${_mtt_payload}")
set(MTT_PAYLOAD_DIR "${_mtt_payload}/VirtualDisplayDriver")
set(MTT_LICENSE "${CMAKE_CURRENT_LIST_DIR}/MttVDD-LICENSE.txt")
install(FILES "${MTT_PAYLOAD_DIR}/MttVDD.inf" "${MTT_PAYLOAD_DIR}/MttVDD.dll"
        "${MTT_PAYLOAD_DIR}/mttvdd.cat" "${MTT_PAYLOAD_DIR}/vdd_settings.xml"
        DESTINATION "drivers/MttVDD" COMPONENT application)
install(FILES "${MTT_LICENSE}" DESTINATION "drivers/MttVDD" RENAME LICENSE.txt COMPONENT application)
install(TARGETS sunshine-mtt-setup RUNTIME DESTINATION "tools" COMPONENT application)

configure_file("${CMAKE_CURRENT_LIST_DIR}/wix_resources/super-screen-bundle.wxs.in"
        "${CMAKE_BINARY_DIR}/super-screen-bundle.wxs" @ONLY)
add_custom_target(super-screen-installer
        COMMENT "Package Sunshine and the signed x64 virtual display driver"
        COMMAND "${CMAKE_CPACK_COMMAND}" -G WIX -D CPACK_PACKAGE_FILE_NAME=Sunshine-SuperScreen
                -D "CPACK_PACKAGE_VERSION=${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}"
        COMMAND "${CMAKE_BINARY_DIR}/.wix/wix.exe" build -arch x64 -ext WixToolset.Bal.wixext
                -out "${CPACK_PACKAGE_DIRECTORY}/Sunshine-Windows-AMD64-SuperScreen-Setup.exe"
                "${CMAKE_BINARY_DIR}/super-screen-bundle.wxs"
        DEPENDS sunshine web-ui sunshine-mtt-setup audio-info dxgi-info sunshinesvc
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
        VERBATIM)

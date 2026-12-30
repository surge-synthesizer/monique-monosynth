# A basic installer setup.
#
# This cmake file introduces these targets
#  monique-staged:      moves all the built assets to a well named directory
#  monique-installer:   depends on monique-staged, builds an installer
#  monique-installer-package:   windows only, packages what is already staged

set(MONIQUE_PRODUCT_DIR ${CMAKE_BINARY_DIR}/monique_products)
file(MAKE_DIRECTORY ${MONIQUE_PRODUCT_DIR})

add_custom_target(monique-staged)
add_custom_target(monique-installer)

set(TARGET_BASE MoniqueMonosynth)

function(monique_package format)
    get_target_property(output_dir ${TARGET_BASE} RUNTIME_OUTPUT_DIRECTORY)

    if(TARGET ${TARGET_BASE}_${format})
        add_dependencies(monique-staged ${TARGET_BASE}_${format})
        add_custom_command(
                TARGET monique-staged
                POST_BUILD
                WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
                COMMAND echo "Installing ${output_dir}/${format} to ${MONIQUE_PRODUCT_DIR}"
                COMMAND ${CMAKE_COMMAND} -E copy_directory ${output_dir}/${format}/ ${MONIQUE_PRODUCT_DIR}/
        )
    endif()
endfunction()

monique_package(VST3)
monique_package(AU)
monique_package(CLAP)
monique_package(Standalone)

if (WIN32)
    message(STATUS "Including special windows cleanup installer stage")
    add_custom_command(TARGET monique-staged
            POST_BUILD
            WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
            COMMAND ${CMAKE_COMMAND} -E echo "Cleaning up windows goobits"
            COMMAND ${CMAKE_COMMAND} -E rm -f "${MONIQUE_PRODUCT_DIR}/${TARGET_BASE}.exp"
            COMMAND ${CMAKE_COMMAND} -E rm -f "${MONIQUE_PRODUCT_DIR}/${TARGET_BASE}.a64n.exp"
            COMMAND ${CMAKE_COMMAND} -E rm -f "${MONIQUE_PRODUCT_DIR}/${TARGET_BASE}.ilk"
            COMMAND ${CMAKE_COMMAND} -E rm -f "${MONIQUE_PRODUCT_DIR}/${TARGET_BASE}.lib"
            COMMAND ${CMAKE_COMMAND} -E rm -f "${MONIQUE_PRODUCT_DIR}/${TARGET_BASE}.pdb"
            )
endif ()

add_dependencies(monique-installer monique-staged)

set(MONIQUE_PACKAGE_TARGETS monique-installer)
if (WIN32)
    # monique-installer restages, which would overwrite the files ci has signed
    add_custom_target(monique-installer-package)
    list(APPEND MONIQUE_PACKAGE_TARGETS monique-installer-package)
endif ()

foreach (PKG ${MONIQUE_PACKAGE_TARGETS})
    add_custom_command(
            TARGET ${PKG}
            POST_BUILD
            WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
            COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/LICENSE-agpl3 ${MONIQUE_PRODUCT_DIR}/LICENSE
    )
endforeach ()

if (NOT DEFINED MONIQUE_BUILD_VERSION)
    string(TIMESTAMP MONIQUE_DATE "%Y-%m-%d")
    set(MONIQUE_BUILD_VERSION "${MONIQUE_DATE}-${GIT_COMMIT_HASH}")
endif()

message(STATUS "MONIQUE_BUILD_VERSION = ${MONIQUE_BUILD_VERSION}")

set(MONIQUE_BASE moniquemonosynth-${CMAKE_SYSTEM_NAME}${MONIQUE_EXTRA_ZIP_NAME}-${MONIQUE_BUILD_VERSION})
set(MONIQUE_ZIP ${MONIQUE_BASE}.zip)
message(STATUS "Zip File Name is ${MONIQUE_ZIP}")

if (APPLE)
    message(STATUS "Configuring for mac installer")
    add_custom_command(
            TARGET monique-installer
            POST_BUILD
            USES_TERMINAL
            WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
            COMMAND ${CMAKE_COMMAND} -E make_directory installer
            COMMAND ${CMAKE_SOURCE_DIR}/libs/sst/sst-plugininfra/scripts/installer_mac/make_installer.sh "MoniqueMonosynth" ${MONIQUE_PRODUCT_DIR} ${CMAKE_SOURCE_DIR}/resources/installer_mac ${CMAKE_BINARY_DIR}/installer "${MONIQUE_BUILD_VERSION}" "${CMAKE_SOURCE_DIR}/assets/installer"
    )
elseif (WIN32)
    message(STATUS "Configuring for win installer")
    foreach (PKG ${MONIQUE_PACKAGE_TARGETS})
        add_custom_command(
            TARGET ${PKG}
            POST_BUILD
            WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
            COMMAND ${CMAKE_COMMAND} -E make_directory installer
            COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/resources/installer/ZipReadmeWindows.txt ${MONIQUE_PRODUCT_DIR}/Readme.txt
            COMMAND ${CMAKE_COMMAND} -E rm -rf "${MONIQUE_PRODUCT_DIR}/Surge Synth Team"
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/installer/Surge Synth Team" "${MONIQUE_PRODUCT_DIR}/Surge Synth Team"
            COMMAND 7z a -r installer/${MONIQUE_ZIP} ${MONIQUE_PRODUCT_DIR}/
            COMMAND ${CMAKE_COMMAND} -E echo "ZIP Installer in: installer/${MONIQUE_ZIP}"
        )
        if (TARGET innosetup::compiler)
            add_dependencies(${PKG} innosetup::compiler)
            # the ID is what makes an upgrade replace older installs
            add_custom_command(
                    TARGET ${PKG}
                    POST_BUILD
                    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
                    COMMAND ${CMAKE_COMMAND} -E make_directory installer
                    COMMAND innosetup::compiler
                    /O"${CMAKE_BINARY_DIR}/installer" /F"${MONIQUE_BASE}" /DName="${TARGET_BASE}"
                    /DNameCondensed="${TARGET_BASE}" /DVersion="${GIT_COMMIT_HASH}"
                    /DID="8D0A95D4-10AB-4457-9366-9A86CF7A7B8F"
                    /DCLAP /DVST3 /DSA
                    /DIcon="${CMAKE_SOURCE_DIR}/resources/installer/logo.ico"
                    /DArch=$<TARGET_PROPERTY:innosetup::compiler,ARCH_ID>
                    /DLicense="${CMAKE_SOURCE_DIR}/LICENSE-agpl3"
                    /DStagedAssets="${MONIQUE_PRODUCT_DIR}"
                    /DData="${CMAKE_SOURCE_DIR}/assets/installer" "$<TARGET_PROPERTY:innosetup::compiler,INSTALL_SCRIPT>"
            )
        endif()
    endforeach ()
else ()
    message(STATUS "Basic Installer: Target is installer/${MONIQUE_ZIP}")
    add_custom_command(
            TARGET monique-installer
            POST_BUILD
            WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
            COMMAND ${CMAKE_COMMAND} -E make_directory installer
            COMMAND ${CMAKE_COMMAND} -E rm -rf "${MONIQUE_PRODUCT_DIR}/Surge Synth Team"
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/installer/Surge Synth Team" "${MONIQUE_PRODUCT_DIR}/Surge Synth Team"
            COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/resources/installer_linux/install-to-home.sh ${MONIQUE_PRODUCT_DIR}/
            COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/resources/installer/ZipReadmeLinux.txt ${MONIQUE_PRODUCT_DIR}/Readme.txt
            COMMAND ${CMAKE_COMMAND} -E tar cvf installer/${MONIQUE_ZIP} --format=zip ${MONIQUE_PRODUCT_DIR}/
            COMMAND ${CMAKE_COMMAND} -E echo "Installer in: installer/${MONIQUE_ZIP}")

    add_custom_command(
            TARGET monique-installer
            POST_BUILD
            WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
            USES_TERMINAL
            COMMAND ${CMAKE_COMMAND} -E env DEB_BASE_VERSION=${CMAKE_PROJECT_VERSION_MAJOR}.${CMAKE_PROJECT_VERSION_MINOR}.${CMAKE_PROJECT_VERSION_PATCH}
                scripts/installer_linux/make_deb.sh ${MONIQUE_PRODUCT_DIR} ${CMAKE_SOURCE_DIR} ${CMAKE_BINARY_DIR}/installer "${MONIQUE_BUILD_VERSION}" "${MONIQUE_EXTRA_ZIP_NAME}"
    )
endif ()

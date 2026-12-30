set(MONIQUE_RESOURCES "${CMAKE_SOURCE_DIR}/resources")

juce_add_binary_data(BinaryData SOURCES
    "${MONIQUE_RESOURCES}/files/A.zip"
    "${MONIQUE_RESOURCES}/files/DARK.mcol"
    "${MONIQUE_RESOURCES}/files/FACTORTY DEFAULT.mlprog"
    "${MONIQUE_RESOURCES}/files/Themes.zip"
    "${MONIQUE_RESOURCES}/fonts/SourceCodePro-Medium.otf"
    "${MONIQUE_RESOURCES}/fonts/lato/Lato-Semibold.ttf"
    "${MONIQUE_RESOURCES}/icon/monique_512x512.png"
    "${MONIQUE_RESOURCES}/icon/monique_desktop_icon_1024x1024.png"
)

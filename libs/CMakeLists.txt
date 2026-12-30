add_subdirectory(sst/sst-cmake)
set(CMAKE_MODULE_PATH "${CMAKE_MODULE_PATH}" PARENT_SCOPE)

add_subdirectory(JUCE EXCLUDE_FROM_ALL)
add_subdirectory(sst/sst-plugininfra EXCLUDE_FROM_ALL)
add_subdirectory(clap-juce-extensions EXCLUDE_FROM_ALL)

add_library(mts-client STATIC MTS-ESP/Client/libMTSClient.cpp)
target_include_directories(mts-client PUBLIC MTS-ESP/Client)
target_link_libraries(mts-client PRIVATE ${CMAKE_DL_LIBS})

add_library(catch2 INTERFACE)
target_include_directories(catch2 INTERFACE catch2/include)

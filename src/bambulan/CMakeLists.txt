# Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
# Bambu printer LAN protocol (decision record 0005): MQTT over TLS, FTPS upload, commands.
# Kept apart from the GUI so the command-line tool and the tests need nothing else.
cmake_minimum_required(VERSION 3.13)
project(bambulan)

add_library(bambulan STATIC
    Commands.cpp
    Commands.hpp
    Ftps.cpp
    Ftps.hpp
    Mqtt.cpp
    Mqtt.hpp
    Session.cpp
    Session.hpp
    Store.cpp
    Store.hpp
    Tls.cpp
    Tls.hpp
)
target_include_directories(bambulan PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_include_directories(bambulan SYSTEM PUBLIC ${CMAKE_SOURCE_DIR}/deps_src)
target_link_libraries(bambulan PUBLIC boost_headeronly libcurl OpenSSL::SSL OpenSSL::Crypto nlohmann_json)
if (WIN32)
    target_link_libraries(bambulan PUBLIC ws2_32 mswsock crypt32 advapi32 iphlpapi bcrypt)
    target_compile_definitions(bambulan PRIVATE -DBOOST_ALL_NO_LIB -DBOOST_USE_WINAPI_VERSION=0x602 -D_WIN32_WINNT=0x0602)
endif()

add_executable(slyce-bambu-lan tool/slyce_bambu_lan.cpp)
target_link_libraries(slyce-bambu-lan bambulan)
target_compile_definitions(slyce-bambu-lan PRIVATE "BAMBULAN_DEFAULT_CA=\"${CMAKE_SOURCE_DIR}/resources/cert/printer.cer\"")

cmake_minimum_required(VERSION 3.16)
project(open5gs-nwdaf VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ─── Find dependencies ─────────────────────────────────────────────────────
find_package(CURL REQUIRED)
find_package(Threads REQUIRED)
# Note: libcurl on this system is built with nghttp2 support internally.
# CURLOPT_HTTP_VERSION_2_PRIOR_KNOWLEDGE is available via curl/curl.h — no
# separate nghttp2 link required.

# ─── Sources ───────────────────────────────────────────────────────────────
set(SOURCES
    src/main.cpp
    src/data_collector.cpp
    src/analytics_engine.cpp
    src/nrf_client.cpp
    src/notifier.cpp
    src/mongo_store.cpp
    src/sbi_server.cpp
)

# ─── Binary ────────────────────────────────────────────────────────────────
add_executable(open5gs-nwdafd ${SOURCES})

target_include_directories(open5gs-nwdafd PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CURL_INCLUDE_DIRS}
)

target_link_libraries(open5gs-nwdafd PRIVATE
    ${CURL_LIBRARIES}
    Threads::Threads
)

target_compile_options(open5gs-nwdafd PRIVATE
    -Wall -Wextra -O2
)

# ─── Install ───────────────────────────────────────────────────────────────
install(TARGETS open5gs-nwdafd DESTINATION /usr/local/bin)
install(FILES config/nwdaf.conf DESTINATION /etc/open5gs-nwdaf)
install(FILES systemd/open5gs-nwdaf.service DESTINATION /etc/systemd/system)

message(STATUS "open5gs-nwdaf ${PROJECT_VERSION} — build type: ${CMAKE_BUILD_TYPE}")

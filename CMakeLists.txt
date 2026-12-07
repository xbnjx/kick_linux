cmake_minimum_required(VERSION 3.16)

if(DEFINED ENV{VITASDK} AND NOT KICK_LINUX)
  if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  endif()
  project(kick_vita C)
  include("${VITASDK}/share/vita.cmake" REQUIRED)
else()
  project(kick_linux C)
endif()

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -std=gnu11")

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  option(KICK_32BIT "Build 32-bit x86 binary (-m32)" OFF)
  if(KICK_32BIT)
    add_compile_options(-m32)
    add_link_options(-m32)
  endif()
endif()

set(KICK_COMMON_SOURCES
  src/main.c
  src/log.c
  src/store.c
  src/kick/kick_api.c
  src/kick/kick_auth.c
  src/media/remote_stream.c
  src/media/hls.c
  src/ui/ui.c
  src/ui/touch.c
  src/ui/text_input.c
  src/ui/thumbs.c
  src/ui/rows_view.c
  src/ui/list_screen.c
  src/ui/channel_screen.c
  src/ui/player_screen.c
  src/ui/player_quality_switch.c
  src/ui/login_screen.c
  src/ui/qrcodegen.c
  src/ui/log_screen.c
  src/ui/strings.c
  src/ui/strings_table.c
  src/ui/kick_i18n.c
  src/ui/strings_es.c
  src/ui/strings_en.c
  src/ui/strings_pt.c
  src/ui/strings_de.c
  src/ui/strings_it.c
  src/ui/strings_fr.c
)

add_library(kick_jansson STATIC
  external/jansson/dump.c external/jansson/error.c external/jansson/hashtable.c
  external/jansson/hashtable_seed.c external/jansson/load.c
  external/jansson/memory.c external/jansson/pack_unpack.c
  external/jansson/strbuffer.c external/jansson/strconv.c
  external/jansson/utf.c external/jansson/value.c external/jansson/version.c)
target_include_directories(kick_jansson PUBLIC external/jansson)
target_compile_definitions(kick_jansson PRIVATE HAVE_CONFIG_H)
target_compile_options(kick_jansson PRIVATE $<$<CONFIG:Release>:-O2> -Wno-format-truncation)

file(GLOB WEBP_SRC
  external/webp/src/dec/*.c
  external/webp/src/dsp/*.c
  external/webp/src/utils/*.c
)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  list(FILTER WEBP_SRC EXCLUDE REGEX "(_sse|_msa|_mips)")
else()
  list(FILTER WEBP_SRC EXCLUDE REGEX "(_msa|_mips)")
endif()
add_library(kick_webp STATIC ${WEBP_SRC})
target_include_directories(kick_webp PUBLIC external/webp external/webp/src)
target_compile_definitions(kick_webp PRIVATE WEBP_EXTERN=extern)
target_compile_options(kick_webp PRIVATE $<$<CONFIG:Release>:-O2>)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_executable(kick-linux
    ${KICK_COMMON_SOURCES}
    src/platform/linux/platform_linux.c
    src/platform/linux/vita_https_linux.c
    src/net/http_linux.c
    src/media/linux_decoder.c
  )

  if(KICK_32BIT)
    set(KICK_DEPS_ARCH "x86")
  else()
    set(KICK_DEPS_ARCH "x86_64")
  endif()
  set(KICK_DEPS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/deps/${KICK_DEPS_ARCH}")
  set(KICK_USE_BUNDLED_DEPS OFF)
  if(EXISTS "${KICK_DEPS_DIR}/include" AND EXISTS "${KICK_DEPS_DIR}/lib/libSDL2-2.0.so.0"
     AND EXISTS "${KICK_DEPS_DIR}/lib/libfreetype.so.6" AND EXISTS "${KICK_DEPS_DIR}/lib/libcurl.so.4")
    set(KICK_USE_BUNDLED_DEPS ON)
    message(STATUS "Using bundled ${KICK_DEPS_ARCH} dependencies from ${KICK_DEPS_DIR}")
  endif()

  if(KICK_USE_BUNDLED_DEPS)
    target_include_directories(kick-linux BEFORE PRIVATE
      ${KICK_DEPS_DIR}/include
      ${KICK_DEPS_DIR}/include/freetype2
      ${KICK_DEPS_DIR}/include/SDL2
    )
    target_link_directories(kick-linux BEFORE PRIVATE ${KICK_DEPS_DIR}/lib)
    target_link_options(kick-linux PRIVATE -Wl,-rpath-link,${KICK_DEPS_DIR}/lib -Wl,--allow-shlib-undefined)
    set_target_properties(kick-linux PROPERTIES
      BUILD_RPATH "${KICK_DEPS_DIR}/lib"
      INSTALL_RPATH "\$ORIGIN/lib:\$ORIGIN/../lib/kick-linux/lib"
    )
    set(KICK_SDL2_LIB "${KICK_DEPS_DIR}/lib/libSDL2-2.0.so.0")
    set(KICK_FT_LIB "${KICK_DEPS_DIR}/lib/libfreetype.so.6")
    set(KICK_CURL_LIB "${KICK_DEPS_DIR}/lib/libcurl.so.4")
  else()
    if(KICK_32BIT)
      target_include_directories(kick-linux BEFORE PRIVATE /usr/include/i386-linux-gnu)
      if(NOT EXISTS "/usr/include/i386-linux-gnu/curl/curl.h" AND EXISTS "/usr/include/x86_64-linux-gnu/curl/curl.h")
        target_compile_options(kick-linux PRIVATE -idirafter /usr/include/x86_64-linux-gnu)
      endif()
    endif()
    set(KICK_SDL2_LIB SDL2)
    set(KICK_FT_LIB freetype)
    set(KICK_CURL_LIB curl)
    if(KICK_32BIT AND NOT EXISTS "/usr/lib/i386-linux-gnu/libcurl.so" AND EXISTS "/usr/lib/i386-linux-gnu/libcurl.so.4")
      set(KICK_CURL_LIB /usr/lib/i386-linux-gnu/libcurl.so.4)
    endif()
  endif()

  target_include_directories(kick-linux PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/linux/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/external/webp/src
    /usr/include/freetype2
    /usr/include/SDL2
  )

  target_compile_options(kick-linux PRIVATE
    -ffunction-sections -fdata-sections
    $<$<CONFIG:Release>:-O2>
  )
  target_link_options(kick-linux PRIVATE -Wl,--gc-sections)

  target_link_libraries(kick-linux PRIVATE
    kick_jansson
    kick_webp
    ${KICK_SDL2_LIB}
    ${KICK_FT_LIB}
    ${KICK_CURL_LIB}
    dl
    pthread
    m
  )

  install(TARGETS kick-linux RUNTIME DESTINATION bin)
  install(DIRECTORY assets DESTINATION share/kick-linux)
  install(FILES LICENSE THIRD_PARTY_NOTICES.md DESTINATION share/doc/kick-linux)
  install(FILES packaging/kick-linux.desktop DESTINATION share/applications)
  install(FILES assets/icons/kick-linux.png DESTINATION share/icons/hicolor/256x256/apps RENAME kick-linux.png)
endif()

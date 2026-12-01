FetchContent_Declare(lua
    URL "https://www.lua.org/ftp/lua-5.4.9.tar.gz"
    URL_HASH SHA256=2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE)
FetchContent_MakeAvailable(lua)
set(lua_source "${lua_SOURCE_DIR}/src")
set(lua_files lapi lauxlib lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes
    lparser lstring ltable ltm lundump lvm lzio)
list(TRANSFORM lua_files PREPEND "${lua_source}/")
list(TRANSFORM lua_files APPEND ".c")
add_library(firstframe_lua STATIC ${lua_files})
target_include_directories(firstframe_lua PUBLIC "${lua_source}")
set_target_properties(firstframe_lua PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
set_source_files_properties("${lua_source}/lvm.c" PROPERTIES COMPILE_DEFINITIONS "strcoll=strcmp")
target_sources(firstframe_lua PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/engine/simulation/lua_seed.c")
if(UNIX)
    target_link_libraries(firstframe_lua PRIVATE m)
endif()

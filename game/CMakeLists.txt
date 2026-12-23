# Ricochet's client and server libraries, and the menu.

cmake_minimum_required(VERSION 3.5)
project(ricochet-vr C CXX)

set(XASH_SDK ${CMAKE_CURRENT_SOURCE_DIR}/../3rdparty/xash3d-fwgs)
set(GAME_DIR ricochet)
set(CLIENT_INSTALL_DIR cl_dlls)
include(cmake/LibraryNaming.cmake)

if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
option(BUILD_MENU "Build the menu library" ON)

set(R ${CMAKE_CURRENT_SOURCE_DIR}/ricochet)

add_library(ricochet_flags INTERFACE)
# Valve's own warnings and permissiveness. The char type is signed on their
# platforms and unsigned on ARM, and some of the code checks this for NULL.
target_compile_options(ricochet_flags INTERFACE
	-fPIC -w -fno-strict-aliasing -fvisibility=hidden
	-fsigned-char -fno-delete-null-pointer-checks
	$<$<COMPILE_LANGUAGE:CXX>:-std=gnu++11>
	$<$<COMPILE_LANGUAGE:CXX>:-fpermissive>
	$<$<COMPILE_LANGUAGE:CXX>:-fno-gnu-unique>)
target_compile_definitions(ricochet_flags INTERFACE
	NDEBUG POSIX _POSIX LINUX _LINUX GNUC HL1 QUIVER QUAKE2 VALVE_DLL
	stricmp=strcasecmp _strnicmp=strncasecmp strnicmp=strncasecmp
	_snprintf=snprintf _vsnprintf=vsnprintf _alloca=alloca)

file(GLOB SERVER_SRC ${R}/dlls/*.cpp ${R}/dlls/wpn_shared/*.cpp)
list(APPEND SERVER_SRC
	${R}/pm_shared/pm_shared.c ${R}/pm_shared/pm_math.c ${R}/pm_shared/pm_debug.c
	game_shared/voice_gamemgr.cpp)
# In the tree, but not in Valve's makefile
foreach(unused AI_BaseNPC_Schedule)
	list(REMOVE_ITEM SERVER_SRC ${R}/dlls/${unused}.cpp)
endforeach()

add_library(ricochet SHARED ${SERVER_SRC})
target_include_directories(ricochet PRIVATE
	${R}/dlls engine common ${R}/pm_shared game_shared public)
target_link_libraries(ricochet PRIVATE ricochet_flags m dl -Wl,--no-undefined)
set_target_postfix(ricochet)

file(GLOB CLIENT_SRC ${R}/cl_dll/*.cpp ${R}/cl_dll/hl/*.cpp)
list(APPEND CLIENT_SRC
	${R}/dlls/wpn_shared/disc_weapon_disc.cpp
	${R}/pm_shared/pm_shared.c ${R}/pm_shared/pm_math.c ${R}/pm_shared/pm_debug.c
	common/parsemsg.cpp public/interface.cpp)

add_library(client SHARED ${CLIENT_SRC})
target_compile_definitions(client PRIVATE CLIENT_DLL CLIENT_WEAPONS
	_snwprintf=swprintf DISABLE_JUMP_ORIGIN DISABLE_VEC_ORIGIN _MAX_PATH=PATH_MAX)
target_include_directories(client PRIVATE
	${R}/cl_dll ${R}/dlls engine public common game_shared ${R}/pm_shared)
target_link_libraries(client PRIVATE ricochet_flags m dl -Wl,--no-undefined)
set_target_postfix(client)

if(BUILD_MENU)
	set(MAINUI_USE_STB ON CACHE BOOL "" FORCE)
	add_subdirectory(../3rdparty/mainui_cpp mainui)
endif()

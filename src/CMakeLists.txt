cmake_minimum_required(VERSION 3.22)
project(engine)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include (${CMAKE_CURRENT_SOURCE_DIR}/../tools/cmake/utils.cmake)

#add_compile_options(-fno-exceptions)

set(BUILD_SHARED_LIBS OFF)

#### system
message("SYSTEM_NAME: ${CMAKE_SYSTEM_NAME}")

option(USE_GLFW "Use glfw window" OFF)
option(VULKAN_AVAILABLE OFF)
option(OPENGL_AVAILABLE OFF)

if (CMAKE_SYSTEM_NAME STREQUAL "Windows")
	add_definitions(-DENGINE_PLATFORM_WINDOWS)
    add_definitions(-DVK_USE_PLATFORM_WIN32_KHR=1)
    add_definitions(-DGLFW_EXPOSE_NATIVE_WIN32)
	add_definitions(-DNOMINMAX)
	add_definitions(-DGLFW_AVAILABLE)
	add_definitions(-DVULKAN_AVAILABLE)
	set(USE_GLFW ON)
	set(VULKAN_AVAILABLE ON)
elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")
	add_definitions(-DENGINE_PLATFORM_LINUX)
	add_definitions(-DVK_USE_PLATFORM_XCB_KHR=1)
	add_definitions(-DGLFW_EXPOSE_NATIVE_X11)
#	add_definitions(-DVK_USE_PLATFORM_XLIB_KHR=1)
#	add_definitions(-DVK_USE_PLATFORM_WAYLAND_KHR=1)

	add_definitions(-DGLFW_AVAILABLE)
	add_definitions(-DVULKAN_AVAILABLE)
	add_definitions(-DOPENGL_AVAILABLE)

	set(USE_GLFW ON)
	set(VULKAN_AVAILABLE ON)
	set(OPENGL_AVAILABLE ON)
else()
	set(USE_GLFW OFF)
	set(VULKAN_AVAILABLE OFF)
	set(OPENGL_AVAILABLE OFF)
endif()

if (NOT (CMAKE_SYSTEM_NAME STREQUAL "Windows"))
	set(CMAKE_CXX_FLAGS_DEBUG "-g")
	set(CMAKE_CXX_FLAGS_RELEASE "-O3")
	message("engine cmake flags (debug+release) configured")
endif()

if (MSVC)
#	add_compile_options("$<$<C_COMPILER_ID:MSVC>:/utf-8>")
#	add_compile_options("$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")
	string(FIND "${CMAKE_CXX_FLAGS}" "/utf-8" _utf8_pos)
	if (_utf8_pos EQUAL -1)
		set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /utf-8")
		set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} /utf-8")
	endif()
endif()

#### flags
add_compile_definitions(
	$<$<CONFIG:Debug>:_DEBUG>
	$<$<CONFIG:Debug>:CHECK_MEMORY_LEAKS>
	$<$<NOT:$<CONFIG:Debug>>:NDEBUG>
)

#### sources
set(ENGINE_SRC_DIRS)
set(ENGINE_HEADERS)
set(ENGINE_SOURCES)

set(
	ENGINE_SRC_DIRS ${ENGINE_SRC_DIRS}
	
	allocators
	common
	core
	device

	ecs

	file
	graphics
	graphics/render
	graphics/render/rhi/common
	graphics/render/features
	graphics/ui
	graphics/ui/utils
	graphics/scene
	graphics/scene/animation
	graphics/scene/animation/action
	graphics/scene/animation/mesh
	graphics/scene/animation/texture
	graphics/scene/objects
	graphics/texture
	graphics/mesh
	graphics/common
	graphics/debug
	graphics/utils
	input
	log
	math

	network
	physics

	stl

	threads
	threads/thread_pool

	utils
	utils/parsers
	utils/profile

	../3rd_party/imgui # use as static_lib?

	tests
)

if (OPENGL_AVAILABLE)
	set(
		ENGINE_SRC_DIRS ${ENGINE_SRC_DIRS}
		graphics/render/rhi/opengl
	)
endif()

if (VULKAN_AVAILABLE)
	set(
		ENGINE_SRC_DIRS ${ENGINE_SRC_DIRS}
		graphics/render/rhi/vulkan
	)

	# for spirv-reflect
	set(
		ENGINE_HEADERS ${ENGINE_HEADERS}
		${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/SPIRV-Reflect/spirv_reflect.h
	)
	set(
		ENGINE_SOURCES ${ENGINE_SOURCES}
		${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/SPIRV-Reflect/spirv_reflect.c
	)
endif()

if (USE_GLFW)
	set(
		ENGINE_SRC_DIRS ${ENGINE_SRC_DIRS}
		device/glfw
	)
else()
	message(FATAL_ERROR "no set correct platform directory!")
endif()

#### для каждого заданного пути
foreach (DIR ${ENGINE_SRC_DIRS})
	message("DIR:" ${DIR})

	# собираем список файлов (не рекурсивно, не GLOB_RECURSE !)
	# можно еще обобщить, задавая список нужных расширений

	file(GLOB
		HEADERS
		${CMAKE_CURRENT_SOURCE_DIR}/${DIR}/*.h
		${CMAKE_CURRENT_SOURCE_DIR}/${DIR}/*.hpp
	)

	file(GLOB
		SOURCES
		${CMAKE_CURRENT_SOURCE_DIR}/${DIR}/*.c
		${CMAKE_CURRENT_SOURCE_DIR}/${DIR}/*.cpp
	)

	list(APPEND ENGINE_HEADERS ${HEADERS})
	list(APPEND ENGINE_SOURCES ${SOURCES})

endforeach(DIR)

list(REMOVE_DUPLICATES ENGINE_HEADERS)
list(REMOVE_DUPLICATES ENGINE_SOURCES)
#######

#### fix paths for windows
if (CMAKE_SYSTEM_NAME STREQUAL "Windows")
	foreach (source IN LISTS ENGINE_SOURCES)
		get_filename_component(source_path "${source}" PATH)
		string(REPLACE "/" "\\" source_path_msvc "${source_path}")
		string(REPLACE ${CMAKE_CURRENT_SOURCE_DIR}/ "Engine/" source_path_msvc "${source_path}")
		source_group("${source_path_msvc}" FILES "${source}")
	endforeach()

	foreach (source IN LISTS ENGINE_HEADERS)
		get_filename_component(source_path "${source}" PATH)
		string(REPLACE "/" "\\" source_path_msvc "${source_path}")
		string(REPLACE ${CMAKE_CURRENT_SOURCE_DIR}/ "Engine/" source_path_msvc "${source_path}")
		source_group("${source_path_msvc}" FILES "${source}")
	endforeach()
endif()
#######

add_library(
	${PROJECT_NAME}
	STATIC
	${ENGINE_SOURCES}
	${ENGINE_HEADERS}
)

if (MSVC)
	target_compile_definitions(${PROJECT_NAME} PRIVATE EASTL_EXCEPTIONS=0)
	target_compile_options(${PROJECT_NAME} PRIVATE /bigobj)
else()
	target_compile_options(${PROJECT_NAME} PRIVATE -fno-exceptions)
endif()

# if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
# 	target_compile_options(${PROJECT_NAME} PRIVATE -mavx2)
# endif()

target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/)

if (VULKAN_AVAILABLE) #### vulkan lib
	#find_package(Vulkan REQUIRED)

	if (NOT DEFINED ENV{VULKAN_SDK})
		message(FATAL_ERROR "VULKAN_SDK environment variable is not set. Install the Vulkan SDK.")
	endif()

	if (CMAKE_SYSTEM_NAME STREQUAL "Windows")
		message(STATUS "VULKAN_SDK = '$ENV{VULKAN_SDK}'")
		set(
			USED_FRAMEWORKS
			general $ENV{VULKAN_SDK}/Lib/vulkan-1.lib
		)
		target_include_directories(${PROJECT_NAME} PUBLIC "$ENV{VULKAN_SDK}/Include")
	elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")
		set(
			USED_FRAMEWORKS
			#Vulkan::Vulkan
			general $ENV{VULKAN_SDK}/lib/libvulkan.so
		)
		target_include_directories(${PROJECT_NAME} PUBLIC $ENV{VULKAN_SDK}/include)
	endif()

	target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/vma/include)
	target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/SPIRV-Reflect)
endif()

#### 3rd_party libraries

# meshoptimizer
message("meshoptimizer library begin")
add_3rdparty_project (${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/meshoptimizer ${CMAKE_BINARY_DIR}/3rd_party/meshoptimizer)
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/meshoptimizer/src)

set(
	USED_FRAMEWORKS ${USED_FRAMEWORKS}
	meshoptimizer
	)
message("meshoptimizer library end")

# ktx
message("ktx library begin")
set(KTX_FEATURE_TOOLS OFF CACHE BOOL "Build KTX tools" FORCE)
set(KTX_FEATURE_TESTS OFF CACHE BOOL "Build KTX tests" FORCE)
set(KTX_FEATURE_STATIC_LIBRARY ON CACHE BOOL "Build KTX static library" FORCE)
set(KTX_FEATURE_KTX2 ON CACHE BOOL "Enable KTX2 support" FORCE)
add_3rdparty_project (${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/KTX-Software ${CMAKE_BINARY_DIR}/3rd_party/KTX-Software)
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/KTX-Software/include)
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/KTX-Software/lib)
set(
	USED_FRAMEWORKS ${USED_FRAMEWORKS}
	ktx
	)
message("ktx library end")

## freetype library
#message("freetype library begin")
#add_3rdparty_project (${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/freetype ${CMAKE_BINARY_DIR}/3rd_party/freetype)
#target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/freetype/include)
# set(
# 	USED_FRAMEWORKS ${USED_FRAMEWORKS}
# 	freetype
# 	)
#message("freetype library end")

# glaze json library
message("glaze library begin")
add_3rdparty_project(${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/glaze ${CMAKE_BINARY_DIR}/3rd_party/glaze)
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/glaze/include)

set(
	USED_FRAMEWORKS ${USED_FRAMEWORKS}
	glaze_glaze
	)
message("glaze library end")

# sail
message("sail library begin")
set(BUILD_SHARED_LIBS OFF)
set(SAIL_THIRD_PARTY_CODECS_PATH OFF)

add_3rdparty_project(${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/sail ${CMAKE_BINARY_DIR}/3rd_party/sail)
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/sail/src)
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/sail/src/bindings)
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_BINARY_DIR}/3rd_party/sail/include)

set(
	USED_FRAMEWORKS ${USED_FRAMEWORKS}
	sail-c++
	)
#target_compile_options(sail-c++ PRIVATE -fexceptions)
message("sail library end")

# curl
message("curl library begin")
add_3rdparty_project (${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/curl ${CMAKE_BINARY_DIR}/3rd_party/curl)
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/curl/include)
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_BINARY_DIR}/3rd_party/curl/include/curl)
set(
	USED_FRAMEWORKS ${USED_FRAMEWORKS}
	libcurl
	)
message("curl library end")

# zlib
message("zlib library begin")
add_3rdparty_project (${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/zlib ${CMAKE_BINARY_DIR}/3rd_party/zlib)
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/zlib)
set(
	USED_FRAMEWORKS ${USED_FRAMEWORKS}
	zlibstatic
	)
message("zlib library end")

# earcut
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/earcut/include/mapbox)

# eastl
message("eastl library begin")
add_3rdparty_project (${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/eastl ${CMAKE_BINARY_DIR}/3rd_party/eastl)
target_compile_definitions(EASTL PRIVATE EASTL_EXCEPTIONS=0)
if (NOT MSVC)
	target_compile_options(EASTL PRIVATE -fno-exceptions)
endif()

target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/eastl/include)
set(
	USED_FRAMEWORKS ${USED_FRAMEWORKS}
	EASTL
	)
message("eastl library end")

# glm
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/glm)

# bc7enc
message("bc7enc library begin")
add_3rdparty_project(${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/bc7enc ${CMAKE_BINARY_DIR}/3rd_party/bc7enc)
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/bc7enc)
set(
	USED_FRAMEWORKS ${USED_FRAMEWORKS}
	bc7enc_lib
)
message("bc7enc library end")

#JoltPhysics
message("JoltPhysics library begin")

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)        # ensure static library build
set(TARGET_UNIT_TESTS OFF CACHE BOOL "" FORCE)        # disable unit tests
set(TARGET_HELLO_WORLD OFF CACHE BOOL "" FORCE)       # disable HelloWorld
set(TARGET_PERFORMANCE_TEST OFF CACHE BOOL "" FORCE)  # disable benchmarks
set(TARGET_SAMPLES OFF CACHE BOOL "" FORCE)           # disable samples (require Vulkan SDK)
set(TARGET_VIEWER OFF CACHE BOOL "" FORCE)            # disable viewer

# useful engine options (optional):
set(CPP_RTTI_ENABLED OFF CACHE BOOL "" FORCE)         # enable if your project uses RTTI (dynamic_cast/typeid)
set(CPP_EXCEPTIONS_ENABLED OFF CACHE BOOL "" FORCE)   # exceptions are disabled by default in Jolt
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE) # OFF = /MD (CMake default), ON = /MT

add_3rdparty_project(${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/JoltPhysics/Build ${CMAKE_BINARY_DIR}/3rd_party/JoltPhysics)
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/JoltPhysics/Jolt)
set(
	USED_FRAMEWORKS ${USED_FRAMEWORKS}
	Jolt
)
message("JoltPhysics library end")

# stb_image (fallback-декодер JPEG/PNG, чтобы не тянуть libjpeg/libpng для sail)
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/stb)

#imgui
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/imgui)

if (USE_GLFW)
	# glfw library
	message("glfw library begin")
	add_3rdparty_project(${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/glfw ${CMAKE_BINARY_DIR}/3rd_party/glfw)
	target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/glfw/include)
	
	set(
		USED_FRAMEWORKS ${USED_FRAMEWORKS}
		glfw
	)
	message("glfw library end")
endif()

# link libraries
target_link_libraries (
	${PROJECT_NAME}
	${USED_FRAMEWORKS}
)

message(STATUS "!!!!!engine generate success!!!!!")

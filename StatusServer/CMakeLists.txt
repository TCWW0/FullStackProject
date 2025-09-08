cmake_minimum_required(VERSION 3.15)
project(StatusServer
    VERSION 0.1.0
    DESCRIPTION "Distributed System Status Server"
    LANGUAGES CXX
)

# ============================= 基础配置 =============================
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_DEBUG_POSTFIX "-d")

# 启用IDE文件夹支持
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# 平台特定设置
if(WIN32)
    add_compile_definitions(
        _WIN32_WINNT=0x0A00
        NOMINMAX
        WIN32_LEAN_AND_MEAN
    )
elseif(UNIX)
    add_compile_definitions(
        _POSIX_C_SOURCE=200809L
    )
endif()

# ============================= 核心依赖配置 =============================
# 定义项目所需的核心依赖
set(CORE_DEPENDENCIES
    Boost  # 将包含asio
    gRPC
    protobuf
    redis++
)

# 设置全局依赖列表
set(GLOBAL_DEPENDENCIES "")

# Boost配置 (重点包含asio)
find_package(Boost 1.70 REQUIRED COMPONENTS system uuid filesystem)
add_library(global_Boost INTERFACE)
target_link_libraries(global_Boost INTERFACE 
    Boost::boost  # Header-only libraries
    Boost::system
    Boost::filesystem
)
list(APPEND GLOBAL_DEPENDENCIES global_Boost)

# gRPC配置
find_package(gRPC CONFIG REQUIRED)
add_library(global_gRPC INTERFACE)
target_link_libraries(global_gRPC INTERFACE 
    gRPC::grpc++ 
    gRPC::grpc++_reflection
)
list(APPEND GLOBAL_DEPENDENCIES global_gRPC)

# Protobuf配置
find_package(Protobuf CONFIG REQUIRED)
add_library(global_protobuf INTERFACE)
target_link_libraries(global_protobuf INTERFACE protobuf::libprotobuf)
list(APPEND GLOBAL_DEPENDENCIES global_protobuf)

# Redis++ 配置
find_package(redis++ CONFIG REQUIRED)
add_library(global_redis++ INTERFACE)
target_link_libraries(global_redis++ INTERFACE redis++::redis++)
list(APPEND GLOBAL_DEPENDENCIES global_redis++)

# ============================= Protobuf/gRPC自动生成 =============================
file(GLOB PROTO_FILES "proto/*.proto")
if(PROTO_FILES)
    # 确保protoc可用
    if(TARGET protobuf::protoc)
        set(PROTOC_EXECUTABLE $<TARGET_FILE:protobuf::protoc>)
    else()
        find_program(PROTOC_EXECUTABLE protoc)
        if(NOT PROTOC_EXECUTABLE)
            message(FATAL_ERROR "Protoc compiler not found!")
        endif()
    endif()
    
    # 确保gRPC插件可用
    if(TARGET gRPC::grpc_cpp_plugin)
        set(GRPC_CPP_PLUGIN $<TARGET_FILE:gRPC::grpc_cpp_plugin>)
    else()
        find_program(GRPC_CPP_PLUGIN grpc_cpp_plugin)
        if(NOT GRPC_CPP_PLUGIN)
            message(FATAL_ERROR "gRPC C++ plugin not found!")
        endif()
    endif()
    
    # 设置生成目录
    set(PROTO_GEN_DIR ${CMAKE_BINARY_DIR}/proto)
    file(MAKE_DIRECTORY ${PROTO_GEN_DIR})

    # 定义变量收集所有生成的文件
    set(ALL_PROTO_SRCS "")
    set(ALL_PROTO_HDRS "")
    
    # 为每个proto文件生成代码
    foreach(PROTO_FILE ${PROTO_FILES})
        get_filename_component(PROTO_ABS_PATH ${PROTO_FILE} ABSOLUTE)
        get_filename_component(PROTO_NAME ${PROTO_FILE} NAME_WE)
        
        set(PROTO_SRCS 
            "${PROTO_GEN_DIR}/${PROTO_NAME}.pb.cc"
            "${PROTO_GEN_DIR}/${PROTO_NAME}.grpc.pb.cc"
        )
        set(PROTO_HDRS 
            "${PROTO_GEN_DIR}/${PROTO_NAME}.pb.h"
            "${PROTO_GEN_DIR}/${PROTO_NAME}.grpc.pb.h"
        )

        # 收集所有生成的文件
        list(APPEND ALL_PROTO_SRCS ${PROTO_SRCS})
        list(APPEND ALL_PROTO_HDRS ${PROTO_HDRS})
        
        add_custom_command(
            OUTPUT ${PROTO_SRCS} ${PROTO_HDRS}
            COMMAND ${PROTOC_EXECUTABLE}
            ARGS --grpc_out=generate_mock_code=true:${PROTO_GEN_DIR}
                 --cpp_out=${PROTO_GEN_DIR}
                 --plugin=protoc-gen-grpc=${GRPC_CPP_PLUGIN}
                 -I ${CMAKE_SOURCE_DIR}/proto
                 ${PROTO_ABS_PATH}
            DEPENDS ${PROTO_ABS_PATH}
            COMMENT "Generating sources for ${PROTO_NAME}.proto"
        )
        
        # 添加文件分组（在 IDE 中显示）
        source_group("Generated\\\\Protobuf" FILES ${PROTO_SRCS} ${PROTO_HDRS})
    endforeach()

    # 添加生成目录到全局包含路径
    include_directories(${PROTO_GEN_DIR})
    message(STATUS "Added protobuf/gRPC generated code directory: ${PROTO_GEN_DIR}")
endif()

# ============================= 模块自动发现 =============================
# 设置模块依赖关系（手动指定）
set(MODULE_DEPENDENCIES
    "Global:Utils"
    "Service:Global"   # Service 依赖 Utils
    #"${PROJECT_NAME}:Service"  # 添加主服务器对Service模块的依赖   
)

# 模块配置函数（修复头文件包含问题）
function(configure_module MODULE_PATH)
    get_filename_component(MODULE_NAME ${MODULE_PATH} NAME)
    message(STATUS "Configuring module: ${MODULE_NAME}")
    
    # 智能文件收集（修复：递归查找头文件）
    file(GLOB_RECURSE SOURCES 
        "${MODULE_PATH}/src/*.cpp"
        "${MODULE_PATH}/src/*.cc"
    )
    
    file(GLOB_RECURSE HEADERS 
        "${MODULE_PATH}/include/*.h"
        "${MODULE_PATH}/include/*.hpp"
        "${MODULE_PATH}/inlcude/*.h"    # 修复拼写错误 inlcude -> include
        "${MODULE_PATH}/inlcude/*.hpp"  # 同时保留可能的错误路径
    )
    
    # 添加模块公共头文件目录
    set(MODULE_PUBLIC_INCLUDES
        "${MODULE_PATH}/include"
        "${MODULE_PATH}/inlcude"  # 兼容可能的错误路径
    )
    
    if(NOT SOURCES)
        message(WARNING "Module ${MODULE_NAME} has no source files - creating interface library")
        add_library(${MODULE_NAME} INTERFACE)
        # 即使没有源文件，也要添加包含目录
        target_include_directories(${MODULE_NAME} INTERFACE ${MODULE_PUBLIC_INCLUDES})
    else()
        # 创建静态库
        add_library(${MODULE_NAME} STATIC ${SOURCES} ${HEADERS})
        
        # 包含目录（修复：添加模块自身的包含路径）
        target_include_directories(${MODULE_NAME} PUBLIC
            ${MODULE_PUBLIC_INCLUDES}  # 模块自身的头文件目录
            ${PROTO_GEN_DIR}           # Protobuf 生成目录
            ${CMAKE_SOURCE_DIR}/include # 全局包含目录
            ${CMAKE_SOURCE_DIR}/modules
        )
        
        # 链接核心依赖
        target_link_libraries(${MODULE_NAME} PUBLIC ${GLOBAL_DEPENDENCIES})

        if(TARGET proto_gen)
            add_dependencies(${MODULE_NAME} proto_gen)
        endif()
    endif()
    
    # IDE组织
    set_target_properties(${MODULE_NAME} PROPERTIES
        FOLDER "modules/${MODULE_NAME}"
    )
    
    # 源文件分组
    if(SOURCES OR HEADERS)
        source_group(TREE ${MODULE_PATH} FILES ${SOURCES} ${HEADERS})
    endif()
    
    # 返回模块目标
    set(MODULE_TARGET ${MODULE_NAME} PARENT_SCOPE)
endfunction()

# 自动发现所有模块
file(GLOB MODULE_DIRS 
    LIST_DIRECTORIES true
    "${CMAKE_SOURCE_DIR}/modules/*"
)

set(ALL_MODULES "")
foreach(MODULE_DIR ${MODULE_DIRS})
    if(IS_DIRECTORY "${MODULE_DIR}")
        configure_module("${MODULE_DIR}")
        list(APPEND ALL_MODULES ${MODULE_TARGET})
    endif()
endforeach()

# 添加模块间依赖关系
foreach(DEP_STR ${MODULE_DEPENDENCIES})
    # 解析依赖关系 (格式: "依赖者:被依赖者")
    string(REPLACE ":" ";" DEP_LIST ${DEP_STR})
    list(GET DEP_LIST 0 DEPENDER)
    list(GET DEP_LIST 1 DEPENDEE)
    
    if(TARGET ${DEPENDER} AND TARGET ${DEPENDEE})
        message(STATUS "Adding dependency: ${DEPENDER} -> ${DEPENDEE}")
        target_link_libraries(${DEPENDER} PUBLIC ${DEPENDEE})
        
        # 添加包含目录传递
        get_target_property(DEPENDEE_INCLUDES ${DEPENDEE} INTERFACE_INCLUDE_DIRECTORIES)
        if(DEPENDEE_INCLUDES)
            target_include_directories(${DEPENDER} PUBLIC ${DEPENDEE_INCLUDES})
        endif()
    else()
        message(WARNING "Cannot add dependency ${DEPENDER} -> ${DEPENDEE}: target not found")
    endif()
endforeach()

# ============================= 依赖可视化 =============================
option(GENERATE_DEPENDENCY_GRAPH "Generate project dependency graph" ON)

if(GENERATE_DEPENDENCY_GRAPH)
    # 查找 Graphviz
    find_program(GRAPHVIZ_DOT_EXECUTABLE dot)
    
    if(GRAPHVIZ_DOT_EXECUTABLE)
        message(STATUS "Found Graphviz: ${GRAPHVIZ_DOT_EXECUTABLE}")
        
        # 创建输出目录
        set(GRAPHVIZ_OUTPUT_DIR "${CMAKE_BINARY_DIR}/dependency_graph")
        file(MAKE_DIRECTORY "${GRAPHVIZ_OUTPUT_DIR}")
        
        # 设置依赖图文件名（使用正斜杠确保跨平台兼容）
        set(DOT_FILE "${GRAPHVIZ_OUTPUT_DIR}/dependencies.dot")
        set(PNG_FILE "${GRAPHVIZ_OUTPUT_DIR}/dependencies.png")
        
        # 使用 CMake 原生路径格式（正斜杠）
        message(STATUS "DOT file path: ${DOT_FILE}")
        message(STATUS "PNG file path: ${PNG_FILE}")
        
        # 生成依赖图命令（分步执行确保文件存在）
        add_custom_command(
            OUTPUT ${PNG_FILE}
            # 第一步：生成 DOT 文件
            COMMAND ${CMAKE_COMMAND} 
                -D "PROJECT_NAME=${PROJECT_NAME}"
                -D "MODULE_DEPENDENCIES=${MODULE_DEPENDENCIES}"
                -D "ALL_MODULES=${ALL_MODULES}"
                -D "DOT_FILE=${DOT_FILE}"
                -P "${CMAKE_CURRENT_LIST_DIR}/generate_dependencies.cmake"
            # 第二步：生成 PNG 文件
            COMMAND ${GRAPHVIZ_DOT_EXECUTABLE} 
                -Tpng "${DOT_FILE}" 
                -o "${PNG_FILE}"
            # 显式声明依赖
            DEPENDS "${CMAKE_CURRENT_LIST_DIR}/generate_dependencies.cmake"
            COMMENT "Generating dependency graph: ${PNG_FILE}"
            VERBATIM
            WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        )
        
        # 添加自定义目标
        #add_custom_target(dependency_graph ALL
        #    DEPENDS ${PNG_FILE}
        #    COMMENT "Dependency graph generated at: ${PNG_FILE}"
        #)
        
        message(STATUS "Dependency graph will be generated at: ${PNG_FILE}")
    else()
        message(STATUS "Graphviz not found - install Graphviz to generate dependency graphs")
    endif()
endif()

# ============================= 主服务器配置 =============================
add_executable(${PROJECT_NAME}
    src/StatusServer.cpp
    ${ALL_PROTO_SRCS}
)

# 添加依赖关系
if(TARGET proto_gen)
    add_dependencies(${PROJECT_NAME} proto_gen)
endif()

# 包含目录（添加全局包含路径）
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_SOURCE_DIR}/include  # 全局头文件目录
    ${PROTO_GEN_DIR}             # Protobuf 生成目录
)

# 链接依赖
target_link_libraries(${PROJECT_NAME} PRIVATE
    Service  Utils
    ${ALL_MODULE_TARGETS}
    ${GLOBAL_DEPENDENCIES}
)

# 添加生成的头文件（为了在IDE中显示）
target_sources(${PROJECT_NAME} PRIVATE ${ALL_PROTO_HDRS})

# 系统库链接 (Windows)
if(WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        ws2_32
        crypt32
    )
endif()

# ============================= 配置文件处理 =============================
# 自动复制配置文件
if(EXISTS "${CMAKE_SOURCE_DIR}/config")
    file(GLOB CONFIG_FILES "config/*.ini" "config/*.json")

    # 仅添加到自定义目标（不在主目标中重复添加）
    add_custom_target(config_files SOURCES ${CONFIG_FILES})
    set_target_properties(config_files PROPERTIES
        FOLDER "Config"
    )

    # 优化源分组命名
    source_group("Configuration" FILES ${CONFIG_FILES})

    foreach(CONFIG_FILE ${CONFIG_FILES})
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_FILE_DIR:${PROJECT_NAME}>/config"
            COMMAND ${CMAKE_COMMAND} -E copy
                "${CONFIG_FILE}"
                "$<TARGET_FILE_DIR:${PROJECT_NAME}>/config/"
            COMMENT "Copying ${CONFIG_FILE} to output"
        )
    endforeach()
endif()

# ============================= 状态报告 =============================
message(STATUS "==============================================")
message(STATUS "  Project: ${PROJECT_NAME} v${PROJECT_VERSION}")
message(STATUS "  Modules: ${ALL_MODULE_TARGETS}")
message(STATUS "  Generated code: ${PROTO_GEN_DIR}")
message(STATUS "  Boost version: ${Boost_VERSION}")
message(STATUS "  gRPC found: ${gRPC_FOUND}")
message(STATUS "==============================================")
cmake_minimum_required(VERSION 3.15)

# ============================= 智能环境检测 =============================
# 自动检测Vcpkg工具链
if(DEFINED ENV{VCPKG_ROOT} AND NOT CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake"
        CACHE STRING "Vcpkg toolchain file")
    message(STATUS "Using Vcpkg toolchain: ${CMAKE_TOOLCHAIN_FILE}")
endif()

# 自动检测Conan包管理器
if(NOT CMAKE_TOOLCHAIN_FILE AND EXISTS "${CMAKE_SOURCE_DIR}/conanfile.txt")
    find_program(CONAN_CMD conan)
    if(CONAN_CMD)
        message(STATUS "Found Conan: ${CONAN_CMD}")
        set(CONAN_PROFILE "default")
        if(WIN32)
            set(CONAN_PROFILE "windows")
        elseif(UNIX)
            set(CONAN_PROFILE "linux")
        endif()
        
        # 自动安装依赖
        execute_process(COMMAND ${CONAN_CMD} install ${CMAKE_SOURCE_DIR} 
            --profile=${CONAN_PROFILE}
            --build=missing
            WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
    endif()
endif()

project(GateServer
    VERSION 0.1.0
    DESCRIPTION "Distributed Chat System Gateway Server"
    LANGUAGES CXX
)

# 在 project() 后添加
if(POLICY CMP0167)
    cmake_policy(SET CMP0167 OLD)
endif()

# ============================= 基础配置 =============================
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_DEBUG_POSTFIX "-d")  # 调试库后缀

# 启用文件夹支持（IDE组织）
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# 平台特定设置
if(WIN32)
    add_compile_definitions(
        _WIN32_WINNT=0x0A00  # Windows 10
        NOMINMAX
        WIN32_LEAN_AND_MEAN
    )
    set(PLATFORM_WINDOWS ON)
elseif(UNIX)
    add_compile_definitions(
        _POSIX_C_SOURCE=200809L
    )
    set(PLATFORM_LINUX ON)
endif()

# ============================= 智能依赖管理 =============================
# 核心依赖列表（移除了特殊处理的依赖）
set(CORE_DEPENDENCIES
    jsoncpp
    redis++
    openssl
    zlib
)

# 设置全局依赖列表
set(GLOBAL_DEPENDENCIES "")

# 单独处理 Boost
if(NOT TARGET Boost::system)
    find_package(Boost CONFIG QUIET)
    if(TARGET Boost::system)
        message(STATUS "Boost found via CONFIG")
    else()
        find_package(Boost REQUIRED COMPONENTS system filesystem url)
    endif()
endif()

if(NOT TARGET global_Boost)
    add_library(global_Boost INTERFACE)
    if(TARGET Boost::system)
        target_link_libraries(global_Boost INTERFACE 
            Boost::system 
            Boost::filesystem
            Boost::url
        )
    else()
        target_include_directories(global_Boost INTERFACE ${Boost_INCLUDE_DIRS})
        target_link_libraries(global_Boost INTERFACE ${Boost_LIBRARIES})
    endif()
    list(APPEND GLOBAL_DEPENDENCIES global_Boost)
    message(STATUS "Loaded dependency: Boost")
endif()

# 单独处理 gRPC
if(NOT TARGET global_gRPC)
    find_package(gRPC CONFIG QUIET)
    if(TARGET gRPC::grpc++)
        message(STATUS "gRPC found via CONFIG")
        add_library(global_gRPC INTERFACE)
        target_link_libraries(global_gRPC INTERFACE 
            gRPC::grpc++ 
            gRPC::grpc++_reflection
        )
    else()
        # 回退到模块模式
        find_package(gRPC MODULE REQUIRED)
        add_library(global_gRPC INTERFACE)
        target_include_directories(global_gRPC INTERFACE ${gRPC_INCLUDE_DIRS})
        target_link_libraries(global_gRPC INTERFACE ${gRPC_LIBRARIES})
    endif()
    list(APPEND GLOBAL_DEPENDENCIES global_gRPC)
    message(STATUS "Loaded dependency: gRPC")
endif()

# 单独处理 Protobuf
if(NOT TARGET global_protobuf)
    # 优先使用CONFIG模式
    find_package(protobuf CONFIG QUIET)
    if(TARGET protobuf::libprotobuf)
        message(STATUS "Protobuf found via CONFIG")
        add_library(global_protobuf INTERFACE)
        target_link_libraries(global_protobuf INTERFACE protobuf::libprotobuf)
    else()
        # 回退到MODULE模式
        find_package(protobuf REQUIRED MODULE)
        add_library(global_protobuf INTERFACE)
        if(Protobuf_INCLUDE_DIRS)
            target_include_directories(global_protobuf INTERFACE ${Protobuf_INCLUDE_DIRS})
        endif()
        if(Protobuf_LIBRARIES)
            target_link_libraries(global_protobuf INTERFACE ${Protobuf_LIBRARIES})
        endif()
    endif()
    list(APPEND GLOBAL_DEPENDENCIES global_protobuf)
    message(STATUS "Loaded dependency: protobuf")
endif()

# ===== 自定义 MySQL Connector 配置 =====
set(MYSQL_CONNECTOR_CUSTOM_DIR "E:/C++Tool/MySQL")

# 检查路径是否存在
if(NOT EXISTS ${MYSQL_CONNECTOR_CUSTOM_DIR})
    message(FATAL_ERROR "Custom MySQL Connector directory not found: ${MYSQL_CONNECTOR_CUSTOM_DIR}")
endif()

# 设置包含路径和库路径（DEBUG版本）
set(MYSQL_CONNECTOR_INCLUDE_DIR "${MYSQL_CONNECTOR_CUSTOM_DIR}/include")
set(MYSQL_CONNECTOR_LIB_DIR "${MYSQL_CONNECTOR_CUSTOM_DIR}/lib64/debug/vs14")

# 添加包含目录
include_directories(${MYSQL_CONNECTOR_INCLUDE_DIR})

# 添加库目录
link_directories(${MYSQL_CONNECTOR_LIB_DIR})

# 创建接口目标
add_library(mysqlcppconn_custom INTERFACE)

# 链接所有必要的 MySQL 库（DEBUG版本）
target_link_libraries(mysqlcppconn_custom INTERFACE
    mysqlcppconn
    mysqlcppconnx
)

# 添加 Windows 系统库
if(WIN32)
    target_link_libraries(mysqlcppconn_custom INTERFACE
        ws2_32
        crypt32
        secur32
        bcrypt
    )
endif()

# 添加到全局依赖列表
list(APPEND GLOBAL_DEPENDENCIES mysqlcppconn_custom)
message(STATUS "Using custom MySQL Connector (DEBUG) from: ${MYSQL_CONNECTOR_CUSTOM_DIR}")

# 智能依赖加载函数（用于其他依赖）
function(load_dependency DEP_NAME)
    # 特别处理 jsoncpp
    if(${DEP_NAME} STREQUAL "jsoncpp")
        # 尝试 CONFIG 模式
        find_package(JsonCpp CONFIG QUIET)
        
        if(TARGET JsonCpp::JsonCpp)
            message(STATUS "Found JsonCpp via CONFIG")
            add_library(global_${DEP_NAME} INTERFACE)
            target_link_libraries(global_${DEP_NAME} INTERFACE JsonCpp::JsonCpp)
        else()
            # 回退到 MODULE 模式
            find_package(JsonCpp MODULE REQUIRED)
            add_library(global_${DEP_NAME} INTERFACE)
            
            if(JsonCpp_INCLUDE_DIRS)
                target_include_directories(global_${DEP_NAME} INTERFACE ${JsonCpp_INCLUDE_DIRS})
            endif()
            
            if(JsonCpp_LIBRARIES)
                target_link_libraries(global_${DEP_NAME} INTERFACE ${JsonCpp_LIBRARIES})
            endif()
        endif()
        
        message(STATUS "Loaded dependency: ${DEP_NAME}")
        list(APPEND GLOBAL_DEPENDENCIES global_${DEP_NAME})
        set(GLOBAL_DEPENDENCIES ${GLOBAL_DEPENDENCIES} PARENT_SCOPE)
        return()
    endif()

    # 尝试CONFIG模式
    find_package(${DEP_NAME} CONFIG QUIET)
    
    # 如果CONFIG模式失败，尝试MODULE模式
    if(NOT ${DEP_NAME}_FOUND AND NOT TARGET ${DEP_NAME}::${DEP_NAME})
        find_package(${DEP_NAME} MODULE REQUIRED)
    endif()
    
    # 创建统一接口目标
    if(NOT TARGET global_${DEP_NAME})
        add_library(global_${DEP_NAME} INTERFACE)
        
        if(TARGET ${DEP_NAME}::${DEP_NAME})
            target_link_libraries(global_${DEP_NAME} INTERFACE ${DEP_NAME}::${DEP_NAME})
        elseif(${DEP_NAME}_FOUND)
            if(${DEP_NAME}_INCLUDE_DIRS)
                target_include_directories(global_${DEP_NAME} INTERFACE ${${DEP_NAME}_INCLUDE_DIRS})
            endif()
            if(${DEP_NAME}_LIBRARIES)
                target_link_libraries(global_${DEP_NAME} INTERFACE ${${DEP_NAME}_LIBRARIES})
            endif()
        endif()
        
        message(STATUS "Loaded dependency: ${DEP_NAME}")
    endif()
    
    list(APPEND GLOBAL_DEPENDENCIES global_${DEP_NAME})
    set(GLOBAL_DEPENDENCIES ${GLOBAL_DEPENDENCIES} PARENT_SCOPE)
endfunction()

# 加载所有核心依赖
foreach(DEP ${CORE_DEPENDENCIES})
    load_dependency(${DEP})
endforeach()

# ==============自动处理Protobuf文件===================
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
    
    # 添加自定义目标
    #add_custom_target(proto_gen ALL
    #    COMMENT "Generating gRPC/Protobuf sources"
    #)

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
    "Utils:Global"    # Utils 依赖 Global
    "Service:Utils"   # Service 依赖 Utils
    "Net:Service"     #Net依赖Service
)

# 模块配置函数
function(configure_module MODULE_PATH)
    get_filename_component(MODULE_NAME ${MODULE_PATH} NAME)
    message(STATUS "Configuring module: ${MODULE_NAME}")
    
    # 智能文件收集
    file(GLOB_RECURSE SOURCES 
        "${MODULE_PATH}/src/*.cpp"
        "${MODULE_PATH}/src/*.cc"
    )
    
    file(GLOB_RECURSE HEADERS 
        "${MODULE_PATH}/include/*.h"
        "${MODULE_PATH}/include/*.hpp"
    )
    
    if(NOT SOURCES)
        message(WARNING "Module ${MODULE_NAME} has no source files - creating interface library")
        add_library(${MODULE_NAME} INTERFACE)
    else()
        # 创建静态库
        add_library(${MODULE_NAME} STATIC ${SOURCES} ${HEADERS})
        
        # 包含目录
        target_include_directories(${MODULE_NAME} PUBLIC
            "${MODULE_PATH}/include"
            ${PROTO_GEN_DIR}
        )
        
        # 链接核心依赖
        target_link_libraries(${MODULE_NAME} PUBLIC ${GLOBAL_DEPENDENCIES})

        if(TARGET proto_gen)
            add_dependencies(${MODULE_NAME} proto_gen)
            message(STATUS "Added proto_gen dependency to ${MODULE_NAME}")
        endif()
    endif()
    
    # IDE组织
    set_target_properties(${MODULE_NAME} PROPERTIES
        FOLDER "modules/${MODULE_NAME}"
        VERSION ${PROJECT_VERSION}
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
        add_custom_target(dependency_graph ALL
            DEPENDS ${PNG_FILE}
            COMMENT "Dependency graph generated at: ${PNG_FILE}"
        )
        
        message(STATUS "Dependency graph will be generated at: ${PNG_FILE}")
    else()
        message(STATUS "Graphviz not found - install Graphviz to generate dependency graphs")
    endif()
endif()

# ============================= 主服务器配置 =============================
# 可执行文件
add_executable(${PROJECT_NAME} 
    src/main.cpp
    ${ALL_PROTO_SRCS}
)

# 添加依赖关系
if(TARGET proto_gen)
    add_dependencies(${PROJECT_NAME} proto_gen)
endif()

# 包含目录
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${PROTO_GEN_DIR}  # 确保包含生成目录
)

# 添加生成的头文件（为了在IDE中显示）
target_sources(${PROJECT_NAME} PRIVATE ${ALL_PROTO_HDRS})

# 链接所有模块
target_link_libraries(${PROJECT_NAME} PRIVATE
    ${ALL_MODULES}
    ${GLOBAL_DEPENDENCIES}
)

# 添加必要的系统库（Windows 特定）
if(WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        ws2_32.lib
        crypt32.lib
        secur32.lib
        bcrypt.lib
    )
endif()

# IDE组织
set_target_properties(${PROJECT_NAME} PROPERTIES
    FOLDER "servers"
    OUTPUT_NAME "gate-server"
)

# 复制 DLL 文件到输出目录
if(WIN32)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy
            "${MYSQL_CONNECTOR_CUSTOM_DIR}/lib64/debug/mysqlcppconn-10-vs14.dll"
            $<TARGET_FILE_DIR:${PROJECT_NAME}>
        COMMAND ${CMAKE_COMMAND} -E copy
            "${MYSQL_CONNECTOR_CUSTOM_DIR}/lib64/debug/mysqlcppconnx-2-vs14.dll"
            $<TARGET_FILE_DIR:${PROJECT_NAME}>
        COMMENT "Copying MySQL DLLs to output directory"
    )
endif()

# ============================= DTO 智能扫描 =============================
if(TARGET Service)
    # 定义 DTO 文件路径
    set(DTO_DIR "${CMAKE_SOURCE_DIR}/modules/Service/DTOs")
    
    if(EXISTS ${DTO_DIR})
        # 递归获取所有 DTO 头文件
        file(GLOB_RECURSE DTO_FILES 
            "${DTO_DIR}/*.h"
            "${DTO_DIR}/*.hpp"
        )
        
        if(DTO_FILES)
            # 将 DTO 文件添加到 Service 模块
            target_sources(Service PRIVATE ${DTO_FILES})
            
            # 添加包含目录（确保路径正确）
            target_include_directories(Service PUBLIC
                ${DTO_DIR}
            )
            
            # 计算相对路径用于分组
            file(RELATIVE_PATH DTO_REL_PATH 
                "${CMAKE_SOURCE_DIR}/modules/Service" 
                ${DTO_DIR}
            )
            
            # 创建精确的分组路径
            set(DTO_GROUP_PATH "${DTO_REL_PATH}")
            
            # 修正源分组路径 - 使用精确的相对路径
            source_group("${DTO_GROUP_PATH}" 
                FILES ${DTO_FILES}
            )
            
            message(STATUS "DTO files added to Service module in group: ${DTO_GROUP_PATH}")
        else()
            message(WARNING "No DTO files found in: ${DTO_DIR}")
        endif()
    else()
        message(WARNING "DTO directory not found: ${DTO_DIR}")
    endif()
else()
    message(WARNING "Service target missing - skipping DTO files")
endif()

# ============================= 智能文件操作 =============================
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

# ============================= 高级特性 =============================
# 单元测试集成 (CTest)
if(BUILD_TESTING)
    enable_testing()
    file(GLOB_RECURSE TEST_SOURCES "tests/*.cpp")
    if(TEST_SOURCES)
        add_executable(${PROJECT_NAME}-tests ${TEST_SOURCES})
        target_link_libraries(${PROJECT_NAME}-tests PRIVATE ${ALL_MODULES} ${GLOBAL_DEPENDENCIES})
        add_test(NAME ${PROJECT_NAME}-tests COMMAND ${PROJECT_NAME}-tests)
        set_target_properties(${PROJECT_NAME}-tests PROPERTIES FOLDER "tests")
    endif()
endif()

# 安装规则
install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION bin
    BUNDLE DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
)

install(DIRECTORY config/ DESTINATION etc/${PROJECT_NAME})

# 包信息生成
include(CMakePackageConfigHelpers)
write_basic_package_version_file(
    ${CMAKE_BINARY_DIR}/${PROJECT_NAME}ConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY AnyNewerVersion
)

# ============================= 状态报告 =============================
message(STATUS "==============================================")
message(STATUS "  Project: ${PROJECT_NAME} v${PROJECT_VERSION}")
message(STATUS "  Modules: ${ALL_MODULES}")
message(STATUS "  Platform: ${CMAKE_SYSTEM_NAME}")
message(STATUS "  Generator: ${CMAKE_GENERATOR}")
message(STATUS "  Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "  Install prefix: ${CMAKE_INSTALL_PREFIX}")
message(STATUS "  Global dependencies: ${GLOBAL_DEPENDENCIES}")
message(STATUS "==============================================")
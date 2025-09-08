# generate_dependencies.cmake
# 确保 DOT_FILE 变量已定义
if(NOT DEFINED DOT_FILE)
    message(FATAL_ERROR "DOT_FILE is not defined!")
endif()

# 输出调试信息
message(STATUS "Generating DOT file: ${DOT_FILE}")
message(STATUS "Project: ${PROJECT_NAME}")
message(STATUS "Modules: ${ALL_MODULES}")

# 确保输出目录存在
get_filename_component(DOT_DIR "${DOT_FILE}" DIRECTORY)
if(NOT EXISTS "${DOT_DIR}")
    file(MAKE_DIRECTORY "${DOT_DIR}")
endif()

# 转义函数：处理特殊字符
function(escape_dot_string INPUT OUTPUT)
    string(REPLACE "\"" "\\\"" ESCAPED "${INPUT}")
    string(REPLACE "(" "\\(" ESCAPED "${ESCAPED}")
    string(REPLACE ")" "\\)" ESCAPED "${ESCAPED}")
    set(${OUTPUT} "${ESCAPED}" PARENT_SCOPE)
endfunction()

# 创建基础图结构
file(WRITE "${DOT_FILE}" "digraph {\n")
file(APPEND "${DOT_FILE}" "  rankdir=LR;\n")
file(APPEND "${DOT_FILE}" "  node [shape=box];\n\n")

# 添加主程序节点
escape_dot_string("${PROJECT_NAME}" ESCAPED_PROJECT_NAME)
if(ESCAPED_PROJECT_NAME)
    file(APPEND "${DOT_FILE}" "  \"${ESCAPED_PROJECT_NAME}\" [label=\"${PROJECT_NAME} (exe)\"];\n\n")
endif()

# 添加模块依赖关系
foreach(DEP_STR ${MODULE_DEPENDENCIES})
    string(REPLACE ":" ";" DEP_LIST ${DEP_STR})
    list(GET DEP_LIST 0 DEPENDER)
    list(GET DEP_LIST 1 DEPENDEE)
    
    escape_dot_string("${DEPENDER}" ESCAPED_DEPENDER)
    escape_dot_string("${DEPENDEE}" ESCAPED_DEPENDEE)
    
    if(ESCAPED_DEPENDER AND ESCAPED_DEPENDEE)
        file(APPEND "${DOT_FILE}" "  \"${ESCAPED_DEPENDER}\" -> \"${ESCAPED_DEPENDEE}\";\n")
    endif()
endforeach()

file(APPEND "${DOT_FILE}" "\n")

# 添加模块到主程序的依赖
foreach(MODULE ${ALL_MODULES})
    escape_dot_string("${MODULE}" ESCAPED_MODULE)
    if(ESCAPED_MODULE AND ESCAPED_PROJECT_NAME)
        file(APPEND "${DOT_FILE}" "  \"${ESCAPED_MODULE}\" -> \"${ESCAPED_PROJECT_NAME}\";\n")
    endif()
endforeach()

file(APPEND "${DOT_FILE}" "\n")

# 添加全局依赖节点
file(APPEND "${DOT_FILE}" "  \"Global_Dependencies\" [shape=ellipse, label=\"Global Dependencies\"];\n")
if(ESCAPED_PROJECT_NAME)
    file(APPEND "${DOT_FILE}" "  \"Global_Dependencies\" -> \"${ESCAPED_PROJECT_NAME}\" [style=dashed];\n")
endif()

# 结束图
file(APPEND "${DOT_FILE}" "}\n")

# 验证文件生成
if(NOT EXISTS "${DOT_FILE}")
    message(FATAL_ERROR "Failed to generate DOT file: ${DOT_FILE}")
else()
    file(READ "${DOT_FILE}" DOT_CONTENT)
    message(STATUS "Generated DOT content:\n${DOT_CONTENT}")
endif()
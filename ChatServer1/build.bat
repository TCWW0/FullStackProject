@echo off
setlocal

REM 设置构建目录
set BUILD_DIR=build

REM 设置构建类型（Debug / Release），默认 Debug
set BUILD_TYPE=%1
if "%BUILD_TYPE%"=="" (
    set BUILD_TYPE=Debug
)

REM 设置 vcpkg toolchain 路径
set VCPKG_TOOLCHAIN=E:/vcpkg/scripts/buildsystems/vcpkg.cmake

REM 创建构建目录（如果不存在）
if not exist %BUILD_DIR% (
    mkdir %BUILD_DIR%
)

REM 进入构建目录
cd %BUILD_DIR%

REM 配置 CMake，带上 vcpkg toolchain
cmake .. -G "Visual Studio 17 2022" -A x64 ^
    -DCMAKE_TOOLCHAIN_FILE=%VCPKG_TOOLCHAIN% ^
    -DCMAKE_BUILD_TYPE=%BUILD_TYPE%

REM 构建项目
cmake --build . --config %BUILD_TYPE%

cd ..
endlocal

pause
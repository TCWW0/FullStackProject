@echo off
setlocal

REM 构建配置（Debug / Release），默认 Debug
set BUILD_TYPE=%1
if "%BUILD_TYPE%"=="" (
    set BUILD_TYPE=Debug
)

REM 构建目录
set BUILD_DIR=build

REM vcpkg 工具链路径
set VCPKG_TOOLCHAIN=E:/vcpkg/scripts/buildsystems/vcpkg.cmake

REM 清理旧的构建目录
echo [Rebuild] Removing old build directory: %BUILD_DIR%
rmdir /s /q %BUILD_DIR%

REM 重新创建构建目录
mkdir %BUILD_DIR%
cd %BUILD_DIR%

REM 重新配置 CMake，使用 VS2022 + vcpkg toolchain
cmake .. -G "Visual Studio 17 2022" -A x64 ^
    -DCMAKE_TOOLCHAIN_FILE=%VCPKG_TOOLCHAIN% ^
    -DCMAKE_BUILD_TYPE=%BUILD_TYPE%

REM 构建项目
cmake --build . --config %BUILD_TYPE%

cd ..
endlocal

pause
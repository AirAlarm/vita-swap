cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
endif()

project(vitaswap_diag C)
include("${VITASDK}/share/vita.cmake" REQUIRED)

set(SQLITE_INCLUDE "" CACHE PATH "folder with sqlite3.h")
set(COMMON "${VITASDK}/share/gcc-arm-vita-eabi/samples/common")

add_executable(vitaswap_diag main.c report.c memvfs.c "${COMMON}/debugScreen.c")
target_include_directories(vitaswap_diag PRIVATE "${SQLITE_INCLUDE}" "${COMMON}")
target_compile_options(vitaswap_diag PRIVATE -std=gnu11 -O2 -Wall -Wextra)
# reads ur0:shell/db/app.db
vita_create_self(eboot.bin vitaswap_diag UNSAFE)
target_link_libraries(vitaswap_diag
  SceCtrl_stub SceDisplay_stub SceIofilemgr_stub SceKernelModulemgr_stub SceLibKernel_stub
  SceProcessmgr_stub SceRegistryMgr_stub SceRtc_stub SceSqlite_stub SceSysmem_stub
  SceSysmodule_stub SceKernelThreadMgr_stub)

vita_create_vpk(VitaSwapDiag.vpk VSWP00001 eboot.bin VERSION 01.02 NAME "VitaSwap Diagnostic")

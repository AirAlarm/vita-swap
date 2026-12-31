cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
endif()

project(vitaswap C)
include("${VITASDK}/share/vita.cmake" REQUIRED)

# sqlite3.h only: the code is the console's own SQLite, through SceSqlite_stub
set(SQLITE_INCLUDE "" CACHE PATH "folder with sqlite3.h")
set(LAYOUT "${CMAKE_CURRENT_SOURCE_DIR}/../layout")
set(DIAG "${CMAKE_CURRENT_SOURCE_DIR}/../diag")
set(ASSETS "${CMAKE_CURRENT_SOURCE_DIR}/assets")

# the boot plugin: no C library in the kernel
add_executable(vitaswap_boot boot.c)
target_compile_options(vitaswap_boot PRIVATE -std=gnu11 -O2 -Wall -Wextra -fno-builtin -fno-tree-loop-distribute-patterns)
target_link_options(vitaswap_boot PRIVATE -nostdlib)
target_link_libraries(vitaswap_boot SceIofilemgrForDriver_stub SceThreadmgrForDriver_stub)
vita_create_self(vitaswap.skprx vitaswap_boot CONFIG "${CMAKE_CURRENT_SOURCE_DIR}/exports.yml" UNSAFE)

add_executable(vitaswap_probe probe.c)
target_compile_options(vitaswap_probe PRIVATE -std=gnu11 -O2 -Wall -Wextra -fno-builtin)
target_link_options(vitaswap_probe PRIVATE -nostdlib)
target_link_libraries(vitaswap_probe SceAppMgr_stub SceIofilemgr_stub SceKernelThreadMgr_stub SceLibKernel_stub)
vita_create_self(vitaswap.suprx vitaswap_probe CONFIG "${CMAKE_CURRENT_SOURCE_DIR}/probe.yml" UNSAFE)

add_executable(vitaswap_app main.c config.c probe_install.c ui.c "${LAYOUT}/layout.c" "${LAYOUT}/memdb.c"
  "${DIAG}/report.c" "${DIAG}/memvfs.c")
target_include_directories(vitaswap_app PRIVATE "${LAYOUT}" "${DIAG}" "${SQLITE_INCLUDE}")
target_compile_options(vitaswap_app PRIVATE -std=gnu11 -O2 -Wall -Wextra)
# room for vita-elf-create's own data after the code; the pictures and fonts fill the default gap
target_link_options(vitaswap_app PRIVATE -Wl,--defsym=__sce_headroom=0x10000)
target_link_libraries(vitaswap_app
  SceCtrl_stub SceDisplay_stub SceIofilemgr_stub SceKernelModulemgr_stub SceLibKernel_stub
  ScePower_stub SceProcessmgr_stub SceRegistryMgr_stub SceRtc_stub SceSqlite_stub
  SceSysmem_stub SceSysmodule_stub SceKernelThreadMgr_stub m)

# UNSAFE: ur0:shell is closed to a normal application
vita_create_self(eboot.bin vitaswap_app UNSAFE)
vita_create_vpk(VitaSwap.vpk VSWP00002 eboot.bin VERSION 00.20 NAME "VitaSwap"
  FILE "${CMAKE_CURRENT_BINARY_DIR}/vitaswap.skprx" vitaswap.skprx
       "${CMAKE_CURRENT_BINARY_DIR}/vitaswap.suprx" vitaswap.suprx
       "${ASSETS}/OFL.txt" OFL.txt
       "${ASSETS}/sce_sys/icon0.png" sce_sys/icon0.png
       "${ASSETS}/sce_sys/livearea/contents/bg.png" sce_sys/livearea/contents/bg.png
       "${ASSETS}/sce_sys/livearea/contents/startup.png" sce_sys/livearea/contents/startup.png
       "${ASSETS}/sce_sys/livearea/contents/template.xml" sce_sys/livearea/contents/template.xml)

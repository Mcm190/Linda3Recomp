# Windows x86_64 programs made on Linux with llvm-mingw (tools/fetch.sh llvm-mingw).
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(mingw "${CMAKE_CURRENT_LIST_DIR}/../build/llvm-mingw")
set(CMAKE_C_COMPILER "${mingw}/bin/x86_64-w64-mingw32-clang")
set(CMAKE_CXX_COMPILER "${mingw}/bin/x86_64-w64-mingw32-clang++")
set(CMAKE_RC_COMPILER "${mingw}/bin/x86_64-w64-mingw32-windres")
set(CMAKE_AR "${mingw}/bin/llvm-ar" CACHE FILEPATH "")
set(CMAKE_RANLIB "${mingw}/bin/llvm-ranlib" CACHE FILEPATH "")
set(CMAKE_FIND_ROOT_PATH "${mingw}/x86_64-w64-mingw32" "${CMAKE_CURRENT_LIST_DIR}/../build/zlib-windows")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(CMAKE_CXX_FLAGS_INIT "-include cstdlib -include exception -include system_error -include algorithm")  # which PSXRecomp forgets in a few files
set(CMAKE_DLLTOOL "${mingw}/bin/llvm-dlltool" CACHE FILEPATH "")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")  # no DLLs beside the programs

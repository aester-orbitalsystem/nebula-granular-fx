# Builds the Windows plugin on Linux with clang-cl. Get the Microsoft libraries with xwin first:
#   xwin --accept-license --arch x86_64 splat --output /path/to/winsdk
# then configure with -DCMAKE_TOOLCHAIN_FILE=cmake/windows-from-linux.cmake -DNEBULA_WINSDK=/path/to/winsdk
#
# JUCE spells a few library names with capitals that Linux treats as different files, so link them:
#   cd /path/to/winsdk/sdk/lib/um/x86_64
#   for n in DbgHelp Dwrite D2d1 DComp; do ln -s "$(ls | grep -i "^$n.lib$" | head -1)" "$n.lib"; done
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)
# xwin leaves out the debug libraries, so test the compiler in Release.
set(CMAKE_TRY_COMPILE_CONFIGURATION Release)
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES NEBULA_WINSDK)

find_program(CLANG_CL NAMES clang-cl clang-cl-20 clang-cl-19 clang-cl-18 REQUIRED)
set(CMAKE_C_COMPILER ${CLANG_CL})
set(CMAKE_CXX_COMPILER ${CLANG_CL})
set(CMAKE_LINKER lld-link)
set(CMAKE_AR llvm-lib)
set(CMAKE_RC_COMPILER llvm-rc)
set(CMAKE_MT llvm-mt)
set(CMAKE_C_COMPILER_TARGET x86_64-pc-windows-msvc)
set(CMAKE_CXX_COMPILER_TARGET x86_64-pc-windows-msvc)

set(includes "")
foreach(dir crt/include sdk/include/ucrt sdk/include/um sdk/include/shared sdk/include/winrt)
  string(APPEND includes " -imsvc ${NEBULA_WINSDK}/${dir}")
endforeach()
# Microsoft's headers ask for a newer Clang than some distributions ship.
string(APPEND includes " -D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH")
set(CMAKE_C_FLAGS_INIT "${includes}")
set(CMAKE_CXX_FLAGS_INIT "${includes} /EHsc")
set(CMAKE_RC_FLAGS_INIT "-I ${NEBULA_WINSDK}/sdk/include/um -I ${NEBULA_WINSDK}/sdk/include/shared -I ${NEBULA_WINSDK}/crt/include -I ${NEBULA_WINSDK}/sdk/include/ucrt")

set(libraries "/libpath:${NEBULA_WINSDK}/crt/lib/x86_64 /libpath:${NEBULA_WINSDK}/sdk/lib/um/x86_64 /libpath:${NEBULA_WINSDK}/sdk/lib/ucrt/x86_64 /manifest:no")
foreach(kind EXE SHARED MODULE)
  set(CMAKE_${kind}_LINKER_FLAGS_INIT "${libraries}")
endforeach()

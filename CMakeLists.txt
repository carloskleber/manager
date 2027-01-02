cmake_minimum_required(VERSION 3.20)
project(manager VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00 WINVER=0x0A00)
if(MSVC)
  # Hybrid CRT: vcruntime estático + UCRT do Windows, sem VC++ Redistributable.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  add_compile_options(/W4 /permissive- /utf-8 /EHsc /GR- "$<$<NOT:$<CONFIG:Debug>>:/O1;/GL;/Gy;/Gw>")
  add_link_options("$<$<NOT:$<CONFIG:Debug>>:/LTCG;/OPT:REF;/OPT:ICF;/NODEFAULTLIB:libucrt.lib>"
                   $<$<CONFIG:Debug>:/NODEFAULTLIB:libucrtd.lib>)
  link_libraries($<IF:$<CONFIG:Debug>,ucrtd,ucrt>)
else()
  # MinGW: útil para conferência no Linux; o binário de entrega é o do MSVC.
  add_compile_options(-Wall -Wextra -Wno-missing-field-initializers -Os -ffunction-sections -fdata-sections)
  add_link_options(-static -s -Wl,--gc-sections)
endif()

include_directories(src)

add_library(manager_core STATIC src/core/history.cpp src/core/processes.cpp)
enable_testing()
add_executable(core_tests tests/test_core.cpp)
target_link_libraries(core_tests PRIVATE manager_core)
add_test(NAME nucleo COMMAND core_tests)

if(WIN32)
  add_executable(manager WIN32 src/win/main.cpp src/win/renderer.cpp src/win/sampler.cpp src/res/manager.rc)
  target_link_libraries(manager PRIVATE manager_core user32 gdi32 pdh)
  if(MSVC)
    target_link_options(manager PRIVATE /MANIFEST:NO)  # o manifesto vem do .rc
  else()
    target_link_options(manager PRIVATE -municode)
  endif()
  # Meta de 100 KB; acima do limite, o build falha.
  add_custom_command(TARGET manager POST_BUILD
    COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:manager> -DMAX=$<IF:$<AND:$<CXX_COMPILER_ID:MSVC>,$<NOT:$<CONFIG:Debug>>>,204800,99999999>
            -P ${CMAKE_SOURCE_DIR}/cmake/check_size.cmake VERBATIM)

  # Ferramentas de desenvolvimento, fora da entrega.
  add_executable(sonda tools/sonda.cpp src/win/sampler.cpp)
  target_link_libraries(sonda PRIVATE manager_core pdh advapi32)
  add_executable(previa tools/previa.cpp src/win/renderer.cpp)
  target_link_libraries(previa PRIVATE manager_core gdi32 user32)
endif()

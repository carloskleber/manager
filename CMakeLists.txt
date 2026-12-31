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

add_executable(sonda tools/sonda.cpp src/win/sampler.cpp)
target_include_directories(sonda PRIVATE src)
target_link_libraries(sonda PRIVATE pdh advapi32)
if(MSVC)
  target_link_options(sonda PRIVATE "/MANIFESTUAC:level='asInvoker' uiAccess='false'")
endif()

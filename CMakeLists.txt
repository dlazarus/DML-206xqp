cmake_minimum_required(VERSION 3.16)
project(dml206xqpclap CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Placa de fondo del mockup congelado: se incrusta en el binario como array C
# (build/plate_png.h). Regenerar el PNG: tools/export_plate.sh.
add_custom_command(
  OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/plate_png.h
  COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/embed.py
          ${CMAKE_CURRENT_SOURCE_DIR}/src/assets/plate.png
          ${CMAKE_CURRENT_BINARY_DIR}/plate_png.h g_plate_png
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/assets/plate.png
          ${CMAKE_CURRENT_SOURCE_DIR}/tools/embed.py
  COMMENT "incrustando placa plate.png")
add_custom_target(plate_hdr DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/plate_png.h)

add_library(dml206xqp SHARED
  src/plugin.cpp
  src/gui.cpp
)
add_dependencies(dml206xqp plate_hdr)
target_include_directories(dml206xqp PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/clap/include
  ${CMAKE_CURRENT_BINARY_DIR}
)
set_target_properties(dml206xqp PROPERTIES
  PREFIX ""
  OUTPUT_NAME "DML-206xqp"   # 15-dic: artefacto con el nombre del repo (build/DML-206xqp.clap)
  SUFFIX ".clap"
  C_VISIBILITY_PRESET hidden
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN ON
)
target_compile_options(dml206xqp PRIVATE -O2 -fPIC)
target_link_libraries(dml206xqp PRIVATE X11 cairo m pthread dl)

# Mini-host de pruebas (dlopen + proceso + render PNG de la GUI)
add_executable(clap_host_test test/host.cpp)
target_include_directories(clap_host_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/clap/include
)
target_compile_features(clap_host_test PRIVATE cxx_std_17)
target_link_libraries(clap_host_test PRIVATE dl m pthread)

# Probe: sin clics al conmutar modo/bypass/barra de frecuencia
add_executable(probe_clicks test/probe_clicks.cpp)
target_include_directories(probe_clicks PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(probe_clicks PRIVATE cxx_std_17)
target_compile_options(probe_clicks PRIVATE -O2)
target_link_libraries(probe_clicks PRIVATE m)

# Probe: respuesta del de-esser (GR vs RANGE, HF ONLY respeta graves)
add_executable(probe_response test/probe_response.cpp)
target_include_directories(probe_response PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(probe_response PRIVATE cxx_std_17)
target_compile_options(probe_response PRIVATE -O2)
target_link_libraries(probe_response PRIVATE m)

# Probe: techo de la curva de comparacion y que RANGE mande en toda la escala
# (regresion del bug: con SLOPE=1.6 la GR se clavaba en ~9.4 dB)
add_executable(probe_range test/probe_range.cpp)
target_include_directories(probe_range PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(probe_range PRIVATE cxx_std_17)
target_compile_options(probe_range PRIVATE -O2)
target_link_libraries(probe_range PRIVATE m)

# Sondeo de pistas reales: delta (HF - banda completa) a lo largo de una voz
# de verdad, histograma y barrido de la rodilla THR. No entra en ./build.sh
# porque necesita un WAV:  ./build/probe_wav pista.wav [freq] [range] [mode] [-o out.wav]
add_executable(probe_wav test/probe_wav.cpp)
target_include_directories(probe_wav PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(probe_wav PRIVATE cxx_std_17)
target_compile_options(probe_wav PRIVATE -O2)
target_link_libraries(probe_wav PRIVATE m)

# make install-clap  -> copia a ~/.clap
add_custom_target(install-clap
  COMMAND ${CMAKE_COMMAND} -E make_directory $ENV{HOME}/.clap
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          $<TARGET_FILE:dml206xqp> $ENV{HOME}/.clap/DML-206xqp.clap
  DEPENDS dml206xqp
)

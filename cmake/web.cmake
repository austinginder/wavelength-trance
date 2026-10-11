# The browser build: wt.wasm (the engine, parameters and presets behind a small C API, web/wt_web.cpp)
# and the demo folder around it (web/*, plus the editor page from ui/index.html).
add_executable(wt-web web/wt_web.cpp)
target_link_libraries(wt-web PRIVATE wt_core)
target_compile_options(wt-web PRIVATE ${WT_WARNINGS})
set_target_properties(wt-web PROPERTIES OUTPUT_NAME wt SUFFIX .wasm)
# Standalone WebAssembly: no Emscripten JavaScript, only WASI imports, which the page stubs out.
target_link_options(wt-web PRIVATE -sSTANDALONE_WASM --no-entry -sALLOW_MEMORY_GROWTH -sINITIAL_MEMORY=8MB)

set(WT_DEMO_DIR ${CMAKE_BINARY_DIR}/demo)
set(WT_DEMO_INPUTS
  ${CMAKE_SOURCE_DIR}/ui/index.html
  ${CMAKE_SOURCE_DIR}/web/shell.html
  ${CMAKE_SOURCE_DIR}/web/host.js
  ${CMAKE_SOURCE_DIR}/web/worklet.js
  ${CMAKE_SOURCE_DIR}/web/editor-shim.js
  ${CMAKE_SOURCE_DIR}/cmake/web-demo.cmake)
add_custom_command(
  OUTPUT ${WT_DEMO_DIR}/index.html
  COMMAND ${CMAKE_COMMAND} -DSOURCE=${CMAKE_SOURCE_DIR} -DWASM=$<TARGET_FILE:wt-web> -DOUT=${WT_DEMO_DIR}
          -DVERSION=${PROJECT_VERSION} -P ${CMAKE_SOURCE_DIR}/cmake/web-demo.cmake
  DEPENDS wt-web ${WT_DEMO_INPUTS}
  COMMENT "Assembling the browser demo")
add_custom_target(wt-demo ALL DEPENDS ${WT_DEMO_DIR}/index.html)

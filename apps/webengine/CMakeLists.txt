# The engine alone for the web interface (apps/webui): an ES module and its .wasm, to load in a
# Web Worker. Built with Emscripten only (emcmake cmake -DNESTALIS_BUILD_WEBENGINE=ON ...).
# Build it with -fwasm-exceptions in CMAKE_CXX_FLAGS (the engine reports bad files with exceptions).
# With -pthread in CMAKE_CXX_FLAGS it nests on every core (the page must be cross-origin isolated).
# ManualLayout (placing parts by hand, as in the desktop program) uses the engine only.
add_executable(nestalis_engine NestalisEngine.cpp ../gui/ManualLayout.cpp)
target_include_directories(nestalis_engine PRIVATE ../gui)
target_link_libraries(nestalis_engine PRIVATE nestalis)
target_compile_definitions(nestalis_engine PRIVATE NESTALIS_VERSION_STRING="${PROJECT_VERSION}")
set(_engine_link
  -lembind
  -sMODULARIZE=1
  -sEXPORT_ES6=1
  -sEXPORT_NAME=createNestalisEngine
  -sENVIRONMENT=web,worker,node
  -sALLOW_MEMORY_GROWTH=1
  -sMAXIMUM_MEMORY=2GB
  -sSTACK_SIZE=1MB
  -sFILESYSTEM=1
  -fwasm-exceptions
  -Os)
if(CMAKE_CXX_FLAGS MATCHES "-pthread")
  list(APPEND _engine_link -pthread -sPTHREAD_POOL_SIZE=navigator.hardwareConcurrency -sINITIAL_MEMORY=64MB)
  set_target_properties(nestalis_engine PROPERTIES OUTPUT_NAME nestalis-engine-mt)
else()
  set_target_properties(nestalis_engine PROPERTIES OUTPUT_NAME nestalis-engine)
endif()
target_link_options(nestalis_engine PRIVATE ${_engine_link})
set_target_properties(nestalis_engine PROPERTIES SUFFIX ".js")

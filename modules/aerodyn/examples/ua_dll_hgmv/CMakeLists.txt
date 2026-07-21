add_library(ua_hgmv SHARED hgmv_dll.c)
target_compile_definitions(ua_hgmv PRIVATE UA_DLL_BUILD)
target_include_directories(ua_hgmv PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../../src
  ${CMAKE_CURRENT_SOURCE_DIR}/../ua_dll_common)
set_target_properties(ua_hgmv PROPERTIES PREFIX "lib" C_STANDARD 11)
if(NOT WIN32)
  target_link_libraries(ua_hgmv m)
endif()

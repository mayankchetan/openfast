add_library(ua_hgmv360 SHARED hgmv360_dll.c)
target_compile_definitions(ua_hgmv360 PRIVATE UA_DLL_BUILD)
target_include_directories(ua_hgmv360 PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../../src
  ${CMAKE_CURRENT_SOURCE_DIR}/../ua_dll_common)
set_target_properties(ua_hgmv360 PROPERTIES PREFIX "lib" C_STANDARD 11)
if(NOT WIN32)
  target_link_libraries(ua_hgmv360 m)
endif()

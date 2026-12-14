add_executable(LoadFileExample src/main.cpp)
set_target_properties(LoadFileExample PROPERTIES DEBUG_POSTFIX "d")
target_link_libraries(LoadFileExample PRIVATE IfcPlusPlus)
install(TARGETS LoadFileExample RUNTIME DESTINATION bin)

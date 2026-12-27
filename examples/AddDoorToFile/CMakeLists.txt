add_executable(AddDoorToFile src/main.cpp)
set_target_properties(AddDoorToFile PROPERTIES DEBUG_POSTFIX "d")
target_link_libraries(AddDoorToFile PRIVATE IfcPlusPlus)
install(TARGETS AddDoorToFile RUNTIME DESTINATION bin)

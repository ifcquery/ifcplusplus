add_executable(CreateIfcWallAndWriteFile src/main.cpp)
set_target_properties(CreateIfcWallAndWriteFile PROPERTIES DEBUG_POSTFIX "d")
target_link_libraries(CreateIfcWallAndWriteFile PRIVATE IfcPlusPlus)
install(TARGETS CreateIfcWallAndWriteFile RUNTIME DESTINATION bin)

# the same wall with the authoring layer
add_executable(CreateIfcWallWithAuthor src/mainWithAuthor.cpp)
set_target_properties(CreateIfcWallWithAuthor PROPERTIES DEBUG_POSTFIX "d")
target_link_libraries(CreateIfcWallWithAuthor PRIVATE IfcPlusPlus)
install(TARGETS CreateIfcWallWithAuthor RUNTIME DESTINATION bin)

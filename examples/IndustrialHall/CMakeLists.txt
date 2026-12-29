add_executable(IndustrialHall
	src/main.cpp
	src/Concrete.cpp
	src/Design.cpp
	src/Envelope.cpp
	src/HallAuthor.cpp
	src/Office.cpp
	src/Steel.cpp
	src/Welds.cpp
)
set_target_properties(IndustrialHall PROPERTIES DEBUG_POSTFIX "d")
target_link_libraries(IndustrialHall PRIVATE IfcPlusPlus)
install(TARGETS IndustrialHall RUNTIME DESTINATION bin)

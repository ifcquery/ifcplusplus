add_executable(HamburgTower
	src/main.cpp
	src/Entrance.cpp
	src/FitOut.cpp
	src/Hull.cpp
	src/Materials.cpp
	src/Pavilion.cpp
	src/Platform.cpp
	src/Shapes.cpp
	src/Site.cpp
	src/Stair.cpp
	src/Structure.cpp
	src/Tower.cpp
)
set_target_properties(HamburgTower PROPERTIES DEBUG_POSTFIX "d")
target_link_libraries(HamburgTower PRIVATE IfcPlusPlus)
install(TARGETS HamburgTower RUNTIME DESTINATION bin)

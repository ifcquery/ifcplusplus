add_executable(OfficeTower
	src/main.cpp
	src/Cores.cpp
	src/Design.cpp
	src/Facade.cpp
	src/FitOut.cpp
	src/Furniture.cpp
	src/PublicFloors.cpp
	src/Materials.cpp
	src/Network.cpp
	src/RoofGarden.cpp
	src/Services.cpp
	src/Site.cpp
	src/Structure.cpp
	src/Tower.cpp
)
set_target_properties(OfficeTower PROPERTIES DEBUG_POSTFIX "d")
target_link_libraries(OfficeTower PRIVATE IfcPlusPlus)
install(TARGETS OfficeTower RUNTIME DESTINATION bin)

add_executable(HamburgTower
	src/main.cpp
	src/BasementStair.cpp
	src/Design.cpp
	src/Entrance.cpp
	src/Fabrication.cpp
	src/FitOut.cpp
	src/Frame3D.cpp
	src/Hull.cpp
	src/Materials.cpp
	src/Pavilion.cpp
	src/Platform.cpp
	src/Railing.cpp
	src/RoofSteel.cpp
	src/Shapes.cpp
	src/Site.cpp
	src/Skin.cpp
	src/Stair.cpp
	src/Stringers.cpp
	src/Structure.cpp
	src/Texture.cpp
	src/Tower.cpp
	../IndustrialHall/src/Welds.cpp
)
set_target_properties(HamburgTower PROPERTIES DEBUG_POSTFIX "d")
target_link_libraries(HamburgTower PRIVATE IfcPlusPlus)
install(TARGETS HamburgTower RUNTIME DESTINATION bin)

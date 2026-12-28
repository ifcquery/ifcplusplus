# parts that the example buildings have in common
set(SHARED ${CMAKE_CURRENT_SOURCE_DIR}/../Shared)
add_executable(OfficeTower
	${SHARED}/Building.cpp
	${SHARED}/FrameDesign.cpp
	${SHARED}/Furniture.cpp
	${SHARED}/Interior.cpp
	${SHARED}/Materials.cpp
	${SHARED}/Network.cpp
	${SHARED}/Outdoor.cpp
	${SHARED}/Services.cpp
	${SHARED}/Plants.cpp
	${SHARED}/Steel.cpp
	src/main.cpp
	src/Cores.cpp
	src/Design.cpp
	src/Facade.cpp
	src/FitOut.cpp
	src/PublicFloors.cpp
	src/RoofGarden.cpp
	src/Services.cpp
	src/Site.cpp
	src/Structure.cpp
	src/Tower.cpp
)
set_target_properties(OfficeTower PROPERTIES DEBUG_POSTFIX "d")
target_include_directories(OfficeTower PRIVATE ${SHARED})
target_link_libraries(OfficeTower PRIVATE IfcPlusPlus)
install(TARGETS OfficeTower RUNTIME DESTINATION bin)

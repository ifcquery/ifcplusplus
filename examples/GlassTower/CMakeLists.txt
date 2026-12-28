# parts that the example buildings have in common
set(SHARED ${CMAKE_CURRENT_SOURCE_DIR}/../Shared)
add_executable(GlassTower
	${SHARED}/Building.cpp
	${SHARED}/FrameDesign.cpp
	${SHARED}/Furniture.cpp
	${SHARED}/Interior.cpp
	${SHARED}/Materials.cpp
	${SHARED}/Network.cpp
	${SHARED}/Outdoor.cpp
	${SHARED}/Plants.cpp
	${SHARED}/Riverside.cpp
	${SHARED}/Services.cpp
	${SHARED}/Steel.cpp
	src/main.cpp
	src/GlassTower.cpp
	src/Structure.cpp
	src/Cores.cpp
	src/Facade.cpp
	src/Crown.cpp
	src/FitOut.cpp
	src/PublicFloors.cpp
	src/Services.cpp
	src/ServicesPlant.cpp
	src/Ways.cpp
	src/Design.cpp
	src/Site.cpp
)
set_target_properties(GlassTower PROPERTIES DEBUG_POSTFIX "d")
target_include_directories(GlassTower PRIVATE ${SHARED})
target_link_libraries(GlassTower PRIVATE IfcPlusPlus)
install(TARGETS GlassTower RUNTIME DESTINATION bin)

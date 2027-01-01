# parts that the example buildings have in common
set(SHARED ${CMAKE_CURRENT_SOURCE_DIR}/../Shared)
add_executable(OrganPipes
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
	src/OrganPipes.cpp
	src/Structure.cpp
	src/Cores.cpp
	src/Facade.cpp
	src/FitOut.cpp
	src/Ways.cpp
	src/Roofs.cpp
	src/Design.cpp
	src/Site.cpp
)
set_target_properties(OrganPipes PROPERTIES DEBUG_POSTFIX "d")
target_include_directories(OrganPipes PRIVATE ${SHARED})
target_link_libraries(OrganPipes PRIVATE IfcPlusPlus)
install(TARGETS OrganPipes RUNTIME DESTINATION bin)

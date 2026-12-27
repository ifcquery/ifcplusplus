set(IFCPP_SOURCE_FILES
	src/ifcpp/IFC4X3/Entities.cpp
	src/ifcpp/IFC4X3/EntityFactory.cpp
	src/ifcpp/IFC4X3/SchemaRules.cpp
	src/ifcpp/IFC4X3/TypeFactory.cpp
	src/ifcpp/IFC4X3/Types.cpp
	src/ifcpp/authoring/Author.cpp
	src/ifcpp/authoring/Geometry.cpp
	src/ifcpp/authoring/Sections.cpp
	src/ifcpp/model/AttributeObject.cpp
	src/ifcpp/model/BuildingGuid.cpp
	src/ifcpp/model/BuildingModel.cpp
	src/ifcpp/model/BuildingObject.cpp
	src/ifcpp/model/ParallelLoop.cpp
	src/ifcpp/model/SchemaCheck.cpp
	src/ifcpp/model/StepObjectAllocator.cpp
	src/ifcpp/model/UnitConverter.cpp
	src/ifcpp/reader/MappedFile.cpp
	src/ifcpp/reader/OlderVersions.cpp
	src/ifcpp/reader/ReaderSTEP.cpp
	src/ifcpp/reader/ReaderUtil.cpp
	src/ifcpp/writer/WriterSTEP.cpp
	src/ifcpp/writer/WriterUtil.cpp
	src/ifcpp/geometry/AlignmentCurve.cpp
	src/ifcpp/geometry/BoxTree.cpp
	src/ifcpp/geometry/CSG_Adapter.cpp
	src/ifcpp/geometry/ClashCheck.cpp
	src/ifcpp/geometry/CurveConverter.cpp
	src/ifcpp/geometry/FaceBuilder.cpp
	src/ifcpp/geometry/FaceConverter.cpp
	src/ifcpp/geometry/GeomDebugDump.cpp
	src/ifcpp/geometry/GeometryConverter.cpp
	src/ifcpp/geometry/GeometryInputData.cpp
	src/ifcpp/geometry/GeomUtils.cpp
	src/ifcpp/geometry/MeshBoolean.cpp
	src/ifcpp/geometry/MeshOps.cpp
	src/ifcpp/geometry/MeshRepair.cpp
	src/ifcpp/geometry/MeshSetCache.cpp
	src/ifcpp/geometry/PlacementConverter.cpp
	src/ifcpp/geometry/PointConverter.cpp
	src/ifcpp/geometry/PolygonMesh.cpp
	src/ifcpp/geometry/PolygonTriangulator.cpp
	src/ifcpp/geometry/PolyInputCache3D.cpp
	src/ifcpp/geometry/ProfileCache.cpp
	src/ifcpp/geometry/ProfileConverter.cpp
	src/ifcpp/geometry/RepresentationConverter.cpp
	src/ifcpp/geometry/SolidModelConverter.cpp
	src/ifcpp/geometry/SplineConverter.cpp
	src/ifcpp/geometry/StylesConverter.cpp
	src/ifcpp/geometry/SurfaceMapping.cpp
	src/ifcpp/geometry/SurfaceTriangulator.cpp
	src/ifcpp/geometry/Sweeper.cpp
	src/ifcpp/geometry/TriangleOptimizer.cpp
)

set(IFCPP_EXTERNAL_SOURCE_FILES
	src/external/Carve/src/lib/mesh.cpp
	src/external/zip-master/zip.c
)

add_library(IfcPlusPlus STATIC ${IFCPP_SOURCE_FILES} ${IFCPP_EXTERNAL_SOURCE_FILES})
add_library(IFCPP::IfcPlusPlus ALIAS IfcPlusPlus)
set_target_properties(IfcPlusPlus PROPERTIES DEBUG_POSTFIX "d" POSITION_INDEPENDENT_CODE ON)

# Everything that is PUBLIC is also used by the applications that link the library: target_link_libraries(MyApplication PRIVATE IFCPP::IfcPlusPlus)
target_compile_features(IfcPlusPlus PUBLIC cxx_std_17)
target_compile_definitions(IfcPlusPlus PUBLIC
	IFCQUERY_STATIC_LIB
	# the Microsoft compiler defines _DEBUG itself
	$<$<AND:$<CONFIG:Debug>,$<NOT:$<CXX_COMPILER_ID:MSVC>>>:_DEBUG>
)
target_include_directories(IfcPlusPlus PUBLIC
	$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
	$<INSTALL_INTERFACE:include>
)
target_include_directories(IfcPlusPlus SYSTEM PUBLIC
	$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/external/Carve/src/include>
)

find_package(Threads REQUIRED)
target_link_libraries(IfcPlusPlus PUBLIC Threads::Threads)

# Warnings are only enabled for the own source files
if(MSVC)
	set_source_files_properties(${IFCPP_SOURCE_FILES} PROPERTIES COMPILE_OPTIONS /W4)
	set_source_files_properties(src/ifcpp/IFC4X3/Entities.cpp src/ifcpp/IFC4X3/EntityFactory.cpp src/ifcpp/IFC4X3/TypeFactory.cpp src/ifcpp/IFC4X3/Types.cpp PROPERTIES COMPILE_OPTIONS "/W4;/bigobj")
else()
	set_source_files_properties(${IFCPP_SOURCE_FILES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")
	set_source_files_properties(${IFCPP_EXTERNAL_SOURCE_FILES} PROPERTIES COMPILE_OPTIONS -w COMPILE_DEFINITIONS _LARGEFILE64_SOURCE)
endif()

# Installation. Other projects can use it with find_package(IFCPP) and target_link_libraries(MyApplication PRIVATE IFCPP::IfcPlusPlus)
set(IFCPP_CONFIG_DIR share/IFCPP/cmake)
install(DIRECTORY src/ifcpp src/external/Carve/src/include/carve
	DESTINATION include
	FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp" PATTERN "*.def"
)
install(TARGETS IfcPlusPlus EXPORT IfcPlusPlus-targets ARCHIVE DESTINATION lib)
install(EXPORT IfcPlusPlus-targets NAMESPACE IFCPP:: DESTINATION ${IFCPP_CONFIG_DIR})
export(EXPORT IfcPlusPlus-targets NAMESPACE IFCPP:: FILE ${CMAKE_BINARY_DIR}/cmake/IfcPlusPlus-targets.cmake)
configure_file(cmake/IFCPPConfig.cmake ${CMAKE_BINARY_DIR}/cmake/IFCPPConfig.cmake COPYONLY)
install(FILES cmake/IFCPPConfig.cmake DESTINATION ${IFCPP_CONFIG_DIR})

# Qt 6 is found with CMAKE_PREFIX_PATH, or with one of the environment variables QTDIR and QT_DIR
find_package(Qt6 QUIET COMPONENTS Widgets OpenGLWidgets HINTS $ENV{QTDIR} $ENV{QT_DIR})

# OpenSceneGraph is found with CMAKE_PREFIX_PATH, or with the environment variable OSG_DIR.
# This can be the installed library, or a folder with the source code and the subfolder build
if(DEFINED ENV{OSG_DIR})
	file(TO_CMAKE_PATH "$ENV{OSG_DIR}" OSG_ROOT_DIR)
	list(APPEND CMAKE_PREFIX_PATH "${OSG_ROOT_DIR}" "${OSG_ROOT_DIR}/build")
endif()
find_package(OpenSceneGraph QUIET COMPONENTS osgDB osgGA osgText osgUtil osgViewer)
find_path(OSG_CONFIG_INCLUDE_DIR osg/Config)		# generated file, it is in another folder if OpenSceneGraph is not installed

if(NOT Qt6_FOUND OR NOT OPENSCENEGRAPH_FOUND OR NOT OSG_CONFIG_INCLUDE_DIR)
	message(WARNING "The viewer example is not built, because Qt 6 or OpenSceneGraph are missing. Set CMAKE_PREFIX_PATH, or the environment variables QTDIR and OSG_DIR. "
		"Qt 6 found: ${Qt6_FOUND} ${Qt6_NOT_FOUND_MESSAGE}, OpenSceneGraph found: ${OPENSCENEGRAPH_FOUND}")
	return()
endif()

add_executable(SimpleViewerExampleQt
	Resources/ifcplusplus.qrc
	src/IfcPlusPlusSystem.cpp
	src/IfcPlusPlusSystem.h
	src/main.cpp
	src/ModelLoader.cpp
	src/ModelLoader.h
	src/ViewerModel.h
	src/cmd/CmdRemoveSelectedObjects.cpp
	src/cmd/CmdRemoveSelectedObjects.h
	src/gui/EntityAttributeWidget.cpp
	src/gui/EntityAttributeWidget.h
	src/gui/IfcTreeWidget.cpp
	src/gui/IfcTreeWidget.h
	src/gui/MainWindow.cpp
	src/gui/MainWindow.h
	src/gui/OpenFileWidget.cpp
	src/gui/OpenFileWidget.h
	src/gui/SettingsWidget.cpp
	src/gui/SettingsWidget.h
	src/viewer/IntersectionHandler.cpp
	src/viewer/IntersectionHandler.h
	src/viewer/Orbit3DManipulator.cpp
	src/viewer/Orbit3DManipulator.h
	src/viewer/ViewController.cpp
	src/viewer/ViewController.h
	src/viewer/ViewerWidget.cpp
	src/viewer/ViewerWidget.h
)
if(WIN32)
	target_sources(SimpleViewerExampleQt PRIVATE Resources/appicon.rc)
endif()
set_target_properties(SimpleViewerExampleQt PROPERTIES
	AUTOMOC ON
	AUTORCC ON
	DEBUG_POSTFIX "d"
	WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>		# the debug version has a console window. Before CMake 3.19, both versions have one
	VS_DEBUGGER_ENVIRONMENT "PATH=$<TARGET_FILE_DIR:Qt6::Core>;${OSG_CONFIG_INCLUDE_DIR}/../bin;$(PATH)"	# folders with the DLL files, for the start in Visual Studio
)
target_include_directories(SimpleViewerExampleQt PRIVATE src)
target_include_directories(SimpleViewerExampleQt SYSTEM PRIVATE ${OPENSCENEGRAPH_INCLUDE_DIRS} ${OSG_CONFIG_INCLUDE_DIR})
target_link_libraries(SimpleViewerExampleQt PRIVATE IfcPlusPlus Qt6::Widgets Qt6::OpenGLWidgets ${OPENSCENEGRAPH_LIBRARIES})
install(TARGETS SimpleViewerExampleQt RUNTIME DESTINATION bin)

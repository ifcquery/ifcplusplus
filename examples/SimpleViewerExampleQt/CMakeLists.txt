# Qt 6 is found with CMAKE_PREFIX_PATH, or with one of the environment variables QTDIR and QT_DIR
find_package(Qt6 QUIET COMPONENTS Widgets OpenGL OpenGLWidgets HINTS $ENV{QTDIR} $ENV{QT_DIR})

if(NOT Qt6_FOUND)
	message(WARNING "The viewer example is not built, because Qt 6 is missing. Set CMAKE_PREFIX_PATH, or the environment variable QTDIR. ${Qt6_NOT_FOUND_MESSAGE}")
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
	src/gui/DropOverlay.cpp
	src/gui/DropOverlay.h
	src/gui/EntityAttributeWidget.cpp
	src/gui/EntityAttributeWidget.h
	src/gui/IfcTreeWidget.cpp
	src/gui/IfcTreeWidget.h
	src/gui/LogWidget.cpp
	src/gui/LogWidget.h
	src/gui/MainWindow.cpp
	src/gui/MainWindow.h
	src/gui/OpenFileWidget.cpp
	src/gui/OpenFileWidget.h
	src/gui/SettingsWidget.cpp
	src/gui/SettingsWidget.h
	src/gui/ViewerOverlay.cpp
	src/gui/ViewerOverlay.h
	src/viewer/IntersectionHandler.cpp
	src/viewer/IntersectionHandler.h
	src/viewer/MarkerBuilder.cpp
	src/viewer/MarkerBuilder.h
	src/viewer/NavigationCube.cpp
	src/viewer/NavigationCube.h
	src/viewer/Orbit3DManipulator.cpp
	src/viewer/Orbit3DManipulator.h
	src/viewer/PolygonFill.cpp
	src/viewer/PolygonFill.h
	src/viewer/Renderer.cpp
	src/viewer/Renderer.h
	src/viewer/SceneBuilder.cpp
	src/viewer/SceneBuilder.h
	src/viewer/SceneData.h
	src/viewer/TextGeometry.cpp
	src/viewer/TextGeometry.h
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
	VS_DEBUGGER_ENVIRONMENT "PATH=$<TARGET_FILE_DIR:Qt6::Core>;$(PATH)"	# folder with the DLL files, for the start in Visual Studio
)
target_include_directories(SimpleViewerExampleQt PRIVATE src)
target_link_libraries(SimpleViewerExampleQt PRIVATE IfcPlusPlus Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets)
install(TARGETS SimpleViewerExampleQt RUNTIME DESTINATION bin)

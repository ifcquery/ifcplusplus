if(NOT WIN32)
	message(WARNING "The viewer example with WebGPU is not built, because it creates the drawing surface only for Windows")
	return()
endif()

# Qt 6 is found with CMAKE_PREFIX_PATH, or with one of the environment variables QTDIR and QT_DIR
find_package(Qt6 QUIET COMPONENTS Widgets HINTS $ENV{QTDIR} $ENV{QT_DIR})

# wgpu-native is found in the subfolder wgpu-native, or with CMAKE_PREFIX_PATH. See README.md in the root folder
set(WGPU_NATIVE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/wgpu-native")
find_path(WGPU_NATIVE_INCLUDE_DIR webgpu/webgpu.h HINTS "${WGPU_NATIVE_DIR}/include")
find_library(WGPU_NATIVE_LIBRARY wgpu_native.dll HINTS "${WGPU_NATIVE_DIR}/lib")
find_file(WGPU_NATIVE_DLL wgpu_native.dll HINTS "${WGPU_NATIVE_DIR}/lib" PATH_SUFFIXES lib bin)

if(NOT Qt6_FOUND OR NOT WGPU_NATIVE_INCLUDE_DIR OR NOT WGPU_NATIVE_LIBRARY OR NOT WGPU_NATIVE_DLL)
	message(WARNING "The viewer example with WebGPU is not built, because Qt 6 or wgpu-native are missing. Set CMAKE_PREFIX_PATH, or the environment variable QTDIR, and unpack wgpu-native into ${WGPU_NATIVE_DIR}. "
		"Qt 6 found: ${Qt6_FOUND} ${Qt6_NOT_FOUND_MESSAGE}, wgpu-native: ${WGPU_NATIVE_INCLUDE_DIR} ${WGPU_NATIVE_LIBRARY} ${WGPU_NATIVE_DLL}")
	return()
endif()

set(QT_EXAMPLE_DIR ../SimpleViewerExampleQt)		# some files are used by both viewers
add_executable(SimpleViewerExampleWebGPU
	Resources/shaders.wgsl
	Resources/viewer.qrc
	src/IfcPlusPlusSystem.cpp
	src/IfcPlusPlusSystem.h
	src/main.cpp
	src/ModelLoader.cpp
	src/ModelLoader.h
	src/ModelWriter.cpp
	src/ModelWriter.h
	src/ViewerModel.h
	src/cmd/CmdRemoveSelectedObjects.cpp
	src/cmd/CmdRemoveSelectedObjects.h
	src/gui/MainWindow.cpp
	src/gui/MainWindow.h
	src/viewer/Camera.cpp
	src/viewer/Camera.h
	src/viewer/IntersectionHandler.cpp
	src/viewer/IntersectionHandler.h
	src/viewer/Renderer.cpp
	src/viewer/Renderer.h
	src/viewer/SceneBuilder.cpp
	src/viewer/SceneBuilder.h
	src/viewer/SceneData.h
	src/viewer/ViewController.cpp
	src/viewer/ViewController.h
	src/viewer/ViewerWidget.cpp
	src/viewer/ViewerWidget.h
	${QT_EXAMPLE_DIR}/Resources/appicon.rc
	${QT_EXAMPLE_DIR}/Resources/ifcplusplus.qrc
	${QT_EXAMPLE_DIR}/src/gui/EntityAttributeWidget.cpp
	${QT_EXAMPLE_DIR}/src/gui/EntityAttributeWidget.h
	${QT_EXAMPLE_DIR}/src/gui/IfcTreeWidget.cpp
	${QT_EXAMPLE_DIR}/src/gui/IfcTreeWidget.h
	${QT_EXAMPLE_DIR}/src/gui/OpenFileWidget.cpp
	${QT_EXAMPLE_DIR}/src/gui/OpenFileWidget.h
	${QT_EXAMPLE_DIR}/src/gui/SettingsWidget.cpp
	${QT_EXAMPLE_DIR}/src/gui/SettingsWidget.h
)
set_target_properties(SimpleViewerExampleWebGPU PROPERTIES
	AUTOMOC ON
	AUTORCC ON
	DEBUG_POSTFIX "d"
	WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>		# the debug version has a console window. Before CMake 3.19, both versions have one
	VS_DEBUGGER_ENVIRONMENT "PATH=$<TARGET_FILE_DIR:Qt6::Core>;$(PATH)"	# folder with the DLL files, for the start in Visual Studio
)
target_include_directories(SimpleViewerExampleWebGPU PRIVATE src ${QT_EXAMPLE_DIR}/src)		# src must be the first one, because some headers exist in both folders
target_include_directories(SimpleViewerExampleWebGPU SYSTEM PRIVATE ${WGPU_NATIVE_INCLUDE_DIR})
target_link_libraries(SimpleViewerExampleWebGPU PRIVATE IfcPlusPlus Qt6::Widgets ${WGPU_NATIVE_LIBRARY})
add_custom_command(TARGET SimpleViewerExampleWebGPU POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different ${WGPU_NATIVE_DLL} $<TARGET_FILE_DIR:SimpleViewerExampleWebGPU>)
install(TARGETS SimpleViewerExampleWebGPU RUNTIME DESTINATION bin)
install(FILES ${WGPU_NATIVE_DLL} DESTINATION bin)

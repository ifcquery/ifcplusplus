# Used by find_package(IFCPP), defines the target IFCPP::IfcPlusPlus
include(CMakeFindDependencyMacro)
find_dependency(Threads)
include("${CMAKE_CURRENT_LIST_DIR}/IfcPlusPlus-targets.cmake")

# ABOUT IFC++

IFC++ is an open source C++ library for reading, writing and processing building models in the IFC format (Industry Foundation Classes).

- Reads IFC files (`.ifc` and `.ifcZIP`) from IFC2X to IFC4X3. Older versions are converted to IFC4X3 when loading.
- All IFC entities and types are available as C++ classes, to read, change or create models, and write them into a file
- Converts the geometry of the model into triangle meshes, for example for a viewer
- [MIT license](LICENSE.txt)


## Building IFC++

A C++17 compiler and CMake 3.16 or newer are needed, other libraries are not required. On Windows, the viewer example is also built if Qt 6 is found.

```
cmake -S . -B build
cmake --build build --config Release --parallel 8
cmake --install build --config Release --prefix <installation folder>
```

With Visual Studio, open `IfcPlusPlus.sln`, or the `.sln` file of one of the [examples](examples).


## Using IFC++

```cmake
find_package(IFCPP REQUIRED)
target_link_libraries(MyApplication PRIVATE IFCPP::IfcPlusPlus)
```

```cpp
#include <iostream>
#include <ifcpp/geometry/GeometryConverter.h>
#include <ifcpp/model/BuildingModel.h>
#include <ifcpp/reader/ReaderSTEP.h>
#include <IfcGloballyUniqueId.h>
#include <IfcWall.h>
using namespace IFC4X3;

int main()
{
	shared_ptr<BuildingModel> model = std::make_shared<BuildingModel>();
	ReaderSTEP reader;
	reader.setMessageCallBack( []( shared_ptr<StatusCallback::Message> message )
	{
		if( !message->m_message_text.empty() ) { std::cout << message->m_message_text << std::endl; }
	} );
	reader.loadModelFromFile( "example.ifc", model );

	for( const auto& [id, entity] : model->getMapIfcEntities() )
	{
		const shared_ptr<IfcWall> wall = dynamic_pointer_cast<IfcWall>( entity );
		if( wall && wall->m_GlobalId )
		{
			std::cout << "wall #" << id << ", GlobalId " << wall->m_GlobalId->m_value << std::endl;
		}
	}

	GeometryConverter converter( model, std::make_shared<GeometrySettings>() );
	converter.convertGeometry();
	std::cout << converter.getShapeInputData().size() << " objects" << std::endl;
}
```

- [LoadFileExample](examples/LoadFileExample/src/main.cpp): loads a file, shows the tree structure of the model, and gets the triangles of all products
- [CreateIfcWallAndWriteFile](examples/CreateIfcWallAndWriteFile/src/main.cpp): creates a wall with an opening, and writes it into a file
- [SimpleViewerExampleQt](examples/SimpleViewerExampleQt): viewer with Qt and OpenGL

The programming interface has changed since earlier versions, see [MIGRATION.md](MIGRATION.md).

### Tectonica: desktop program based on IFC++

[Tectonica](https://github.com/ifcquery/Tectonica) is a free desktop program (MIT license) built on IFC++, with Qt and WebGPU: view, check, edit, split and merge IFC models, together with meshes, point clouds and terrain in one scene.
It is the successor of IfcSplitAndMerge, and a larger example of how IFC++ is used in an application. Source code and Windows releases: [github.com/ifcquery/Tectonica](https://github.com/ifcquery/Tectonica)


## Web-based alternative: xeoIFC

IFC++ is made for native C++ applications. For applications in the browser, [xeoIFC](https://github.com/xeofoundry/xeoIFC) is the web-based alternative.
It is written in Rust, which works better in the browser than C++, and uses WebAssembly and WebGPU.

**Extremely high performance in the browser, desktop and server.** Load IFC models like the [Garabit viaduct](https://xeofoundry.github.io/xeoIFC/showcase/garabit/)
model directly in the browser without installing anything.
The command-line converter processed more than 2,200 real-world IFC files (95 GB) in under 20 minutes on one workstation.<br>
[https://xeofoundry.github.io/xeoIFC/](https://xeofoundry.github.io/xeoIFC/)

<p align="center">
  <a href="https://xeofoundry.github.io/xeoIFC/"><img
    src="https://xeofoundry.github.io/xeoIFC/showcase/readme/Garabit-viaduct-bearing-xeoIFC.webp"
    width="100%" alt="xeoIFC viewer with the Garabit viaduct: a bearing of the arch, cut by a section plane"></a>
</p>
<p align="center"><sub>The Garabit viaduct in the xeoIFC viewer: 9 IFC files in one scene, 678,768 rivets.
Source and downloads: <a href="https://github.com/xeofoundry/xeoIFC">github.com/xeofoundry/xeoIFC</a>.</sub></p>

# ABOUT IFC++

IFC++ is an open source C++ library for reading, writing and processing building models in the IFC format (Industry Foundation Classes).

- Reads IFC files (`.ifc` and `.ifcZIP`) from IFC2X to IFC4X3. Older versions are converted to IFC4X3 when loading.
- All IFC entities and types are available as C++ classes, to read, change or create models, and write them into a file
- Creates models from parts and elements, without dealing with placements, relationships and GUIDs, also in a file from another application
- Converts the geometry of the model into triangle meshes, for example for a viewer
- Checks models: the rules of the IFC schema, and elements that overlap
- [MIT license](LICENSE.txt), except the example HamburgTower: [all rights reserved](examples/HamburgTower/LICENSE.txt)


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
#include <ifcpp/IFC4X3/Entities.h>
#include <ifcpp/model/BuildingModel.h>
#include <ifcpp/reader/ReaderSTEP.h>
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

### Writing models

[Author.h](IfcPlusPlus/src/ifcpp/authoring/Author.h) is a layer on top of the IFC entities. A wall with a door:

```cpp
#include <iostream>
#include <ifcpp/authoring/Author.h>
using namespace ifcpp;

int main()
{
	Author a("My application", "My project");
	a.setSite("Site", rect(0, 0, 20000, 20000));
	a.setBuilding("House");
	const int ground = a.addStorey("Ground floor", "", 0);

	PartDef* wall = a.part(Kind::WALL, "Wall 200", "", "C30/37", "concrete", { a.box(0, 0, 0, 5000, 200, 3000) });
	PartDef* door = a.part(Kind::DOOR, "Door 1010 x 2130", "", "Oak", "oak", { a.box(0, 60, 0, 1010, 130, 2130) });
	door->width = 1010;
	door->height = 2130;

	const Element w = a.place(wall, frameAt(1000, 1000, 0), ground);
	const Element hole = a.opening(w, frameAt(2000, 1000, 0), 1010, 200, 2130);
	a.fill(hole, a.place(door, frameAt(2000, 1000, 0), ground));

	a.checkClashes(std::cout, 1);
	a.write("house.ifc", std::cout);
}
```

- A part is described once and placed as often as needed. Equal parts share their geometry, type object, mark, property sets and quantities
- Wrong input throws an exception with the name of the part: unknown materials, bodies without a volume, wrong coordinate systems
- The same input gives the same file. GlobalIds do not change if other elements are added
- Steel and concrete structures: rolled sections by name, plates with holes, bolts with nut and washers, anchors, reinforcing bars, and assemblies with their marks
- `Author(application, model)` adds to a model that was loaded from a file. The entities of the file stay as they are
- What the layer does not cover can be set directly: `ifc()` returns the IFC entity of an element, a part or a storey, `addKind()` adds other IFC classes

### Checking models

[SchemaCheck.h](IfcPlusPlus/src/ifcpp/model/SchemaCheck.h) finds what does not correspond to the IFC schema: missing attributes, wrong types and values, duplicate GlobalIds, elements outside of the spatial structure, and more than 240 of the WHERE rules.

```cpp
#include <ifcpp/model/SchemaCheck.h>

writeSchemaErrors( checkSchema( *model ), std::cout );
```

[ClashCheck.h](IfcPlusPlus/src/ifcpp/geometry/ClashCheck.h) finds elements that overlap, with the depth of the overlap. It uses the meshes of the geometry converter, so a pipe in an opening of a wall is not a clash.

The example [CheckFile](examples/CheckFile/src/main.cpp) does both for any file. The number is the tolerance in mm:

```
CheckFile example.ifc 2
```

### Examples

- [LoadFileExample](examples/LoadFileExample/src/main.cpp): loads a file, shows the tree structure of the model, and gets the triangles of all products
- [CreateIfcWallAndWriteFile](examples/CreateIfcWallAndWriteFile/src/main.cpp): creates a wall with an opening from single IFC entities, and writes it into a file. [mainWithAuthor.cpp](examples/CreateIfcWallAndWriteFile/src/mainWithAuthor.cpp) does the same with the authoring layer
- [AddDoorToFile](examples/AddDoorToFile/src/main.cpp): adds a door to a wall of an existing file
- [CheckFile](examples/CheckFile/src/main.cpp): checks the rules of the schema and looks for elements that overlap. It includes a set of wrong files as a test
- [IndustrialHall](examples/IndustrialHall): creates a steel hall with all plates and bolts, foundations, loading docks and offices, checked by a structural design
- [OfficeTower](examples/OfficeTower): creates an office tower with structure, facade, furnished interior, building services, roof garden and plaza, with a preliminary design and a clash check
- [GlassTower](examples/GlassTower): creates a glass high-rise of 100 m with slanted plans, sloping glass roofs, building services and a georeferenced site, with a preliminary design and a clash check
- [GlassShards](examples/GlassShards): creates three glass shards with sharp edges that connect two existing blocks on the same plot, with structure, building services, a preliminary design and a clash check
- [HamburgTower](examples/HamburgTower): creates an observation tower with a spiral stair and a hull of wire mesh, and a restaurant below a curved shell, from the drawings of a student draft. Joint work of three authors, all rights reserved, not under the MIT license
- [SimpleViewerExampleQt](examples/SimpleViewerExampleQt): viewer with Qt and OpenGL

The programming interface has changed since earlier versions, see [MIGRATION.md](MIGRATION.md).

## Showcase: an industrial hall, written with IFC++

The example [IndustrialHall](examples/IndustrialHall) writes the complete model of a distribution hall of 120 m x 72 m: steel frames with all plates and bolts, foundations, 14 loading docks, walls, roof, and an office building.
No modelling program is involved. A C++ program creates all entities with IFC++ from a list of dimensions, after a preliminary structural design of the frames, connections and foundations according to the Eurocodes.

<p align="center">
  <a href="examples/IndustrialHall"><img
    src="examples/IndustrialHall/IndustrialHall.png"
    width="100%" alt="Industrial hall with offices and loading docks. The roof covering is hidden over the right part and shows the steel frames, purlins and bracing"></a>
</p>
<p align="center">
  <img src="examples/IndustrialHall/IndustrialHall_frame_corner.png" width="32%" alt="Frame corner seen from inside: column, rafter with haunch, end plate with bolts, purlins, roof sheeting">
  <img src="examples/IndustrialHall/IndustrialHall_column_base.png" width="32%" alt="Column base: base plate on grout, four anchor bolts, shear key, reinforcement of the foundation">
  <img src="examples/IndustrialHall/IndustrialHall_docks.png" width="32%" alt="Three loading docks with shelters and bumpers, seen from the yard">
</p>
<p align="center"><sub>Above: the hall, with the roof covering hidden over the right part. Below: a frame corner, a column base with the reinforcement of its foundation (concrete hidden), three of the loading docks.
All pictures are drawn from the meshes that IFC++ creates from the file.</sub></p>

- Download the model: [IndustrialHall.ifcZIP](examples/IndustrialHall/IndustrialHall.ifcZIP) (1.7 MB, IFC4X3). It has 17,801 products, 6,438 of them are bolts and anchors
- The example also writes several halls into one file. Ten halls are 178,010 products and 1.2 million entities in 95 MB. IFC++ reads this file in 0.3 s, and converts its geometry in 0.4 s (AMD Ryzen 9 7940HS, 8 cores)
- [How the model is written](examples/IndustrialHall/README.md#how-the-model-is-written): equal parts share one geometry, bolts connect their assemblies, doors and windows fill openings


## Showcase: an office tower, written with IFC++

The example [OfficeTower](examples/OfficeTower) writes a tower with 12 storeys and a basement: steel frame with composite floors, concrete cores, facade units, furnished offices, building services with their plant rooms, a solar facade, a Japanese roof garden with a cafe, and the plaza in front of it.

<p align="center">
  <a href="examples/OfficeTower"><img
    src="examples/OfficeTower/OfficeTower.jpg"
    width="100%" alt="Corner of the office tower with its lobby at dusk"></a>
</p>
<p align="center">
  <img src="examples/OfficeTower/OfficeTower_garden.jpg" width="100%" alt="Roof garden in Japanese style at dusk: stone lantern, maples, pond with a zigzag bridge, and the timber pavilion with the garden cafe">
</p>
<p align="center">
  <img src="examples/OfficeTower/OfficeTower_office.jpg" width="49%" alt="Office floor with work places, meeting room and tea kitchen">
  <img src="examples/OfficeTower/OfficeTower_lobby.jpg" width="49%" alt="Lobby with reception, main stair and revolving doors">
</p>
<p align="center">
  <img src="examples/OfficeTower/OfficeTower_structure.jpg" width="49%" alt="Steel frame at the corner that hangs on diagonals, with composite floors, web openings and bolts">
  <img src="examples/OfficeTower/OfficeTower_services.jpg" width="49%" alt="Ducts, chilled water, sprinklers and cable trays above the ceiling">
</p>
<p align="center"><sub>All pictures are drawn from the meshes that IFC++ creates from the file. The light, the sky and the buildings in the background are added.</sub></p>

- View the model in the browser: [open OfficeTower in xeoIFC](https://xeofoundry.github.io/xeoIFC-apps/?load=https://raw.githubusercontent.com/ifcquery/ifcplusplus/master/examples/OfficeTower/OfficeTower.ifcZIP), without installing anything
- Download the model: [OfficeTower.ifcZIP](examples/OfficeTower/OfficeTower.ifcZIP) (28 MB, IFC4X3)
- The model has 78,683 products with 2,722 different parts, 310 rooms and outdoor areas, and 1,061,516 entities in 114 MB
- 27,309 ducts, pipes, cable trays and fittings are connected by ports, and the program checks that each of them reaches its plant
- [How the model is written](examples/OfficeTower/README.md#how-the-model-is-written): the building is described with parts and elements, without IFC classes. The [plan of the authoring layer](AUTHORING_PLAN.md) lists what is next


## Showcase: a glass high-rise, written with IFC++

The example [GlassTower](examples/GlassTower) writes a tower of 100 m for a real plot in Leipzig, Germany: two glass prisms with slanted plans and sloping glass roofs, their steel structure, furnished floors, building services, and the plaza between two open rivers.
It is a design study of our own, not a project of the city.

<p align="center">
  <a href="examples/GlassTower"><img
    src="examples/GlassTower/GlassTower.jpg"
    width="100%" alt="Two glass prisms with lit floors and glass crowns at dusk, seen from the crossing"></a>
</p>
<p align="center">
  <img src="examples/GlassTower/GlassTower_garden.jpg" width="49%" alt="Winter garden with maple and cafe tables below the sloping glass">
  <img src="examples/GlassTower/GlassTower_office.jpg" width="49%" alt="Office floor along the slanted facade">
</p>
<p align="center">
  <img src="examples/GlassTower/GlassTower_structure.jpg" width="49%" alt="Steel frame, composite floors and concrete cores of both prisms">
  <img src="examples/GlassTower/GlassTower_services.jpg" width="49%" alt="All ducts, pipes and machines of the tower, from the basements to the plant floor">
</p>
<p align="center"><sub>All pictures are drawn from the meshes that IFC++ creates from the file. The light, the sky and the buildings in the background are added.</sub></p>

- View the model in the browser: [open GlassTower in xeoIFC](https://xeofoundry.github.io/xeoIFC-apps/?load=https://raw.githubusercontent.com/ifcquery/ifcplusplus/master/examples/GlassTower/GlassTower.ifcZIP), without installing anything
- Download the model: [GlassTower.ifcZIP](examples/GlassTower/GlassTower.ifcZIP) (24 MB, IFC4X3)
- The model has 88,801 products with 4,097 different parts, 582 rooms and outdoor areas, and 1,233,594 entities in 106 MB
- It is georeferenced with `IfcMapConversion`. Outlines of the neighbours: GeoSN, dl-de/by-2-0
- 157 checks of a preliminary design cover the structure, the glass crowns and the escape ways. The program writes no model if one of them fails


## Showcase: glass shards between two existing blocks, written with IFC++

The example [GlassShards](examples/GlassShards) writes a second design for the same plot in Leipzig: three wedges of glass that split apart like shards. Their sharp edges point to the crossing, and two low wings connect them with the existing blocks.
The facade is glass from the ground to the roof. It is a design study of our own, not a project of the city.

<p align="center">
  <a href="examples/GlassShards"><img
    src="examples/GlassShards/GlassShards.jpg"
    width="100%" alt="Three glass shards with sharp edges and lit floors at dusk, seen from the crossing"></a>
</p>
<p align="center">
  <img src="examples/GlassShards/GlassShards_court.jpg" width="49%" alt="The crack between two shards with a red maple, seen over the open river">
  <img src="examples/GlassShards/GlassShards_office.jpg" width="49%" alt="Office floor in the sharp edge of the middle shard, with glass on both sides">
</p>
<p align="center">
  <img src="examples/GlassShards/GlassShards_structure.jpg" width="49%" alt="Steel frame and composite floors of the three shards around one concrete core, on piles">
  <img src="examples/GlassShards/GlassShards_services.jpg" width="49%" alt="All ducts, pipes and machines, from the basements to the plant floor">
</p>
<p align="center"><sub>All pictures are drawn from the meshes that IFC++ creates from the file. The light, the sky and the buildings in the background are added.</sub></p>

- View the model in the browser: [open GlassShards in xeoIFC](https://xeofoundry.github.io/xeoIFC-apps/?load=https://raw.githubusercontent.com/ifcquery/ifcplusplus/master/examples/GlassShards/GlassShards.ifcZIP), without installing anything
- Download the model: [GlassShards.ifcZIP](examples/GlassShards/GlassShards.ifcZIP) (31 MB, IFC4X3, georeferenced)
- The model has 122,144 products with 4,094 different parts, 649 rooms, and 1,544,853 entities in 136 MB
- 39,335 ducts, pipes, cable trays and fittings are connected by ports, and the program checks that each of them reaches its plant
- 129 checks of a preliminary design cover the structure, the foundations and the escape ways. The program writes no model if one of them fails


## Showcase: the Hamburg Tower, written with IFC++

The example [HamburgTower](examples/HamburgTower) writes an observation tower with a restaurant, a prize-winning student draft of 2005 by Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold: [www.hamburgtower.com](https://www.hamburgtower.com/).
A stair winds four times around a steel lattice, inside a hull of stainless steel wire mesh. The restaurant next to it lies below a convex shell. The dimensions are taken from the original drawings.

The example is a joint work of the three authors. All rights reserved, it is [not under the MIT license](examples/HamburgTower/LICENSE.txt) of IFC++.

<p align="center">
  <a href="examples/HamburgTower"><img
    src="examples/HamburgTower/HamburgTower.jpg"
    width="100%" alt="Observation tower with a spiral stair behind a translucent hull, and the restaurant below its shell on the hill"></a>
</p>
<p align="center">
  <img src="examples/HamburgTower/HamburgTower_top.jpg" width="49%" alt="The tower, the terrace and the restaurant from above">
  <img src="examples/HamburgTower/HamburgTower_terrace.jpg" width="49%" alt="Terrace between the restaurant and the entrance of the tower">
</p>
<p align="center">
  <img src="examples/HamburgTower/HamburgTower_stair.jpg" width="49%" alt="Spiral stair between the hull and the lattice">
  <img src="examples/HamburgTower/HamburgTower_lattice.jpg" width="49%" alt="Lattice of steel tubes with the lift shaft and the entrance, the hull is hidden">
</p>
<p align="center"><sub>All pictures are drawn from the geometry in the file. The light, the sky and the land around the hill are added.</sub></p>

- View the model in the browser: [open HamburgTower in xeoIFC](https://xeofoundry.github.io/xeoIFC-apps/?load=https://raw.githubusercontent.com/ifcquery/ifcplusplus/master/examples/HamburgTower/HamburgTower.ifcZIP), without installing anything
- Download the model: [HamburgTower.ifcZIP](examples/HamburgTower/HamburgTower.ifcZIP) (3.0 MB, IFC4X3, georeferenced)
- The model has 9,481 products with 1,958 different parts, down to the bolts of the lattice, the wires of the railings and the furniture of the restaurant
- [How the model is written](examples/HamburgTower/README.md#how-the-model-is-written): the curves of the stair and the hull are functions of the angle that a visitor has walked


## Tectonica: desktop program based on IFC++

[Tectonica](https://github.com/ifcquery/Tectonica) is a free desktop viewer built on IFC++, with Qt and WebGPU: view, check, edit, split and merge IFC models, together with meshes, point clouds and terrain in one scene.
It is the successor of IfcSplitAndMerge, and a larger example of how IFC++ is used in an application. Download here for free: [github.com/ifcquery/Tectonica](https://github.com/ifcquery/Tectonica)


## Web-based alternative: xeoIFC

IFC++ is made for native C++ applications. For applications in the browser, [xeoIFC](https://github.com/xeofoundry/xeoIFC) is the web-based alternative.
It is written in Rust, which works better in the browser than C++, and uses WebAssembly and WebGPU.

**High performance in the browser** Load IFC models like the [Garabit viaduct](https://xeofoundry.github.io/xeoIFC/showcase/garabit/)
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

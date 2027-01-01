# ABOUT IFC++

IFC++ is an open source C++ library for reading, writing and processing building models in the IFC format (Industry Foundation Classes).

- Reads IFC files (`.ifc` and `.ifcZIP`) from IFC2X to IFC4X3. Older versions are converted to IFC4X3 when loading.
- All IFC entities and types are available as C++ classes, to read, change or create models, and write them into a file
- Creates models from parts and elements, without dealing with placements, relationships and GUIDs, also in a file from another application
- Converts the geometry of the model into triangle meshes, for example for a viewer
- Checks models: the rules of the IFC schema, and elements that overlap
- [MIT license](LICENSE.txt)


## Tectonica: the IFC viewer built on IFC++

**A 343 MB IFC file with 4.4 million entities, on the screen 1.5 seconds after the program start.**
[Tectonica](https://github.com/ifcquery/tectonica) is a free desktop program to view, check, edit, split and merge IFC models. It shows what IFC++ can do in an application.

**[Download Tectonica for Windows](https://github.com/ifcquery/tectonica/releases)** (free, installer or zip)

<p align="center">
  <a href="https://github.com/ifcquery/tectonica"><img
    src="https://raw.githubusercontent.com/ifcquery/tectonica/HEAD/images/s-office-section.jpg"
    width="100%" alt="Tectonica with an office floor cut open by a section plane: desks, meeting tables, washrooms and stair, with hatched walls"></a>
</p>
<p align="center">
  <a href="https://github.com/ifcquery/tectonica#examples-with-public-models"><img src="https://raw.githubusercontent.com/ifcquery/tectonica/HEAD/images/sixty5.jpg" width="32%" alt="Residential tower Sixty5 in Tectonica"></a>
  <a href="https://github.com/ifcquery/tectonica#examples-with-public-models"><img src="https://raw.githubusercontent.com/ifcquery/tectonica/HEAD/images/acerno.jpg" width="32%" alt="Bridge Viadotto Acerno with its alignment and terrain in Tectonica"></a>
  <a href="https://github.com/ifcquery/tectonica#examples-with-public-models"><img src="https://raw.githubusercontent.com/ifcquery/tectonica/HEAD/images/ltu-a-house.jpg" width="32%" alt="University building LTU A-House with courtyards and terrain in Tectonica"></a>
</p>
<p align="center"><sub>Above: S_Office, cut by a section plane. Below: Sixty5 (buildingSMART International, CC BY 4.0), Viadotto Acerno, LTU A-House.
<a href="https://github.com/ifcquery/tectonica#models-in-the-examples">Sources of the models</a></sub></p>

- **Fast:** Sixty5 (343 MB) is loaded in 1.0 s, LTU A-House (3.4 million entities) in 1.0 s, S_Office in 0.7 s. [All loading times](https://github.com/ifcquery/tectonica#loading-times), measured on a laptop with public models that you can try yourself
- **View:** section planes, measuring, walking, storeys, 2D drawings as SVG or PDF, and a search in names, properties, materials and classifications
- **Check:** clashes, IDS rules, BCF issues, comparison of two models, tables as CSV or XLSX
- **Edit, split and merge:** change, move and delete objects with undo, write one file for each storey or class, merge several models into one IFC file
- **More than IFC:** plant models (AVEVA RVM), steel parts (DSTV NC), glTF, meshes, point clouds, LandXML and terrain, together in one scene
- **Private:** works offline, and uses the internet only if you ask for it

Tectonica is the successor of IfcSplitAndMerge.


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
- [IndustrialHall](examples/IndustrialHall): creates a steel hall with all plates, bolts and welds, foundations, loading docks and offices, checked by a structural design
- [OfficeTower](examples/OfficeTower): creates an office tower with structure, facade, furnished interior, building services, roof garden and plaza, with a preliminary design and a clash check
- [GlassShards](examples/GlassShards): creates a high-rise of three glass shards with sharp edges that connect two existing blocks, with structure, building services, a georeferenced site, a preliminary design and a clash check
- [OrganPipes](examples/OrganPipes): creates a high-rise of seventeen round glass pipes on the same plot, with flat slabs on round columns, three cores, furnished floors, a preliminary design and a clash check
- [SimpleViewerExampleQt](examples/SimpleViewerExampleQt): viewer with Qt and OpenGL

The programming interface has changed since earlier versions, see [MIGRATION.md](MIGRATION.md).

## Showcase: an industrial hall, written with IFC++

The example [IndustrialHall](examples/IndustrialHall) writes the complete model of a distribution hall of 120 m x 72 m: steel frames with all plates, bolts and welds, foundations, 14 loading docks, walls, roof, and an office building.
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
<p align="center">
  <img src="examples/IndustrialHall/IndustrialHall_weld.png" width="66%" alt="The top flange of a rafter at its end plate. Left: the bevel of the flange, the welds are hidden. Right: the butt weld of the flange and the fillet welds of the web">
</p>
<p align="center"><sub>Each weld is designed according to EN 1993-1-8 and is an IfcFastener of its own. Left: the flange of a rafter with its bevel for a butt weld, the welds are hidden. Right: with the welds.</sub></p>

- Download the model: [IndustrialHall.ifcZIP](examples/IndustrialHall/IndustrialHall.ifcZIP) (2.4 MB, IFC4X3). It has 22,633 products, 6,438 of them are bolts and anchors, and 4,832 are welds
- The example also writes several halls into one file. Ten halls are 226,330 products and 1.6 million entities in 128 MB. IFC++ reads this file in 0.3 s, and converts its geometry in 0.5 s (AMD Ryzen 9 7940HS, 8 cores)
- [How the model is written](examples/IndustrialHall/README.md#how-the-model-is-written): equal parts share one geometry, bolts connect their assemblies, welds join their parts, doors and windows fill openings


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


## Showcase: glass shards between two existing blocks, written with IFC++

The example [GlassShards](examples/GlassShards) writes a high-rise of 100 m for a real plot in Leipzig, Germany: three wedges of glass that split apart like shards. Their sharp edges point to the crossing, and two low wings connect them with the existing blocks.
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
- Download the model: [GlassShards.ifcZIP](examples/GlassShards/GlassShards.ifcZIP) (31 MB, IFC4X3). It is georeferenced with `IfcMapConversion`. Outlines of the neighbours: GeoSN, dl-de/by-2-0
- The model has 122,144 products with 4,094 different parts, 649 rooms, and 1,544,853 entities in 136 MB
- 39,335 ducts, pipes, cable trays and fittings are connected by ports, and the program checks that each of them reaches its plant
- 129 checks of a preliminary design cover the structure, the foundations and the escape ways. The program writes no model if one of them fails


## Showcase: organ pipes of glass around a court, written with IFC++

The example [OrganPipes](examples/OrganPipes) writes another high-rise of 100 m for the same plot: seventeen round pipes of glass around a court that opens to the crossing. Two rows of pipes step down to the existing blocks and join them.
It is a design study of our own, not a project of the city.

<p align="center">
  <a href="examples/OrganPipes"><img
    src="examples/OrganPipes/OrganPipes.jpg"
    width="100%" alt="Seventeen round glass pipes of different heights with lit floors at dusk, seen from the crossing"></a>
</p>
<p align="center">
  <img src="examples/OrganPipes/OrganPipes_court.jpg" width="49%" alt="The court between the pipes with a red maple">
  <img src="examples/OrganPipes/OrganPipes_terrace.jpg" width="49%" alt="Garden with a red maple on the roof of a pipe">
</p>
<p align="center"><sub>All pictures are drawn from the meshes that IFC++ creates from the file. The light, the sky and the buildings in the background are added.</sub></p>

- View the model in the browser: [open OrganPipes in xeoIFC](https://xeofoundry.github.io/xeoIFC-apps/?load=https://raw.githubusercontent.com/ifcquery/ifcplusplus/master/examples/OrganPipes/OrganPipes.ifcZIP), without installing anything
- Download the model: [OrganPipes.ifcZIP](examples/OrganPipes/OrganPipes.ifcZIP) (18 MB, IFC4X3). It is georeferenced with `IfcMapConversion`. Outlines of the neighbours: GeoSN, dl-de/by-2-0
- The model has 42,668 products with 3,359 different parts, 466 rooms, and 706,213 entities in 76 MB. Building services are not part of it
- 50 checks of a preliminary design cover the structure, the foundations and the escape ways. The program writes no model if one of them fails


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

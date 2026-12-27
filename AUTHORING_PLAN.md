# Plan: an authoring API for IFC++

Stages 1, 2, 3 and 5 are done (2026-12-27). The next one is stage 4.

## Starting point

IFC++ can already write any model, because every entity and every attribute is accessible. What is missing is the level between the building and the entities:

- The example [CreateIfcWallAndWriteFile](examples/CreateIfcWallAndWriteFile/src/main.cpp) needs 363 lines for one wall with one opening. Each application writes the same helper functions again: placements, profiles, representations, relations, GUIDs, owner history
- Nothing told the author that a model is wrong. IFC++ had no check of the schema rules
- [IndustrialHall](examples/IndustrialHall) and [OfficeTower](examples/OfficeTower) each had such a level of their own, 2,120 lines and 3,150 lines. They have grown from the same idea and have the same structure

This level is now a part of the library: [Author.h](IfcPlusPlus/src/ifcpp/authoring/Author.h). Both examples use it. It has been tested with a model of 79,477 products and 1,051,486 entities, which is written without an error of the schema.
The building description of 6,600 lines contains no IFC class.

## What it looks like

A wall with a door. The [wall example](examples/CreateIfcWallAndWriteFile/src/main.cpp) with single IFC entities needs 363 lines, and has no door in its opening:

```cpp
#include <ifcpp/authoring/Author.h>
using namespace ifcpp;

Author a("My application", "My project");
a.setSite("Site", rect(0, 0, 20000, 20000));
a.setBuilding("House");
const int ground = a.addStorey("Ground floor", "", 0);

PartDef* wall = a.part(Kind::WALL, "Wall 200", "", "C30/37", "concrete", { a.box(0, 0, 0, 5000, 200, 3000) });
PartDef* door = a.part(Kind::DOOR, "Door 1010 x 2130", "", "Oak", "oak", { a.box(0, 60, 0, 1010, 130, 2130) });
door->width = 1010;
door->height = 2130;

Element w = a.place(wall, frameAt(1000, 1000, 0), ground);
Element hole = a.opening(w, frameAt(2000, 1000, 0), 1010, 200, 2130);
a.fill(hole, a.place(door, frameAt(2000, 1000, 0), ground));

a.checkClashes(std::cout, 1);
a.write("house.ifc", std::cout);
```

It writes 134 entities, and the file has no errors of the schema.

The principles:

1. **Parts and elements.** A part is described once and placed often. Equal parts are recognised and share geometry, type, mark, properties and quantities. This is what keeps the file small: 79,477 products have 2,436 parts
2. **Relations are collected.** One relation for all elements of a storey, a type, a material or a property set, written at the end
3. **No model with silent errors.** Wrong input throws an exception, with the name of the part and the position if they are known: unknown materials and styles, bodies without a volume, coordinate systems with wrong axes, missing sizes, a GlobalId that is used twice, properties that are set after the part was placed.
   If a call fails after it has created entities, `finish()` and `write()` refuse the incomplete model
4. **The same input gives the same file.** The GUIDs are made from the storey or the parent element, the name and the position, so that two versions of a building can be compared. An element that is moved or renamed gets a new one. The mark is not used, because marks are running numbers
5. **No IFC class in the header.** Programs that use the API compile fast, and the API stays the same when the schema changes

## Stages

Each stage is useful by itself and can be released. The two examples are the tests: their files must not change, except where a stage intends it.

### 1. Move the level into the library: done

- New folder `IfcPlusPlus/src/ifcpp/authoring` with `Geometry`, `Author` and the table of the kinds, in the namespace `ifcpp`. OfficeTower uses it from there
- Remove what is special for the tower: the application name in the GUIDs and in the owner history, the date, the cost groups according to DIN 276 become optional, the table of the colours becomes `addStyle()`
- Done when: OfficeTower writes exactly the same data section as before, apart from the new GUIDs, and the wall example has a second version with the API
- Result: all 1,049,232 lines of the file were the same as before, apart from the GUIDs. [mainWithAuthor.cpp](examples/CreateIfcWallAndWriteFile/src/mainWithAuthor.cpp) has 45 lines
- The move and the new checks brought up mistakes in OfficeTower that nobody had seen. They are corrected: the properties of the sprinklers were lost, three kinds of products had the property `Reference` twice, lift doors were described as swing doors, the coordinate system of the bench slats was mirrored

### 2. Open it for everything the API does not cover: done

- `author.ifc(element)` and `author.ifc(part)` return the IFC entity, so that each attribute can still be set directly. Without this, users would have to choose between the API and IFC++
- Kinds of parts can be added by the application. Today they are a fixed table with 124 lines
- `Author(shared_ptr<BuildingModel>)`: add elements, property sets and types to a model that was loaded from a file. This needs its units, contexts, storeys and existing GUIDs
- Done when: a program adds a door to a file from another application, and all other entities stay as they are
- Result: [AddDoorToFile](examples/AddDoorToFile/src/main.cpp) was tested with 429 files of different applications and versions, IFC2X to IFC4X3. 231 of them have a straight wall with enough space, and got a door. Compared with loading and writing without the door, no line has changed, and the volume of the wall is smaller by the opening
- Also added: `addProperties()` for the property sets of a single element, and `add()` for entities that the application creates itself
- Limits: IFC++ writes IFC4X3, also if the file had an older version. Existing elements can be changed only through `ifc()`. Objects that are placed on a grid or an alignment can't get new parts

### 3. Structures: bring IndustrialHall onto the same level: done

- `IndustrialHall` had its own level. From the hall: rolled sections by name, cut ends of members, bolts with nut and washers, assemblies with marks, reinforcement
- `IndustrialHall/src/Kit.cpp` with 1,884 lines is removed
- Done when: the model of the hall has the same products, marks, weights and geometry as before
- Result: all products of one hall and of ten halls have the same names, marks, positions, geometry, openings and bolted connections as before. The 16,161 meshes of a hall have the same triangles and the same volumes. `Kit` and `Sections` with 2,400 lines are replaced by [HallAuthor](examples/IndustrialHall/src/HallAuthor.h) with 165 lines
- New in the API: `steelSection()`, `member()`, `plate()`, `bolt()`, `anchor()`, `reinforcingBar()`, `Assembly`, cut ends of extrusions (`Body::cuts`), several buildings on one site, `connectWith()` for groups of bolts, `writePartList()`
- One weight has changed: two insulation layers at the ridge are 0.04 % lighter, because the cut is now a part of the volume. The mesh confirms the new value
- The properties of the parts have the names of the library now: `Component.Mark` instead of `Fabrication.PartMark`. The type of a part has the name of the part, "IPE600" instead of "Rafter". The GUIDs are new
- The weight of a part is a number in kg now. It was a text in OfficeTower ("2047 kg"), these 2,415 lines of its file have changed

### 4. Building services

- `Network` from the tower: paths with bends, tees, end caps, ports and systems. Reducers are missing in the example. The sizes, materials and fittings become a table that the application passes in
- The check that each part is connected with its plant
- Done when: OfficeTower uses it from the library

### 5. Checks: done

- Rules of the schema: mandatory attributes, sizes of lists, allowed types, unique GUIDs, one container for each element, and the most important WHERE rules. This also helps users who only read files. For OfficeTower this check was done with a separate program
- Clash check with the exact meshes instead of convex pieces and bounding boxes. The geometry module of IFC++ already creates these meshes
- Done when: both examples are free of errors, and a set of wrong files is reported correctly
- Result: `checkSchema()` in [SchemaCheck.h](IfcPlusPlus/src/ifcpp/model/SchemaCheck.h) checks the attributes, the inverse attributes, the GUIDs, the spatial structure and 243 WHERE rules, in created and in loaded models. The checks of the attributes are generated from the EXPRESS schema, like the classes.
  `ClashCheck` in [ClashCheck.h](IfcPlusPlus/src/ifcpp/geometry/ClashCheck.h) finds products whose meshes overlap, with the depth and the place of the overlap. `Author::checkClashes()` uses it, and checks bolts, anchors and reinforcing bars too
- [CheckFile](examples/CheckFile/src/main.cpp) does both checks for any file. Its folder [wrong_files](examples/CheckFile/wrong_files) has 15 files with 310 errors that are marked in the files. `ctest` compares them with the errors that are found
- The clash check was compared with another method, random points and rays, for 48,892 pairs of elements from real files. It missed no overlap above the tolerance of 2 mm. Of 16,346 reported clashes, 28 could not be confirmed, and 32 are thin layers that already vanish if one element is moved by 2 mm
- Both examples had real mistakes that the old check could not see, so their models have changed. In the tower there were 274 clashes: ducts through beams without an opening, anchor bolts that reached below the base slab, basement pipes through posts, embedded plates that reached past the corner of the core, tie rods of the canopy that ended in the soffit. In the hall, rooflights stood in the insulation, and bolts of the verge touched the wall panels
- `PartDef::clash` has two new values for parts that are meant to overlap: `IN_CONCRETE` for cast-in parts, and `IN_STEEL` for bolts, because rolled sections are modelled without holes
- Limits: about 100 WHERE rules are not checked, mostly those of structural analysis, textures, and the lining of doors and windows. The depth of a clash is an estimate for bodies with recesses. In a loaded model, `Author::checkClashes()` checks only the new elements

### 6. More geometry, when there is a need for it

- Boolean operations between bodies, profiles with arcs (`IfcIndexedPolyCurve`), sweeps along a curve, profile and layer sets as materials
- Georeferencing (`IfcMapConversion`), alignments for roads and bridges

## Not planned

- A parametric modeller with constraints. The program that uses the API is the parametric model
- Structural design in the library. Design.cpp shows how an application does it with the data of its model
- A layer for other languages, before the C++ interface has settled

## Decisions

| Question | Decision |
|---|---|
| Kinds as a fixed table, or IFC classes as template parameters (`part<IfcWall>(...)`)? | Table with own entries. Templates would bring the IFC headers with 2 MB into each file that uses the API |
| Exceptions or messages for wrong input? | Exceptions while authoring. Reading stays as it is, with messages |
| Millimetres, or a free choice of the unit? | The program always works in millimetres. The file can have millimetres or metres, a loaded file keeps its unit |
| One library or a separate one? | One. The folder has 4,600 lines, and needs only the other parts of IFC++ |

Suggested order: stages 1 and 2 as the first release, because they decide the interface. Then 3, 5, 4. Stage 6 only on demand.

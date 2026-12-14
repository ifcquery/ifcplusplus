# Upgrading programs that use IFC++

Reading, writing and creating geometry is much faster now and needs a fraction of the memory, and the geometry is more accurate.
Some changes of the programming interface were necessary for this. Most programs need only a few small changes, and the compiler shows where.

Three things are **not** found by the compiler: [casts to select types](#select-types), [changes of shared geometry](#geometry-is-shared), and [changed behaviour](#changed-behaviour).

- [Project settings](#project-settings)
- [IFC classes](#ifc-classes)
- [Model, reader and writer](#model-reader-and-writer)
- [Geometry](#geometry)
- [Changed behaviour](#changed-behaviour)


## Project settings

With CMake, linking the target is enough. It adds the include folders and definitions:

```cmake
find_package(IFCPP REQUIRED)		# or add_subdirectory(ifcplusplus)
target_link_libraries(MyApplication PRIVATE IFCPP::IfcPlusPlus)
```

Without CMake, these settings are needed:

- include folders `IfcPlusPlus/src`, `IfcPlusPlus/src/ifcpp/IFC4X3/include` and `IfcPlusPlus/src/external/Carve/src/include`
- definition `IFCQUERY_STATIC_LIB`, because the library is always static
- C++17 or newer

`cmake --install` copies the library into the folder `lib`, before it was `bin`.

For Visual Studio projects, the property sheet `IfcPlusPlus/IfcPlusPlus.props` contains these settings.

The libraries glm, earcut, RapidJSON, nowide and zippy were only used in a few places, and are not part of IFC++ any more.
If your program uses them, add them to your own project.

The headers of IFC++ don't contain `using namespace IFC4X3;` any more, and include only what they need themselves. Add the line to your source files if it is missing,
and include the headers of all classes that you use, for example `IfcWall.h`.


## IFC classes

### Select types

Select types such as `IfcAxis2Placement` or `IfcValue` were base classes of their members. Now they are only a second name for the common base class of their members.
Most of the memory of a model was needed for these additional base classes.

The type of an attribute has the same name as before, and can be used in the same way. But a cast to a select type does not test any more if an object belongs to it.
Use the function with the name of the select type instead:

```cpp
// before
if( dynamic_pointer_cast<IfcActorSelect>( object ) ) { /* ... */ }
```
```cpp
// now
if( object && isIfcActorSelect( *object ) ) { /* ... */ }
```

Casts to one of the members work as before:

```cpp
shared_ptr<IfcAxis2Placement3D> placement = dynamic_pointer_cast<IfcAxis2Placement3D>( local_placement->m_RelativePlacement );
```

A forward declaration like `class IfcValue;` does not compile any more. Include `IfcValue.h` instead.

### Lists of numbers

Lists of numbers were lists of objects, for example `std::vector<shared_ptr<IfcPositiveInteger> >`. Now they contain the numbers: `std::vector<int>` and `std::vector<double>`,
or `List2D<int>` and `List2D<double>` for lists of lists.

```cpp
// before
for( const std::vector<shared_ptr<IfcLengthMeasure> >& point : point_list->m_CoordList )
{
	double x = point[0]->m_value;
}
```
```cpp
// now
for( const auto& point : point_list->m_CoordList )
{
	double x = point[0];
}
```

`List2D` can be used like a vector of vectors, but the rows can't be changed in length:

```cpp
point_list->m_CoordList.push_back( { 0.0, 0.0, 3.5 } );
size_t num_points = point_list->m_CoordList.size();
double z = point_list->m_CoordList[0][2];
```

<details>
<summary>All attributes that have changed</summary>

| | |
|---|---|
| `List2D<double>` | `IfcCartesianPointList2D::m_CoordList`, `IfcCartesianPointList3D::m_CoordList`, `IfcColourRgbList::m_ColourList`, `IfcRationalBSplineSurfaceWithKnots::m_WeightsData`, `IfcStructuralLoadConfiguration::m_Locations`, `IfcTextureVertexList::m_TexCoordsList`, `IfcTriangulatedFaceSet::m_Normals` |
| `List2D<int>` | `IfcIndexedPolygonalFaceWithVoids::m_InnerCoordIndices`, `IfcIndexedTriangleTextureMap::m_TexCoordIndex`, `IfcTextureCoordinateIndicesWithVoids::m_InnerTexCoordIndices`, `IfcTriangulatedFaceSet::m_CoordIndex` |
| `std::vector<double>` | `IfcBSplineCurveWithKnots::m_Knots`, `IfcBSplineSurfaceWithKnots::m_UKnots`, `m_VKnots`, `IfcLightDistributionData::m_SecondaryPlaneAngle`, `m_LuminousIntensity`, `IfcMaterialLayerWithOffsets::m_OffsetValues`, `IfcMaterialProfileWithOffsets::m_OffsetValues`, `IfcOpenCrossProfileDef::m_Widths`, `m_Slopes`, `IfcPolynomialCurve::m_CoefficientsX`, `m_CoefficientsY`, `m_CoefficientsZ`, `IfcRationalBSplineCurveWithKnots::m_WeightsData`, `IfcStructuralLoadCase::m_SelfWeightCoefficients`, `IfcSurfaceReinforcementArea::m_SurfaceReinforcement1`, `m_SurfaceReinforcement2`, `IfcTextureCoordinateGenerator::m_Parameter`, `IfcTextureVertex::m_Coordinates`, `IfcVirtualGridIntersection::m_OffsetDistances` |
| `std::vector<int>` | `IfcArcIndex::m_vec`, `IfcLineIndex::m_vec`, `IfcBSplineCurveWithKnots::m_KnotMultiplicities`, `IfcBSplineSurfaceWithKnots::m_UMultiplicities`, `m_VMultiplicities`, `IfcIndexedColourMap::m_ColourIndex`, `IfcIndexedPolygonalFace::m_CoordIndex`, `IfcPolygonalFaceSet::m_PnIndex`, `IfcRecurrencePattern::m_DayComponent`, `m_WeekdayComponent`, `m_MonthComponent`, `IfcReference::m_ListPositions`, `IfcRelConnectsPathElements::m_RelatingPriorities`, `m_RelatedPriorities`, `IfcTextureCoordinateIndices::m_TexCoordIndex`, `IfcTriangulatedFaceSet::m_PnIndex`, `IfcTriangulatedIrregularNetwork::m_Flags` |
| `double[3]` | `IfcCartesianPoint::m_Coordinates` (as before) and `IfcDirection::m_DirectionRatios`. Coordinates that don't exist are `NAN`, for example z of a 2D point |

</details>

### Inverse attributes

Inverse attributes have the type `WeakPtrVector<IfcRelAggregates>` instead of `std::vector<weak_ptr<IfcRelAggregates> >`, which needs 8 bytes instead of 24 if the list is empty.
It has the usual functions of `std::vector`, so loops compile without changes. Only references to the list itself need `auto`:

```cpp
const auto& decomposed_by = object_definition->m_IsDecomposedBy_inverse;
```

### Access to attributes by name

`getAttributes` and `getAttributesInverse` still return the name and value of each attribute. Numbers and lists are returned as temporary objects of the types
`IntegerAttribute`, `RealAttribute` and `AttributeObjectVector`. Changing one of these does not change the entity.

### Creating objects by name

`EntityFactory::createEntityObject( "IFCWALL" )` returns a `shared_ptr` instead of a raw pointer that had to be deleted.


## Model, reader and writer

### Entities of a model

`BuildingModel::getMapIfcEntities()` returns a container that needs less memory than `std::unordered_map`. After loading a file, the entities have the same order as in the file.
The usual functions (`find`, `size`, `emplace`, `erase`, loops, ...) work as before, only the type has changed:

```cpp
// before
const std::unordered_map<int, shared_ptr<BuildingEntity> >& map_entities = ifc_model->getMapIfcEntities();
```
```cpp
// now
const auto& map_entities = ifc_model->getMapIfcEntities();
```

### Reading and writing

Existing code compiles without changes. Much memory is saved by writing directly into a file instead of a `std::stringstream`:

```cpp
std::ofstream file( "model.ifc", std::ios::binary );
WriterSTEP writer;
writer.writeModelToStream( file, ifc_model );
```

- `ReaderSTEP::loadModelFromBuffer` is new, for files that are already in memory.
- Messages can be sent from several threads, but never at the same time. A program with a user interface has to pass them on to its own thread.
- If a callback function throws an exception, it is passed on to the program that called `loadModelFromFile` or `convertGeometry`. Before, this ended the complete program.
- On Linux, a file must not be shortened by another program while it is loaded, because it is mapped into memory. Windows prevents this.
- `ReaderSTEP::readSingleStepLine` and `readEntityArguments` don't exist any more. Functions in `ReaderUtil.h` and `WriterUtil.h` that read or write a single attribute have been replaced.
- The exception `UnknownEntityException` was only used inside of the reader, and has been removed.

### Loops in several threads

The macro `FOR_EACH_LOOP` has been replaced by a function. It also uses several threads with compilers that don't support `std::execution::par`:

```cpp
// before
FOR_EACH_LOOP vec_products.begin(), vec_products.end(), [&]( const shared_ptr<IfcProduct>& product ) { checkProduct( product ); } );
```
```cpp
// now, with #include <ifcpp/model/ParallelLoop.h>
parallelFor( vec_products.size(), 10, [&]( size_t ii ) { checkProduct( vec_products[ii] ); } );
```


## Geometry

### Geometry is shared

If several products or items have the same geometry, they use the same mesh sets, polylines, points and texts. Functions like `meshset->transform( ... )` or `meshset->invert()`, and new values in `meshset->vertex_storage`,
also change all other products with this geometry. Change a copy instead:

```cpp
shared_ptr<carve::mesh::MeshSet<3> > copy( meshset->clone() );
```

`ItemShapeData::applyTransformToItem` and `ProductShapeData::applyTransformToProduct` do this already.

### Faces and triangles

Faces can have any number of corners, and adjacent faces in the same plane are combined more often than before. There is a function for programs that need triangles:

```cpp
std::vector<uint32_t> triangles;
MeshOps::triangulateMeshSet( *meshset, triangles );
for( uint32_t index : triangles )
{
	const vec3& point = meshset->vertex_storage[index].v;
}
```

`MeshOps::createRenderMesh` also creates normal vectors and the lines of sharp edges.

### Access to vertices, faces and edges

Vertices, faces and edges are stored in one block of memory, and are connected with pointers of 4 bytes instead of 8. They can be used like normal pointers, but need an explicit type:

```cpp
// before
auto* edge = face->edge;
std::vector<carve::mesh::Vertex<3> >& vertices = meshset->vertex_storage;
```
```cpp
// now
const carve::mesh::Edge<3>* edge = face->edge;
const auto& vertices = meshset->vertex_storage;
```

| Before | Now |
|---|---|
| `mesh->closed_edges` | `mesh->getClosedEdges()` |
| `mesh->is_negative`, `mesh->calcOrientation()` | `mesh->isNegative()` |
| `mesh->is_inner_mesh`, `mesh->m_volume` | removed. `mesh->volume()` is negative for the boundary of a void |

### Replaced functions

| Before | Now |
|---|---|
| `MeshOps::retriangulateMeshSetForExport` | `MeshOps::triangulateMeshSet` |
| `CSG_Adapter::computeCSG( ..., carve::csg::CSG::A_MINUS_B, ... )` | `CSG_Adapter::computeCSG( ..., MeshBoolean::Operation::A_MINUS_B, ... )` |
| `MeshOps::checkMeshSetValidAndClosed` | `meshset->isClosed()` |
| `MeshOps::simplifyMeshSet`, `resolveOpenEdges`, `MeshSimplifier`, `CarveMeshNormalizer`, `EdgeLoopFinder` | not necessary any more, removed |
| `PlacementConverter::convertIfcAxis2Placement3D`, `convertIfcPlacement`, `convertTransformationOperator` | `PlacementConverter::getMatrix` |
| `PlacementConverter::getWorldCoordinateSystem` | removed, it was not used |
| `FaceConverter::createTriangulated3DFace` | `FaceBuilder::addLoop` and `createFace` |
| `GeometryConverter::m_clear_memory_immedeately` | not necessary any more, removed |
| `ConverterOSG::getMapRepresentationToSwitch` | removed, the map was always empty |
| `UnhandledRepresentationException` | errors are sent as messages to the callback function |
| `polyhedron.createMesh( carve::input::opts(), eps )` | `polyhedron.createMesh( eps )` |
| `meshset->faceBegin()`, `faceEnd()` | loops over `meshset->meshes` and `mesh->faces` |
| `carve::geom2d::signedArea`, `pointInPolySimple` | `GeomUtils::signedArea`, `getPointPosition` |
| `carve::exception::str()` | `what()` |

### Removed functions

Functions that IFC++ does not use itself have been removed, for example from `GeomUtils` (also `Ray`, `Plane` and `intersectRayPlane`), `MeshOps`, `GeomDebugDump`, `SceneGraphUtils` and `ConverterOSG`.
The converter classes for curves, profiles, faces, solids, styles etc. have a smaller interface. They are normally used only by the library itself.

Only the parts of Carve that IFC++ needs are left: mesh sets and the classes to create them, vectors, planes, matrices and bounding boxes.
Polyhedra, octrees, `geom2d` and the boolean operations have been removed. `CSG_Adapter` uses the new class `MeshBoolean` instead.

These settings of `GeometrySettings` have been removed, because the code that used them does not exist any more: `m_callback_simplify_mesh`, `m_mergeAlignedEdges`, `m_maxNumFaceEdges`, `m_mapCsgTimeTag`,
`setMinTriangleArea`, `setEpsilonCoplanarAngle` and `setRenderBoundingBoxes`.


## Changed behaviour

### Reading files

- A value that does not exist in an enumeration is reported, and the attribute is `nullptr`. Before, it was replaced by the first value of the enumeration without a message.
- References to entities with the wrong type are reported. Lists don't contain `nullptr` elements in this case.
- If several entities have the same id, the first one is used, and an error is reported.
- If loading is canceled, the model is empty afterwards.
- A file without `HEADER` section is read, with an error message.
- Entities of older IFC versions that don't exist any more are replaced by their successors, for example `IfcProxy` by `IfcBuildingElementProxy`. Before, some of them were lost.
  Attributes are assigned correctly if their order was different, for example the attributes of `IfcTask` in IFC2X3.
- If an apostrophe or a semicolon is missing, only this statement is damaged, and an error is reported.
- Numbers that are too large are reported. The currency of an IFC2X3 file is `EUR` instead of `.EUR.`.

### Writing files

- The schema in the header is always `IFC4X3_ADD2`, because the entities are written in this version. Before, it was the schema of the loaded file, for example `IFC2X3`.
- Numbers smaller than 0.00001 are written with an exponent, for example `1.2E-07`. Before, the last digits of small numbers were lost.

### Geometry

- Cylinders, spheres, B-spline surfaces and other curved surfaces are divided into faces depending on their curvature. Before, only the boundary of the face was used.
- Alignment curves and placements along them (`IfcLinearPlacement`) are supported, as well as `IfcSectionedSolidHorizontal`.
- If an opening could not be subtracted, the complete product sometimes disappeared. This does not happen any more.
- Bodies that should be closed are repaired if they have small gaps, missing polygons, or faces with the wrong orientation.
- Faces with damaged coordinates (not a number, or more than 1e15 m away from the origin) are left out, with a message.
- Operands of boolean operations that are not closed are repaired too. If this is not possible, the faces of the first operand are only cut, and the second operand is ignored, with a message.
- The parts of an `IfcCompositeProfileDef` are separate meshes, so that each of them is closed.
- Representations with the identifier `Clearance` are not converted, and `Body-Fallback` only if there is no `Body`. Openings with the identifier `Reference` are normally already part of the shape of the element,
  so they are only subtracted if there is still material of the element in the middle of the opening.
- `GeometrySettings::m_excludeIfcTypes` is empty by default. If the geometry of the openings themselves is not needed, `IFCOPENINGELEMENT` can be added. This saves time and memory, and the openings are still subtracted from the elements.
- Large circles get more points, so that the distance from the exact circle is limited. `setNumVerticesPerCircleGivenRadius` can be used to set a different rule. Both sides of a curved wall or pipe get the same number of points.
- Materials of product types and of layer sets are also used for the color of a product. The style of an item has priority over the style of its layer.
- If a `GlobalId` is used more than once, the first object keeps it. The others get a new one, which is the same in each run.
- Sites, buildings and facilities that are not connected with the project are added to it. Before, this was only done for one site.
- Nested objects, ports and systems are also part of the structure.
- Results don't depend on the number of threads, and are the same on Windows and Linux, apart from the last digit.

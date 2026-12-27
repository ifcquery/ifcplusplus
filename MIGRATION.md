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

- include folders `IfcPlusPlus/src` and `IfcPlusPlus/src/external/Carve/src/include`
- definition `IFCQUERY_STATIC_LIB`, because the library is always static
- C++17 or newer

`cmake --install` copies the library into the folder `lib`, before it was `bin`.

For Visual Studio projects, the property sheet `IfcPlusPlus/IfcPlusPlus.props` contains these settings.

The libraries glm, earcut, RapidJSON, nowide and zippy were only used in a few places, and are not part of IFC++ any more.
If your program uses them, add them to your own project.

The headers of IFC++ don't contain `using namespace IFC4X3;` any more, and include only what they need themselves. Add the line to your source files if it is missing,
and include [`Entities.h`](#one-header-for-all-classes) if you use IFC classes.


## IFC classes

### One header for all classes

The IFC classes don't have their own header files any more. All of them are in `Entities.h`, which includes the types and enumerations in `Types.h`. The classes themselves have the same names and attributes:

```cpp
// before
#include <IfcWall.h>
#include <ifcpp/IFC4X3/include/IfcLabel.h>
```
```cpp
// now
#include <ifcpp/IFC4X3/Entities.h>
```

Many files can be converted by replacing this regular expression with `#include <ifcpp/IFC4X3/Entities.h>`. It also finds headers of your own program if their names begin with `Ifc`, so check these.
It does not matter if the same line is in a file several times.

```
#include\s*[<"](ifcpp/IFC4X3/include/)?Ifc\w+\.h[>"]
```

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

A forward declaration like `class IfcValue;` does not compile any more. Include `ifcpp/IFC4X3/Types.h` instead.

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

New functions of `BuildingModel`, and of the container:

- `removeEntities` removes many entities at once. This is much faster than calling `removeEntity` in a loop. For a few entities of a large model, `removeEntity` is faster.
- `hasRemovedEntities` is true if `removeEntity` or `removeEntities` has been called. Entities that are erased directly from `getMapIfcEntities()` are not noticed.
- `insertEntityLists` inserts several lists of entities, in several threads if the model is empty and the ids are in ascending order.
- `addInverseAttributes` is a faster `resolveInverseAttributes`, only for models without any inverse attributes.
- `IdMap::tryEmplace` moves the value only if the id is not used yet. `IdMap::insertAscending` fills an empty map in several threads.
- `destroyStepObject` and `StepObjectRemovalScope` in `StepObjectAllocator.h` are used by the library to destroy entities.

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
- `WriterSTEP` can be canceled with `setCancelCheck`. The text in the stream is not complete then, so the file should be deleted.
- `WriterSTEP` can write into the stream from another thread than the caller, but never from two threads at the same time. This is only important for your own stream classes.
- `StepStream::m_map_entities` and `m_num_invalid_references` are new. They are used to find [references to removed entities](#writing-files).
- `StepReadContext` keeps at most `MAX_NUM_ERRORS` errors, with at most `MAX_ERROR_TEXT_LENGTH` characters each. `m_num_omitted_errors` is the number of the others.
- `readObjectList` in `ReaderUtil.h` has a new overload with a `StepReadContext&` as last parameter. It reports items without value. The function without this parameter still exists, and reports nothing.
- `findStatementInString` and `addMissingItemError` in `ReaderUtil.h` are new.

`StepListReader::size()` returns the number of items of the list as before, but has to search the text for it on every call. Existing loops still work. The new function `isEmpty()` is faster:

```cpp
// before, searches the list once per item
StepListReader list( arg );
for( size_t ii = 0; ii < list.size(); ++ii ) { readItem( list.next() ); }
```
```cpp
// now
StepListReader list( arg );
while( !list.isEmpty() ) { readItem( list.next() ); }
```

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

### Optional: mapped items with the same mesh sets

By default, the position of an `IfcMappedItem` is applied to its geometry, so each mapped item has its own mesh sets. With `GeometrySettings::setKeepMappedItemTransforms( true )`, all mapped items with the same source use the same mesh sets,
and the position is in `ItemShapeData::m_transform`. Models with many equal parts need much less memory then, and can be drawn with instances. The program has to use the matrix for the item and all its child items:

```cpp
void addItem( const ItemShapeData& item, carve::math::Matrix matrix )		// at first: product_shape.getTransform()
{
	if( item.m_transform )
	{
		matrix = matrix*( *item.m_transform );
	}
	// draw item.m_meshsets with the matrix ...
	for( const shared_ptr<ItemShapeData>& child : item.m_child_items )
	{
		addItem( *child, matrix );
	}
}
```

`ItemShapeData::bakeTransform` applies the matrices to the geometry afterwards. `ConverterOSG` creates a `MatrixTransform` for these items.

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

### New functions and parameters

Existing calls compile without changes, the new parameters are optional:

- `GeomUtils::isPolygonInside` checks if a polygon is inside of another one.
- `GeomUtils::ConversionCounter` throws a `BuildingException` if nested entities need too many conversions, see [limits](#limits-for-damaged-files).
- `CurveConverter::getHalfSpaceBoundary2D` returns the boundary of an `IfcPolygonalBoundedHalfSpace`, and corrects points that were converted from feet twice.
- `SplineConverter::convertBSplineCurve` has the parameters `begin_parameter` and `end_parameter`, and returns `false` if they are not valid. Before, it returned `void`.
- `Sweeper::connectPlacements` connects the same profile at several placements.
- `FaceConverter::createSurfaceMapping` has the parameter `isNotUsable`, to distinguish surfaces that are not supported or not valid from plane ones.
  For `IfcRectangularTrimmedSurface` and `IfcCurveBoundedSurface`, it returns the mapping of the basis surface instead of null.
- `FaceBuilder::createFace` has the parameter `isRounded`, for faces that are not exactly plane because of rounded coordinates.
- `SurfaceMapping::createSpline` has the parameter `isCurvedOnly`. With `false`, plane surfaces are possible too. `SurfaceMapping::SplineSurface::isValid` is new.
- `MeshBoolean::getMinDistanceOfParts` returns the distance that separate parts of the second operand need to have. `PolygonMesh::addOppositeFaces` adds the back side of each face.

### Removed functions

Functions that IFC++ does not use itself have been removed, for example from `GeomUtils` (also `Ray`, `Plane` and `intersectRayPlane`), `MeshOps`, `GeomDebugDump`, `SceneGraphUtils` and `ConverterOSG`.
The converter classes for curves, profiles, faces, solids, styles etc. have a smaller interface. They are normally used only by the library itself.

The viewer example `SimpleViewerExampleQt` does not use OpenSceneGraph any more: it draws with the OpenGL functions of Qt. `ConverterOSG.h` and `SceneGraphUtils.h` still exist for programs that use OpenSceneGraph.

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
- More entities of IFC2X3 are replaced, for example `IfcBezierCurve`, `IfcRationalBezierCurve`, `IfcRoundedEdgeFeature`, `IfcElectricalCircuit`, `IfcRelAssignsTasks` and `IfcRelOverridesProperties`.
  `OverridingProperties` of `IfcRelOverridesProperties` is lost, with an error message.
- Items without value in a list of objects, for example `(#1,$,#2)`, are left out as before, but now this is reported: `item without value is left out of a list, so the position of the following items is different`.
- Negative ids like `#-5` are not valid. Before, such entities were added to the model.
- Strings with characters in ISO 8859-1 are converted to UTF-8. Before, the text was not valid UTF-8. The code pages `\PB\` (ISO 8859-2) and `\PE\` (ISO 8859-5) are supported for `\S\` characters.
- The error message contains at most 1000 errors, then `... and N more errors`, and at most 1000 ids of missing or duplicate entities. Texts with more than 300 characters are cut.
- If there is not enough memory, the model is empty afterwards, and `std::bad_alloc` is passed on to the program. Before, the model could be incomplete.
- Archives (`.ifcZIP`) are rejected if the stated size of the file does not fit to the size of the compressed data.
- `readHeader` with a stream stops in front of the data section if `ENDSEC` is missing.

### Editing models

- If the project is removed with `removeEntity`, `getIfcProject()` is empty. Before, it still returned the removed project. If it is replaced with `insertEntity`, the new project is returned.
- Property sets in an `IfcPropertySetDefinitionSet` have inverse attributes, and are removed from the relationship by `removeEntity`.
- `removeUnreferencedEntities` keeps `IfcWellKnownText` and `IfcMaterialClassificationRelationship`.
- Long chains of entities (for example 100,000 placements) don't cause a stack overflow any more when a model is destroyed.

### Writing files

- `WriterSTEP::m_writeNumberPrecision` is 22 by default, before it was 15. Exactly the same numbers are read again. Files with many computed numbers are a little larger. For the old format, set it to 15.
- References to entities that were removed with `removeEntity` or `removeEntities`, or that were never inserted into the model, are written as `$`. Before, the file contained `#12` without this entity, or `#-1`.
  An error message is sent: `N references to entities that are not in the model have been written as $`.
- Select values that are not a valid number are written as `$` instead of `IFCREAL($)`.
- If the header has no `FILE_SCHEMA`, it is added.
- `Could not write the complete model` is also sent if the error occurs when the stream is flushed, for example because the disk is full.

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

Curves, profiles and solids:

- Some versions of Revit convert the boundary of an `IfcPolygonalBoundedHalfSpace` with arcs from feet twice. This is corrected, so the volume of clipped curved walls can change.
  Warning: `The points of the boundary of the half space were converted from feet twice. This is corrected`.
- Boundaries of half spaces that cross themselves are divided into parts. Before, nothing was cut in some cases.
- Trimmed B-spline, composite, indexed and offset curves use the points of the file, also if it prefers the parameters. B-spline curves can be trimmed with parameters only.
  Warning if this is not possible: `The parameters of the trimmed curve are not valid, the complete curve is used`.
- Distances along circles and arcs are measured on the arc, not on the lines that replace it. This moves linear placements and sections on such curves a little.
- Inner curves of a profile that are outside of the outer curve, or inside of another inner curve, are ignored. If curves cross each other, the shape can be wrong, with the new warning `The boundaries of the profile cross each other`.
- If two profiles of a tapered or sectioned solid have opposite directions, one of them is reversed. Before, the volume was too small or 0.
- Swept solids: a part of a polyline from parameter n to n+1 is used correctly, `IfcCurveBoundedPlane` is supported as reference surface, and closed curves of an `IfcSweptDiskSolidPolygonal` are also rounded at the first point.
  New warnings: `ReferenceSurface is not supported, the rotation of the profile is derived from the directrix` and `StartParam and EndParam are only supported as a length for this directrix. Other values are ignored`.

Faces and surfaces:

- `IfcSphericalSurface`, `IfcToroidalSurface` and B-spline surfaces as items of a representation create an open mesh. Before, they had no geometry.
  The limits of an `IfcRectangularTrimmedSurface` on such a surface are not supported, so the complete surface is shown.
- If the surface of a face can't be used, a minor warning is sent: `The surface of at least one face is not supported or not valid. It is approximated by triangles between the points of the boundary`.
- Separate loops of a face are also found if the face is not exactly plane because of rounded coordinates.

Openings and repair of bodies:

- Layers up to 0.05 mm (and up to 1 % of the average thickness of the body) in front of an opening are removed. Before, a thin film could close the opening. If only such a layer would be left of an element, it has no geometry.
- Openings are also cut into surfaces that have faces for both sides. Before, these surfaces disappeared.
- If parts of the first operand of a union overlap each other, they are united too.
- Holes of a mesh are closed separately for each connected part if it is not possible to close all of them. A mesh set that is still open can have more closed meshes than before.
- Two bodies in a row with open ends get a face at each end. Before, they were connected by a tube.
- Closed meshes that are inside out are inverted, also if other meshes of the same mesh set are open. `MeshRepair::orientClosedMeshes` ignores open meshes,
  and `MeshRepair::createClosedMeshSet` with a mesh set can also invert meshes that were closed before.

Colors and structure:

- Transparent layers of a material layer set don't make the complete element transparent any more, if there is also an opaque layer. The last opaque layer gives the color.
- The style of the operands of a boolean result has priority over the style of its layer.
- Elements in storeys, spaces etc. that are not connected with the project are children of these. Before, they had no parent. `getObjectsOutsideSpatialStructure` still returns all of them.
- If the unit converter of the model is replaced after the `GeometryConverter` was created, the new one is used.

### Limits for damaged files

Small files can contain nested entities that need any amount of time or memory. There are limits now, which are far above the values of normal files:

| Limit | What happens | Message |
|---|---|---|
| 1,000 nested placements | warning, only the inner placements are used, so the position is wrong | `Placements are nested too deeply` |
| 10,000,000 items in a nested mapped item, 1,000,000 if it contains itself | warning, the mapped item is skipped | `Nested mapped items have too many items, they are ignored` |
| 100,000 nested profiles | error, the item has no geometry | `Profile has too many nested parts` |
| 1,000,000 nested curves | error, the item has no geometry | `Curve has too many nested segments` |
| 10,000 nested boolean results | error, the item has no geometry | `IfcBooleanResult has too many nested operations` |

If the second operands of an `IfcBooleanResult` are nested in more than 100 levels, the text of the error is `IfcBooleanResult contains itself, or has too many levels`. The limit is the same as before.

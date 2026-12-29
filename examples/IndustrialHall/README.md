# IndustrialHall

Writes the model of a distribution hall as it could be built, from nothing but the dimensions in [Params.h](src/Params.h).
It is an example of how a large and detailed IFC model is created with IFC++, and a test model for programs that read IFC.

![The hall with its offices and loading docks, the roof covering is hidden over the right part](IndustrialHall.png)

```
IndustrialHall [IndustrialHall.ifc] [number of halls]
```

The program writes three files: the model, the structural design `..._design.md`, and the part list `..._parts.csv`.
The model of one hall is in this folder: [IndustrialHall.ifcZIP](IndustrialHall.ifcZIP)

## The building

- Steel hall 120 m x 72 m: 21 portal frames with three spans of 24 m, eaves 10 m, roof pitch 5 %. Rafters IPE 600 with haunches, columns HEA 500 and HEA 450, purlins, wind girders, vertical bracing, gable posts
- All connections with their plates, stiffeners, bolts and welds: end plates of the rafters, site splices, apex joints, column bases with anchor bolts and shear keys, gusset plates of the bracing
- Pad foundations with their bottom reinforcement, strip foundations, floor slab in panels with joints
- 14 loading docks with levellers in pits, sectional doors, shelters and bumpers, a gate with a ramp, the yard 1.20 m below the floor, and the retaining wall between them
- Precast concrete walls up to the height of the doors, sandwich panels above, a band of windows
- Roof of trapezoidal sheeting, insulation and membrane, 48 rooflights, gutters and downpipes
- Office building of reinforced concrete with two storeys: 28 rooms, stair, windows and doors, flat roof

| | One hall | Ten halls |
|---|---|---|
| Products | 22,633 | 226,330 |
| Assemblies (IfcElementAssembly) | 1,232 | 12,320 |
| Bolts and anchors (IfcMechanicalFastener) | 6,438 | 64,380 |
| Welds (IfcFastener) | 4,832 | 48,320 |
| Steel | 500 t | 4,995 t |
| Entities in the file | 172,502 | 1.6 million |
| File size | 13 MB | 128 MB |
| Triangles of the geometry | 3.6 million | 36 million |

With more than one hall the program writes a logistics park. The halls stand in two rows, their loading docks face each other across the yard.

## Engineering

[Design.cpp](src/Design.cpp) is a structural design according to the Eurocodes with the German national annexes. It runs before the model is written, from the same dimensions:
loads, a plane frame analysis with second-order effects from sway, member checks, bolted connections, welds, column bases, foundations, the retaining wall of the docks, roof drainage, and the concrete structure of the offices.
The program writes its 105 checks into the design report, and it writes no model if one of them fails.

Each weld of the workshop is designed according to EN 1993-1-8 section 4, and the model takes its welds from this design. Most of them are fillet welds.
The flange of a rafter gets fillet welds on its end plate if a throat of up to 7 mm is enough. If not, its end is bevelled at 45 degrees and gets a single bevel butt weld with full penetration,
and the end plate is of steel with the quality Z25 for tension in the direction of its thickness (EN 1993-1-10). On site the parts are bolted.

![The top flange of a rafter at its end plate. Left: the bevel of the flange, the welds are hidden. Right: the butt weld of the flange and the fillet welds of the web](IndustrialHall_weld.png)

After the model is assembled, a clash check looks for parts that occupy the same space, with the exact meshes of all parts including bolts, welds, anchors and reinforcement. The program returns an error if it finds one.
Only two kinds of overlap are intended: bolts in rolled sections, which are modelled without holes, and steel that is cast into concrete or grout.

The design is a preliminary design. It shows that the sections, connections and foundations are reasonable. It does not replace the structural analysis and the independent check that a building permit requires.
The values of the ground are assumptions. The design report lists what is not part of it.

Not modelled: holes in rolled sections (plates have their holes), the reinforcement except for the bottom layer of the pad foundations,
the screws of the sheeting and of the panels, the fixings of the precast walls, building services, and the drainage below the ground.

## How the model is written

The model is written with the authoring layer of IFC++, [Author.h](../../IfcPlusPlus/src/ifcpp/authoring/Author.h). It has the rolled sections by name, plates with holes, bolts with nut and washers, anchors, reinforcing bars and assemblies.
[HallAuthor.h](src/HallAuthor.h) adds what is special for the hall. The other files describe the building and contain no IFC classes:

- A part is a piece of material with its geometry: a rolled section, a plate with holes, a bolt, a foundation. Equal parts share one `IfcRepresentationMap`, one type object and one part mark. A hall has 20,960 parts, bolts and welds of 280 kinds
- An assembly is what leaves the workshop in one piece. It becomes an `IfcElementAssembly` that aggregates its parts. Equal assemblies get the same assembly mark
- Bolts are `IfcMechanicalFastener`, and `IfcRelConnectsWithRealizingElements` tells which two assemblies each group connects
- Welds are `IfcFastener` of the type `WELD` with the property set `Pset_FastenerWeld`: kind of weld, throat, leg, length and process. Each weld has the body of its beads, and `IfcRelConnectsWithRealizingElements` tells which two parts it joins.
  The bevel for a butt weld is cut from the flange with an `IfcBooleanClippingResult`
- Openings are `IfcOpeningElement` with `IfcRelVoidsElement`, doors and windows fill them with `IfcRelFillsElement`
- Each part has its material, its colour, and a property set with mark, material, weight and the number of equal parts in the model. Steel parts also have their profile, length, weld and execution class

| File | Content |
|---|---|
| [Params.h](src/Params.h) | all dimensions and loads |
| [Design.cpp](src/Design.cpp) | structural design, writes the design report |
| [HallAuthor.cpp](src/HallAuthor.cpp) | kinds of parts, materials, colours and names of the hall |
| [Steel.cpp](src/Steel.cpp) | frames, purlins, bracing, gables, with their welds |
| [Welds.cpp](src/Welds.cpp) | bodies of the weld beads, bevels |
| [Concrete.cpp](src/Concrete.cpp) | foundations, floor slab, loading docks, yard |
| [Envelope.cpp](src/Envelope.cpp) | walls, doors, dock equipment, roof, drainage |
| [Office.cpp](src/Office.cpp) | office building |

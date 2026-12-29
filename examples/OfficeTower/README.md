# OfficeTower

Writes the model of an office tower as it could be built, with its structure, facade, interior, building services, a Japanese roof garden, and the plaza around it.
It is an example of how a large and detailed IFC model is created with IFC++, and a test model for programs that read IFC.

![The corner of the tower with the lobby at dusk](OfficeTower.jpg)

```
OfficeTower [OfficeTower.ifc]
```

The program writes three files: the model, the preliminary design `..._design.md`, and the list of quantities `..._quantities.csv`.
Two runs write the same model, apart from the time in the header of the file.
The model is in this folder: [OfficeTower.ifcZIP](OfficeTower.ifcZIP)

![The roof garden with its pond and the garden cafe at dusk](OfficeTower_garden.jpg)

| | |
|---|---|
| ![Office floor](OfficeTower_office.jpg) | ![Ducts, pipes and trays above the ceiling, the ceiling is hidden](OfficeTower_services.jpg) |
| Office floor with work places, meeting room and tea kitchen | Above the ceiling: ducts, chilled water, sprinklers, cable trays |
| ![Lobby](OfficeTower_lobby.jpg) | ![Steel frame](OfficeTower_structure.jpg) |
| Lobby with reception and main stair | Corner of the frame that hangs on diagonals |

## The building

- 12 storeys and a basement, 27,000 m² of floor area. A glass box and three boxes with bronze fins stand out from the tower, carried by cantilevers of up to 6.9 m. A wing with seven storeys is connected to it
- Roof garden on the wing, in Japanese style: pond with a zigzag bridge, lawns, moss, maples, pines and bamboo, raked gravel, stone lanterns, and a timber pavilion with the garden cafe below thin copper roofs. The two storeys next to it stand back, so the upper three storeys hang 7.5 m over its terrace
- Steel frame on a grid of 9 m x 9 m: welded girders with openings for the ducts, end plates, splices and bolts, composite columns, composite slabs on steel deck. The corner of the glass box hangs on diagonals over two storeys
- Two concrete cores with lifts, stairs, shafts and toilets, basement with a raft
- Facade of prefabricated units: panes, frames, spandrel panels, fins and blinds, a post and beam facade at the lobby, glass canopy with tie rods, lines of light along the boxes
- Photovoltaics as a part of the architecture: solar spandrel panels and awnings, and 252 windows closed with solar modules in an irregular pattern, cover 46 % of the south, east and west facades, 1,508 modules with 735 kWp. The screen around the plant on the roof consists of vertical modules
- Lobby with reception, main stair and cafe, conference centre, ten office floors with 987 desks, meeting rooms, phone boxes and tea kitchens. All 310 rooms and outdoor areas are spaces with their use, area and finishes
- Building services from the plant to the outlets in the rooms: air handling, chilled ceilings, heating, sprinklers, cold water, waste water, cable trays, lighting, fire alarm and data. 27,309 ducts, pipes, trays and fittings are connected by ports
- Plaza with paving, planted beds, trees, water basin, benches and lights

| | |
|---|---|
| Products | 78,683 |
| Different parts | 2,722 |
| Ports of the building services | 77,656 |
| Steel | 2,142 t |
| Concrete | 10,488 m³ |
| Entities in the file | 1,061,516 |
| File size | 114 MB |
| Triangles of the geometry | 21.8 million |

## Engineering

[Design.cpp](src/Design.cpp) is a preliminary design according to the Eurocodes. It takes the beams, spans and rooms from the model, and calculates each beam line as a continuous beam.
It covers beams with their connections and web openings, the truss, columns, slabs, the stability of the cores, the foundation, parts of the facade, the daylight, the weight of the roof garden, its timber pavilion, and rules of the building regulations such as escape distances, stairs, toilets and the number of sprinklers.
The program writes its 132 checks into the design report, and it writes no model if one of them fails.

After the model is assembled, a clash check looks for elements that occupy the same space, with the exact meshes of all elements. The program returns an error if it finds one.
Intended overlaps are bolts in rolled sections, which are modelled without holes, steel that is cast into concrete, furniture on a rug, plants in their soil, and rocks in the pond.
The network check makes sure that each duct, pipe and tray is connected with its plant.

The design shows that the sections, connections and the layout are reasonable. It does not replace the structural analysis, the fire protection concept and the independent checks that a building permit requires.
The values of the ground are assumptions. The design report lists what is not part of it.

Not modelled: welds, reinforcement bars (the ratios are properties of the concrete parts), rainwater pipes below the roof drains, the pipes and the exhaust air of the toilets in the wing and in the basement, hot water, the supply of the hose reels, cable trays in the vertical shafts,
heating pipes on the floors, the cables of the solar modules, the pipes of the garden cafe, the slopes of the paving, and the insulation at the edge of the basement slab.

## How the model is written

The files that describe the building use the authoring layer of IFC++, [Author.h](../../IfcPlusPlus/src/ifcpp/authoring/Author.h), and contain no IFC classes:

- A part is a thing with its geometry: a beam with its end plates, a pane of glass, an office chair. Equal parts are recognised. They share one `IfcRepresentationMap`, one type object, one mark, and their property sets, quantities, materials and classification
- An element is a placed part. It belongs to a storey, a room, or another element: a pane belongs to its curtain wall, a flight to its stair
- [Kinds.def](../../IfcPlusPlus/src/ifcpp/authoring/Kinds.def) is a table with one line for each kind of part: IFC class, predefined type, property set, base quantities, cost group according to DIN 276, and how the clash check treats it
- [Network.h](../Shared/Network.h) lays ducts, pipes and trays along a path with their bends, tees and end caps, and connects them by `IfcDistributionPort` in the direction of the flow

| File | Content |
|---|---|
| [Tower.h](src/Tower.h) | levels, grid, sections, and what the other files share |
| [Design.cpp](src/Design.cpp) | preliminary design, writes the design report |
| [Shared](../Shared) | what [GlassShards](../GlassShards) needs too: styles and materials, steel connections, furniture, plants, partitions, doors, stairs, lifts, paving, and the network of ducts and pipes |
| [Structure.cpp](src/Structure.cpp), [Cores.cpp](src/Cores.cpp) | steel frame, slabs, basement, cores, stairs, lifts |
| [Facade.cpp](src/Facade.cpp) | facade units, lobby facade, canopy |
| [FitOut.cpp](src/FitOut.cpp), [PublicFloors.cpp](src/PublicFloors.cpp) | rooms, partitions, ceilings, lobby, conference centre |
| [Services.cpp](src/Services.cpp) | building services |
| [RoofGarden.cpp](src/RoofGarden.cpp) | roof garden with pond, plants, and the timber pavilion |
| [Site.cpp](src/Site.cpp) | plaza |

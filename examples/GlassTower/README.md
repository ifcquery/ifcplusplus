# GlassTower

Writes the model of a glass high-rise of 100 m for a real plot: the corner of Goerdelerring and Ranstädter Steinweg in Leipzig, Germany.
It is an example of slanted plans and sloping glass, georeferencing, and a high-rise structure with IFC++, and a test model for programs that read IFC.

![The tower from the crossing at dusk](GlassTower.jpg)

**This is a design study of our own. It is not a project of the City of Leipzig or of an investor, and not based on a design by others.**
It follows what the city has published about the place, see [The place](#the-place).

```
GlassTower [GlassTower.ifc]
```

The program writes three files: the model, the preliminary design `..._design.md`, and the list of quantities `..._quantities.csv`.
Two runs write the same model, apart from the time in the header of the file.
The model is in this folder: [GlassTower.ifcZIP](GlassTower.ifcZIP)

![The site from above: the plaza between two open rivers](GlassTower_site.jpg)

| | |
|---|---|
| ![Winter garden](GlassTower_garden.jpg) | ![Office floor](GlassTower_office.jpg) |
| Winter garden on top of the low prism | Office floor along the slanted facade |
| ![Structure](GlassTower_structure.jpg) | ![Building services](GlassTower_services.jpg) |
| Structure. The slabs of the upper floors are hidden | Building services from the plant rooms to the outlets, painted by system |

## The building

- Two prisms of glass with sharp folds, 3 m apart. The high one has 20 storeys and a plant floor below sloping glass that ends at 100.0 m. The low one has 17 storeys and a public winter garden with trees below its own glass roof. A bridge connects them on each floor
- 26,000 m² of floor area with two basements: lobby, cafe and gallery on the ground floor, a conference floor with an auditorium, 18 office floors with 654 desks in several layouts
- The corners of the facade have angles between 69° and 143°. Columns, cores and mains stay on a grid that is parallel to the gap
- Storey-high units of triple glazing with blinds and glass corners with a mitre joint, thin edges of the floors, a roof with crystalline solar cells between two panes
- Steel frame with composite floors on 13 columns filled with concrete, which stand behind the glass. Cantilevers of up to 6 m carry the folded edges. The main core takes the wind on both prisms. Raft with 54 bored piles
- Two safety stairs with vestibules and overpressure, a fire fighting lift, sprinklers with their own tank and pumps
- Building services from the plant to the outlets in the rooms: air handling, chilled ceilings, heating, sprinklers, cold water, waste water, cable trays, lighting, fire alarm and data. 33,768 ducts, pipes, trays and fittings are connected by ports
- Plaza with paving, beds, trees, benches and lights, two open rivers with their walls, a stepped bank to sit at the water, a bridge, roads with kerbs, and the neighbouring buildings as blocks

| | |
|---|---|
| Products | 88,801 |
| Different parts | 4,097 |
| Rooms and outdoor areas | 582 |
| Ports of the building services | 89,678 |
| Steel | 1,885 t |
| Concrete | 12,304 m³ |
| Entities in the file | 1,233,594 |
| File size | 106 MB |
| Triangles of the geometry | 18.3 million |

## The place

| The city | The model |
|---|---|
| Development plan no. 366 "Spitze Goerdelerring / Ranstädter Steinweg" was started in 2011 for a building of about 100 m. According to press reports it has been on hold since 2014 | Highest point exactly 100.0 m above the ground floor |
| A paper of the city of 2019 calls 90 m to 100 m uncontested at this place | The high prism points to the crossing and the old town |
| The council decided in 2018 to open the Pleißemühlgraben, a covered river, along the Goerdelerring: 10 m wide, not before 2032 | The river is open, with a stepped bank. The old channel below the tower is assumed to be removed |
| The row of trees at the Goerdelerring stays, with a bridge near the neighbour and a path at the water | Modelled like this |

The model has its position in the file, with `IfcProjectedCRS` (EPSG:25833) and `IfcMapConversion`. The building grid is turned by 213° against the grid of the map.

Assumptions: the text of plan no. 366 was not available, so nothing in the model was compared with it. The ground floor is set to 108 m above sea level.
The exact line of the new river, its levels, the kerbs, lanes and crossings, and the heights of the neighbouring buildings are estimated. The soil is not known.
A tower at this place needs a development plan that also fixes the distances to its neighbours.

Outlines of the neighbouring buildings, the plot and the Elstermühlgraben: parcel map of Saxony, simplified. **Source: GeoSN, dl-de/by-2-0** ([GeoSN](https://www.geosn.sachsen.de), [licence](https://www.govdata.de/dl-de/by-2-0)).

## Engineering

[Design.cpp](src/Design.cpp) is a preliminary design according to the Eurocodes and the German rules for high-rise buildings. It takes the beams, spans and rooms from the model.
It covers beams with their connections and web openings, columns, slabs, both glass crowns, the wind over the height, torsion and sway, the core walls, the bridges between the prisms, raft and piles, and the uplift of the basements next to the river.
[Ways.cpp](src/Ways.cpp) measures the escape ways through the doors and around the walls: the longest one has 33.6 m of 35 m.
The program writes its 157 checks into the design report, and it writes no model if one of them fails.

After the model is assembled, a clash check looks for elements that occupy the same space, with the exact meshes of all elements. The program returns an error if it finds one.
Intended overlaps are steel that is cast into concrete, furniture on a rug, and plants in their soil.
The network check makes sure that each duct, pipe and tray is connected with its plant.

The design shows that the sections, connections and the layout are reasonable. It does not replace the structural analysis, the wind tunnel test, the fire protection concept and the independent checks that a building permit requires.
The design report lists what is not part of it.

Not modelled: welds, reinforcement bars (the ratios are properties of the concrete parts), rainwater pipes below the roof drains, hot water, heating pipes on the office floors, cable trays in the vertical shafts, the cables of the solar cells, the pipes of the cafe and of the pantries,
the ventilation of the basements, smoke extraction, lightning protection, and the slopes of the paving.

## How the model is written

The building is described with the authoring layer of IFC++, [Author.h](../../IfcPlusPlus/src/ifcpp/authoring/Author.h). [OfficeTower](../OfficeTower/README.md#how-the-model-is-written) explains its parts, elements and kinds.
What the towers have in common is in [Shared](../Shared): materials, steel connections, furniture, plants, partitions, doors, stairs, lifts, the network of ducts and pipes, the paving, and the rivers, roads and neighbours of this plot.

| File | Content |
|---|---|
| [GlassTower.h](src/GlassTower.h) | outlines, levels, grid, cores, and the position on the map |
| [Design.cpp](src/Design.cpp), [Ways.cpp](src/Ways.cpp) | preliminary design, escape ways, writes the design report |
| [Structure.cpp](src/Structure.cpp), [Cores.cpp](src/Cores.cpp) | steel frame, slabs, basements, piles, cores, stairs, lifts |
| [Facade.cpp](src/Facade.cpp), [Crown.cpp](src/Crown.cpp) | glass units for any angle, both crowns with their steel |
| [FitOut.cpp](src/FitOut.cpp), [PublicFloors.cpp](src/PublicFloors.cpp) | rooms, partitions, ceilings, lobby, conference floor, winter garden |
| [Services.cpp](src/Services.cpp), [ServicesPlant.cpp](src/ServicesPlant.cpp) | building services on the floors, and in the plant rooms |
| [Site.cpp](src/Site.cpp) | foot of the building, plaza, trees. [Riverside.cpp](../Shared/Riverside.cpp) adds the rivers, roads and neighbours |

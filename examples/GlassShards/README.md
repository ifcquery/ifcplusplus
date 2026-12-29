# GlassShards

Writes the model of a glass high-rise of 100 m that closes the gap between two existing blocks: the corner of Goerdelerring and Ranstädter Steinweg in Leipzig, Germany.
Three wedges of glass split apart like shards, and their sharp edges point to the crossing.
It is an example of acute angles, of joints to existing buildings, and of a facade that is glass from the ground to the roof, written with IFC++. It is also a large test model for programs that read IFC.

![The three shards from the crossing at dusk](GlassShards.jpg)

**This is a design study of our own. It is not a project of the City of Leipzig or of an investor, and not based on a design by others.**
It follows what the city has published about the place, see [The place](#the-place).

```
GlassShards [GlassShards.ifc]
```

The program writes three files: the model, the preliminary design `..._design.md`, and the list of quantities `..._quantities.csv`.
Two runs write the same model, apart from the time in the header of the file.
The model is in this folder: [GlassShards.ifcZIP](GlassShards.ifcZIP)

![The site from above: three shards between two existing blocks and two open rivers](GlassShards_site.jpg)

![A crack between two shards, seen over the open river](GlassShards_court.jpg)

| | |
|---|---|
| ![Office floor](GlassShards_office.jpg) | ![Terrace](GlassShards_terrace.jpg) |
| Office floor in the sharp edge of the middle shard | Terrace on the southern shard, next to the crack |
| ![Structure](GlassShards_structure.jpg) | ![Building services](GlassShards_services.jpg) |
| Structure. The slabs of the upper floors are hidden | Building services from the plant rooms to the outlets, painted by system |

All pictures are drawn from the meshes that IFC++ creates from the file. The light, the sky and the buildings with windows in the background are added.

## The building

- Three shards with sharp edges of 18°, 26° and 22°. The middle one has 24 storeys and ends at 100.0 m, the others have 20 and 17 storeys and end at 84 m and 72 m. All floors go up to flat roofs, two of them are terraces with maples
- Two low wings with 4 and 5 storeys connect the outer shards with the existing blocks Ranstädter Steinweg 1 and Goerdelerring 5. Fire walls and movement joints separate the buildings
- The facade is glass from the ground to the edge of the roof: the panes have 28,000 m², 98 % of its area. The columns stand behind it
- Glazed bridges cross the cracks on each floor. On the ground floor, the cracks lead from the plaza into the entrance hall
- 24,500 m² of rooms with two basements: hall, restaurant, gallery and two shops on the ground floor, a conference floor with an auditorium, offices with 663 desks, a cafeteria next to the southern terrace, and a sky lounge in the highest sharp edge
- Steel frame with composite floors on 26 columns filled with concrete. Cantilevers of up to 6.4 m carry the sharp edges. One concrete core in the middle shard takes the wind on all three. Raft with 62 bored piles, 6 more below the wings
- Two safety stairs with vestibules and overpressure, a fire fighting lift, sprinklers with their own tank and pumps, and an outside stair of steel for the northern wing
- Building services from the plant to the outlets in the rooms: air handling, chilled ceilings, heating, sprinklers, cold water, waste water, cable trays, lighting, fire alarm and data. 39,335 ducts, pipes, trays and fittings are connected by ports
- Plaza with paving, beds, trees, seats and lines of light, a yard with a lawn, two open rivers with their walls, a stepped bank, a bridge, roads with kerbs, and the neighbouring buildings as blocks

| | |
|---|---|
| Products | 122,144 |
| Different parts | 4,094 |
| Rooms | 649 |
| Ports of the building services | 103,652 |
| Steel | 2,517 t |
| Concrete | 14,608 m³ |
| Entities in the file | 1,544,853 |
| File size | 136 MB |
| Triangles of the geometry | 21.8 million |

## The place

| The city | The model |
|---|---|
| Development plan no. 366 "Spitze Goerdelerring / Ranstädter Steinweg" was started in 2011 for a building of about 100 m. According to press reports it has been on hold since 2014 | The middle shard ends at 100.0 m above the ground floor |
| A paper of the city of 2019 calls 90 m to 100 m uncontested at this place | The sharp edges point to the crossing and the old town |
| The council decided in 2018 to open the Pleißemühlgraben, a covered river, along the Goerdelerring: 10 m wide, not before 2032 | The river is open, with a stepped bank. The old channel below the building is assumed to be removed |
| The row of trees at the Goerdelerring stays, with a bridge near the neighbour and a path at the water | Modelled like this |

The model has its position in the file, with `IfcProjectedCRS` (EPSG:25833) and `IfcMapConversion`. The building grid is turned by 213° against the grid of the map.

Assumptions:

- The text of the development plan no. 366 was not available, so nothing in the model was compared with it. The ground floor is set to 108 m above sea level
- The two existing blocks can take a new building at their end walls. Windows in these walls would have to be closed, and the owners have to agree. The depth of their foundations is not known
- The heights of the neighbouring buildings, the exact line of the new river, its levels, the kerbs, lanes and crossings are estimated. The soil is not known

A tower at this place needs a development plan that also fixes the distances to its neighbours.

Outlines of the neighbouring buildings, the plot and the Elstermühlgraben: parcel map of Saxony, simplified. **Source: GeoSN, dl-de/by-2-0** ([GeoSN](https://www.geosn.sachsen.de), [licence](https://www.govdata.de/dl-de/by-2-0)).

## Engineering

[Design.cpp](src/Design.cpp) is a preliminary design according to the Eurocodes and the German rules for high-rise buildings. It takes the beams, spans and rooms from the model.
It covers beams with their connections and web openings, columns, slabs, the wind over the height, torsion and sway, the core walls, the bridges between the shards, raft and piles, the uplift of the basements next to the river, and the outside stair.
[Ways.cpp](src/Ways.cpp) measures the escape ways through the doors and around the walls: the longest one has 34.6 m of 35 m.
The program writes its 129 checks into the design report, and it writes no model if one of them fails.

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
| [GlassShards.h](src/GlassShards.h), [GlassShards.cpp](src/GlassShards.cpp) | outlines, levels, grid, core, and the position on the map |
| [Design.cpp](src/Design.cpp), [Ways.cpp](src/Ways.cpp) | preliminary design, escape ways, writes the design report |
| [Structure.cpp](src/Structure.cpp), [Cores.cpp](src/Cores.cpp), [OutsideStair.cpp](src/OutsideStair.cpp) | steel frame, slabs, basements, piles, core, stairs, lifts |
| [Facade.cpp](src/Facade.cpp), [Roofs.cpp](src/Roofs.cpp) | glass units for any angle, the sharp edges, roofs and terraces |
| [FitOut.cpp](src/FitOut.cpp), [PublicFloors.cpp](src/PublicFloors.cpp) | rooms, partitions, ceilings, hall, restaurant, conference floor, lounge |
| [Services.cpp](src/Services.cpp), [ServicesPlant.cpp](src/ServicesPlant.cpp) | building services on the floors, and in the plant rooms |
| [Site.cpp](src/Site.cpp) | foot of the building, joints to the existing blocks, plaza, yard, trees |

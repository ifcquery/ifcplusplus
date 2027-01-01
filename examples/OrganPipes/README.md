# OrganPipes

Writes the model of a glass high-rise of 100 m for the same plot as [GlassShards](../GlassShards): the corner of Goerdelerring and Ranstädter Steinweg in Leipzig, Germany.
Seventeen slender round pipes of glass stand around a court that opens to the crossing. Two rows of pipes step down to the existing blocks and join them.
It is an example of round floor plans made of flat panes, of flat slabs on round columns, and of joints to existing buildings, written with IFC++.

![The pipes around the court from the crossing at dusk](OrganPipes.jpg)

**This is a design study of our own. It is not a project of the City of Leipzig or of an investor, and not based on a design by others.**

```
OrganPipes [OrganPipes.ifc]
```

The program writes three files: the model, the preliminary design `..._design.md`, and the list of quantities `..._quantities.csv`.
Two runs write the same model, apart from the time in the header of the file.
The model is in this folder: [OrganPipes.ifcZIP](OrganPipes.ifcZIP)

![The court with a red maple](OrganPipes_court.jpg)

| | |
|---|---|
| ![From above](OrganPipes_site.jpg) | ![Joints to the existing blocks](OrganPipes_joint.jpg) |
| The site from above | The pipes step down to the existing blocks |
| ![Structure](OrganPipes_structure.jpg) | |
| Slabs, columns, cores and piles | |

| | |
|---|---|
| ![Office floor](OrganPipes_office.jpg) | ![Terrace](OrganPipes_terrace.jpg) |
| Office floor in the northern arm | Garden on the roof of a pipe, with a red maple |

All pictures are drawn from the meshes that IFC++ creates from the file. The light, the sky and the buildings with windows in the background are added.

## The building

- 17 pipes with 4 to 24 storeys. The highest one ends at 100.0 m. The outline of each storey is the union of its circles, with a small curve between two pipes
- The two last pipes end flat in front of the existing blocks Ranstädter Steinweg 1 and Goerdelerring 5, with fire walls and movement joints of 70 mm
- The facade is glass from the ground to the edge of the roof. Each pane is flat and up to about 1.5 m wide. The posts stand above each other as far as their pipes go up. A white line marks each floor
- Flat slabs of 280 mm on 50 round composite columns, and three concrete cores that share the wind. One basement on a piled raft, and a bored pile below each outer column
- Entrance hall, restaurant, cafe, shop and exhibition on the ground floor, offices with 578 desks, meeting rooms, and a sky lounge on floor 23
- Two safety stairs with vestibules in the main core and one in each arm, a fire fighting lift
- Gardens on the roofs of the lower pipes, the larger ones with a maple
- Court and plaza with paving, beds, trees, seats and lines of light, two open rivers, roads, and the neighbouring buildings as blocks

| | |
|---|---|
| Products | 42,668 |
| Different parts | 3,359 |
| Rooms | 466 |
| Gross floor area | 20,864 m² |
| Steel, without reinforcement | 445 t |
| Concrete | 13,355 m³ |
| Entities in the file | 706,213 |
| File size | 76 MB |
| Triangles of the geometry | 10.1 million |

## The place

[GlassShards](../GlassShards/README.md#the-place) lists what the city has published about this plot, and the assumptions about the rivers, the roads and the existing blocks. They are the same here.
The model has its position in the file, with `IfcProjectedCRS` (EPSG:25833) and `IfcMapConversion`.

A tower at this place needs a development plan that also fixes the distances to its neighbours.

Outlines of the neighbouring buildings, the plot and the Elstermühlgraben: parcel map of Saxony, simplified. **Source: GeoSN, dl-de/by-2-0** ([GeoSN](https://www.geosn.sachsen.de), [licence](https://www.govdata.de/dl-de/by-2-0)).

## Engineering

[Design.cpp](src/Design.cpp) is a preliminary design according to the Eurocodes and the German rules for high-rise buildings. It takes the outlines, columns, cores and rooms from the model.
Each slab is calculated as a grid of strips of 500 mm. The design also covers punching, the columns, the wind on the three cores with the second order effects, the raft, the piles and the basement walls.
[Ways.cpp](src/Ways.cpp) measures the escape ways through the doors and around the walls: the longest one has 28.6 m of 35 m.
The program writes its 50 checks into the design report, and it writes no model if one of them fails.

After the model is assembled, a clash check looks for elements that occupy the same space, with the exact meshes of all elements. The program returns an error if it finds one.
Intended overlaps are steel that is cast into concrete, furniture on a rug, and plants in their soil.

The design shows that the dimensions and the layout are reasonable. It does not replace the structural analysis, the wind tunnel test, the fire protection concept and the independent checks that a building permit requires.
The properties of the soil are assumptions.

Not modelled: building services (there are shafts and rooms for them), sprinklers, accessible toilets, and reinforcement bars (the ratios are properties of the concrete parts). The design report lists what else is missing.

## How the model is written

The building is described with the authoring layer of IFC++, [Author.h](../../IfcPlusPlus/src/ifcpp/authoring/Author.h). [OfficeTower](../OfficeTower/README.md#how-the-model-is-written) explains its parts, elements and kinds.
What the towers have in common is in [Shared](../Shared).

| File | Content |
|---|---|
| [OrganPipes.h](src/OrganPipes.h), [OrganPipes.cpp](src/OrganPipes.cpp) | pipes, outlines of the storeys, levels, cores, columns |
| [Design.cpp](src/Design.cpp), [Ways.cpp](src/Ways.cpp) | preliminary design, escape ways, writes the design report |
| [Structure.cpp](src/Structure.cpp), [Cores.cpp](src/Cores.cpp) | slabs, columns, basement, piles, cores, stairs, lifts |
| [Facade.cpp](src/Facade.cpp), [Roofs.cpp](src/Roofs.cpp) | glass units for any angle, fire walls, roofs and gardens |
| [FitOut.cpp](src/FitOut.cpp) | rooms, partitions, furniture, hall, restaurant, lounge |
| [Site.cpp](src/Site.cpp) | court, plaza, joints to the existing blocks, trees |

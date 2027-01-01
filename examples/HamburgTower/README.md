# HamburgTower

Writes the model of the Hamburg Tower, an observation tower with a restaurant on the former landfill hill in Hamburg-Georgswerder.
The design is a prize-winning student draft of 2005 by Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold: [www.hamburgtower.com](https://www.hamburgtower.com/).
It is an example of how a building with curved and twisted shapes is created with IFC++.

**Joint work of the three authors, all rights reserved. This folder is not under the MIT license of IFC++**, see [License](#license).

![The tower with its spiral stair and hull, the restaurant below its shell, and the paths on the hill](HamburgTower.jpg)

**View the model in the browser: [open HamburgTower in xeoIFC](https://xeofoundry.github.io/xeoIFC-apps/?load=https://raw.githubusercontent.com/ifcquery/ifcplusplus/master/examples/HamburgTower/HamburgTower.ifcZIP)**, without installing anything

```
HamburgTower [HamburgTower.ifc]
```

The program writes three files: the model, the structural design `..._design.md`, and the list of quantities `..._quantities.csv`.
The model is in this folder: [HamburgTower.ifcZIP](HamburgTower.ifcZIP)

| | |
|---|---|
| ![View from above](HamburgTower_top.jpg) | ![Terrace](HamburgTower_terrace.jpg) |
| View from above | Terrace between the restaurant and the tower |
| ![Spiral stair](HamburgTower_stair.jpg) | ![Lattice](HamburgTower_lattice.jpg) |
| Spiral stair between the hull and the lattice | Lattice, lift shaft and entrance, the hull is hidden |
| ![Restaurant](HamburgTower_restaurant.jpg) | ![Bar](HamburgTower_bar.jpg) |
| Restaurant, kitchen and bar, cut below the roof | Bar |
| ![Restaurant from the north](HamburgTower_north.jpg) | ![Restaurant from the west](HamburgTower_west.jpg) |
| Between the tower and the restaurant, from the north | Shell of the restaurant from the west, with the glass of the basement |

The light, the sky and the land around the hill are added to the pictures.

## The building

- A stair winds four times around a lattice of steel tubes, up to the platform 51.84 m above the terrace. Its first flight is a wide open stair that starts on the terrace
- The hull is a translucent mesh of stainless steel wires. It hangs from a rim outside of the stair and is tensioned down to the stair one turn below, so it gets its concave shape. The rim goes up in one continuous curve, also beside the landings of the stair
- 8 columns on a circle of 6 m with diagonals between them, nodes with their plates and bolts, struts to the outer stringer of the stair, and the frame of the lift shaft with two lifts in the middle
- The landfill still settles. The columns stand on a steel ring with 12 hydraulic jacks that level the tower
- The restaurant is convex, in contrast to the tower. Its shell has a smooth skin of polished stainless steel without visible joints, on insulation and welded ribs, with larch boards inside. At the opening in the north the edges of the roof and of the floor join the shell in one band, and the floor seems to float above the ground
- The facade is curved glass without frames, stiffened by fins of glass. In the north, panes with a white and a light green print alternate with clear ones. The basement opens to the west. The restaurant, the bar, the lounge, the kitchen and the rooms in the basement are furnished as in the ground plan
- A timber terrace joins both buildings. Around it are the top of the hill with its paths, landscape steps, a ramp, and the yard for deliveries

| | |
|---|---|
| Products | 26,192 |
| Different parts | 3,923 |
| Welds (IfcFastener) | 4,967 |
| Bolts and anchors (IfcMechanicalFastener) | 8,584 |
| Steel | 158 t |
| Concrete | 344 m³ |
| Entities in the file | 307,863 |
| File size | 30 MB |

### Steel work

| | |
|---|---|
| ![Segment of the railing with its posts, arms and welds](HamburgTower_railing.jpg) | ![Ribs, purlins and columns of the restaurant, the shell is hidden](HamburgTower_roof.jpg) |
| Railing of the stair: welded segments, each post stands with two bolts on the stringer | Steel structure of the restaurant, the shell is hidden |
| ![Node of the lattice with gusset plates, slotted ends of the diagonals, bolts and welds](HamburgTower_node.jpg) | ![Bolted joint of a rib with its end plates and fillet welds](HamburgTower_joint.jpg) |
| Node of the lattice: gusset plates with fillet welds, end pieces of the diagonals with butt welds | Joint of a rib of the restaurant: end plates with fillet welds |

The steel is divided into pieces that can be made in a workshop, transported on a normal truck and bolted together on the site:

| Piece | Size | Joint on the site |
|---|---|---|
| Railing of the stair | 90 segments, about 2 m long, 22 to 48 kg | two bolts for each post, sleeves in the handrail |
| Outer and inner stringer | 66 segments, up to 460 kg | bolted plates on the flanges and the web |
| Treads and landings | one piece for each step, the wide ones at the start in several, up to 60 kg, landings up to 175 kg | bolts to angles at the stringers |
| Columns of the lattice | tubes of up to 420 kg between nodes of up to 200 kg, the lowest pieces with their feet up to 980 kg | plug with bolts in the end of the tube |
| Diagonals, struts, tubes to the lift shaft | up to 101 kg | slotted ends, bolted to the gusset plates |
| Lift shaft | columns of up to 12.9 m and 420 kg, beams | bolted end plates |
| Levelling ring | 4 segments of 1.6 t | bolted end plates |
| Edge and ring beam of the platform | segments of up to 520 kg | bolted plates |
| Ribs and beams of the restaurant | welded I sections of up to 7.4 m and 340 kg | bolted end plates |
| Hull | one panel of mesh for each quarter turn, rolled up for the transport | fixed on the rim and on an angle at the stringer, U bolts on the rods between them |
| Skin of the shell | 52 segments, up to 3 m wide and 590 kg | welded and ground on the site |

[Design.cpp](src/Design.cpp) is a preliminary structural design according to the Eurocodes. It runs before the model is written: a frame in space of the tower with wind from 8 directions, another one of the restaurant, and 77 checks of members and joints.
It also finds the throat of 68 types of welds from the forces of the joints (EN 1993-1-8, section 4), and the model takes its welds from there: fillet welds, butt welds of tubes and mitres, and single bevel butt welds, each one as an `IfcFastener` that is related to the parts it joins.
The program writes no model if one of the checks fails.

The design shows that the sections, joints and welds are reasonable. It does not replace the structural analysis and the independent check that a building permit requires. The report lists what is not part of it, for example fatigue, vibrations and the foundation.

### Wire mesh of the hull

![The woven mesh of the hull from a distance of about one meter, with the lattice behind it](HamburgTower_mesh.jpg)

The weave of the hull is a texture that is embedded in the file: wires of 1.7 mm every 6 mm, in their real size, about half of the area is open.
It is an `IfcBlobTexture`, and an `IfcIndexedTriangleTextureMap` for each panel puts it on the curved surface.
Programs that do not support the textures of IFC show the hull as a glossy metal that is partly transparent.

## Sources

The dimensions are taken from the drawings 1:200, 1:50 and 1:10, the structural analysis with SOFiSTiK, and the 3D model of the authors.
What the draft leaves open is added in a simple way, so that the model is complete:

- Tower: cross beams of the stair, supports of the first flight, parts of the lifts, division into pieces, joints and welds
- Restaurant: layers of the shell, joints of the ribs, prints of the glass, partitions of the basement, footings, foundation and retaining walls, types of the furniture, equipment of the kitchen
- Hill: levels between the paths, a third step from the terrace to the meadow. The path falls evenly from the end of the ramp, and the yard is at the level of the basement floor

The model is georeferenced with `IfcMapConversion` in ETRS89 / UTM zone 32N (EPSG:25832): the axis of the tower is at 568300.8 E, 5929532.0 N, and the terrace is 35.5 m above NN.
The position is measured in the site plan of the authors, which fits to the city map 1:5000. The accuracy is about 2 m.

After the model is assembled, a clash check looks for elements that occupy the same space, with the exact meshes of all elements. The program returns an error if it finds one.
Intended overlaps are bolts in rolled sections, steel that is cast into concrete, and paths, kerbs, lights and benches in the ground.

Not modelled: reinforcement, pipes, ducts and cables. The single wires of the hull are only in the texture.

## How the model is written

The model is written with the authoring layer of IFC++, [Author.h](../../IfcPlusPlus/src/ifcpp/authoring/Author.h). Parts are described once and placed as often as needed: from the third flight on, all quarters of the stair share their parts.
Curved shapes are closed meshes. [Shapes.h](src/Shapes.h) adds what they need: sections that change along their way, sheets with a double curvature, and floors of boards.

| File | Content |
|---|---|
| [Tower.h](src/Tower.h), [Tower.cpp](src/Tower.cpp) | dimensions of the tower, and the curves of the stair and the hull as functions of the angle that a visitor has walked |
| [Design.cpp](src/Design.cpp), [Frame3D.cpp](src/Frame3D.cpp) | loads, checks and welds, and the analysis of a frame in space |
| [Fabrication.cpp](src/Fabrication.cpp) | pieces of the workshop with their welds, prepared ends of tubes, sections with mitres |
| [Structure.cpp](src/Structure.cpp) | foundation with the levelling ring, lattice, lift shaft, struts |
| [Stair.cpp](src/Stair.cpp), [Stringers.cpp](src/Stringers.cpp), [Railing.cpp](src/Railing.cpp) | spiral stair with its treads, the segments of the stringers and their joints, railings and lights |
| [Hull.cpp](src/Hull.cpp), [Texture.cpp](src/Texture.cpp) | wire mesh with its rim, brackets and rods, and its texture |
| [Platform.cpp](src/Platform.cpp), [Entrance.cpp](src/Entrance.cpp) | viewing platform, entrance, lifts |
| [Pavilion.cpp](src/Pavilion.cpp), [Skin.cpp](src/Skin.cpp), [FitOut.cpp](src/FitOut.cpp) | restaurant with its shell, facade and basement, the smooth skin of the shell, and the furniture |
| [RoofSteel.cpp](src/RoofSteel.cpp), [BasementStair.cpp](src/BasementStair.cpp) | ribs, beams and columns of the restaurant, and the stairs to its basement |
| [Site.cpp](src/Site.cpp) | terrace and hill |
| [Materials.cpp](src/Materials.cpp) | styles and materials |

## License

Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved.

This applies to everything in this folder: the program, the model, the pictures and the texts. The MIT license of IFC++ does not apply here, see [LICENSE.txt](LICENSE.txt).

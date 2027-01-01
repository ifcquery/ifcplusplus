// Copyright 2005-2026 Johannes Oelschlaeger, Jan Voswinckel and Fabian Gerold. All rights reserved, not under the MIT license, see LICENSE.txt in the folder of this example

#include "Tower.h"

void addStylesAndMaterials(Author& a)
{
	const std::vector<std::pair<const char*, Style> > styles = {
		// tower. Bare steel gets its brightness from the highlights. With a brighter colour the viewers show it as a white area
		{ "steel light", { 0.500, 0.510, 0.520, 0, 0.5, 0.45, Style::METAL } }, { "stainless", { 0.560, 0.570, 0.580, 0, 0.8, 0.35, Style::METAL } }, { "steel plate", { 0.480, 0.490, 0.500, 0, 0.5, 0.45, Style::METAL } }, { "weld", { 0.900, 0.880, 0.780, 0, 0.6, 0.35, Style::METAL } }, { "bolt", { 0.620, 0.620, 0.600, 0, 0.6, 0.35, Style::METAL } },
		{ "wire mesh", { 0.600, 0.610, 0.620, 0.28, 1.0, 0.15, Style::METAL } }, { "wire", { 0.600, 0.610, 0.620, 0, 0.7, 0.40, Style::METAL } }, { "rim", { 0.660, 0.670, 0.680, 0, 0.7, 0.40, Style::METAL } },
		{ "larch", { 0.700, 0.590, 0.470, 0, 0.2, 0.60, Style::MATT } }, { "larch dark", { 0.560, 0.450, 0.340, 0, 0.2, 0.65, Style::MATT } }, { "batten", { 0.420, 0.340, 0.260, 0, 0.1, 0.80, Style::MATT } },
		{ "hydraulic", { 0.760, 0.560, 0.110, 0, 0.5, 0.40, Style::PLASTIC } }, { "chrome", { 0.830, 0.835, 0.840, 0, 0.9, 0.08, Style::METAL } }, { "led", { 1.000, 0.900, 0.720, 0, 0, 1.0, Style::MATT } },
		{ "shaft glass", { 0.500, 0.580, 0.580, 0.45, 0.7, 0.15, Style::GLASS } }, { "lift car", { 0.720, 0.735, 0.740, 0, 0.6, 0.30, Style::METAL } }, { "anthracite", { 0.215, 0.222, 0.235, 0, 0.4, 0.45, Style::PLASTIC } },
		{ "concrete slab", { 0.600, 0.600, 0.590, 0, 0.1, 0.90, Style::MATT } }, { "floor tower", { 0.330, 0.335, 0.340, 0, 0.3, 0.50, Style::MATT } },
		// restaurant
		{ "shell", { 0.800, 0.800, 0.785, 0, 0.9, 0.30, Style::METAL } }, { "shell white", { 0.955, 0.955, 0.945, 0, 0.6, 0.22, Style::PLASTIC } }, { "glass door", { 0.560, 0.780, 0.700, 0.70, 0.9, 0.02, Style::GLASS } },
		{ "glass green", { 0.600, 0.830, 0.720, 0.58, 0.9, 0.02, Style::GLASS } }, { "glass pale", { 0.740, 0.910, 0.820, 0.54, 0.9, 0.05, Style::GLASS } }, { "glass white", { 0.880, 0.960, 0.910, 0.40, 0.8, 0.10, Style::GLASS } }, { "glass fin", { 0.700, 0.880, 0.800, 0.66, 0.9, 0.02, Style::GLASS } },
		{ "partition", { 0.905, 0.900, 0.880, 0, 0.1, 0.80, Style::MATT } }, { "tile", { 0.780, 0.780, 0.765, 0, 0.5, 0.30, Style::PLASTIC } }, { "oak floor", { 0.640, 0.500, 0.350, 0, 0.3, 0.45, Style::MATT } },
		{ "oak furniture", { 0.560, 0.410, 0.270, 0, 0.3, 0.45, Style::MATT } }, { "bar top", { 0.960, 0.965, 0.960, 0, 0.7, 0.15, Style::PLASTIC } }, { "fabric green", { 0.250, 0.460, 0.380, 0, 0, 0.95, Style::MATT } },
		{ "fabric grey", { 0.350, 0.360, 0.370, 0, 0, 0.95, Style::MATT } }, { "kitchen steel", { 0.740, 0.750, 0.755, 0, 0.7, 0.28, Style::METAL } }, { "screed", { 0.540, 0.535, 0.525, 0, 0.1, 0.80, Style::MATT } },
		// landscape
		{ "meadow", { 0.515, 0.590, 0.345, 0, 0, 0.95, Style::MATT } }, { "soil", { 0.430, 0.360, 0.280, 0, 0, 0.95, Style::MATT } }, { "path", { 0.800, 0.790, 0.765, 0, 0.1, 0.90, Style::MATT } }, { "concrete light", { 0.760, 0.755, 0.740, 0, 0.1, 0.80, Style::MATT } } };
	for (const auto& [name, style] : styles)
	{
		a.addStyle(name, style);
	}
	struct Material
	{
		const char* name;
		double density;
		const char* category;
	};
	// Sheet cladding: sheets of 2 mm and their substructure in a layer of 20 mm. Wire mesh: the sheet of the model is 4 mm thick, and the mesh weighs 6 kg/m2, see Texture.cpp
	const std::vector<Material> materials = {
		{ "1.4401", 7850, "steel" }, { "A4-70", 7850, "steel" }, { "Weld metal G 42 4 M21 3Si1", 7850, "steel" }, { "Weld metal 19 12 3 L", 7850, "steel" }, { "Wire mesh 1.4401", 1500, "steel" }, { "Sheet cladding 1.4401", 1100, "steel" }, { "Larch", 590, "other" }, { "EPDM", 1200, "other" }, { "Hydraulic cylinder", 6000, "steel" }, { "Equipment", 300, "other" }, { "Laminated glass", 2500, "glass" },
		{ "Insulating glass unit", 1750, "glass" }, { "Fibre-reinforced concrete", 2300, "concrete" }, { "Upholstery", 80, "other" }, { "Solid surface", 1700, "other" }, { "Landfill cover", 1800, "other" },
		{ "Water-bound surface", 2000, "other" } };
	for (const Material& m : materials)
	{
		a.addMaterial(m.name, m.density, m.category);
	}
}

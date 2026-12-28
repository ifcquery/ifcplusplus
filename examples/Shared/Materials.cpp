#include "Building.h"

// Every style has a colour of its own, so that a program that only reads colours can still tell the materials apart
void addStylesAndMaterials(Author& a)
{
	const std::vector<std::pair<const char*, Style> > styles = {
		{ "steel plate", { 0.300, 0.315, 0.335, 0, 0.5, 0.45, Style::METAL } }, { "bolt", { 0.620, 0.620, 0.600, 0, 0.6, 0.35, Style::METAL } }, { "chrome", { 0.830, 0.835, 0.840, 0, 0.9, 0.08, Style::METAL } },
		{ "concrete fair-faced", { 0.735, 0.725, 0.700, 0, 0.1, 0.75, Style::MATT } }, { "concrete core", { 0.600, 0.600, 0.590, 0, 0.1, 0.90, Style::MATT } }, { "bronze", { 0.360, 0.305, 0.265, 0, 0.6, 0.35, Style::METAL } },
		{ "bronze light", { 0.470, 0.400, 0.345, 0, 0.6, 0.32, Style::METAL } }, { "dark frame", { 0.110, 0.112, 0.118, 0, 0.5, 0.40, Style::METAL } }, { "glass blue", { 0.420, 0.610, 0.740, 0.62, 0.9, 0.02, Style::GLASS } },
		{ "glass clear", { 0.780, 0.860, 0.850, 0.84, 0.9, 0.02, Style::GLASS } }, { "glass dark", { 0.180, 0.230, 0.260, 0.45, 0.9, 0.03, Style::GLASS } }, { "glass balustrade", { 0.700, 0.830, 0.810, 0.80, 0.9, 0.02, Style::GLASS } },
		{ "glass frosted", { 0.860, 0.900, 0.900, 0.45, 0.5, 0.40, Style::GLASS } }, { "spandrel dark", { 0.150, 0.190, 0.225, 0, 0.8, 0.08, Style::PLASTIC } }, { "spandrel blue", { 0.190, 0.275, 0.345, 0, 0.8, 0.06, Style::PLASTIC } },
		{ "led", { 1.000, 0.850, 0.610, 0, 0, 1.0, Style::MATT } }, { "light warm", { 1.000, 0.930, 0.800, 0, 0, 1.0, Style::MATT } }, { "light white", { 0.990, 0.970, 0.930, 0, 0, 1.0, Style::MATT } },
		{ "sign green", { 0.050, 0.620, 0.300, 0, 0, 1.0, Style::MATT } }, { "limestone", { 0.770, 0.725, 0.645, 0, 0.2, 0.60, Style::MATT } }, { "granite light", { 0.560, 0.555, 0.545, 0, 0.2, 0.60, Style::MATT } },
		{ "granite mid", { 0.495, 0.490, 0.480, 0, 0.2, 0.58, Style::MATT } }, { "granite dark", { 0.255, 0.255, 0.260, 0, 0.4, 0.35, Style::MATT } }, { "granite polished", { 0.075, 0.078, 0.085, 0, 0.8, 0.10, Style::PLASTIC } },
		{ "terrazzo", { 0.800, 0.785, 0.755, 0, 0.6, 0.18, Style::PLASTIC } }, { "carpet grey", { 0.310, 0.320, 0.330, 0, 0, 1.0, Style::MATT } }, { "carpet blue", { 0.165, 0.245, 0.325, 0, 0, 1.0, Style::MATT } },
		{ "carpet sand", { 0.585, 0.535, 0.460, 0, 0, 1.0, Style::MATT } }, { "carpet green", { 0.245, 0.330, 0.270, 0, 0, 1.0, Style::MATT } }, { "tile light", { 0.830, 0.825, 0.805, 0, 0.5, 0.25, Style::PLASTIC } },
		{ "tile dark", { 0.215, 0.225, 0.235, 0, 0.5, 0.25, Style::PLASTIC } }, { "screed", { 0.540, 0.535, 0.525, 0, 0.1, 0.80, Style::MATT } }, { "ceiling white", { 0.915, 0.915, 0.905, 0, 0.2, 0.55, Style::MATT } },
		{ "ceiling dark", { 0.150, 0.152, 0.156, 0, 0.1, 0.70, Style::MATT } }, { "oak dark", { 0.375, 0.250, 0.155, 0, 0.3, 0.45, Style::MATT } }, { "timber outside", { 0.450, 0.315, 0.215, 0, 0.2, 0.60, Style::MATT } },
		{ "mesh fabric", { 0.095, 0.100, 0.108, 0, 0.1, 0.85, Style::MATT } }, { "fabric grey", { 0.430, 0.440, 0.445, 0, 0, 0.95, Style::MATT } }, { "fabric petrol", { 0.090, 0.300, 0.345, 0, 0, 0.95, Style::MATT } },
		{ "fabric rust", { 0.605, 0.290, 0.150, 0, 0, 0.95, Style::MATT } }, { "fabric mustard", { 0.745, 0.550, 0.180, 0, 0, 0.95, Style::MATT } }, { "fabric sand", { 0.705, 0.650, 0.565, 0, 0, 0.95, Style::MATT } },
		{ "leather", { 0.400, 0.225, 0.125, 0, 0.3, 0.50, Style::PLASTIC } }, { "felt", { 0.370, 0.395, 0.400, 0, 0, 1.0, Style::MATT } }, { "screen on", { 0.140, 0.290, 0.470, 0, 0.6, 0.15, Style::PLASTIC } },
		{ "ceramic", { 0.960, 0.960, 0.950, 0, 0.8, 0.10, Style::PLASTIC } }, { "mirror", { 0.880, 0.900, 0.905, 0, 1.0, 0.02, Style::METAL } }, { "duct", { 0.705, 0.720, 0.735, 0, 0.6, 0.38, Style::METAL } },
		{ "duct extract", { 0.640, 0.625, 0.520, 0, 0.6, 0.40, Style::METAL } }, { "pipe chilled", { 0.180, 0.420, 0.690, 0, 0.3, 0.50, Style::PLASTIC } }, { "pipe chilled return", { 0.380, 0.560, 0.760, 0, 0.3, 0.50, Style::PLASTIC } },
		{ "pipe heating", { 0.760, 0.270, 0.180, 0, 0.3, 0.50, Style::PLASTIC } }, { "pipe heating return", { 0.800, 0.460, 0.350, 0, 0.3, 0.50, Style::PLASTIC } }, { "pipe sprinkler", { 0.690, 0.075, 0.070, 0, 0.4, 0.40, Style::PLASTIC } },
		{ "pipe water", { 0.200, 0.560, 0.360, 0, 0.3, 0.50, Style::PLASTIC } }, { "pipe waste", { 0.460, 0.330, 0.240, 0, 0.2, 0.60, Style::PLASTIC } }, { "tray", { 0.590, 0.605, 0.615, 0, 0.6, 0.42, Style::METAL } },
		{ "equipment", { 0.480, 0.530, 0.560, 0, 0.4, 0.45, Style::PLASTIC } }, { "equipment light", { 0.790, 0.800, 0.800, 0, 0.4, 0.45, Style::PLASTIC } }, { "membrane", { 0.230, 0.232, 0.235, 0, 0.1, 0.85, Style::MATT } },
		{ "gravel", { 0.605, 0.580, 0.540, 0, 0, 1.0, Style::MATT } }, { "solar", { 0.035, 0.050, 0.110, 0, 0.8, 0.10, Style::PLASTIC } }, { "corten", { 0.360, 0.170, 0.095, 0, 0.1, 0.80, Style::MATT } },
		{ "soil", { 0.200, 0.145, 0.105, 0, 0, 1.0, Style::MATT } }, { "water", { 0.090, 0.155, 0.180, 0.25, 0.95, 0.02, Style::GLASS } }, { "water jet", { 0.900, 0.945, 0.960, 0.35, 0.7, 0.15, Style::GLASS } },
		{ "bark", { 0.290, 0.240, 0.195, 0, 0, 1.0, Style::MATT } }, { "leaf", { 0.210, 0.335, 0.115, 0, 0.1, 0.65, Style::MATT } }, { "leaf light", { 0.350, 0.455, 0.160, 0, 0.1, 0.65, Style::MATT } },
		{ "leaf dark", { 0.110, 0.230, 0.090, 0, 0.1, 0.60, Style::MATT } }, { "grass", { 0.400, 0.450, 0.200, 0, 0.1, 0.75, Style::MATT } }, { "grass dry", { 0.625, 0.560, 0.350, 0, 0, 0.90, Style::MATT } },
		{ "red", { 0.810, 0.120, 0.100, 0, 0.4, 0.45, Style::PLASTIC } }, { "book a", { 0.560, 0.180, 0.160, 0, 0.1, 0.80, Style::MATT } }, { "book b", { 0.170, 0.300, 0.420, 0, 0.1, 0.80, Style::MATT } },
		{ "book c", { 0.850, 0.800, 0.680, 0, 0.1, 0.80, Style::MATT } }, { "concrete outside", { 0.690, 0.685, 0.670, 0, 0.1, 0.80, Style::MATT } }, { "timber warm", { 0.620, 0.420, 0.255, 0, 0.2, 0.55, Style::MATT } }, { "timber charred", { 0.125, 0.115, 0.107, 0, 0.3, 0.55, Style::MATT } },
		{ "cedar", { 0.665, 0.475, 0.310, 0, 0.2, 0.55, Style::MATT } }, { "paper", { 0.945, 0.915, 0.840, 0.18, 0.1, 0.80, Style::MATT } }, { "roof tile", { 0.200, 0.215, 0.232, 0, 0.4, 0.42, Style::PLASTIC } },
		{ "bamboo", { 0.690, 0.605, 0.345, 0, 0.3, 0.45, Style::MATT } }, { "bamboo green", { 0.335, 0.465, 0.165, 0, 0.4, 0.40, Style::MATT } }, { "moss", { 0.225, 0.340, 0.085, 0, 0, 1.0, Style::MATT } },
		{ "lawn", { 0.255, 0.420, 0.125, 0, 0, 0.95, Style::MATT } }, { "leaf bamboo", { 0.405, 0.545, 0.195, 0, 0.1, 0.60, Style::MATT } }, { "leaf maple", { 0.640, 0.105, 0.060, 0, 0.1, 0.60, Style::MATT } },
		{ "leaf maple light", { 0.810, 0.265, 0.075, 0, 0.1, 0.60, Style::MATT } }, { "leaf pine", { 0.085, 0.205, 0.105, 0, 0.1, 0.65, Style::MATT } }, { "blossom", { 0.880, 0.420, 0.560, 0, 0.1, 0.70, Style::MATT } },
		{ "rock", { 0.390, 0.385, 0.370, 0, 0.1, 0.85, Style::MATT } }, { "rock dark", { 0.265, 0.270, 0.268, 0, 0.1, 0.80, Style::MATT } }, { "gravel white", { 0.850, 0.835, 0.795, 0, 0, 1.0, Style::MATT } },
		{ "pebbles", { 0.160, 0.165, 0.170, 0, 0.3, 0.60, Style::MATT } }, { "water pond", { 0.075, 0.170, 0.165, 0.35, 0.95, 0.02, Style::GLASS } }, { "solar line", { 0.190, 0.230, 0.330, 0, 0.6, 0.30, Style::METAL } }, { "iris", { 0.370, 0.250, 0.690, 0, 0.1, 0.70, Style::MATT } }, { "tatami", { 0.720, 0.700, 0.450, 0, 0, 0.95, Style::MATT } }, { "indigo", { 0.110, 0.160, 0.340, 0, 0, 0.95, Style::MATT } },
		{ "copper", { 0.545, 0.480, 0.410, 0, 0.5, 0.42, Style::METAL } }, { "lantern", { 1.000, 0.900, 0.730, 0, 0, 0.95, Style::MATT } } };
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
	const std::vector<Material> materials = {
		{ "1.4301", 7850, "steel" }, { "1.4401", 7850, "steel" }, { "1.4404", 7850, "steel" }, { "10.9", 7850, "steel" }, { "8.8", 7850, "steel" },
		{ "Aluminium, anodised bronze", 2700, "aluminium" }, { "Bitumen membrane", 1100, "other" }, { "Clay", 2000, "other" }, { "Copper", 8900, "other" }, { "CuZn", 8400, "other" }, { "Drainage board", 60, "other" }, { "EN-GJL-150", 7200, "iron" }, { "Electronics", 500, "other" },
		{ "Equipment", 300, "other" }, { "Fabric", 60, "other" }, { "Felt", 200, "other" }, { "Granite", 2700, "other" }, { "Insulating glass unit", 1750, "glass" },
		{ "Laminated glass", 2500, "glass" }, { "Leather", 90, "other" }, { "Limestone", 2500, "other" }, { "Melamine board", 650, "other" }, { "Oak veneer", 650, "other" },
		{ "P235GH", 7850, "steel" }, { "Plants", 300, "other" }, { "Polyamide", 1140, "other" }, { "Raised floor panel", 400, "other" }, { "Substrate", 1100, "other" },
		{ "Terrazzo", 2300, "other" }, { "Vacuum insulation panel", 200, "other" }, { "Weathering steel", 7850, "steel" } };
	for (const Material& m : materials)
	{
		a.addMaterial(m.name, m.density, m.category);
	}
}

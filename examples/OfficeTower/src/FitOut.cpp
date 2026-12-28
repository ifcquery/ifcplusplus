#include "FitOut.h"

#include <algorithm>
#include <stdexcept>

// Office floors, and what all floors have in common: rooms, walls, floors, ceilings and toilets

namespace
{
	Rect overlap(const Rect& p, const Rect& q) { return { std::max(p.x0, q.x0), std::max(p.y0, q.y0), std::min(p.x1, q.x1), std::min(p.y1, q.y1) }; }
}

// ---- rooms --------------------------------------------------------------------------------------------------------
void FitOut::openRooms(int level, const std::vector<std::pair<std::string, Rect> >& zones, const std::string& use, int persons, bool public_area)
{
	// The outline of the storey in rectangles. The slanting corner of the wing is cut off at the end
	const Polygon inside = t.interior(level, 300);
	std::vector<double> xs, ys;
	for (const Pt& p : inside)
	{
		xs.push_back(p.x);
		ys.push_back(p.y);
	}
	std::sort(xs.begin(), xs.end());
	std::sort(ys.begin(), ys.end());
	std::vector<Rect> cells;
	std::vector<Rect> outside;
	Pt cut_from, cut_to;
	bool has_cut = false;
	for (size_t i = 0; i < inside.size(); ++i)
	{
		const Pt &p = inside[i], &q = inside[(i + 1) % inside.size()];
		if (std::abs(p.x - q.x) > 1 && std::abs(p.y - q.y) > 1)
		{
			cut_from = p;
			cut_to = q;
			has_cut = true;
		}
	}
	const Rect corner = { cut_to.x, cut_to.y, cut_from.x, cut_from.y };
	for (size_t i = 0; i + 1 < xs.size(); ++i)
	{
		for (size_t j = 0; j + 1 < ys.size(); ++j)
		{
			const double x = (xs[i] + xs[i + 1]) / 2, y = (ys[j] + ys[j + 1]) / 2;
			if (xs[i + 1] - xs[i] > 1 && ys[j + 1] - ys[j] > 1 && (contains(inside, x, y) || (has_cut && corner.contains(x, y))))
			{
				cells.push_back({ xs[i], ys[j], xs[i + 1], ys[j + 1] });
			}
		}
	}
	double total = 0;
	std::vector<std::pair<std::string, Region> > regions;
	for (const auto& zone : zones)
	{
		std::vector<Rect> parts;
		for (const Rect& c : cells)
		{
			const Rect r = overlap(c, zone.second);
			if (r.x1 - r.x0 > 1 && r.y1 - r.y0 > 1)
			{
				parts.push_back(r);
			}
		}
		for (Region& region : rectRegion(parts, closed[level]))
		{
			if (has_cut)
			{
				for (size_t i = 0; i < region.outline.size(); ++i)
				{
					if (std::hypot(region.outline[i].x - corner.x0, region.outline[i].y - corner.y1) < 2)
					{
						Pt& before = region.outline[(i + region.outline.size() - 1) % region.outline.size()];
						if (before.x < cut_from.x)
						{
							// a closed room is beside the corner, so the slanting edge ends at its wall
							before.y = cut_to.y + (before.x - cut_to.x) * (cut_from.y - cut_to.y) / (cut_from.x - cut_to.x);
							region.outline[i] = cut_to;
							break;
						}
						region.outline[i] = cut_from;
						region.outline.insert(region.outline.begin() + i + 1, cut_to);
						break;
					}
				}
			}
			const double area = std::abs(signedArea(region.outline));
			if (area > 2e6)
			{
				total += area;
				regions.push_back({ zone.first, region });
			}
		}
	}
	for (const auto& r : regions)
	{
		room(level, r.first, use, r.second, static_cast<int>(std::lround(persons * std::abs(signedArea(r.second.outline)) / total)), 0, public_area);
	}
}

void FitOut::coreRooms(int level)
{
	const double to_slab = (level == ROOF ? 3600 : steelTop(level + 1) - z(level));
	std::vector<Rect>& c = closed[level];
	c.push_back({ CORE_1.x0, CORE_1.y0, CORE_1.x1, CORE_1.y1 });
	if (level != ROOF)
	{
		room(level, "Lift lobby", "Circulation", Rect{ 19250, 13300, 22450, 22700 }, 0, 0, level <= L2);
	}
	room(level, "Stair 1", "Escape stair", Rect{ 13700, 13700, 16450, 19700 }, 0, to_slab);
	room(level, "Stair 2", "Escape stair", Rect{ 25250, 16300, 28000, 22300 }, 0, to_slab);
	room(level, "Electrical room", "Technical room", Rect{ 13700, 19950, 16450, 22300 }, 0, to_slab);
	room(level, "Data room", "Technical room", Rect{ 25250, 13700, 28000, 16050 }, 0, to_slab);
	room(level, "Air shaft south", "Shaft", Rect{ 28250, 13700, 31300, 16600 }, 0, to_slab);
	room(level, "Pipe shaft", "Shaft", Rect{ 28250, 16850, 31300, 19150 }, 0, to_slab);
	room(level, "Air shaft north", "Shaft", Rect{ 28250, 19400, 31300, 22300 }, 0, to_slab);
	if (level <= L7)
	{
		c.push_back({ CORE_2.x0, CORE_2.y0, CORE_2.x1, CORE_2.y1 });
		room(level, "Stair 3", "Escape stair", Rect{ 13650, 40650, 16400, 46650 }, 0, to_slab);
		room(level, level == B1 ? "Pump room" : "Accessible toilet", level == B1 ? "Technical room" : "Toilets", Rect{ 16650, 43450, 19350, 46650 }, 0, level == B1 ? to_slab : 2700);
	}
	if (level == ROOF)
	{
		return;
	}
	later.push_back([=]
	{
		solidFloor(level, { rect(19250, 13700, 22450, 22300), {} }, "Terrazzo", "terrazzo");
		solidFloor(level, { rect(13700, 19950, 16450, 22300), {} }, "Screed", "screed");
		solidFloor(level, { rect(25250, 13700, 28000, 16050), {} }, "Screed", "screed");

		if (level != B1) { liftLobby(level, level == L1 ? 3000 : 2700); }
	});
}

// ---- floors -------------------------------------------------------------------------------------------------------
void FitOut::raisedFloor(int level, const std::string& style, const std::vector<Patch>& patches)
{
	Polygon outline = t.interior(level, SLAB_EDGE + 6);
	if (level == L2)
	{
		// up to the edges of the opening above the lobby
		outline = offsetPolygon(t.slab[L2], { 68, 3, 68, 246, 246, 246, 246, 246, 246, 246, 246, 246, 200 });
	}
	std::vector<Rect> voids = { { CORE_1.x0 - 3, CORE_1.y0 - 3, WC_BLOCK.x1 + 3, CORE_1.y1 + 3 } };
	if (t.hasWing(level))
	{
		voids.push_back({ CORE_2.x0 - 3, CORE_2.y0 - 3, CORE_2.x1 + 3, CORE_2.y1 + 3 });
	}
	for (const Rect& r : trussSlots(level))
	{
		voids.push_back({ r.x0 - 5, r.y0 - 5, r.x1 + 5, r.y1 + 5 });
	}
	if (!trussSlots(level).empty())
	{
		// end plates of the gusset plates
		voids.push_back({ -1665, 56530, -1335, 57060 });
		voids.push_back({ -1665, 41940, -1335, 42470 });
	}
	auto columns = [&](const std::function<bool(double, double)>& inside)
	{
		std::vector<Vec3> round;
		for (const Column& c : t.columns)
		{
			if (c.from <= level && level < c.to && !c.post && inside(c.x, c.y) && std::none_of(voids.begin(), voids.end(), [&](const Rect& v) { return v.contains(c.x, c.y); }))
			{
				round.push_back({ c.x, c.y, std::max(t.columnSize(c, level).diameter, t.columnSize(c, level - 1).diameter) + 24 });	// the splice is above the floor
			}
		}
		return round;
	};
	auto inPatch = [&](double x, double y) { return std::any_of(patches.begin(), patches.end(), [&](const Patch& p) { return p.r.contains(x, y); }); };
	auto place = [&](const Profile* profile, const std::string& colour)
	{
		PartDef* part = a.part(Kind::FLOORING, "Raised floor with carpet", "calcium sulphate panels 600 x 600 x 30 mm on steel pedestals, carpet tiles 8 mm", "Raised floor panel", colour,
			{ a.extrude(profile, frameAt(0, 0, -38), 30, "screed"), a.extrude(profile, frameAt(0, 0, -8), 8, colour) });
		part->width = 38;
		part->layers = { { "Fabric", 8, "Carpet tiles" }, { "Raised floor panel", 30, "Panel on pedestals" } };
		part->with({ "Pset_CoveringCommon", "FlammabilityRating", "Bfl-s1" });
		a.place(part, frameAt(0, 0, z(level)), t.storey[level]);
	};
	std::vector<Polygon> holes;
	std::vector<Rect> cut = voids;
	for (const Patch& p : patches)
	{
		cut.push_back(p.r);
	}
	for (const Region& r : rectRegion(cut, {}))
	{
		holes.push_back(r.outline);
	}
	place(a.polygon(outline, holes, columns([&](double x, double y) { return contains(outline, x, y) && !inPatch(x, y); })), style);
	for (const Patch& p : patches)
	{
		for (const Region& r : rectRegion({ p.r }, voids))
		{
			place(a.polygon(r.outline, r.voids, columns([&](double x, double y) { return contains(r.outline, x, y); })), p.style);
		}
	}
}

// ---- ceilings -----------------------------------------------------------------------------------------------------
// Lower ceiling with metal panels below the main ducts, with downlights and with panels at the sides
void FitOut::lowCeiling(int level, const Rect& r, bool along_x, const std::string& style)
{
	const bool lower = level != L1;		// on the ground floor there is enough space for the ducts
	const double h = ceilingHeight(level) - (lower ? CEILING - SPINE : 0), length = along_x ? r.x1 - r.x0 : r.y1 - r.y0, width = along_x ? r.y1 - r.y0 : r.x1 - r.x0;
	const Frame f = along_x ? frameAt(r.x0, r.y0, z(level) + h) : Frame{ { r.x1, r.y0, z(level) + h }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } };
	const int n = std::max(1, static_cast<int>(std::lround(length / 1500))), rows = std::max(1, static_cast<int>(std::lround(width / 1650)));
	const double dx = length / n, dy = width / rows;
	for (int i = 0; i < n; ++i)
	{
		for (int j = 0; j < rows; ++j)
		{
			const Vec3 centre = f.point({ (i + 0.5) * dx, (j + 0.5) * dy, 0 });
			std::vector<Polygon> grille;
			std::vector<Vec3> sprinkler;
			if ((i + j) % 2 != 0)
			{
				// extract air next to the core, sprinklers in the other row
				const bool north = centre.y > 18000, inner = std::abs(centre.y - 18000) < 6500;
				const double y = along_x ? mirrored(north, inner ? Y_EXTRACT : Y_SPRINKLER) - r.y0 - j * dy : (j + 0.5) * dy - j * dy;
				if (along_x && inner && std::abs(centre.x - DUCT_OUTLET_EXTRACT) > 600)
				{
					grille.push_back(rect(dx / 2 - 205, y - 105, dx / 2 + 205, y + 105));
					t.ceilingHoles.push_back({ level, centre.x, r.y0 + j * dy + y, true });
				}
				else if (along_x ? !inner : j == 1)
				{
					// not where a branch pipe leaves the main
					const double line = centre.x - 450 - 3000 * std::round((centre.x - 450) / 3000);
					double shift = 0;
					if (along_x && line > -100 && line < 230) { shift = line < 65 ? -200 : 200; }
					else if (along_x && north && std::abs(centre.x - 10057) < 180) { shift = centre.x < 10057 ? -150 : 150; }
					const double row = centre.y - 39530 - 3000 * std::round((centre.y - 39530) / 3000);
					if (!along_x && std::abs(row) < 130) { shift = 200; }
					sprinkler.push_back({ dx / 2 + shift, y, 40 });
					t.ceilingHoles.push_back({ level, centre.x + (along_x ? shift : 0), along_x ? r.y0 + j * dy + y : centre.y + shift, false });
				}
			}
			PartDef* panel = a.part(Kind::CEILING, "Metal ceiling panel", "steel 0.7 mm, perforated, with mineral wool, hinged", "S235", style, { a.extrude(a.polygon(rect(2, 2, dx - 2, dy - 2), grille, sprinkler), Frame{}, 25) });
			panel->weight = 14;
			panel->width = 25;
			a.place(panel, f.at(i * dx, j * dy, 0), t.where(level, centre.x, centre.y));
			if ((i + j) % 2 == 0)
			{
				downlight(level, centre.x, centre.y, h);
			}
		}
	}
	if (!lower)
	{
		return;
	}
	// openings for the ducts and pipes from the core, and where the lower ceiling goes on into the wing. Notches: from x0 to x1, down to y0
	auto side = [&](double y, const std::vector<Rect>& notches)
	{
		const double top = CEILING - SPINE + 40;
		std::vector<Polygon> pieces(1);
		std::vector<Pt> upper = { { 0, top } };
		double start = 0;
		for (const Rect& n : notches)
		{
			if (n.x0 < 0 || n.x1 > length) { continue; }
			upper.push_back({ n.x0, top });
			if (n.y0 > 1)
			{
				upper.insert(upper.end(), { { n.x0, n.y0 }, { n.x1, n.y0 }, { n.x1, top } });
				continue;
			}
			upper.insert(upper.end(), { { n.x0, 0 }, { start, 0 } });
			std::reverse(upper.begin(), upper.end());
			pieces.back() = upper;
			pieces.push_back({});
			start = n.x1;
			upper = { { start, top } };
		}
		upper.insert(upper.end(), { { length, top }, { length, 0 }, { start, 0 } });
		std::reverse(upper.begin(), upper.end());
		pieces.back() = upper;
		for (const Polygon& p : pieces)
		{
			PartDef* part = a.part(Kind::CEILING, "Bulkhead", "vertical plasterboard at the side of the lower ceiling", "Gypsum board", "ceiling white", { a.extrude(a.polygon(p), { { 0, 15, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }, 15) });
			part->width = 15;
			a.place(part, f.at(0, y, 0), t.storey[level]);
		}
	};
	if (!along_x)
	{
		side(-17, {});
		side(width + 2, {});
		return;
	}
	const bool north = r.y0 > 18000;
	const std::vector<Rect> core = { { DUCT_OUTLET_EXTRACT - 270 - r.x0, 100, DUCT_OUTLET_EXTRACT + 270 - r.x0, 0 }, { X_CHILLED - 60 - r.x0, 290, X_SPRINKLER + 60 - r.x0, 0 } };
	const std::vector<Rect> wing = t.hasWing(level) ? std::vector<Rect>{ { 9030 - r.x0, 0, 13100 - r.x0, 0 } } : std::vector<Rect>{};
	side(-17, north ? core : std::vector<Rect>{});
	side(width + 2, north ? wing : core);
}

void FitOut::rafts(int level, const std::vector<Rect>& keep_out, const std::string& style)
{
	const Polygon inside = t.interior(level, 330);
	const double h = ceilingHeight(level), hanger = steelTop(level + 1) - z(level) - h - 5;
	std::vector<Rect> rows;		// y0, y1 and the limits in x
	for (double y = 750; y < 9000; y += 3000) { rows.push_back({ -1e5, y, 1e5, y + 3000 }); }
	for (double y = 13500; y < 22000; y += 3000) { rows.push_back({ -1e5, y, 13200, y + 3000 }); rows.push_back({ 36200, y, 1e5, y + 3000 }); }
	for (double y = 26250; y < 59000; y += 3000) { rows.push_back({ -1e5, y, 1e5, y + 3000 }); }
	if (t.setBack(level)) { rows.push_back({ -1e5, 26250, SETBACK_X, 28200 }); }		// shorter in front of the garden
	for (const Rect& row : rows)
	{
		const double y0 = row.y0 + 75, y1 = row.y1 - 75, half = (y1 - y0) / 2;
		for (int i = -3; i < 30; ++i)
		{
			const double c0 = i * 1500.0 + 75, c1 = c0 + 1350;
			Rect r = { 0, 0, 0, 0 };
			for (const auto& p : clipLine(inside, true, y0))
			{
				for (const auto& q : clipLine(inside, true, y1))
				{
					const double x0 = std::max({ c0, p.first, q.first }), x1 = std::min({ c1, p.second, q.second });
					if (x1 - x0 > r.x1 - r.x0) { r = { std::ceil(x0), y0, std::floor(x1), y1 }; }
				}
			}
			if (r.x1 - r.x0 < 700 || r.x0 < row.x0 || r.x1 > row.x1 || std::any_of(keep_out.begin(), keep_out.end(), [&](const Rect& k) { return k.overlaps(r); }))
			{
				continue;
			}
			std::vector<Rect> columns = obstacles;
			for (const Column& c : t.columns)
			{
				const double half = t.columnSize(c, level).diameter / 2 + 30;
				if (c.from <= level && level < c.to && r.overlaps({ c.x - half, c.y - half, c.x + half, c.y + half }))
				{
					columns.push_back({ c.x - half, c.y - half, c.x + half, c.y + half });
				}
			}
			const double x = (i + 0.5) * 1500, y = (row.y0 + row.y1) / 2;
			Polygon outline = rectRegion({ r }, columns).front().outline;
			for (Pt& p : outline) { p = { p.x - x, p.y - y }; }
			const bool devices = ((i % 2) + 2) % 2 == 0, in_wing = y > 38000;
			// air outlets where a duct passes above, and beside the girders
			double air = 0;
			if (devices && (in_wing ? !(x > CORE_2.x0 && y > CORE_2.y0 && y < CORE_2.y1) : std::any_of(DUCT_LINES.begin(), DUCT_LINES.end(), [&](double line) { return std::abs(line - x) < 1; })))
			{
				air = std::abs(y - 750 - 4500) < 400 ? 750 : half < 1400 ? 225 - half : -750;
			}
			auto free = [&](double dx, double dy, double half)
			{
				return contains(outline, dx - half, dy - half) && contains(outline, dx + half, dy - half) && contains(outline, dx + half, dy + half) && contains(outline, dx - half, dy + half);
			};
			if (air != 0 && !free(0, air, 220)) { air = 0; }
			if (level <= L2 && std::abs(y - 48750) < 1) { air = 0; }		// a wall stands below the duct
			const bool usable = free(0, 0, 60);
			std::vector<Polygon> outlet;
			if (air != 0) { outlet.push_back(rect(-155, air - 155, 155, air + 155)); }
			std::vector<Body> b = { a.extrude(a.polygon(outline, outlet, devices && usable ? std::vector<Vec3>{ { 0, 0, 40 } } : std::vector<Vec3>{}), Frame{}, 40, style) };
			for (double dx : { -400.0, 400.0 })
			{
				if (level == L2 && in_wing && std::abs(x + dx - 11500) < 270) { dx = 11780 - x; }		// beside the main duct
				for (double side : { -1.0, 1.0 })
				{
					double dy = side * (half - 225);
					while (std::abs(dy) > 700 && std::any_of(t.columns.begin(), t.columns.end(), [&](const Column& c) { return std::hypot(c.x - x - dx, c.y - y - dy) < 570; }))
					{
						dy -= side * 100;		// beside the ring of the column
					}
					if (x + dx > r.x0 + 20 && x + dx < r.x1 - 20 && !(level == L1 && x + dx < 21500) && std::none_of(columns.begin(), columns.end(), [&](const Rect& c) { return c.contains(x + dx, y + dy); }))
					{
						b.push_back(a.cylinder({ dx, dy, 40 }, { dx, dy, hanger }, 6, "galvanised"));
					}
				}
			}
			PartDef* part = a.part(Kind::CEILING, "Ceiling raft", "chilled metal ceiling with acoustic fleece, 90 W/m2", "Aluminium", style, b);
			part->weight = 34;
			part->width = 40;
			a.place(part, frameAt(x, y, z(level) + h), t.where(level, x, y));
			if (usable) { t.rafts.push_back({ level, x, y, devices, air, half }); }
			else if (air != 0) { throw std::runtime_error("rafts: air outlet in a raft without sprinkler"); }
		}
	}
}

// All ceilings of a floor. Below the main ducts the ceiling is lower
void FitOut::ceilings(int level, const std::vector<Rect>& keep_out)
{
	std::vector<Rect> out = keep_out;
	const double h = ceilingHeight(level), east = level == L1 ? 43200 : 44700;
	const bool wing = t.hasWing(level);
	const double west = level <= L2 ? 3500 : 330, west_north = level >= L2 && level <= L5 ? -2650 : 330;
	for (const Rect& r : { Rect{ west, 9800, east, 13080 }, Rect{ west_north, 22920, east, level == L1 ? 25900.0 : 26200.0 } })
	{
		// pieces between the areas without this ceiling
		std::vector<Rect> cut;
		for (const Rect& k : keep_out) { cut.push_back({ k.x0, r.y0 - 1, k.x1, k.overlaps(r) ? r.y1 + 1 : r.y0 - 1 }); }
		double x = r.x0;
		for (double limit : [&] { std::vector<double> v; for (const Rect& k : keep_out) { if (k.overlaps(r)) { v.push_back(k.x0); v.push_back(k.x1); } } std::sort(v.begin(), v.end()); v.push_back(r.x1); return v; }())
		{
			const double mid = (x + limit) / 2;
			if (limit - x > 700 && std::none_of(keep_out.begin(), keep_out.end(), [&](const Rect& k) { return k.overlaps(r) && k.contains(mid, (r.y0 + r.y1) / 2); }))
			{
				lowCeiling(level, { std::max(x, r.x0), r.y0, limit, r.y1 }, true);
			}
			x = std::max(x, limit);
		}
	}
	if (wing)
	{
		const double end = level == L2 ? 47930 : level == L1 ? 59000 : 59270;		// in the conference centre up to the auditorium
		lowCeiling(level, { 9050, 26230, 13080, end - 30 }, false);
		out.push_back({ 9000, 26200, 13100, end });
		out.push_back({ CORE_2.x0 - 100, CORE_2.y0 - 100, CORE_2.x1 + 100, CORE_2.y1 + 100 });
		// strips next to core 2
		plainCeiling(level, { 13120, 47050, 19500, 47200 }, h);
	}
	rafts(level, out);
	// strips along the facades and next to the core
	if (level >= L3)
	{
		std::vector<std::pair<double, double> > south = level == L3 || level == L4 ? std::vector<std::pair<double, double> >{ { 330, 21150 }, { 21330, 44670 } } : level >= L6 && level <= L8 ? std::vector<std::pair<double, double> >{ { 330, 18150 }, { 18330, 44670 } } : std::vector<std::pair<double, double> >{ { 330, 44670 } };
		for (const auto& s : south)
		{
			plainCeiling(level, { s.first, t.southEdge(level, (s.first + s.second) / 2) + 330, s.second, 720 }, h);
		}
		plainCeiling(level, { 12080, 13120, 13280, 22880 }, h);
		plainCeiling(level, { 36120, 13120, 37400, 22880 }, h);
		if (t.setBack(level))
		{
			plainCeiling(level, { 24330, 35280, 44670, 35670 }, h);
			plainCeiling(level, { 23945, 26325, 24310, 28125 }, h);
		}
		else if (!wing)
		{
			plainCeiling(level, { 330, 35280, 44670, 35670 }, h);
		}
		else
		{
			plainCeiling(level, { 24330, 35280, 44670, 35670 }, h);
			plainCeiling(level, { level >= L6 ? -4170.0 : 1800.0, 59280, 23670, 59670 }, h);
		}
	}
}

// ---- office floor -------------------------------------------------------------------------------------------------
// The toilets beside core 1, and a second accessible one in core 2
void FitOut::toilets(int level)
{
	sanitaryRooms(level);
	if (level >= L8) { return; }
	later.push_back([=]
	{
		const double ceiling = 2700;
		const Frame south = frameAt(0, 0, z(level)).turned(180);
		// second accessible toilet in core 2
		solidFloor(level, { rect(16650, 43450, 19350, 46650), {} }, "Ceramic", "tile dark", 12);
		plainCeiling(level, { 16655, 43455, 19345, 46645 }, ceiling, "white", 15);
		sanitaryDevice(level, f.toilet(), frameAt(17700, 46650, z(level)));
		put(f.grabRails(), level, frameAt(17700, 46650, z(level)));
		sanitaryDevice(level, f.basins(1, 700), south.at(-17300, -43450, 0));
		put(f.mirror(700), level, south.at(-17300, -43450, 0));
		downlight(level, 17900, 44400, ceiling);
		downlight(level, 17900, 45800, ceiling);
		++t.toilets[level];
	});
}

// 1 or 2 if the module begins or ends at a facade
static int facadeSide(const Frame& at, char module)
{
	const double far = at.o.x + at.x.x * (module == 'B' ? 9000 : 4500);
	return at.o.x < 1 || at.o.x > 44999 ? 1 : far < 1 || far > 44999 ? 2 : 0;
}

void FitOut::officeFloor(int level)
{
	const char* south_plans[] = { "MPNKLTMPKM", "B-PKLNTMPM", "MKPTLMNKPM", "MKPNLKTPMM" };
	const char* north_plans[] = { "MPLKTLNMPM", "MKPTLNPKB-", "MKMPNLTKPM", "MKPMLTNPKM" };
	const std::string south = south_plans[level % 4], north = north_plans[(level + 1) % 4];
	const bool wing = t.hasWing(level), setback = t.setBack(level), cells = level == L9 || level == L11 || level == L12;
	coreRooms(level);
	toilets(level);

	for (int k = 0; k < 10; ++k)
	{
		if (south[k] != '-')
		{
			const Frame at = frameAt(4500.0 * k, 6750, z(level));
			hub(level, at, south[k], k, facadeSide(at, south[k]));
		}
		if (north[k] != '-' && ((!wing && !setback) || 9 - k >= 6))
		{
			// seen from the north side, the first module is in the east
			const Frame at = { { 45000 - 4500.0 * k, 29250, z(level) }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } };
			hub(level, at, north[k], k + 10, facadeSide(at, north[k]));
		}
	}
	if (cells)
	{
		// the walls stand below the joints of the ceiling
		cellOffice(level, frameAt(200, 16500, z(level)), 5400, 3000);
		later.push_back([=] { for (double y : { 16500.0, 19500.0 }) { wall(level, { 210, y }, { 5600 + 25, y }, WallType::GLASS); } });
	}
	if (wing)
	{
		// rooms in the middle of the wing
		meetingRoom(level, frameAt(4500, 41250, z(level)), 4500, 3000, 'E', 6, "Meeting room", 0, true);
		meetingRoom(level, frameAt(4500, 44250, z(level)), 4500, 3000, 'E', 6, "Meeting room");
	}
	std::vector<std::pair<std::string, Rect> > zones = { { "Office south", { -1e5, -1e5, 1e5, 13300 } }, { "Office west", { -1e5, 13300, 20000, 22700 } }, { "Office east", { 30000, 13300, 1e5, 22700 } }, { "Office north", { -1e5, 22700, 1e5, 36000 } } };
	if (wing) { zones.push_back({ "Office wing", { -1e5, 36000, 1e5, 1e5 } }); }
	openRooms(level, zones, "Open office", wing ? 104 : setback ? 76 : 96);

	for (const std::function<void()>& place : later) { place(); }
	later.clear();

	// floor: the way around the core has another colour
	const std::string colours[] = { "carpet grey", "carpet blue", "carpet grey", "carpet sand" };
	std::vector<Patch> patches = { { { 1500, 9900, 43500, 13100 }, "carpet sand" }, { { 1500, 22900, 43500, 26100 }, "carpet sand" } };
	if (colours[level % 4] == "carpet sand") { for (Patch& p : patches) { p.style = "carpet blue"; } }
	if (wing) { patches.push_back({ { 9150, 26100, 12950, 56000 }, patches[0].style }); }
	raisedFloor(level, colours[level % 4], patches);
	if (level == L6 || level == L7) { obstacles = { { -1680, 47500, -1320, 51500 } }; }		// the diagonals of the trusses
	ceilings(level, {});
	obstacles.clear();

	// ---- work places along the facades
	const double zf = z(level);
	for (int k = 0; k < 10; ++k)
	{
		const double x = 2250 + 4500.0 * k;
		cluster(level, frameAt(x, 2560, zf));
		if ((!wing && !setback) || k >= 6) { cluster(level, frameAt(x, 36000 - 2560, zf)); }
		// seats in the window zone of the boxes
		const double edge = t.southEdge(level, x);
		if (edge < -1000 && x > 21500 + (edge > -2000 ? 1000 : 0))
		{
			const bool deep = edge < -2000;
			put(f.armchair(k % 2 ? "fabric petrol" : "fabric sand"), level, frameAt(x - 750, edge + (deep ? 1250 : 800), zf).turned(-60));
			put(f.armchair(k % 2 ? "fabric petrol" : "fabric sand"), level, frameAt(x + 750, edge + (deep ? 1250 : 800), zf).turned(60));
			put(f.roundTable(450, 520, "oak"), level, frameAt(x, edge + (deep ? 1300 : 850), zf));
			if (deep && k % 2 && k < 9) { put(f.plant(0), level, frameAt(x + 1900, edge + 900, zf)); }
		}
	}
	if (!cells)
	{
		cluster(level, frameAt(2560, 15750, zf).turned(90));
		cluster(level, frameAt(2560, 20250, zf).turned(90));
	}
	else
	{
		for (double y : { 15000.0, 21000.0 })
		{
			put(f.armchair("fabric petrol"), level, frameAt(1500, y - 650, zf).turned(-120));
			put(f.armchair("fabric petrol"), level, frameAt(1500, y + 650, zf).turned(-60));
			put(f.roundTable(450, 520, "oak"), level, frameAt(1500, y, zf));
		}
	}
	cluster(level, frameAt(45000 - 2560, 15750, zf).turned(90));
	cluster(level, frameAt(45000 - 2560, 20250, zf).turned(90));

	// ---- around the core
	put(f.pantry(3600), level, Frame{ { CORE_1.x0 - 360, 17950, zf }, { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } });
	put(f.coffeeMachine(), level, Frame{ { CORE_1.x0 - 300, 17650, zf + 890 }, { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } });
	for (double y : { 15300.0, 18000.0, 20700.0 })
	{
		const Frame table = frameAt(8200, y, zf);
		put(f.roundTable(900, 740, "white"), level, table);
		const std::string colour = fabric();
		for (int i = 0; i < 4; ++i) { put(f.visitorChair(colour), level, table.turned(45 + 90.0 * i).at(0, -720, 0).turned(random.between(-10, 10))); }
	}
	put(f.plant(0), level, frameAt(6900, 14100, zf));
	put(f.plant(1), level, frameAt(6900, 21900, zf));
	put(f.locker(10), level, frameAt(16100, CORE_1.y0 - 255, zf));
	put(f.locker(10), level, frameAt(16100, CORE_1.y1 + 255, zf).turned(180));
	put(f.printer(), level, Frame{ { WC_BLOCK.x1 + 340, 14200, zf }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } });
	put(f.cabinet(2, 1100, "white", false), level, Frame{ { WC_BLOCK.x1 + 240, 21950, zf }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } });
	put(f.cabinet(3, 1100, "white", true), level, frameAt(39000, 18000, zf).turned(90));

	if (setback)
	{
		// lounge with a view of the roof garden, free in front of its doors
		lounge(level, frameAt(2500, 26950, zf), level);
		highTable(level, frameAt(9900, 27100, zf), true);
		lounge(level, frameAt(13800, 26950, zf), level + 1);
		highTable(level, frameAt(21700, 27100, zf), true);
		lounge(level, frameAt(25650, 30900, zf).turned(-90), level + 2);
		put(f.cabinet(2, 1100, "white", true), level, frameAt(25600, 34000, zf));
		for (const Pt& p : { Pt{ 7900, 27800 }, Pt{ 11700, 27800 }, Pt{ 16000, 27800 }, Pt{ 24700, 28800 }, Pt{ 24700, 35300 } }) { put(f.plant(random.below(2)), level, frameAt(p.x, p.y, zf)); }
	}
	if (!wing)
	{
		return;
	}
	// ---- wing
	for (double x : { 6750.0, 11250.0, 15750.0, 20250.0 }) { cluster(level, frameAt(x, 60000 - 2560, zf)); }
	cluster(level, frameAt(24000 - 2560, 52300, zf).turned(90));
	cluster(level, frameAt(24000 - 2560, 37900, zf).turned(90));
	const double west = level >= L6 ? -4500 : -3000;
	for (double y : { 33950.0, 38050.0 }) { cluster(level, frameAt(west + 2560, y, zf).turned(90)); }
	if (level < L6)
	{
		for (double y : { 43000.0, 47000.0 }) { cluster(level, frameAt(west + 2560, y, zf).turned(90)); }
		lounge(level, frameAt(3000, 53000, zf).turned(63), level);
	}
	else
	{
		// next to the truss
		for (double y : { 43000.0, 46500.0, 50000.0, 53500.0 })
		{
			put(f.armchair("fabric sand"), level, frameAt(-3500, y - 800, zf).turned(-120));
			put(f.armchair("fabric sand"), level, frameAt(-3500, y + 800, zf).turned(-60));
			put(f.roundTable(450, 520, "oak"), level, frameAt(-3450, y, zf));
		}
		lounge(level, frameAt(1700, 53300, zf), level);
		for (double y : { 43000.0, 47000.0 }) { cluster(level, frameAt(1500, y, zf).turned(90)); }
	}
	// meeting place in front of the wing
	lounge(level, frameAt(2600, 28200, zf), level + 1);
	highTable(level, frameAt(6700, 28300, zf), true);
	highTable(level, frameAt(6700, 31300, zf), true);
	lounge(level, frameAt(16000, 28600, zf), level + 2);
	put(f.cabinet(3, 1100, "white", true), level, frameAt(16000, 31000, zf));
	lounge(level, frameAt(20800, 28600, zf).turned(180), level);
	highTable(level, frameAt(17600, 32250, zf), true);
	put(f.bookShelf(3600, level), level, frameAt(16500, 39900, zf));
	for (const Pt& p : { Pt{ 14300, 26900 }, Pt{ 23200, 27200 }, Pt{ 14000, 38800 }, Pt{ 3400, 41400 }, Pt{ 23200, 40000 - 400 }, Pt{ 8600, 47900 }, Pt{ 5100, 47900 } }) { put(f.plant(random.below(3)), level, frameAt(p.x, p.y, zf)); }
	highTable(level, frameAt(16800, 50300, zf), true);
	put(f.cabinet(3, 1100, "fabric petrol", true), level, frameAt(16800, 52700, zf));
	for (double y : { 49000.0, 50400.0 }) { put(f.booth(), level, frameAt(6600, y + 400, zf).turned(-90)); }
}

void FitOut::build()
{
	for (int level = L3; level <= L12; ++level)
	{
		officeFloor(level);
	}
	conferenceFloor();
	groundFloor();
	basement();
	roofTerrace();
}

void buildFitOut(Tower& t)
{
	FitOut(t).build();
}

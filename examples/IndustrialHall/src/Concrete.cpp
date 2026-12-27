#include "Hall.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <map>

// Foundations, floor slab, loading dock and yard.
// Every column stands on a pad foundation with a grouted pocket for its shear key and four anchor bolts.
// On the side of the loading docks the yard is lower than the floor: there the foundations lie deeper and carry pedestals.

namespace
{
	std::string fmt(const char* format, ...)
	{
		char buffer[256];
		va_list args;
		va_start(args, format);
		std::vsnprintf(buffer, sizeof(buffer), format, args);
		va_end(args);
		return buffer;
	}

	struct Box2
	{
		double x0, y0, x1, y1;
	};

	// Outline of the rectangle (0, 0, w, h) without the given rectangles, which all reach to its border and leave it in one piece
	Polygon cutRectangle(double w, double h, const std::vector<Box2>& cuts)
	{
		std::vector<double> xs = { 0, w }, ys = { 0, h };
		for (const Box2& c : cuts)
		{
			for (double x : { c.x0, c.x1 }) { if (x > 0 && x < w) xs.push_back(x); }
			for (double y : { c.y0, c.y1 }) { if (y > 0 && y < h) ys.push_back(y); }
		}
		std::sort(xs.begin(), xs.end());
		std::sort(ys.begin(), ys.end());
		xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
		ys.erase(std::unique(ys.begin(), ys.end()), ys.end());
		const int nx = static_cast<int>(xs.size()) - 1, ny = static_cast<int>(ys.size()) - 1;
		auto filled = [&](int i, int j)
		{
			if (i < 0 || j < 0 || i >= nx || j >= ny)
			{
				return false;
			}
			const double x = (xs[i] + xs[i + 1]) / 2, y = (ys[j] + ys[j + 1]) / 2;
			for (const Box2& c : cuts)
			{
				if (x > c.x0 && x < c.x1 && y > c.y0 && y < c.y1)
				{
					return false;
				}
			}
			return true;
		};
		// edges of the border, with the material on their left. Key: start point, value: end point, as indices of the grid
		std::map<std::pair<int, int>, std::pair<int, int> > edges;
		for (int i = 0; i < nx; ++i)
		{
			for (int j = 0; j < ny; ++j)
			{
				if (!filled(i, j))
				{
					continue;
				}
				if (!filled(i, j - 1)) edges[{ i, j }] = { i + 1, j };
				if (!filled(i + 1, j)) edges[{ i + 1, j }] = { i + 1, j + 1 };
				if (!filled(i, j + 1)) edges[{ i + 1, j + 1 }] = { i, j + 1 };
				if (!filled(i - 1, j)) edges[{ i, j + 1 }] = { i, j };
			}
		}
		Polygon outline;
		if (edges.empty())
		{
			return outline;
		}
		const std::pair<int, int> start = edges.begin()->first;
		std::pair<int, int> at = start, previous = { -1, -1 };
		do
		{
			const std::pair<int, int> next = edges.at(at);
			// a corner only where the direction changes
			if (previous.first < 0 || (at.first - previous.first) * (next.second - at.second) != (at.second - previous.second) * (next.first - at.first))
			{
				outline.push_back({ xs[at.first], ys[at.second] });
			}
			previous = at;
			at = next;
		} while (at != start);
		// the start point is not a corner if the last and the first edge have the same direction
		if (outline.size() > 2)
		{
			const Pt& a = outline.back();
			const Pt& b = outline[0];
			const Pt& c = outline[1];
			if (std::abs((b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x)) < 1e-9)
			{
				outline.erase(outline.begin());
			}
		}
		return outline;
	}

	class Concrete
	{
	public:
		explicit Concrete(Hall& h) : hall(h), author(h.author), p(h.p), concrete(h.p.concreteFoundation)
		{
			L = p.length();
			W = p.width();
			bs = p.baySpacing;
		}

		void build()
		{
			for (const Hall::Column& column : hall.columns)
			{
				columnFoundation(column);
			}
			for (const Hall::GablePost& post : hall.gablePosts)
			{
				gablePostFoundation(post);
			}
			stripFootings();
			dockWall();
			floorSlab();
			dockPits();
			yard();
		}

	private:
		Hall& hall;
		HallAuthor& author;
		const HallParams& p;
		const std::string concrete;
		double L = 0, W = 0, bs = 0;

		Element box(Kind kind, const std::string& name, const std::string& description, const std::string& style, double x0, double y0, double z0, double x1, double y1, double z1, int storey, const std::string& material = "")
		{
			PartDef* part = author.box(kind, name, description, material.empty() ? concrete : material, style, x1 - x0, y1 - y0, z1 - z0);
			return author.place(part, hall.origin * frameAt(x0, y0, z0), storey);
		}

		// Bottom reinforcement of a foundation: bars in both directions with the ends bent up
		void mesh(double x0, double y0, double x1, double y1, double bottom, double diameter, double spacing)
		{
			const double cover = 50, hook = 250, r = diameter / 2;
			for (int direction = 0; direction < 2; ++direction)
			{
				const double bar_length = (direction == 0 ? x1 - x0 : y1 - y0) - 2 * cover - diameter;
				const double across = (direction == 0 ? y1 - y0 : x1 - x0) - 2 * cover - diameter;
				const int count = static_cast<int>(std::floor(across / spacing)) + 1;
				const double first = cover + r + (across - (count - 1) * spacing) / 2;
				PartDef* part = author.reinforcingBar("Bottom reinforcement of the foundation", diameter, { { 0, 0, hook }, { 0, 0, 0 }, { bar_length, 0, 0 }, { bar_length, 0, hook } }, "B500B", "rebar");
				const double z = bottom + cover + r + direction * diameter;
				for (int i = 0; i < count; ++i)
				{
					const Frame frame = direction == 0 ? frameAt(x0 + cover + r, y0 + first + i * spacing, z) : Frame{ { x0 + first + i * spacing, y0 + cover + r, z }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } };
					author.place(part, hall.origin * frame, hall.storeyFoundation);
				}
			}
		}

		// pocket for the shear key, grout below the base plate and in the pocket, anchor bolts
		void columnBase(const Element& steel, const Element& foundation, double x, double y, double plate_x, double plate_y, int anchor, double embedment, double base_plate, const std::vector<Frame>& anchors)
		{
			const double top = p.columnBaseLevel - p.groutThickness, pocket = 200, depth = p.shearKeyLength - p.groutThickness + 50;
			author.opening(foundation, hall.origin * frameAt(x - pocket / 2, y - pocket / 2, top - depth), pocket, pocket, depth);
			Body pad, fill;
			pad.profile = author.rectangle(plate_x + 20, plate_y + 20);
			pad.depth = p.groutThickness;
			fill.profile = author.rectangle(pocket, pocket);
			fill.position = frameAt(0, 0, -depth);
			fill.depth = depth;
			PartDef* grout = author.part(Kind::GROUT, fmt("Grout %.0fx%.0fx%.0f", plate_x + 20, plate_y + 20, p.groutThickness), "Non-shrink grout below the base plate and in the pocket of the shear key", "Grout", "grout", { pad, fill });
			author.place(grout, hall.origin * frameAt(x, y, top), hall.storeyFoundation);
			author.bolts(author.anchor(anchor, p.steelGrade, embedment, p.groutThickness, base_plate), anchors, hall.storeyFoundation, steel, foundation, "Column base");
		}

		void columnFoundation(const Hall::Column& column)
		{
			const SteelSection& s = steelSection(column.outer ? p.outerColumn : p.innerColumn);
			const double x = column.frame * bs, y = column.row * p.span;
			const bool dock = column.row == 0;
			double length = column.outer ? p.outerFootingLength : column.braced ? p.bracedFootingLength : p.innerFootingLength;
			double width = column.outer ? p.outerFootingWidth : column.braced ? p.bracedFootingWidth : p.innerFootingWidth;
			double top = p.footingTop, centre = y;
			if (dock)
			{
				length = p.dockFootingLength;
				width = p.dockFootingWidth;
				top = p.dockFootingTop;
				centre = y + p.dockFootingOffset;
			}
			const double bottom = top - p.footingThickness;
			Element foundation = box(Kind::PAD_FOOTING, fmt("Foundation %.0fx%.0fx%.0f", width, length, p.footingThickness), "Pad foundation", "concrete", x - width / 2, centre - length / 2, bottom, x + width / 2, centre + length / 2, top, hall.storeyFoundation);
			mesh(x - width / 2, centre - length / 2, x + width / 2, centre + length / 2, bottom, 16, 150);
			if (dock)
			{
				// the pedestal reaches from the foundation up to the column base, the wall of the dock passes in front of it
				foundation = box(Kind::CONCRETE_COLUMN, fmt("Pedestal %.0fx%.0f", p.pedestalWidth, s.h / 2 + 190 - hall.wallY0), "Pedestal below the column", "concrete",
					x - p.pedestalWidth / 2, hall.wallY0, top, x + p.pedestalWidth / 2, y + s.h / 2 + 190, p.footingTop, hall.storeyFoundation);
			}
			std::vector<Frame> anchors;
			for (int i : { -1, 1 })
			{
				for (int j : { -1, 1 })
				{
					anchors.push_back(column.element.world * frameAt(i * p.anchorGaugeX / 2, j * p.anchorGaugeY / 2, -p.basePlateThickness));
				}
			}
			columnBase(column.element, foundation, x, y, s.b + 2 * p.basePlateProjection, s.h + 2 * p.basePlateProjection, p.anchorBolt, p.anchorEmbedment, p.basePlateThickness, anchors);
		}

		void gablePostFoundation(const Hall::GablePost& post)
		{
			const SteelSection& s = steelSection(p.gablePost);
			const double size = p.gableFootingSize, top = p.footingTop, bottom = top - p.gableFootingThickness;
			const Element foundation = box(Kind::PAD_FOOTING, fmt("Foundation %.0fx%.0fx%.0f", size, size, p.gableFootingThickness), "Pad foundation", "concrete",
				post.x - size / 2, post.y - size / 2, bottom, post.x + size / 2, post.y + size / 2, top, hall.storeyFoundation);
			mesh(post.x - size / 2, post.y - size / 2, post.x + size / 2, post.y + size / 2, bottom, 12, 150);
			std::vector<Frame> anchors;
			for (int i : { -1, 1 })
			{
				for (int j : { -1, 1 })
				{
					anchors.push_back(post.element.world * frameAt(i * 70.0, j * 70.0, -20));
				}
			}
			// the web of the post points along the hall
			columnBase(post.element, foundation, post.x, post.y, s.h + 60, s.b + 60, 24, 450, 20, anchors);
		}

		// Strip foundations below the precast walls, between the pad foundations. 'blocks' are the pad foundations along the wall: centre and half length
		void strips(bool along_x, double line, std::vector<std::pair<double, double> > blocks, double top)
		{
			std::sort(blocks.begin(), blocks.end());
			const double w = p.stripFootingWidth, bottom = top - p.stripFootingDepth;
			for (size_t i = 0; i + 1 < blocks.size(); ++i)
			{
				const double a = blocks[i].first + blocks[i].second, b = blocks[i + 1].first - blocks[i + 1].second;
				if (b - a < 100)
				{
					continue;
				}
				const std::string name = fmt("Strip foundation %.0fx%.0fx%.0f", w, p.stripFootingDepth, b - a);
				if (along_x)
				{
					box(Kind::STRIP_FOOTING, name, "Strip foundation below the wall", "concrete", a, line - w / 2, bottom, b, line + w / 2, top, hall.storeyFoundation);
				}
				else
				{
					box(Kind::STRIP_FOOTING, name, "Strip foundation below the wall", "concrete", line - w / 2, a, bottom, line + w / 2, b, top, hall.storeyFoundation);
				}
			}
		}

		void stripFootings()
		{
			const double offset = p.plinthWallThickness / 2;
			std::vector<std::pair<double, double> > side, dock, gable;
			for (int frame = 0; frame <= p.numBays; ++frame)
			{
				side.emplace_back(frame * bs, p.outerFootingWidth / 2);
				dock.emplace_back(frame * bs, p.dockFootingWidth / 2);
			}
			strips(true, hall.wallY1 + offset, side, p.footingTop);
			// The base of the dock wall, at the level of the deep foundations and between them. Its heel lies below the fill of the floor
			for (int bay = 0; bay < p.numBays; ++bay)
			{
				const double x0 = bay * bs + p.dockFootingWidth / 2, x1 = (bay + 1) * bs - p.dockFootingWidth / 2;
				const double y0 = hall.wallY0 - p.dockWallThickness - p.dockBaseToe, y1 = hall.wallY0 + p.dockBaseHeel;
				box(Kind::STRIP_FOOTING, fmt("Base of the dock wall %.0fx%.0fx%.0f", y1 - y0, p.dockBaseThickness, x1 - x0), "Base of the retaining wall of the loading dock", "concrete",
					x0, y0, p.dockFootingTop - p.dockBaseThickness, x1, y1, p.dockFootingTop, hall.storeyFoundation);
			}
			// The gables: corner columns, inner columns and gable posts. At the corner of the dock side the wall stands on the pedestal
			const double pedestal_end = steelSection(p.outerColumn).h / 2 + 190;
			gable.emplace_back((hall.wallY0 + pedestal_end) / 2, (pedestal_end - hall.wallY0) / 2);
			gable.emplace_back(W, p.outerFootingLength / 2);
			for (int row = 1; row + 1 < p.numRows(); ++row)
			{
				gable.emplace_back(row * p.span, p.innerFootingLength / 2);
			}
			for (double station : p.gablePostPositions)
			{
				gable.emplace_back(station, p.gableFootingSize / 2);
				gable.emplace_back(W - station, p.gableFootingSize / 2);
			}
			strips(false, hall.wallX0 - offset, gable, p.footingTop);
			strips(false, hall.wallX1 + offset, gable, p.footingTop);
		}

		// The wall between the yard and the fill below the floor, from the deep foundations up to the floor: a cantilever retaining wall
		void dockWall()
		{
			const double t = p.dockWallThickness, outside = p.plinthWallThickness;
			for (int bay = 0; bay < p.numBays; ++bay)
			{
				const double x0 = bay == 0 ? hall.wallX0 - outside : bay * bs, x1 = bay + 1 == p.numBays ? hall.wallX1 + outside : (bay + 1) * bs;
				box(author.retainingWall, fmt("Dock wall %.0fx%.0fx%.0f", t, -p.dockFootingTop, x1 - x0), "Wall of the loading dock, cast in place", "concrete", x0, hall.wallY0 - t, p.dockFootingTop, x1, hall.wallY0, 0, hall.storeyFoundation);
			}
		}

		// outer faces of the pit of a dock leveller
		struct Pit
		{
			double x0, x1, y1;
		};
		Pit pit(int bay) const
		{
			const double centre = (bay + 0.5) * bs, wall = 200;
			return { centre - p.dockPitWidth / 2 - wall, centre + p.dockPitWidth / 2 + wall, hall.wallY0 + p.dockPitLength + wall };
		}

		// The floor: concrete with steel fibres on a compacted base, in panels of one bay. The joints lie in the middle between the columns,
		// each column stands in a hole of its panel and is separated from the slab by a joint
		void floorSlab()
		{
			const double joint = 10, gap = 20, t = p.floorSlabThickness;
			std::vector<double> xs = { hall.wallX0 + joint }, ys = { hall.wallY0 + joint };
			for (double x = bs / 2; x < L; x += bs)
			{
				xs.push_back(x);
			}
			for (double y = bs / 2; y < W; y += bs)
			{
				ys.push_back(y);
			}
			xs.push_back(hall.wallX1 - joint);
			ys.push_back(hall.wallY1 - joint);
			const SteelSection& oc = steelSection(p.outerColumn);
			const SteelSection& ic = steelSection(p.innerColumn);
			const SteelSection& gp = steelSection(p.gablePost);
			for (size_t i = 0; i + 1 < xs.size(); ++i)
			{
				for (size_t j = 0; j + 1 < ys.size(); ++j)
				{
					const double x0 = xs[i], x1 = xs[i + 1], y0 = ys[j], y1 = ys[j + 1];
					// The pits of the dock levellers are cut out of the panels along the dock. Columns and gable posts stand in holes,
					// near the edge of the slab the hole is open to the edge
					std::vector<Box2> cuts;
					std::vector<Polygon> voids;
					if (j == 0)
					{
						for (int bay : { static_cast<int>(i) - 1, static_cast<int>(i) })
						{
							if (bay >= 0 && bay < p.numBays && p.isDockBay(bay))
							{
								cuts.push_back({ pit(bay).x0 - joint - x0, -1, pit(bay).x1 + joint - x0, pit(bay).y1 + joint - y0 });
							}
						}
					}
					auto hole = [&](double x, double y, double dx, double dy)
					{
						if (x > x0 && x < x1 && y > y0 && y < y1)
						{
							Box2 b{ x - dx / 2 - gap - x0, y - dy / 2 - gap - y0, x + dx / 2 + gap - x0, y + dy / 2 + gap - y0 };
							const double near = 150;
							const bool at_edge = b.x0 < near || b.y0 < near || b.x1 > x1 - x0 - near || b.y1 > y1 - y0 - near;
							if (b.x0 < near) b.x0 = -1;
							if (b.y0 < near) b.y0 = -1;
							if (b.x1 > x1 - x0 - near) b.x1 = x1 - x0 + 1;
							if (b.y1 > y1 - y0 - near) b.y1 = y1 - y0 + 1;
							if (at_edge)
							{
								cuts.push_back(b);
							}
							else
							{
								voids.push_back(rect(b.x0, b.y0, b.x1, b.y1));
							}
						}
					};
					for (const Hall::Column& column : hall.columns)
					{
						const SteelSection& s = column.outer ? oc : ic;
						hole(column.frame * bs, column.row * p.span, s.b, s.h);
					}
					for (const Hall::GablePost& post : hall.gablePosts)
					{
						hole(post.x, post.y, gp.h, gp.b);
					}
					const Polygon outline = cutRectangle(x1 - x0, y1 - y0, cuts);
					PartDef* panel = author.prism(Kind::SLAB, fmt("Floor slab %.0f mm", t), "Floor slab, concrete with steel fibres, on a compacted base", concrete, "concrete", outline, t, voids);
					author.place(panel, hall.origin * frameAt(x0, y0, -t), hall.storeyGround);
				}
			}
		}

		// The pit of a dock leveller: a trough in the floor behind the wall of the dock, open at the top
		void dockPits()
		{
			const double wall = 200, depth = p.dockPitDepth, base = 220;
			const double dx = p.dockPitWidth + 2 * wall, dy = p.dockPitLength + wall;
			Body bottom, walls;
			bottom.profile = author.polygon(rect(0, 0, dx, dy));
			bottom.position = frameAt(0, 0, -depth - base);
			bottom.depth = base;
			walls.profile = author.polygon({ { 0, 0 }, { wall, 0 }, { wall, p.dockPitLength }, { dx - wall, p.dockPitLength }, { dx - wall, 0 }, { dx, 0 }, { dx, dy }, { 0, dy } });
			walls.position = frameAt(0, 0, -depth);
			walls.depth = depth;
			PartDef* part = author.part(author.wall, fmt("Dock leveller pit %.0fx%.0fx%.0f", p.dockPitWidth, p.dockPitLength, depth), "Pit of the dock leveller", concrete, "concrete", { bottom, walls });
			for (int bay : p.dockBays)
			{
				author.place(part, hall.origin * frameAt(pit(bay).x0, hall.wallY0, 0), hall.storeyGround);
			}
		}

		// The yard in front of the loading docks, and the ramp to the gate at floor level
		void yard()
		{
			const double t = 250, top = p.dockLevel, y1 = hall.wallY0 - p.dockWallThickness, panel = 5000;
			const int rows = static_cast<int>(p.yardDepth / panel);
			for (int bay = 0; bay < p.numBays; ++bay)
			{
				for (int row = 0; row < rows; ++row)
				{
					box(author.paving, fmt("Yard slab %.0f mm", t), "Concrete paving of the yard, on a frost-resistant base", "paving", bay * bs, y1 - (row + 1) * panel, top - t, (bay + 1) * bs, y1 - row * panel, top, hall.storeyGround);
				}
			}
			// ramp: a wedge on the yard, with kerbs on both sides
			const double width = p.gateWidth + 1000, kerb = 300, x0 = (p.gateBay + 0.5) * bs - width / 2;
			PartDef* ramp = author.prism(author.paving, fmt("Ramp %.0fx%.0f", width, p.rampLength), "Ramp from the yard to the gate, concrete on compacted fill", concrete, "paving", { { 0, 0 }, { p.rampLength, 0 }, { 0, -top } }, width);
			PartDef* side = author.prism(author.retainingWall, fmt("Ramp kerb %.0fx%.0f", kerb, p.rampLength), "Kerb of the ramp", concrete, "concrete", { { 0, 0 }, { p.rampLength, 0 }, { p.rampLength, 300 }, { 0, -top + 300 } }, kerb);
			// in the coordinates of the prism x runs away from the hall, y up and z along the hall
			auto frame = [&](double x) { return hall.origin * Frame{ { x, y1, top }, { 0, -1, 0 }, { 0, 0, 1 }, { -1, 0, 0 } }; };
			author.place(ramp, frame(x0 + width), hall.storeyGround);
			author.place(side, frame(x0), hall.storeyGround);
			author.place(side, frame(x0 + width + kerb), hall.storeyGround);
		}
	};
}

void buildConcrete(Hall& hall)
{
	Concrete concrete(hall);
	concrete.build();
}

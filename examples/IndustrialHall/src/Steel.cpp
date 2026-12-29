#include "Hall.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <tuple>

#include "Welds.h"

// The steel structure: portal frames with haunched end plate connections, purlins, bracing, gable posts.
// Every plate, every bolt and every weld is a part of the model, as in a fabrication model.
// The welds are the ones of the structural design (Design.cpp, section 7): their type and size are read from there. A flange with a
// butt weld has its bevel, the weld itself is an IfcFastener of the type WELD between the two parts that it joins.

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

	double roundUp(double v, double step) { return std::ceil(v / step - 1e-9) * step; }

	// convex hull, counter clockwise
	Polygon convexHull(Polygon points)
	{
		std::sort(points.begin(), points.end(), [](const Pt& a, const Pt& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
		auto turn = [](const Pt& a, const Pt& b, const Pt& c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); };
		Polygon hull(2 * points.size());
		size_t k = 0;
		for (size_t i = 0; i < points.size(); ++i)
		{
			while (k >= 2 && turn(hull[k - 2], hull[k - 1], points[i]) <= 1e-9)
			{
				--k;
			}
			hull[k++] = points[i];
		}
		for (size_t i = points.size() - 1, lower = k + 1; i > 0; --i)
		{
			while (k >= lower && turn(hull[k - 2], hull[k - 1], points[i - 1]) <= 1e-9)
			{
				--k;
			}
			hull[k++] = points[i - 1];
		}
		hull.resize(k - 1);
		return hull;
	}

	// how the plate is welded to its assembly, for the workshop
	PartDef* welded(PartDef* part, const std::string& text)
	{
		const bool has_weld = std::any_of(part->properties.begin(), part->properties.end(), [](const Property& p) { return p.name == "Weld"; });
		return has_weld ? part : part->with({ "Fabrication", "Weld", Property::TEXT, text });	// the welds of an end plate are more than the 255 characters of a label
	}

	// Plate across a member: the polygon has the coordinates (x, y) of the member, the plate reaches from z to z + thickness.
	// side -1 turns the plate around the y axis, so the same part is used on both sides of the web
	Frame crossFrame(double z, double thickness, int side = 1)
	{
		return side > 0 ? frameAt(0, 0, z) : Frame{ { 0, 0, z + thickness }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, 0, -1 } };
	}

	// Plate in the plane of the web: the polygon has the coordinates (z, y) of the member, the plate reaches from x - thickness to x
	Frame sideFrame(double x, double z = 0)
	{
		return Frame{ { x, 0, z }, { 0, 0, 1 }, { 0, 1, 0 }, { -1, 0, 0 } };
	}

	// Plane across a member at z that looks back along its axis: for the plate at the far end
	Frame facingBack(double z)
	{
		return Frame{ { 0, 0, z }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } };
	}

	// Edge of a plate on the surface that it is welded to, in the coordinates of the plate: the outline runs from a to b, the plate lies on its left.
	// The frame lies in the surface: x along the edge, z towards the plate, the origin in the middle of the thickness. gap: between the edge and the surface.
	// lean: sine of the angle between the surface and a plane that is square to the plate. Then the plate rises from the surface along (0, lean, cos)
	Frame edgeFrame(const Pt& a, const Pt& b, double thickness, double gap, double lean)
	{
		const double l = std::hypot(b.x - a.x, b.y - a.y);
		const Vec3 x{ (b.x - a.x) / l, (b.y - a.y) / l, 0 }, left{ -x.y, x.x, 0 };
		const Vec3 z = left * std::sqrt(1 - lean * lean) + Vec3{ 0, 0, lean };
		return Frame{ Vec3{ a.x, a.y, thickness / 2 } - left * gap, x, cross(z, x), z };
	}

	// outline of a section on its end plate
	BeadPath outlineOf(const SteelSection& s)
	{
		return s.kind == SteelSection::CHS ? circlePath(s.h / 2) : SectionContour(s).around();
	}

	class Steel
	{
	public:
		explicit Steel(Hall& h) : hall(h), author(h.author), p(h.p), design(h.design), raf(steelSection(h.p.rafter)), oc(steelSection(h.p.outerColumn)), ic(steelSection(h.p.innerColumn)), pur(steelSection(h.p.purlin))
		{
			slope = p.roofSlope;
			alpha = std::atan(slope);
			ca = std::cos(alpha);
			sa = std::sin(alpha);
			ta = slope;
			hr = raf.h / 2;
			H = p.eavesHeight;
			W = p.width();
			L = p.length();
			bs = p.baySpacing;
			nb = p.numBays;
		}

		void build()
		{
			planRoofBracing();
			planWallBracing();
			for (int frame = 0; frame <= nb; ++frame)
			{
				buildFrame(frame);
			}
			buildStruts();
			buildPurlins();
			buildFlyBraces();
			placePlanned();
			buildGablePosts();
			buildVerges();
		}

	private:
		// a bolted member that is placed after the frames it connects to
		struct Planned
		{
			Assembly assembly;
			Frame frame;
			int storey;
			struct BoltGroup
			{
				PartDef* bolt;
				std::vector<Frame> frames;
				int host;
				std::string name;
			};
			std::vector<BoltGroup> bolts;
		};
		// a plate that is welded to the web of a rafter or column for the bracing
		struct Extra
		{
			PartDef* plate;
			Frame frame;				// in the coordinates of the hall
			Pt from, to;				// edge on the web, in the coordinates of the plate
			const WeldDesign* weld;
		};
		struct Haunch
		{
			Polygon web, flange;
			double bottom = 0, flange_inner = 0, flange_centre = 0;		// vertical distances from the axis of the rafter, in the end face
			double flange_length = 0;
			Pt b0, b1, c0, c1;			// outer and inner face of the flange, at the end face (0) and at the rafter (1)
			Pt along;					// direction of the flange, from the end face to the rafter
		};
		struct EndPlate
		{
			PartDef* part = nullptr;
			std::vector<double> rows;	// levels of the bolt rows, from the axis of the rafter
		};
		struct Piece
		{
			double t0 = 0, t1 = 0;		// along the axis of the rafter, from the system point of the outer column
		};
		// an end of a rafter at its end plate
		struct RafterEnd
		{
			Frame plane;				// in the face of the plate: the origin on the axis of the rafter, x across, y along the web, z into the rafter
			Vec3 up;					// direction of the rafter in these coordinates
			int into = 1;				// +1: the rafter begins at the plate, -1: it ends there
			bool skew = false;			// the plate is vertical, it is not square to the rafter
			const WeldDesign* top = nullptr;		// welds of the flanges
			const WeldDesign* bottom = nullptr;
			bool haunch = false;		// below the bottom flange
		};

		Hall& hall;
		HallAuthor& author;
		const HallParams& p;
		const DesignResult& design;
		const SteelSection& raf;
		const SteelSection& oc;
		const SteelSection& ic;
		const SteelSection& pur;
		double slope = 0, alpha = 0, ca = 1, sa = 0, ta = 0, hr = 0, H = 0, W = 0, L = 0, bs = 0;
		int nb = 0;
		std::map<int, std::vector<Extra> > extras;							// by rafter or column
		std::map<int, Element> hosts;										// rafters and columns
		std::vector<Planned> planned;
		std::map<std::tuple<int, int, int, int>, Element> purlin_at;		// half, line, frame, side of the frame
		std::map<std::tuple<int, int, int>, Element> gable_purlins;			// gable, half, line

		// ---- geometry -------------------------------------------------------------------------------------------------
		// Each half of a frame is described in its own coordinates: x along the hall, y from the outer column row to the ridge, z up.
		// The second half is the first one, turned around the vertical axis
		Frame halfFrame(int half, double x) const
		{
			if (half == 0)
			{
				return frameAt(x, 0, 0);
			}
			return Frame{ { x, W, 0 }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } };
		}
		Vec3 axisPoint(double station) const { return { 0, station, H + slope * station }; }
		// directions of the roof in the coordinates of the hall: up the slope, and normal to the roof
		Vec3 roofU(int half) const { return half == 0 ? Vec3{ 0, ca, sa } : Vec3{ 0, -ca, sa }; }
		Vec3 roofN(int half) const { return half == 0 ? Vec3{ 0, -sa, ca } : Vec3{ 0, sa, ca }; }
		// point above the axis of the rafter, measured normal to the roof
		Vec3 roofPoint(int half, double x, double station, double above) const
		{
			return Vec3{ x, half == 0 ? station : W - station, H + slope * station } + roofN(half) * above;
		}

		// the rafter of one half has three pieces: eaves to splice, splice to inner column, inner column to ridge
		Piece piece(int index) const
		{
			const double splice = p.spliceStation() / ca;
			switch (index)
			{
			case 0: return { (oc.h / 2 + p.kneePlateThickness) / ca, splice - p.splicePlateThickness };
			case 1: return { splice + p.splicePlateThickness, (p.span - ic.h / 2 - p.kneePlateThickness) / ca };
			default: return { (p.span + ic.h / 2 + p.kneePlateThickness) / ca, (W / 2 - p.splicePlateThickness) / ca };
			}
		}
		int pieceAt(double station) const { return station < p.spliceStation() ? 0 : station < p.span ? 1 : 2; }
		// z along the axis, y normal to the roof, in the coordinates of the half frame
		Frame rafterLocal(int index) const
		{
			const double t0 = piece(index).t0;
			return Frame{ { 0, t0 * ca, H + t0 * sa }, { -1, 0, 0 }, { 0, -sa, ca }, { 0, ca, sa } };
		}
		Frame rafterWorld(int frame, int half, int index) const { return halfFrame(half, frame * bs) * rafterLocal(index); }
		double columnBottom() const { return p.columnBaseLevel + p.basePlateThickness; }
		Frame columnWorld(int frame, int row) const
		{
			const bool is_outer = row == 0 || row == 3;
			return halfFrame(row < 2 ? 0 : 1, frame * bs) * frameAt(0, is_outer ? 0 : p.span, columnBottom());
		}
		static int rafterId(int frame, int half, int index) { return frame * 8 + half * 3 + index; }
		static int columnId(int frame, int row) { return 100000 + frame * 8 + row; }
		// side of the rafter in the coordinates of the hall, from the side in its own coordinates
		static int hallSide(int half, int rafter_side) { return half == 0 ? -rafter_side : rafter_side; }

		bool isTubeNode(double station) const
		{
			if (std::find(p.roofBracingNodes.begin(), p.roofBracingNodes.end(), station) == p.roofBracingNodes.end())
			{
				return false;
			}
			for (int row = 0; row * p.span <= W / 2; ++row)
			{
				if (std::abs(station - row * p.span) < 1000)
				{
					return false;	// beside a column: the strut between the column heads is the post
				}
			}
			return true;
		}
		// Fly braces stand on both sides of the rafter. Where a post of the wind girder is in the way, the brace on that side is left out
		bool flyBraceAt(int frame, double station, int hall_side) const
		{
			if (frame == 0 || frame == nb || !p.hasFlyBrace(station))
			{
				return false;
			}
			const int bay = hall_side > 0 ? frame : frame - 1;
			return !(p.isRoofBracedBay(bay) && isTubeNode(station));
		}

		// ---- welds ----------------------------------------------------------------------------------------------------
		// Adds a weld to an assembly, with the relation to the two parts that it joins. The beads have the coordinates of 'frame'.
		// length: of one run. penetration: thickness of the part with a butt weld, 0: fillet welds
		void addWeld(Assembly& a, const WeldDesign& w, const Frame& frame, std::vector<Mesh> beads, double length, int part_a, int part_b, bool both_sides = false, double penetration = 0, Clash clash = Clash::FULL)
		{
			// The first point of the weld is its origin. So equal welds are one part, and the welds of an assembly have different origins
			const Vec3 origin = beads.front().points.front();
			for (Mesh& mesh : beads)
			{
				for (Vec3& point : mesh.points)
				{
					point = point - origin;
				}
			}
			HallAuthor::Weld info;
			info.joint = w.joint;
			info.bevel = penetration > 0;
			info.bothSides = both_sides;
			info.throat = w.throat;
			info.leg = w.cap;
			info.penetration = penetration;
			info.length = std::round(length);
			info.runs = info.bevel ? 1 : static_cast<int>(beads.size());
			info.utilisation = w.utilisation;
			info.clash = clash;
			if (info.bevel)
			{
				info.preparation = preparation();
			}
			const int index = a.add(author.weldSeam(info, beads), frame * frameAt(origin));
			a.join(index, part_a, part_b, "Weld: " + w.joint);
		}

		static std::string preparation()
		{
			return fmt("bevel of %g degrees from the outer face of the flange, root face %g mm (EN ISO 9692-1)", WeldDesign::BEVEL_ANGLE, WeldDesign::ROOT_FACE);
		}

		// Fillet welds along lines on a plane. up: direction of the surfaces of the welded part in the coordinates of the plane
		void weldPaths(Assembly& a, const WeldDesign& w, const Frame& plane, const std::vector<BeadPath>& paths, int part_a, int part_b, bool both_sides = false, const Vec3& up = { 0, 0, 1 }, Clash clash = Clash::FULL)
		{
			std::vector<Mesh> beads;
			double run = 0;
			for (const BeadPath& path : paths)
			{
				beads.push_back(bead(Frame(), path, w.leg(), w.leg(), up));
				run = std::max(run, path.length());
			}
			addWeld(a, w, plane, beads, run, part_a, part_b, both_sides, 0, clash);
		}

		// Fillet welds on both sides of a plate, along an edge of its outline: from 'from' to 'to', the plate lies on the left. See edgeFrame()
		void weldEdge(Assembly& a, const WeldDesign& w, const Frame& plate_frame, const Pt& from, const Pt& to, double thickness, int plate, int host, double gap = 0, double lean = 0)
		{
			const double l = std::hypot(to.x - from.x, to.y - from.y);
			addWeld(a, w, plate_frame * edgeFrame(from, to, thickness, gap, lean), edgeBeads(Frame(), 0, l, thickness, w.leg(), gap, { 0, lean, std::sqrt(1 - lean * lean) }), l, plate, host, true);
		}

		// material of an end plate: the butt welds of the flanges pull in the direction of its thickness (EN 1993-1-10, table 3.2)
		std::string throughThicknessGrade(const char* key)
		{
			const int quality = static_cast<int>(design.values.at(key));
			if (quality == 0)
			{
				return p.plateGrade;
			}
			const std::string name = p.plateGrade + "+Z" + std::to_string(quality);
			author.addMaterial(name, 7850, "steel");
			return name;
		}

		// ---- frames ---------------------------------------------------------------------------------------------------
		RafterEnd rafterEnd(double z, int into, bool skew, const char* top, const char* bottom, bool with_haunch) const
		{
			const double c = skew ? ca : 1, s = skew ? sa : 0;
			RafterEnd e;
			e.plane = Frame{ { 0, 0, z }, { static_cast<double>(into), 0, 0 }, { 0, c, s }, { 0, -into * s, into * c } };
			e.up = { 0, into * s, c };
			e.into = into;
			e.skew = skew;
			e.top = &design.weld(top);
			e.bottom = &design.weld(bottom);
			e.haunch = with_haunch;
			return e;
		}
		// In the vertical end face of a rafter: a direction of its side view (x along the rafter, y normal to the roof) in the coordinates of the end plate
		Vec3 inPlate(const Pt& direction, int into) const
		{
			return { 0, direction.x * sa + direction.y * ca, into * (direction.x * ca - direction.y * sa) };
		}
		// and a point of the plane x = 0 of the end plate in the side view
		Pt inSideView(const Vec3& point, int into) const
		{
			return { point.y * sa + into * point.z * ca, point.y * ca - into * point.z * sa };
		}

		BevelJoint flangeBevel(const RafterEnd& e, int flange) const
		{
			const double k = e.skew ? 1 / ca : 1;
			BevelJoint j;
			j.x0 = -raf.b / 2;
			j.x1 = raf.b / 2;
			j.y_inner = flange * (hr - raf.tf) * k;
			j.y_outer = flange * hr * k;
			j.up = e.up;
			j.angle = WeldDesign::BEVEL_ANGLE;
			j.root_face = WeldDesign::ROOT_FACE;
			j.cap = (flange > 0 ? e.top : e.bottom)->cap;
			return j;
		}

		// The rafter, with the bevels of the flanges that have a butt weld
		PartDef* rafterPart(double length, double cut_start, double cut_end, const std::vector<RafterEnd>& ends)
		{
			std::vector<Cut> bevels;
			for (const RafterEnd& e : ends)
			{
				for (int flange : { 1, -1 })
				{
					if ((flange > 0 ? e.top : e.bottom)->type != WeldDesign::BEVEL)
					{
						continue;
					}
					if (flange < 0 && e.haunch)
					{
						throw std::runtime_error("the model has no detail for a butt weld of the bottom flange above a haunch");
					}
					const BevelJoint j = flangeBevel(e, flange);
					bevels.push_back({ e.plane.point(j.cutPoint()), e.plane.direction(j.cutNormal()) });
				}
			}
			if (bevels.empty())
			{
				return author.member(author.beam, "Rafter", p.rafter, length, p.steelGrade, "steel frame", cut_start, cut_end);
			}
			// as Author::member(), with more cuts
			const double extra_start = cut_start != 0 ? hr * std::abs(std::tan(cut_start)) + 1 : 0, extra_end = cut_end != 0 ? hr * std::abs(std::tan(cut_end)) + 1 : 0;
			Body body = author.extrude(author.section(p.rafter), frameAt(0, 0, -extra_start), length + extra_start + extra_end);
			if (cut_start != 0)
			{
				body.cuts.push_back({ { 0, 0, 0 }, { 0, std::sin(cut_start), -std::cos(cut_start) } });
			}
			if (cut_end != 0)
			{
				body.cuts.push_back({ { 0, 0, length }, { 0, -std::sin(cut_end), std::cos(cut_end) } });
			}
			body.cuts.insert(body.cuts.end(), bevels.begin(), bevels.end());
			PartDef* part = author.fabricated(author.part(author.beam, p.rafter, "Rafter", p.steelGrade, "steel frame", { body }), length, p.rafter);
			return part->with({ "Fabrication", "WeldPreparation", preparation() });
		}

		// welds of the section of the rafter to its end plate
		void weldRafterEnd(Assembly& a, const RafterEnd& e, int rafter, int plate)
		{
			const WeldDesign& web = design.weld("rafter.web");
			const SectionContour contour(raf, e.skew ? 1 / ca : 1);
			weldPaths(a, web, e.plane, { contour.web(1), contour.web(-1) }, rafter, plate, true, e.up);
			for (int flange : { 1, -1 })
			{
				const WeldDesign& w = flange > 0 ? *e.top : *e.bottom;
				if (w.type == WeldDesign::BEVEL)
				{
					// butt weld from the outer face, fillet welds at its root on both sides of the web
					std::vector<Mesh> beads = { flangeBevel(e, flange).groove() };
					for (const BeadPath& path : contour.flangeInside(flange))
					{
						beads.push_back(bead(Frame(), path, w.leg(), w.leg(), e.up));
					}
					addWeld(a, w, e.plane, beads, raf.b, rafter, plate, false, raf.tf);
				}
				else if (flange < 0 && e.haunch)
				{
					// the web of the haunch stands below the flange, its welds to the plate run through
					const double gap = raf.tw / 2 + web.leg();
					weldPaths(a, w, e.plane, contour.flangeWithGap(flange, -gap, gap), rafter, plate, false, e.up);
				}
				else
				{
					weldPaths(a, w, e.plane, { contour.flange(flange) }, rafter, plate, false, e.up);
				}
			}
		}

		// Side view of a haunch below the rafter, cut from the section of the rafter: x along the rafter, y up, the origin is the point of the
		// axis in the vertical end face. direction +1: the rafter begins at the end face, -1: it ends there
		Haunch haunch(int direction, double depth, double length) const
		{
			const double tf = raf.tf;
			const Pt b0{ -(hr + depth) * ta, -(hr + depth) };
			const Pt b1{ direction * length, -hr };
			const double l = std::hypot(b1.x - b0.x, b1.y - b0.y);
			const Pt d{ (b1.x - b0.x) / l, (b1.y - b0.y) / l };
			const Pt m = direction > 0 ? Pt{ -d.y, d.x } : Pt{ d.y, -d.x };	// normal of the flange, pointing up
			const Pt i0{ b0.x + m.x * tf, b0.y + m.y * tf };					// a point of the inner face of the flange
			const double t1 = (-hr - i0.y) / d.y;
			const Pt c1{ i0.x + d.x * t1, -hr };								// inner face meets the rafter
			const double t0 = (i0.y * ta - i0.x) / (d.x - d.y * ta);
			const Pt c0{ i0.x + d.x * t0, i0.y + d.y * t0 };					// inner face meets the end face
			Haunch h;
			h.flange = { b0, b1, c1, c0 };
			h.web = { { -hr * ta, -hr }, c1, c0 };
			h.bottom = b0.y / ca;
			h.flange_inner = c0.y / ca;
			h.flange_centre = (b0.y + c0.y) / 2 / ca;
			h.flange_length = l;
			h.b0 = b0;
			h.b1 = b1;
			h.c0 = c0;
			h.c1 = c1;
			h.along = d;
			return h;
		}

		// The haunch at the end e of a rafter, with its welds. Web and flange of a haunch are one piece, cut from the section of the rafter
		void addHaunch(Assembly& a, const Haunch& h, double z, const RafterEnd& e, const WeldDesign& flange_weld, const WeldDesign& seam, int rafter, int plate)
		{
			const WeldDesign& web_weld = design.weld("rafter.web");
			const WeldDesign& tip = design.weld("haunch.tip");
			const bool butt_weld = flange_weld.type == WeldDesign::BEVEL;
			const Vec3 up_flange = inPlate(h.along, e.into);
			const double half = raf.b / 2;

			// The flange ends on the rafter with a nose, so a fillet weld fits there. At the end plate it has the bevel of its butt weld
			const Pt n1{ h.b1.x - h.along.x * p.haunchNose / h.along.y, -hr - p.haunchNose }, n0{ n1.x, -hr };
			BevelJoint bevel;
			bevel.x0 = -half;
			bevel.x1 = half;
			bevel.y_inner = h.flange_inner;
			bevel.y_outer = h.bottom;
			bevel.up = up_flange;
			bevel.angle = WeldDesign::BEVEL_ANGLE;
			bevel.root_face = WeldDesign::ROOT_FACE;
			bevel.cap = flange_weld.cap;
			const Polygon outline = butt_weld ? Polygon{ inSideView(bevel.edge(0), e.into), n1, n0, h.c1, h.c0, inSideView(bevel.root(0), e.into) } : Polygon{ h.b0, n1, n0, h.c1, h.c0 };

			const int web_plate = a.add(welded(author.plate(Kind::WEB_PLATE, "Haunch web, cut from " + p.rafter, h.web, raf.tw, p.steelGrade, "steel frame"),
				"to the end plate: " + web_weld.text() + " on both sides, to the rafter: " + seam.text() + " on both sides"), sideFrame(raf.tw / 2, z));
			Body solid;
			solid.profile = author.polygon(outline);
			solid.depth = raf.b;
			PartDef* flange = author.fabricated(author.part(Kind::FLANGE_PLATE, fmt("PL%gx%gx%.0f", raf.tf, raf.b, h.flange_length), "Haunch flange, cut from " + p.rafter, p.steelGrade, "steel frame", { solid }), h.flange_length);
			flange->width = raf.tf;
			if (butt_weld)
			{
				flange->with({ "Fabrication", "WeldPreparation", preparation() });
			}
			const int flange_plate = a.add(welded(flange, "to the end plate: " + flange_weld.text() + ", to the rafter: " + tip.text()), sideFrame(half, z));

			// web to the end plate: from the flange of the haunch up to the rafter. The ends of the beads lie on these two
			const double leg = web_weld.leg(), top = -hr / ca;
			std::vector<Mesh> beads;
			for (int side : { 1, -1 })
			{
				const Vec3 low{ side * raf.tw / 2, h.flange_inner, 0 }, high{ side * raf.tw / 2, top, 0 }, out{ side * leg, 0, 0 };
				beads.push_back(sweepBead({ BeadSection{ low, low + out, low + up_flange * leg }, BeadSection{ high, high + out, high + e.up * leg } }));
			}
			addWeld(a, web_weld, e.plane, beads, top - h.flange_inner, web_plate, plate, true);

			// flange to the end plate. On its inner face the welds begin beside the welds of the web. The outline of the flange runs against x there
			const double gap = raf.tw / 2 + leg, fillet = flange_weld.leg();
			if (butt_weld)
			{
				BeadPath left, right;
				left.points = { { -gap, h.flange_inner }, { -half, h.flange_inner } };
				right.points = { { half, h.flange_inner }, { gap, h.flange_inner } };
				addWeld(a, flange_weld, e.plane, { bevel.groove(), bead(Frame(), left, fillet, fillet, up_flange), bead(Frame(), right, fillet, fillet, up_flange) }, raf.b, flange_plate, plate, false, raf.tf);
			}
			else
			{
				BeadPath around;
				around.points = { { -gap, h.flange_inner }, { -half, h.flange_inner }, { -half, h.bottom }, { half, h.bottom }, { half, h.flange_inner }, { gap, h.flange_inner } };
				weldPaths(a, flange_weld, e.plane, { around }, flange_plate, plate, false, up_flange);
			}

			// Below the rafter: x along the rafter, z down. The welds of the web end before its tip, the nose of the flange has a weld across the rafter
			const Frame below{ { 0, -hr, z }, { 0, 0, 1 }, { -1, 0, 0 }, { 0, -1, 0 } };
			const double at_plate = -hr * ta + e.into * std::ceil(leg), at_tip = h.c1.x - e.into * 60;
			addWeld(a, seam, below, edgeBeads(Frame(), std::min(at_plate, at_tip), std::max(at_plate, at_tip), raf.tw, seam.leg()), std::abs(at_tip - at_plate), web_plate, rafter, true);
			BeadPath nose;
			nose.points = e.into > 0 ? std::vector<Pt>{ { n0.x, -half }, { n0.x, half } } : std::vector<Pt>{ { n0.x, half }, { n0.x, -half } };
			weldPaths(a, tip, below, { nose }, flange_plate, rafter);
		}

		// vertical plate in the coordinates of the half frame: the polygon has the coordinates (-x, z - level), the plate reaches from y to y + thickness
		static Frame verticalFrame(double y, double level) { return Frame{ { 0, y, level }, { -1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 } }; }

		EndPlate endPlate(const std::vector<double>& rows, double bottom, double top, double width, double thickness, double gauge, int bolt, const std::string& grade, const std::string& welds)
		{
			EndPlate e;
			std::vector<Vec3> holes;
			for (double row : rows)
			{
				e.rows.push_back(std::round(row));
				holes.push_back({ -gauge / 2, std::round(row), Author::holeDiameter(bolt) });
				holes.push_back({ gauge / 2, std::round(row), Author::holeDiameter(bolt) });
			}
			e.part = welded(author.plate(Kind::SPLICE_PLATE, "End plate", rect(-width / 2, std::round(bottom), width / 2, std::round(top)), thickness, grade, "steel plate", holes), welds);
			return e;
		}
		std::string webWeldText() const { return "webs: " + design.weld("rafter.web").text() + " on both sides"; }

		// end plate of the connection to a column, in the vertical end face of the rafter
		EndPlate kneePlate(const Haunch& h)
		{
			std::vector<double> rows = { hr / ca + p.kneeRowAboveFlange };
			for (double r : p.kneeRowsBelowFlange)
			{
				rows.push_back((hr - raf.tf) / ca - r);
			}
			for (double r : p.kneeRowsAboveHaunchFlange)
			{
				rows.push_back(h.flange_inner + r);
			}
			return endPlate(rows, h.bottom - 20, hr / ca + 100, p.kneePlateWidth, p.kneePlateThickness, p.kneeGauge, p.kneeBolt, throughThicknessGrade("knee.plate_Z"),
				"top flange of the rafter: " + design.weld("knee.flange").text() + ", bottom flange: " + design.weld("knee.inner_flange").text() + ", flange of the haunch: " + design.weld("knee.haunch_flange").text() + ", " + webWeldText());
		}

		// end plate of the apex joint
		EndPlate apexPlate(const Haunch& h)
		{
			const std::vector<double> rows = { (hr - raf.tf) / ca - p.spliceRowDistance, h.flange_inner + p.spliceRowDistance + 90, h.flange_inner + p.spliceRowDistance };
			return endPlate(rows, h.bottom - 15, hr / ca + 10, p.splicePlateWidth, p.splicePlateThickness, p.spliceGauge, p.spliceBolt, throughThicknessGrade("apex.plate_Z"),
				"top flange of the rafter: " + design.weld("apex.top_flange").text() + ", bottom flange: " + design.weld("apex.inner_flange").text() + ", flange of the haunch: " + design.weld("apex.haunch_flange").text() + ", " + webWeldText());
		}

		// end plate of the site splice, square to the rafter: flush at the top, extended below the bottom flange
		EndPlate splicePlate()
		{
			const double inside = hr - raf.tf - p.spliceRowDistance;
			const std::vector<double> rows = { inside, 0, -inside, -(hr + p.spliceRowDistance) };
			return endPlate(rows, -(hr + p.spliceRowDistance + 45), hr + 10, p.splicePlateWidth, p.splicePlateThickness, p.spliceGauge, p.spliceBolt, throughThicknessGrade("splice.plate_Z"),
				"flanges: " + design.weld("splice.flange").text() + ", " + webWeldText());
		}

		Haunch kneeHaunch(int direction) const { return haunch(direction, p.haunchDepth, p.haunchLength - p.kneePlateThickness); }
		Haunch apexHaunch() const { return haunch(-1, p.apexHaunchDepth, p.apexHaunchLength); }

		// stiffener between the flanges of the rafter, on one side of the web: full depth, or from the bottom flange up to a level
		void addRafterStiffener(Assembly& a, double top, double z, int side)
		{
			const WeldDesign& w = design.weld("rafter.stiffener");
			const double t = p.rafterStiffener, c = raf.r + 3, w0 = raf.tw / 2, w1 = raf.b / 2, y1 = hr - raf.tf;
			const bool full = top >= y1;
			Polygon outline = { { w0 + c, -y1 }, { w1, -y1 }, { w1, top } };
			if (full)
			{
				outline.push_back({ w0 + c, y1 });
				outline.push_back({ w0, y1 - c });
			}
			else
			{
				outline.push_back({ w0, top });
			}
			outline.push_back({ w0, -y1 + c });
			const Frame frame = crossFrame(z, t, side);
			const int plate = a.add(welded(author.plate(Kind::STIFFENER, "Stiffener", outline, t, p.plateGrade, "steel plate"), w.text() + " on both sides"), frame);
			weldEdge(a, w, frame, { w0 + c, -y1 }, { w1, -y1 }, t, plate, 0);
			if (full)
			{
				weldEdge(a, w, frame, { w1, y1 }, { w0 + c, y1 }, t, plate, 0);
			}
			weldEdge(a, w, frame, { w0, full ? y1 - c : top }, { w0, -y1 + c }, t, plate, 0);
		}

		// small plate on the web and the bottom flange of the rafter, with a hole for the fly brace
		void addFlyLug(Assembly& a, double z, int side)
		{
			const WeldDesign& w = design.weld("rafter.fly_lug");
			const double t = p.lugThickness, c = raf.r + 1, w0 = raf.tw / 2, y1 = hr - raf.tf;
			const Polygon outline = { { w0 + c, -y1 }, { 106, -y1 }, { 106, -y1 + 100 }, { w0, -y1 + 100 }, { w0, -y1 + c } };
			const Frame frame = crossFrame(z, t, side);
			const int plate = a.add(welded(author.plate(Kind::CLEAT, "Lug for fly brace", outline, t, p.secondaryGrade, "steel plate", { { 75, -215, 13 } }), w.text() + " on both sides"), frame);
			weldEdge(a, w, frame, outline[0], outline[1], t, plate, 0);
			weldEdge(a, w, frame, outline[3], outline[4], t, plate, 0);
		}

		Element buildRafter(int frame, int half, int index)
		{
			const Piece pc = piece(index);
			const double length = pc.t1 - pc.t0;
			const Frame local = rafterLocal(index);
			const Frame to_local = local.inverse();
			const bool gable = frame == 0 || frame == nb;
			auto along = [&](double station) { return station / ca - pc.t0; };	// position of a station along the piece

			// At a column and at the ridge the end plate is vertical and a haunch stands below the rafter. At a splice the plate is square to the rafter
			const RafterEnd start = index == 1 ? rafterEnd(0, 1, false, "splice.flange", "splice.flange", false) : rafterEnd(0, 1, true, "knee.flange", "knee.inner_flange", true);
			const RafterEnd end = index == 0 ? rafterEnd(length, -1, false, "splice.flange", "splice.flange", false) :
				index == 1 ? rafterEnd(length, -1, true, "knee.flange", "knee.inner_flange", true) : rafterEnd(length, -1, true, "apex.top_flange", "apex.inner_flange", true);

			Assembly a{ "Rafter", "R" };
			const int rafter = a.add(rafterPart(length, index != 1 ? alpha : 0, index != 0 ? alpha : 0, { start, end }), Frame());

			// start of the piece
			if (index == 1)
			{
				const int plate = a.add(splicePlate().part, crossFrame(-p.splicePlateThickness, p.splicePlateThickness));
				weldRafterEnd(a, start, rafter, plate);
			}
			else
			{
				const Haunch h = kneeHaunch(1);
				const int plate = a.add(kneePlate(h).part, to_local * verticalFrame(local.o.y - p.kneePlateThickness, local.o.z));
				weldRafterEnd(a, start, rafter, plate);
				addHaunch(a, h, 0, start, design.weld("knee.haunch_flange"), design.weld("knee.haunch_seam"), rafter, plate);
			}
			// end of the piece
			const Vec3 end_point = local.point({ 0, 0, length });
			if (index == 0)
			{
				const int plate = a.add(splicePlate().part, crossFrame(length, p.splicePlateThickness));
				weldRafterEnd(a, end, rafter, plate);
			}
			else if (index == 1)
			{
				const Haunch h = kneeHaunch(-1);
				const int plate = a.add(kneePlate(h).part, to_local * verticalFrame(end_point.y, end_point.z));
				weldRafterEnd(a, end, rafter, plate);
				addHaunch(a, h, length, end, design.weld("knee.haunch_flange"), design.weld("knee.haunch_seam"), rafter, plate);
			}
			else
			{
				const Haunch h = apexHaunch();
				const int plate = a.add(apexPlate(h).part, to_local * verticalFrame(end_point.y, end_point.z));
				weldRafterEnd(a, end, rafter, plate);
				addHaunch(a, h, length, end, design.weld("apex.haunch_flange"), design.weld("apex.haunch_seam"), rafter, plate);
			}

			// lugs for the fly braces
			for (double station : p.purlinStations())
			{
				if (pieceAt(station) != index)
				{
					continue;
				}
				for (int side : { 1, -1 })
				{
					if (flyBraceAt(frame, station, hallSide(half, side)))
					{
						addFlyLug(a, along(station) - p.lugThickness / 2, side);
					}
				}
			}
			// gable frames: stiffeners above the gable posts. The post of the wind girder is bolted to the web on the inner side, so the stiffener ends below it
			if (gable)
			{
				const int outside = (frame == 0 ? 1 : -1) * (half == 0 ? 1 : -1);	// in the coordinates of the rafter, x points against the x axis of the half frame
				for (double station : p.gablePostPositions)
				{
					if (pieceAt(station) == index)
					{
						addRafterStiffener(a, hr - raf.tf, along(station) - p.rafterStiffener / 2, outside);
						addRafterStiffener(a, -125, along(station) - p.rafterStiffener / 2, -outside);
					}
				}
			}
			addExtras(a, rafterId(frame, half, index), rafterWorld(frame, half, index));
			const Element element = author.place(a, hall.origin * rafterWorld(frame, half, index), hall.storeyRoof);
			hosts[rafterId(frame, half, index)] = element;
			return element;
		}

		// the gusset plates of the bracing, welded to the web of the member. The member is the first part of its assembly
		void addExtras(Assembly& a, int host, const Frame& host_frame)
		{
			auto it = extras.find(host);
			if (it != extras.end())
			{
				const Frame to_host = host_frame.inverse();
				for (const Extra& extra : it->second)
				{
					const Frame frame = to_host * extra.frame;
					const int plate = a.add(extra.plate, frame);
					weldEdge(a, *extra.weld, frame, extra.from, extra.to, p.bracingGusset, plate, 0);
				}
			}
		}

		Element buildColumn(int frame, int row)
		{
			const bool is_outer = row == 0 || row == 3;
			const SteelSection& s = is_outer ? oc : ic;
			const SectionContour contour(s);
			const double station = is_outer ? 0 : p.span;
			const double bottom = columnBottom();
			// the column ends above the end plate of the higher rafter
			const double face = station + s.h / 2 + p.kneePlateThickness;
			const double top = roundUp(H + slope * face + hr / ca + 100 + 15, 5);
			const double length = top - bottom;

			Assembly a{ is_outer ? "Outer column" : "Inner column", "C" };
			const int column = a.add(author.member(author.column, "Column", s.name, length, p.steelGrade, "steel frame"), Frame());

			// base plate with the holes for the anchor bolts, shear key below
			const double bx = s.b / 2 + p.basePlateProjection, by = s.h / 2 + p.basePlateProjection, gx = p.anchorGaugeX / 2, gy = p.anchorGaugeY / 2, hole = p.anchorBolt + 6;
			const int base_plate = a.add(welded(author.plate(Kind::BASE_PLATE, "Base plate", rect(-bx, -by, bx, by), p.basePlateThickness, p.plateGrade, "steel plate", { { -gx, -gy, hole }, { gx, -gy, hole }, { gx, gy, hole }, { -gx, gy, hole } }),
				design.weld("column.base").text() + " all around"), frameAt(0, 0, -p.basePlateThickness));
			weldPaths(a, design.weld("column.base"), Frame(), { contour.around() }, column, base_plate);
			addShearKey(a, is_outer ? frameAt(0, 0, -p.basePlateThickness - p.shearKeyLength) : Frame{ { 0, 0, -p.basePlateThickness - p.shearKeyLength }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }, base_plate);
			// the cap plate is as large as the section, it is welded between the flanges
			const int cap_plate = a.add(welded(author.plate(Kind::COVER_PLATE, "Cap plate", rect(-s.b / 2, -s.h / 2, s.b / 2, s.h / 2), p.columnCapPlate, p.plateGrade, "steel plate"), design.weld("column.cap").text() + " between the flanges"), frameAt(0, 0, length));
			weldPaths(a, design.weld("column.cap"), facingBack(length), { contour.between(1), contour.between(-1) }, column, cap_plate);

			// stiffeners in line with the top flange of the rafter and with the flange of the haunch. They follow the slope of the roof
			const double top_flange = H + slope * station + (hr - raf.tf / 2) / ca;
			double haunch_flange = 0;
			if (is_outer)
			{
				haunch_flange = H + slope * face + kneeHaunch(1).flange_centre - slope * (face - station);
			}
			else
			{
				const double lower = H + slope * (2 * station - face) + kneeHaunch(-1).flange_centre, upper = H + slope * face + kneeHaunch(1).flange_centre;
				haunch_flange = (lower + upper) / 2;
			}
			const WeldDesign& to_flange = design.weld("column.stiffener_flange");
			const WeldDesign& to_web = design.weld("column.stiffener_web");
			const double c = s.r + 3, w0 = s.tw / 2, w1 = s.b / 2, half_length = std::floor((s.h / 2 - s.tf) / ca - 1), t = p.columnStiffenerThickness;
			const Polygon outline = { { -half_length + c, w0 }, { half_length - c, w0 }, { half_length, w0 + c }, { half_length, w1 }, { -half_length, w1 }, { -half_length, w0 + c } };
			PartDef* stiffener = welded(author.plate(Kind::STIFFENER, "Stiffener", outline, t, p.plateGrade, "steel plate"), "to the flanges: " + to_flange.text() + " on both sides, to the web: " + to_web.text() + " on both sides");
			// The stiffeners end short of the flanges, the welds bridge the gap. The flanges are not square to the stiffeners
			const double gap = (s.h / 2 - s.tf) / ca - half_length;
			const Vec3 u{ 0, ca, sa }, n{ 0, -sa, ca };
			for (double level : { top_flange, haunch_flange })
			{
				const Vec3 centre{ 0, 0, level - bottom };
				for (int side : { 1, -1 })
				{
					const Frame plate_frame = side > 0 ? Frame{ centre + n * (t / 2), u, { 1, 0, 0 }, -n } : Frame{ centre - n * (t / 2), u, { -1, 0, 0 }, n };
					const int plate = a.add(stiffener, plate_frame);
					weldEdge(a, to_web, plate_frame, outline[0], outline[1], t, plate, column);
					weldEdge(a, to_flange, plate_frame, outline[2], outline[3], t, plate, column, gap, -side * sa);
					weldEdge(a, to_flange, plate_frame, outline[4], outline[5], t, plate, column, gap, side * sa);
				}
			}
			addExtras(a, columnId(frame, row), columnWorld(frame, row));
			const Element element = author.place(a, hall.origin * columnWorld(frame, row), hall.storeyGround);
			hosts[columnId(frame, row)] = element;

			Hall::Column info;
			info.element = element;
			info.frame = frame;
			info.row = row;
			info.outer = is_outer;
			info.braced = p.isWallBracedBay(frame) || p.isWallBracedBay(frame - 1);
			hall.columns.push_back(info);
			return element;
		}

		// The shear key below a base plate. It stands in the grouted pocket of the foundation, with its welds
		void addShearKey(Assembly& a, const Frame& frame, int base_plate)
		{
			const WeldDesign& flanges = design.weld("column.key_flange");
			const WeldDesign& web = design.weld("column.key_web");
			PartDef* part = author.member(Kind::MEMBER, "Shear key", p.shearKey, p.shearKeyLength, p.steelGrade, "steel plate");
			part->clash = Clash::IN_CONCRETE;
			const int key = a.add(welded(part, "flanges: " + flanges.text() + ", web: " + web.text() + " on both sides"), frame);
			const SectionContour contour(steelSection(p.shearKey));
			const Frame plane = frame * facingBack(p.shearKeyLength);
			weldPaths(a, flanges, plane, { contour.flange(1), contour.flange(-1) }, key, base_plate, false, { 0, 0, 1 }, Clash::IN_CONCRETE);
			weldPaths(a, web, plane, { contour.web(1), contour.web(-1) }, key, base_plate, true, { 0, 0, 1 }, Clash::IN_CONCRETE);
		}

		void buildFrame(int frame)
		{
			Element ridge[2];
			for (int half = 0; half < 2; ++half)
			{
				const Frame hf = hall.origin * halfFrame(half, frame * bs);
				const Element outer_column = buildColumn(frame, half == 0 ? 0 : 3);
				const Element inner_column = buildColumn(frame, half == 0 ? 1 : 2);
				Element rafter[3];
				for (int index = 0; index < 3; ++index)
				{
					rafter[index] = buildRafter(frame, half, index);
				}
				ridge[half] = rafter[2];

				// bolts of the end plates at the columns
				auto kneeBolts = [&](int index, bool start, const Element& column, double flange)
				{
					const Frame local = rafterLocal(index);
					const Vec3 face = start ? local.o : local.point({ 0, 0, piece(index).t1 - piece(index).t0 });
					const EndPlate plate = kneePlate(kneeHaunch(start ? 1 : -1));
					std::vector<Frame> frames;
					for (double row : plate.rows)
					{
						for (int side : { -1, 1 })
						{
							frames.push_back(hf * frameZX({ side * p.kneeGauge / 2, face.y, face.z + row }, { 0, start ? -1.0 : 1.0, 0 }, { 1, 0, 0 }));
						}
					}
					author.bolts(author.bolt(p.kneeBolt, "10.9", p.kneePlateThickness + flange), frames, hall.storeyRoof, column, rafter[index], "Rafter to column");
				};
				kneeBolts(0, true, outer_column, oc.tf);
				kneeBolts(1, false, inner_column, ic.tf);
				kneeBolts(2, true, inner_column, ic.tf);

				// site splice
				{
					const Frame local = rafterLocal(0);
					const double z = piece(0).t1 - piece(0).t0;
					std::vector<Frame> frames;
					for (double row : splicePlate().rows)
					{
						for (int side : { -1, 1 })
						{
							frames.push_back(hf * frameZX(local.point({ side * p.spliceGauge / 2, row, z }), local.z, local.x));
						}
					}
					author.bolts(author.bolt(p.spliceBolt, "10.9", 2 * p.splicePlateThickness), frames, hall.storeyRoof, rafter[0], rafter[1], "Rafter splice");
				}
			}
			// apex joint
			{
				const Frame hf = hall.origin * halfFrame(0, frame * bs);
				const Frame local = rafterLocal(2);
				const Vec3 face = local.point({ 0, 0, piece(2).t1 - piece(2).t0 });
				std::vector<Frame> frames;
				for (double row : apexPlate(apexHaunch()).rows)
				{
					for (int side : { -1, 1 })
					{
						frames.push_back(hf * frameZX({ side * p.spliceGauge / 2, face.y, face.z + row }, { 0, 1, 0 }, { 1, 0, 0 }));
					}
				}
				author.bolts(author.bolt(p.spliceBolt, "10.9", 2 * p.splicePlateThickness), frames, hall.storeyRoof, ridge[0], ridge[1], "Apex joint");
			}
		}

		// ---- bracing --------------------------------------------------------------------------------------------------
		// A diagonal of an angle between two nodes on the axes of rafters or columns. Its gusset plates lie in the plane through the nodes and the
		// direction of the hall, they are welded to the webs beside the nodes: beside the end plate of the tube, where a node has one (post).
		// The axis of the diagonal goes through the middle of the weld of each gusset, so the welds carry its force without a moment.
		// face +1: the angle lies on the gussets on the side of 'up', -1 on the other side: the two diagonals of a panel pass each other
		void diagonal(const std::string& name, const std::string& section_name, const WeldDesign& gusset_weld, const Vec3& a, const Vec3& b, int host_a, int host_b, double web_a, double web_b,
			bool post_a, bool post_b, const Vec3& up, int face, int storey)
		{
			const SteelSection& s = steelSection(section_name);
			const double tg = p.bracingGusset, gauge = 50;
			const int count = p.bracingBoltCount;
			const Vec3 x_axis{ 1, 0, 0 };
			Vec3 normal = normalized(cross(x_axis, normalized(b - a)));
			if (dot(normal, up) < 0)
			{
				normal = -normal;
			}
			const Vec3 side = normal * static_cast<double>(face);
			Vec3 w = normalized(cross(normal, x_axis));		// line of the welds on the webs, from the first node towards the second one
			if (dot(w, b - a) < 0)
			{
				w = -w;
			}
			const Vec3 working_point[2] = { a + w * p.gussetOffset(post_a), b - w * p.gussetOffset(post_b) };
			const Vec3 d = normalized(working_point[1] - working_point[0]);
			PartDef* bolt = author.bolt(p.bracingBolt, "10.9", tg + s.tw);

			Planned member{ Assembly{ name, "D" }, Frame(), storey, {} };
			double cut[2] = { 0, 0 };
			for (int end = 0; end < 2; ++end)
			{
				const Vec3 origin = working_point[end];
				const Vec3 dir = end == 0 ? d : -d;			// from the gusset into the diagonal
				const Vec3 along = end == 0 ? w : -w;		// along the weld, away from the node
				const double web = end == 0 ? web_a : web_b;
				const Vec3 q = dot(dir, x_axis) > 0 ? x_axis : -x_axis;
				const double dp = dot(dir, along), dq = dot(dir, q);
				const HallParams::Gusset g = p.gusset(dp, dq, web);
				cut[end] = g.angleStart;

				// gusset in its own coordinates: x along the weld, y away from the web, the origin in the middle of the weld
				Polygon points;
				for (double t : { g.angleStart - 10, g.farEnd })
				{
					for (double across : { -p.gussetHalfWidth, p.gussetHalfWidth })
					{
						points.push_back({ std::round(dp * t - dq * across), std::round(dq * t + dp * across) });
					}
				}
				const Pt weld_start{ -p.gussetWeld / 2, web / 2 }, weld_end{ p.gussetWeld / 2, web / 2 };
				points.push_back(weld_start);
				points.push_back(weld_end);
				std::vector<Vec3> holes;
				Planned::BoltGroup group{ bolt, {}, end == 0 ? host_a : host_b, name };
				for (int i = 0; i < count; ++i)
				{
					const double t = g.angleStart + p.gussetEdge + p.gussetPitch * i;
					holes.push_back({ dp * t, dq * t, Author::holeDiameter(p.bracingBolt) });
					group.frames.push_back(frameZX(origin + dir * t + side * (tg / 2 + s.tw), -side, dir));
				}
				member.bolts.push_back(group);
				PartDef* gusset = welded(author.plate(Kind::GUSSET, "Gusset plate", convexHull(points), tg, p.plateGrade, "steel plate", holes), gusset_weld.text() + " on both sides");
				Frame gf;
				gf.x = along;
				gf.y = q;
				gf.z = cross(along, q);
				gf.o = origin - gf.z * (tg / 2);
				extras[end == 0 ? host_a : host_b].push_back({ gusset, gf, weld_start, weld_end, &gusset_weld });
			}

			// The leg with the bolts lies on the gussets, the bolt line is 50 mm from the heel. In the section of the angle the heel is at (-b/2, -h/2)
			const double total = length(working_point[1] - working_point[0]);
			const double member_length = std::floor(total - cut[0] - cut[1]);
			const double start = cut[0] + (total - cut[0] - cut[1] - member_length) / 2;
			const Vec3 across = cross(side, d);
			member.frame = frameZY(working_point[0] + d * start + side * (tg / 2 + s.h / 2) + across * (s.h / 2 - gauge), d, side);
			member.assembly.add(author.member(author.brace, name, section_name, member_length, p.steelGrade, "steel bracing"), Frame());
			planned.push_back(member);
		}

		// A tube between the webs of two rafters or columns, with end plates and four bolts at each end. 'along' is the direction of the axis of the rafter or column
		void tube(const std::string& name, const std::string& section_name, const Vec3& a, const Vec3& b, int host_a, int host_b, double web_a, double web_b, const Vec3& along, int storey)
		{
			const WeldDesign& w = design.weld("tube.end_plate");
			const SteelSection& s = steelSection(section_name);
			const double tp = p.tubeEndPlate;
			const int bolt_diameter = 16;
			const Vec3 d = normalized(b - a);
			const double total = length(b - a) - web_a / 2 - web_b / 2;
			const double hole = Author::holeDiameter(bolt_diameter);
			const std::vector<Vec3> holes = { { -85, -65, hole }, { 85, -65, hole }, { 85, 65, hole }, { -85, 65, hole } };
			PartDef* plate = welded(author.plate(Kind::SPLICE_PLATE, "End plate", rect(-115, -95, 115, 95), tp, p.plateGrade, "steel plate", holes), w.text() + " all around");
			Planned member{ Assembly{ name, "T" }, frameZY(a + d * (web_a / 2), d, along), storey, {} };
			const int strut = member.assembly.add(author.member(Kind::STRUT, name, section_name, total - 2 * tp, p.steelGrade, "steel bracing"), frameAt(0, 0, tp));
			const int first = member.assembly.add(plate, Frame());
			const int second = member.assembly.add(plate, frameAt(0, 0, total - tp));
			weldPaths(member.assembly, w, frameAt(0, 0, tp), { outlineOf(s) }, strut, first);
			weldPaths(member.assembly, w, facingBack(total - tp), { outlineOf(s) }, strut, second);
			for (int end = 0; end < 2; ++end)
			{
				Planned::BoltGroup group{ author.bolt(bolt_diameter, "8.8", tp + (end == 0 ? web_a : web_b)), {}, end == 0 ? host_a : host_b, name };
				for (const Vec3& h : holes)
				{
					const Vec3 point = member.frame.point({ h.x, h.y, end == 0 ? tp : total - tp });
					group.frames.push_back(frameZX(point, end == 0 ? -d : d, member.frame.x));
				}
				member.bolts.push_back(group);
			}
			planned.push_back(member);
		}

		void planRoofBracing()
		{
			const std::vector<double>& nodes = p.roofBracingNodes;
			const Vec3 up{ 0, 0, 1 };
			const std::string name = "Wind girder diagonal";
			const WeldDesign& weld = design.weld("gusset.roof");
			for (int bay : p.roofBracingBays)
			{
				const double xa = bay * bs, xb = xa + bs;
				auto node = [&](int half, bool second, double station) { return roofPoint(half, second ? xb : xa, station, 0); };
				auto host = [&](int half, bool second, double station) { return rafterId(second ? bay + 1 : bay, half, pieceAt(station)); };
				for (int half = 0; half < 2; ++half)
				{
					for (size_t i = 0; i + 1 < nodes.size(); ++i)
					{
						const double s0 = nodes[i], s1 = nodes[i + 1];
						if (s1 - s0 < 1000)
						{
							continue;	// the two nodes on both sides of a column
						}
						diagonal(name, p.roofBracing, weld, node(half, false, s0), node(half, true, s1), host(half, false, s0), host(half, true, s1), raf.tw, raf.tw, isTubeNode(s0), isTubeNode(s1), up, 1, hall.storeyRoof);
						diagonal(name, p.roofBracing, weld, node(half, false, s1), node(half, true, s0), host(half, false, s1), host(half, true, s0), raf.tw, raf.tw, isTubeNode(s1), isTubeNode(s0), up, -1, hall.storeyRoof);
					}
					for (double station : nodes)
					{
						if (isTubeNode(station))
						{
							tube("Wind girder post", p.roofBracingStrut, node(half, false, station), node(half, true, station), host(half, false, station), host(half, true, station), raf.tw, raf.tw, roofU(half), hall.storeyRoof);
						}
					}
				}
				// the panel across the ridge: its diagonals run level, below the ridge
				const double s = nodes.back();
				diagonal(name, p.roofBracing, weld, node(0, false, s), node(1, true, s), host(0, false, s), host(1, true, s), raf.tw, raf.tw, isTubeNode(s), isTubeNode(s), up, 1, hall.storeyRoof);
				diagonal(name, p.roofBracing, weld, node(1, false, s), node(0, true, s), host(1, false, s), host(0, true, s), raf.tw, raf.tw, isTubeNode(s), isTubeNode(s), up, -1, hall.storeyRoof);
			}
		}

		// level of the struts between the column heads: the system point of the frame
		double strutLevel(int row) const { return row == 0 || row == 3 ? H : H + slope * p.span; }

		void planWallBracing()
		{
			const Vec3 up{ 0, 1, 0 };
			const std::string name = "Vertical bracing diagonal";
			const WeldDesign& weld = design.weld("gusset.wall");
			for (int bay : p.wallBracingBays)
			{
				for (int row = 0; row < 4; ++row)
				{
					const SteelSection& c = row == 0 || row == 3 ? oc : ic;
					const double y = row * p.span, xa = bay * bs, xb = xa + bs;
					// two tiers, with a tube between them. The upper node lies between the plate of the strut and the stiffeners of the column
					const double bottom = p.wallBracingBottom, top = strutLevel(row) - p.wallBracingTop, middle = std::round((bottom + top) / 2);
					const int ha = columnId(bay, row), hb = columnId(bay + 1, row);
					auto node = [&](bool second, double z) { return Vec3{ second ? xb : xa, y, z }; };
					diagonal(name, p.wallBracing, weld, node(false, bottom), node(true, middle), ha, hb, c.tw, c.tw, false, true, up, 1, hall.storeyGround);
					diagonal(name, p.wallBracing, weld, node(true, bottom), node(false, middle), hb, ha, c.tw, c.tw, false, true, up, -1, hall.storeyGround);
					diagonal(name, p.wallBracing, weld, node(false, middle), node(true, top), ha, hb, c.tw, c.tw, true, false, up, 1, hall.storeyGround);
					diagonal(name, p.wallBracing, weld, node(true, middle), node(false, top), hb, ha, c.tw, c.tw, true, false, up, -1, hall.storeyGround);
					tube("Bracing strut", p.wallBracingStrut, node(false, middle), node(true, middle), ha, hb, c.tw, c.tw, { 0, 0, 1 }, hall.storeyGround);
				}
			}
		}

		void placePlanned()
		{
			for (const Planned& member : planned)
			{
				const Element element = author.place(member.assembly, hall.origin * member.frame, member.storey);
				for (const Planned::BoltGroup& group : member.bolts)
				{
					std::vector<Frame> frames;
					for (const Frame& f : group.frames)
					{
						frames.push_back(hall.origin * f);
					}
					author.bolts(group.bolt, frames, member.storey, element, hosts.at(group.host), group.name);
				}
			}
		}

		// struts between the heads of the columns, along the hall: end plates, bolted through the webs of the columns
		void buildStruts()
		{
			const double tp = p.strutEndPlate;
			const double hole = Author::holeDiameter(p.strutBolt);
			const std::vector<Vec3> holes = { { -105, -70, hole }, { 105, -70, hole }, { 105, 70, hole }, { -105, 70, hole } };
			for (int row = 0; row < 4; ++row)
			{
				const bool is_outer = row == 0 || row == 3;
				const SteelSection& c = is_outer ? oc : ic;
				const std::string& section_name = is_outer ? p.eavesStrut : p.innerStrut;
				const WeldDesign& w = design.weld(is_outer ? "strut.eaves" : "strut.inner");
				const BeadPath outline = outlineOf(steelSection(section_name));
				PartDef* plate = welded(author.plate(Kind::SPLICE_PLATE, "End plate", rect(-135, -110, 135, 110), tp, p.plateGrade, "steel plate", holes), w.text() + " all around");
				const double y = row * p.span, z = strutLevel(row);
				const double total = bs - c.tw;
				std::vector<Element> struts;
				for (int bay = 0; bay < nb; ++bay)
				{
					Assembly a{ is_outer ? "Eaves strut" : "Strut", "S" };
					const int strut = a.add(author.member(Kind::STRUT, is_outer ? "Eaves strut" : "Strut between the columns", section_name, total - 2 * tp, p.steelGrade, "steel bracing"), frameAt(0, 0, tp));
					const int first = a.add(plate, Frame());
					const int second = a.add(plate, frameAt(0, 0, total - tp));
					weldPaths(a, w, frameAt(0, 0, tp), { outline }, strut, first);
					weldPaths(a, w, facingBack(total - tp), { outline }, strut, second);
					// x of the strut across the hall, y up
					struts.push_back(author.place(a, hall.origin * frameZY({ bay * bs + c.tw / 2, y, z }, { 1, 0, 0 }, { 0, 0, 1 }), hall.storeyRoof));
				}
				// one set of bolts goes through the plates on both sides of the web
				for (int frame = 0; frame <= nb; ++frame)
				{
					const double plates = frame == 0 || frame == nb ? tp : 2 * tp;
					const double x = frame * bs - c.tw / 2 - (frame == 0 ? 0 : tp);
					std::vector<Frame> frames;
					for (const Vec3& h : holes)
					{
						frames.push_back(hall.origin * frameZX({ x, y + h.x, z + h.y }, { 1, 0, 0 }, { 0, 1, 0 }));
					}
					author.bolts(author.bolt(p.strutBolt, "10.9", c.tw + plates), frames, hall.storeyRoof, hosts.at(columnId(frame, row)), struts[std::min(frame, nb - 1)], "Strut to column");
				}
			}
		}

		// ---- purlins --------------------------------------------------------------------------------------------------
		void buildPurlins()
		{
			const std::vector<double> stations = p.purlinStations();
			const double overhang = 120, gap = 5, tp = p.purlinEndPlate, tl = p.lugThickness;
			PartDef* bolt = author.bolt(p.purlinBolt, "8.8", pur.tf + raf.tf);
			// plate at the gable end for the verge angle, lug below the bottom flange for the fly brace
			const WeldDesign& plate_weld = design.weld("purlin.end_plate");
			const WeldDesign& lug_weld = design.weld("purlin.lug");
			const SectionContour contour(pur);
			PartDef* end_plate = welded(author.plate(Kind::SPLICE_PLATE, "End plate", rect(-pur.b / 2, -pur.h / 2, pur.b / 2, pur.h / 2), tp, p.secondaryGrade, "steel plate", { { -28, 50, 13 }, { 28, 50, 13 } }), plate_weld.text() + " between the flanges");
			PartDef* lug = welded(author.plate(Kind::CLEAT, "Lug for fly brace", rect(-45, -pur.h / 2 - 85, 45, -pur.h / 2), tl, p.secondaryGrade, "steel plate", { { 0, -pur.h / 2 - 50, 13 } }), lug_weld.text() + " on both sides");
			for (int half = 0; half < 2; ++half)
			{
				const Vec3 n = roofN(half), u = roofU(half);
				for (int line = 0; line < static_cast<int>(stations.size()); ++line)
				{
					const double station = stations[line];
					// The pieces run over two bays. From line to line the joints are shifted by one bay
					std::vector<int> joints = { 0 };
					for (int frame = line % 2 == 0 ? 2 : 1; frame < nb; frame += 2)
					{
						joints.push_back(frame);
					}
					joints.push_back(nb);
					for (size_t j = 0; j + 1 < joints.size(); ++j)
					{
						const int fa = joints[j], fb = joints[j + 1];
						const double xa = fa == 0 ? -overhang : fa * bs + gap, xb = fb == nb ? L + overhang : fb * bs - gap;
						Assembly a{ "Purlin", "P" };
						const int purlin = a.add(author.member(Kind::PURLIN, "Purlin", p.purlin, xb - xa, p.secondaryGrade, "steel secondary"), Frame());
						if (fa == 0)
						{
							const int plate = a.add(end_plate, frameAt(0, 0, -tp));
							weldPaths(a, plate_weld, Frame(), { contour.between(1), contour.between(-1) }, purlin, plate);
						}
						if (fb == nb)
						{
							const int plate = a.add(end_plate, frameAt(0, 0, xb - xa));
							weldPaths(a, plate_weld, facingBack(xb - xa), { contour.between(1), contour.between(-1) }, purlin, plate);
						}
						for (int frame = fa; frame <= fb; ++frame)
						{
							for (int side : { -1, 1 })
							{
								const double x = frame * bs + side * 600;
								if (x > xa && x < xb && flyBraceAt(frame, station, side))
								{
									// the upper edge of the lug is welded to the bottom flange
									const Frame lug_frame = sideFrame(tl / 2, x - xa);
									const int plate = a.add(lug, lug_frame);
									weldEdge(a, lug_weld, lug_frame, { 45, -pur.h / 2 }, { -45, -pur.h / 2 }, tl, plate, purlin);
								}
							}
						}
						const Element element = author.place(a, hall.origin * frameZY(roofPoint(half, xa, station, hr + pur.h / 2), { 1, 0, 0 }, n), hall.storeyRoof);
						if (fa == 0)
						{
							gable_purlins[std::make_tuple(0, half, line)] = element;
						}
						if (fb == nb)
						{
							gable_purlins[std::make_tuple(1, half, line)] = element;
						}

						// two bolts through the flanges at each rafter, set diagonally. At a joint each piece has its own two bolts
						for (int frame = fa; frame <= fb; ++frame)
						{
							const Vec3 seat = roofPoint(half, frame * bs, station, hr + pur.tf);
							std::vector<Frame> frames;
							auto add = [&](double dx, double du) { frames.push_back(hall.origin * frameZX(seat + Vec3{ dx, 0, 0 } + u * du, -n, { 1, 0, 0 })); };
							if (frame == fa && fa != 0)
							{
								add(60, 28);
								add(60, -28);
							}
							else if (frame == fb && fb != nb)
							{
								add(-60, 28);
								add(-60, -28);
							}
							else
							{
								add(60, 28);
								add(-60, -28);
							}
							author.bolts(bolt, frames, hall.storeyRoof, element, hosts.at(rafterId(frame, half, pieceAt(station))), "Purlin fixing");
							if (frame > fa || fa == 0)
							{
								purlin_at[std::make_tuple(half, line, frame, -1)] = element;
							}
							if (frame < fb || fb == nb)
							{
								purlin_at[std::make_tuple(half, line, frame, 1)] = element;
							}
						}
					}
				}
			}
		}

		// fly braces from the bottom flange of the rafter up to the purlin, they hold the bottom flange where it is in compression
		void buildFlyBraces()
		{
			const SteelSection& s = steelSection(p.flyBrace);
			const std::vector<double> stations = p.purlinStations();
			const double lug = p.lugThickness;
			PartDef* bolt = author.bolt(12, "8.8", s.tw + lug);
			const Vec3 x_axis{ 1, 0, 0 };
			for (int frame = 1; frame < nb; ++frame)
			{
				for (int half = 0; half < 2; ++half)
				{
					const Vec3 n = roofN(half), u = roofU(half);
					for (int line = 0; line < static_cast<int>(stations.size()); ++line)
					{
						for (int side : { -1, 1 })
						{
							if (!flyBraceAt(frame, stations[line], side))
							{
								continue;
							}
							const Vec3 axis = roofPoint(half, frame * bs, stations[line], 0);
							const Vec3 a = axis + x_axis * (side * 75.0) - n * 215, b = axis + x_axis * (side * 600.0) + n * (hr - 50);
							const Vec3 d = normalized(b - a);
							const double member_length = std::round(length(b - a)) + 50;
							// the lugs are centred on the web of the purlin, the leg of the angle lies on their faces that look up the roof
							const Vec3 across = cross(u, d);
							Assembly brace{ "Fly brace", "FB" };
							brace.add(author.member(author.brace, "Fly brace", p.flyBrace, member_length, p.secondaryGrade, "steel secondary"), Frame());
							const Element element = author.place(brace, hall.origin * frameZY(a - d * 25 + u * (lug / 2 + s.h / 2) + across * (s.h / 2 - 30), d, u), hall.storeyRoof);
							author.bolts(bolt, { hall.origin * frameZX(a + u * (lug / 2 + s.tw), -u, d) }, hall.storeyRoof, element, hosts.at(rafterId(frame, half, pieceAt(stations[line]))), "Fly brace");
							author.bolts(bolt, { hall.origin * frameZX(b + u * (lug / 2 + s.tw), -u, d) }, hall.storeyRoof, element, purlin_at.at(std::make_tuple(half, line, frame, side)), "Fly brace");
						}
					}
				}
			}
		}

		// ---- gables ---------------------------------------------------------------------------------------------------
		// The gable posts stand below the rafter of the gable frame, their outer flange carries the wall panels
		void buildGablePosts()
		{
			const SteelSection& s = steelSection(p.gablePost);
			const double base_plate = p.gablePostBasePlate, cap = p.gablePostCapPlate;
			const double bottom = p.columnBaseLevel + base_plate;
			const WeldDesign& base_weld = design.weld("gable_post.base");
			const WeldDesign& cap_weld = design.weld("gable_post.cap");
			PartDef* bolt = author.bolt(p.bracingBolt, "10.9", cap + raf.tf);
			for (int gable = 0; gable < 2; ++gable)
			{
				const int frame = gable == 0 ? 0 : nb;
				for (int half = 0; half < 2; ++half)
				{
					const int outside = (gable == 0 ? -1 : 1) * (half == 0 ? 1 : -1);	// in the coordinates of the half frame
					const Frame hf = halfFrame(half, frame * bs);
					for (double station : p.gablePostPositions)
					{
						// the outer flange of the post is in line with the flanges of the corner columns
						const double x = outside * (oc.b / 2 - s.h / 2);
						const double top = H + slope * station - (hr + cap) / ca;
						const double post_length = top - bottom;
						// the top of the post is cut to the slope of the roof
						const double extra = s.b / 2 * ta + 1;
						Body solid;
						solid.profile = author.section(p.gablePost);
						solid.depth = post_length + extra;
						solid.cuts.push_back({ { 0, 0, post_length }, { sa, 0, ca } });
						PartDef* post = author.fabricated(author.part(author.gablePost, p.gablePost, "Gable post", p.steelGrade, "steel frame", { solid }), post_length, p.gablePost);

						Assembly a{ "Gable post", "GP" };
						const int member = a.add(post, Frame());
						const double hole = 24 + 6;
						const int base = a.add(welded(author.plate(Kind::BASE_PLATE, "Base plate", rect(-s.b / 2 - 30, -s.h / 2 - 30, s.b / 2 + 30, s.h / 2 + 30), base_plate, p.plateGrade, "steel plate", { { -70, -70, hole }, { 70, -70, hole }, { 70, 70, hole }, { -70, 70, hole } }),
							base_weld.text() + " all around"), frameAt(0, 0, -base_plate));
						weldPaths(a, base_weld, Frame(), { SectionContour(s).around() }, member, base);
						addShearKey(a, frameAt(0, 0, -base_plate - p.shearKeyLength), base);
						// cap plate on the slope, with the holes for the bolts into the bottom flange of the rafter. The post is not centred below the rafter
						const double hole_cap = Author::holeDiameter(p.bracingBolt), g = p.kneeGauge / 2, offset = oc.b / 2 - s.h / 2;
						PartDef* cap_plate = welded(author.plate(Kind::COVER_PLATE, "Cap plate", rect(-150, -s.h / 2, 150, s.h / 2), cap, p.plateGrade, "steel plate",
							{ { -75, -g + offset, hole_cap }, { 75, -g + offset, hole_cap }, { 75, g + offset, hole_cap }, { -75, g + offset, hole_cap } }), cap_weld.text() + " between the flanges and around their tips");
						// the web of the post points along the hall: x of the post is -y of the half frame, y of the post is x of the half frame
						const Frame post_frame{ { x, station, bottom }, { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } };
						const Vec3 head{ x, station, top };
						const Frame cap_frame = outside > 0 ? Frame{ head, { 0, ca, sa }, { -1, 0, 0 }, { 0, -sa, ca } } : Frame{ head, { 0, -ca, -sa }, { 1, 0, 0 }, { 0, -sa, ca } };
						const int cap_index = a.add(cap_plate, post_frame.inverse() * cap_frame);
						// The plate ends at the outer faces of the flanges. In its sloped underside the section of the post is longer across the web
						const Frame under_cap{ { 0, 0, post_length }, { ca, 0, -sa }, { 0, -1, 0 }, { -sa, 0, -ca } };
						const SectionContour on_slope(s, 1, 1 / ca);
						weldPaths(a, cap_weld, under_cap, { on_slope.side(1), on_slope.side(-1) }, member, cap_index, false, { sa, 0, ca });
						const Element element = author.place(a, hall.origin * hf * post_frame, hall.storeyGround);

						std::vector<Frame> frames;
						const Vec3 u{ 0, ca, sa }, n{ 0, -sa, ca };
						for (int side : { -1, 1 })
						{
							for (int along : { -1, 1 })
							{
								frames.push_back(hall.origin * hf * frameZX(Vec3{ side * g, station, top } + u * (along * 75.0), n, { 1, 0, 0 }));
							}
						}
						author.bolts(bolt, frames, hall.storeyGround, element, hosts.at(rafterId(frame, half, pieceAt(station))), "Gable post to rafter");

						Hall::GablePost info;
						info.element = element;
						const Vec3 position = hf.point({ x, station, 0 });
						info.x = position.x;
						info.y = position.y;
						hall.gablePosts.push_back(info);
					}
				}
			}
		}

		// Angles along the verges, bolted to the end plates of the purlins: they carry the edge of the roof sheeting
		void buildVerges()
		{
			const std::string section_name = "L90x9";
			const SteelSection& s = steelSection(section_name);
			const std::vector<double> stations = p.purlinStations();
			const double overhang = 120, tp = p.purlinEndPlate;		// the heads of the bolts end 3 mm in front of the panels
			PartDef* bolt = author.bolt(12, "8.8", s.tw + tp);
			// Pieces from the eaves to the ridge. The joint is at a purlin, and the angle is left out where the heads of the columns reach up between the purlins
			const double joint = 4 * p.purlinSpacing;
			const std::vector<std::pair<double, double> > pieces = { { p.eavesPurlinOffset - 100, joint - 5 }, { joint + 5, p.span - p.innerPurlinOffset + 100 }, { p.span + p.innerPurlinOffset - 100, W / 2 - 50 } };
			for (int gable = 0; gable < 2; ++gable)
			{
				const Vec3 out{ gable == 0 ? -1.0 : 1.0, 0, 0 };
				const double x_face = gable == 0 ? -overhang - tp : L + overhang + tp;
				for (int half = 0; half < 2; ++half)
				{
					const Vec3 n = roofN(half), u = roofU(half);
					// the heel of the angle is at the top of the purlins. Its leg hangs down in front of the end plates, the other leg points outwards
					const Vec3 direction = dot(cross(out, u), n) < 0 ? u : -u;
					for (const auto& range : pieces)
					{
						const double s0 = range.first, s1 = range.second;
						const double member_length = std::round((s1 - s0) / ca);
						const Vec3 heel = roofPoint(half, x_face, dot(direction, u) > 0 ? s0 : s1, hr + pur.h);
						Assembly a{ "Verge angle", "V" };
						a.add(author.member(Kind::MEMBER, "Verge angle", section_name, member_length, p.secondaryGrade, "steel secondary"), Frame());
						const Element element = author.place(a, hall.origin * frameZY(heel - n * (s.h / 2) + out * (s.h / 2), direction, out), hall.storeyRoof);
						for (int line = 0; line < static_cast<int>(stations.size()); ++line)
						{
							std::vector<Frame> frames;
							for (int side : { -1, 1 })
							{
								const double station = stations[line] + side * 28 / ca;
								if (station > s0 && station < s1)
								{
									frames.push_back(hall.origin * frameZX(roofPoint(half, x_face, stations[line], hr + pur.h / 2 + 50) + u * (side * 28.0) + out * s.tw, -out, u));
								}
							}
							if (!frames.empty())
							{
								author.bolts(bolt, frames, hall.storeyRoof, element, gable_purlins.at(std::make_tuple(gable, half, line)), "Verge angle");
							}
						}
					}
				}
			}
		}
	};
}

void buildSteel(Hall& hall)
{
	Steel steel(hall);
	steel.build();
}

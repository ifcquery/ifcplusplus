#include "GlassShards.h"

// Steel stair in the yard behind the northern wing: the ways from the wing to the safety stairs of the core would be longer than 35 m.
// It is not connected to the building. x: along the wing, away from the existing block, y: away from the glass, z: up. The flights are parallel to the glass

namespace
{
	const double LANE_0 = 350, WIDTH = 1300, LANE_1 = LANE_0 + WIDTH + 100, OUTER = LANE_1 + WIDTH;		// both flights beside each other
	const double HALF = 800, GOING = 280, RUN = 11 * GOING, FAR = HALF + RUN + 1400;	// half of the landing at the doors, end of the landing between the flights
	const double SHS = 120, FRAME = 200, PAD_TOP = -150, RAIL = 1100;
	const double X_NEAR = HALF - 60, X_FAR = HALF + RUN + 60, Y_IN = LANE_0 - SHS, Y_OUT = OUTER + 10 + SHS / 2;		// axes of the columns

	struct OutsideStair
	{
		GlassShards& t;
		Author& a;
		Frame base;					// on the ground, at the glass, in the axis of the doors. Its x axis points to the existing block
		const char* steel = "S355J2";
		const char* style = "galvanised";

		Frame at(double x, double y, double z) const { return base.at(-x, y, z); }
		void flight(double z, int n, double riser, bool back, In where)
		{
			const double run = (n - 1) * GOING, slope = riser / GOING;
			std::vector<Body> steps;
			for (int i = 1; i < n; ++i)
			{
				steps.push_back(a.box((i - 1) * GOING - 20, 14, i * riser - 35, i * GOING, WIDTH - 14, i * riser));
			}
			PartDef* tread = a.part(Kind::STAIR_FLIGHT, "Steel flight", fmt("grating treads with a non-slip edge, %d risers %.1f mm, going %.0f mm, clear width %.0f mm", n, riser, GOING, WIDTH - 100), steel, style, steps);
			tread->risers = n;
			tread->riser = riser;
			tread->tread = GOING;
			tread->length = run;
			const Frame xz = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } };
			PartDef* stringer = a.part(Kind::STRINGER, "Stringer FL 300x12", "flat steel, bolted to the landings", steel, style, { a.extrude(a.polygon({ { 0, 2 }, { (242 - riser) / slope, 2 }, { run, run * slope + riser - 240 }, { run, run * slope + riser + 60 }, { 0, riser + 60 } }), xz, 12) });
			stringer->length = std::hypot(run, run * slope);
			std::vector<Body> bars;
			auto line = [&](double height, double r) { bars.push_back(a.tube({ { 40, 0, 40 * slope + riser + height }, { run - 40, 0, (run - 40) * slope + riser + height } }, r)); };
			line(RAIL, 21);
			for (int i = 1; i < 8; ++i) { line(60 + i * 130.0, 6); }
			for (int i = 0; i <= 3; ++i) { const double x = 60 + i * (run - 120) / 3; bars.push_back(a.box(x - 20, -6, x * slope + riser + 78, x + 20, 6, x * slope + riser + RAIL - 15)); }
			PartDef* rail = a.part(Kind::RAILING, "Railing of the flight", "flat bars 40 x 12, rods 12 mm, handrail 42.4 mm", steel, style, bars);
			rail->length = stringer->length;
			rail->height = RAIL;
			const Frame f = back ? at(HALF + run, LANE_0, z) : Frame{ at(HALF, OUTER, z).o, -base.x, -base.y, base.z };		// x: upwards, y: to the left
			a.place(tread, f, where);
			for (double y : { 12.0, WIDTH }) { a.place(stringer, f.at(0, y, 0), where); }
			for (double y : { 6.0, WIDTH - 6 }) { a.place(rail, f.at(0, y, 0), where); }
		}
		// from x0 to x1. bridge: with a plate to the door
		void landing(double x0, double x1, double z, bool bridge, In where)
		{
			const double l = x1 - x0, w = OUTER - LANE_0;
			std::vector<Body> bodies = { a.box(60, 60, -40, l - 60, w - 60, 0), a.box(0, 0, -FRAME, l, 60, 0), a.box(0, w - 60, -FRAME, l, w, 0), a.box(0, 60, -FRAME, 60, w - 60, 0), a.box(l - 60, 60, -FRAME, l, w - 60, 0), a.box(l / 2 - 30, 60, -FRAME, l / 2 + 30, w - 60, -42) };
			if (bridge) { bodies.push_back(a.box(l / 2 - 640, 30 - LANE_0, -12, l / 2 + 640, 0, 0)); }
			PartDef* part = a.part(Kind::LANDING, "Steel landing", fmt("grating 40 mm on a frame of channels UPN 200%s", bridge ? ", with a chequer plate to the door" : ""), steel, style, bodies);
			part->width = FRAME;
			a.place(part, at(x1, LANE_0, z), where);
		}
		void rail(const Pt& from, const Pt& to, double z, In where)
		{
			const double l = std::hypot(to.x - from.x, to.y - from.y);
			const int n = std::max(1, static_cast<int>(std::ceil((l - 60) / 1200)));
			std::vector<Body> bars = { a.tube({ { 0, 0, RAIL }, { l, 0, RAIL } }, 21) };
			for (int i = 1; i < 8; ++i) { bars.push_back(a.tube({ { 0, 0, 60 + i * 130.0 }, { l, 0, 60 + i * 130.0 } }, 6)); }
			for (int i = 0; i <= n; ++i) { const double x = 30 + i * (l - 60) / n; bars.push_back(a.box(x - 20, -6, 2, x + 20, 6, RAIL - 15)); }
			PartDef* part = a.part(Kind::RAILING, "Railing of the landing", "flat bars 40 x 12, rods 12 mm, handrail 42.4 mm", steel, style, bars);
			part->length = l;
			part->height = RAIL;
			const Vec3 d = normalized(at(to.x, to.y, 0).o - at(from.x, from.y, 0).o);
			a.place(part, Frame{ at(from.x, from.y, z).o, d, { -d.y, d.x, 0 }, { 0, 0, 1 } }, where);
		}
		void column(double x, double y, double top, const std::vector<double>& landings, In where)
		{
			std::vector<Body> bodies = { a.extrude(a.hollow(SHS, SHS, 8, 12), frameAt(0, 0, PAD_TOP + 20), top - PAD_TOP - 20), a.box(-125, -125, PAD_TOP, 125, 125, PAD_TOP + 20), a.box(-SHS / 2, -SHS / 2, top, SHS / 2, SHS / 2, top + 6) };
			const double gap = y < LANE_0 ? LANE_0 - y - SHS / 2 : y - SHS / 2 - OUTER, side = y < LANE_0 ? 1 : -1;
			for (double z : landings) { bodies.push_back(a.box(-50, side > 0 ? SHS / 2 : -SHS / 2 - gap, z - FRAME + 10, 50, side > 0 ? SHS / 2 + gap : -SHS / 2, z - 10)); }
			PartDef* part = a.part(Kind::COLUMN, "Column SHS 120x8", "with a base plate and rigid joints to the landings", steel, style, bodies);
			part->length = top - PAD_TOP;
			a.place(part, at(x, y, 0), where);
		}
		void brace(double x0, double x1, double y, double z0, double z1, In where)
		{
			PartDef* part = a.part(Kind::BRACE, "Brace 20 mm", "round steel with turnbuckle", steel, style, { a.cylinder({ 0, 0, 0 }, { x1 - x0, 0, z1 - z0 }, 20) });
			part->length = std::hypot(x1 - x0, z1 - z0);
			a.place(part, Frame{ at(x0, y, z0).o, -base.x, -base.y, base.z }, where);
		}
		void build();
	};
}

void OutsideStair::build()
{
	const int last = WING_N_ROOF - 1;
	std::vector<double> near, far;			// heights of the landings
	for (int level = L1; level < last; ++level)
	{
		const int flights = level == L1 ? 4 : 2, n = level == L1 ? 9 : 12;
		const In where = t.storey[level];
		const double z = floorLevel(level), riser = storeyHeight(level) / (flights * n), run = (n - 1) * GOING;
		for (int i = 0; i < flights; ++i)
		{
			const double end = z + (i + 1) * n * riser;
			flight(z + i * n * riser, n, riser, i % 2 == 1, where);
			if (i % 2 == 0)
			{
				landing(HALF + run, FAR, end, false, where);
				far.push_back(end);
				rail({ FAR - 25, LANE_0 + 50 }, { FAR - 25, OUTER - 50 }, end, where);
				for (double y : { LANE_0 + 25, OUTER - 25 }) { rail({ HALF + run + 45, y }, { FAR - 50, y }, end, where); }
				continue;
			}
			const bool door = i + 1 == flights;
			landing(-HALF, HALF, end, door, door ? In(t.storey[level + 1]) : where);
			near.push_back(end);
			rail({ -HALF + 25, LANE_0 + 50 }, { -HALF + 25, OUTER - 50 }, end, where);
			rail({ -HALF + 50, OUTER - 25 }, { HALF - 45, OUTER - 25 }, end, where);
			if (!door) { rail({ -HALF + 50, LANE_0 + 25 }, { HALF - 45, LANE_0 + 25 }, end, where); continue; }
			for (double x : { -610.0, 610.0 }) { rail({ x, 60 }, { x, LANE_0 - 5 }, end, where); }
		}
	}
	rail({ HALF - 25, LANE_1 + 5 }, { HALF - 25, OUTER - 50 }, near.back(), t.storey[last]);		// above the last flight
	for (double y : { Y_IN, Y_OUT })
	{
		for (double x : { -X_NEAR, X_NEAR }) { column(x, y, near.back() + RAIL, near, t.storey[L1]); }
		for (double x : { X_FAR, FAR - 60 }) { column(x, y, far.back() + RAIL, far, t.storey[L1]); }
		double z = PAD_TOP + 200;
		for (double top : near)			// crossed ties between the columns
		{
			brace(X_NEAR + 75, X_FAR - 75, y - 15, z, top - 250, t.storey[L1]);
			brace(X_NEAR + 75, X_FAR - 75, y + 15, top - 250, z, t.storey[L1]);
			z = top + 50;
		}
	}
	bool first = true;
	for (const Rect& r : outsideStairGround().foundations)
	{
		std::vector<Body> bodies = { a.box(r.x0, r.y0, PAD_TOP - 850, r.x1, r.y1, PAD_TOP) };
		if (first) { const Rect stand = outsideStairGround().stands.back(); bodies.push_back(a.box(stand.x0, stand.y0, PAD_TOP, stand.x1, stand.y1, 0)); }		// the lowest flight stands on it
		first = false;
		PartDef* pad = a.part(Kind::PAD_FOOTING, fmt("Foundation %.1f x %.1f m", (r.x1 - r.x0) / 1000, (r.y1 - r.y0) / 1000), "of the outside stair, free of frost", "C30/37", "concrete", bodies);
		pad->width = r.y1 - r.y0;
		pad->height = 850;
		a.place(pad, base, t.storey[L1]);
	}
}

StairGround outsideStairGround()
{
	const Vec3 out = normalized({ WING_N[3].y - WING_N[2].y, WING_N[2].x - WING_N[3].x, 0 });
	StairGround g = { { { WING_STAIR.x, WING_STAIR.y, 0 }, { out.y, -out.x, 0 }, out, { 0, 0, 1 } }, { { -X_NEAR - 450, 40, X_NEAR + 450, Y_OUT + 400 }, { -FAR - 400, 40, 500 - X_FAR, Y_OUT + 400 } }, {} };
	for (double x : { -X_NEAR, X_NEAR, X_FAR, FAR - 60 }) { for (double y : { Y_IN, Y_OUT }) { g.stands.push_back({ -x - SHS / 2, y - SHS / 2, -x + SHS / 2, y + SHS / 2 }); } }
	g.stands.push_back({ -HALF - 240, LANE_1, -HALF + 60, OUTER - 70 });
	return g;
}

void buildOutsideStair(GlassShards& t)
{
	OutsideStair{ t, t.a, outsideStairGround().base }.build();
}

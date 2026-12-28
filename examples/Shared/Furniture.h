#pragma once

#include <map>

#include "Building.h"

// Catalogue of furniture and equipment. Each piece is modelled once, when it is needed for the first time.
// Origin: on the floor in the middle of the piece. The user sits or stands on the side of -y and looks towards +y, chairs look towards +y.
class Furniture
{
public:
	explicit Furniture(Author& author) : a(author) {}

	// work places
	PartDef* desk(bool oak);					// 1600 x 800, adjustable height
	PartDef* taskChair();
	PartDef* monitor(int variant);				// on an arm behind the desk: 0 one wide screen, 1 two screens
	PartDef* deskSet(int variant);				// keyboard, mouse, notebook, lamp ...: stands on the desk
	PartDef* deskScreen(const std::string& fabric);	// between two desks, 1600 long
	PartDef* pedestal();
	PartDef* cabinet(int doors, double height, const std::string& front, bool plants);	// 800 mm for each door, depth 450
	PartDef* locker(int columns);				// 400 mm for each column, depth 500, height 2100
	PartDef* bookShelf(double width, int seed);
	PartDef* printer();
	// meeting and lounge
	PartDef* visitorChair(const std::string& fabric);
	PartDef* table(double length, double width, double height, const std::string& top, bool rounded);	// table for meetings
	PartDef* roundTable(double diameter, double height, const std::string& top);
	PartDef* stool(double height, const std::string& fabric);
	PartDef* sofa(int seats, const std::string& fabric);
	PartDef* armchair(const std::string& fabric);
	PartDef* pouf(const std::string& fabric);
	PartDef* booth();							// telephone booth 1100 x 1000 x 2250, open side at -y
	PartDef* highBackSofa(const std::string& fabric);	// two benches with high backs and a table, 1500 x 2200
	PartDef* display(double width, double centre);		// screen on a wall, the wall is at y = 0, the screen looks towards -y
	PartDef* whiteboard(double width);
	PartDef* lectern();
	PartDef* rug(double dx, double dy, const std::string& style);
	// kitchen, café and reception
	PartDef* pantry(double width);				// wall at y = +350
	PartDef* counter(double length, double depth, double height, const std::string& front, const std::string& top);
	PartDef* coffeeMachine();
	PartDef* receptionDesk();
	PartDef* turnstile(bool end);				// speed gate, one side with its panel
	PartDef* bench(double length);
	PartDef* pendant(double drop);				// lamp that hangs from the ceiling, origin at the ceiling
	PartDef* ringLight(double diameter, double drop);
	// plants
	PartDef* plant(int kind);					// 0 fig tree, 1 palm, 2 upright leaves, 3 low bush for boxes
	// sanitary
	PartDef* toilet();							// wall at y = +0, the pan stands towards -y
	PartDef* urinal();
	PartDef* basins(int number, double width);	// wash table with mirror behind it: wall at y = 0, table towards -y
	PartDef* mirror(double width);
	PartDef* cubicle(double width, double depth);	// front with door and one side wall. Origin: front left corner, y towards the wall
	PartDef* grabRails();
	PartDef* towelDispenser();
	PartDef* shower();
	// basement
	PartDef* bicycleStand();
	PartDef* wasteContainer();

	static Mesh leaves(Random& random, int number, const Vec3& centre, const Vec3& size, double leaf_length, double leaf_width);

private:
	template<typename Make>
	PartDef* once(const std::string& key, Make make)
	{
		PartDef*& p = made[key];
		if (!p) { p = make(); }
		return p;
	}
	Body slab(double dx, double dy, double z0, double z1, double radius, const std::string& style, double x = 0, double y = 0) { return a.extrude(a.roundedRectangle(dx, dy, radius), frameAt(x, y, z0), z1 - z0, style); }
	Body bx(double x0, double y0, double z0, double x1, double y1, double z1, const std::string& style) { return a.box(x0, y0, z0, x1, y1, z1, style); }
	Body soft(double dx, double dy, double dz, const Vec3& centre, const std::string& style, double exponent = 5);
	PartDef* piece(Kind kind, const std::string& name, const std::string& description, const std::string& material, const std::string& style, double weight, const std::vector<Body>& bodies);
	Author& a;
	std::map<std::string, PartDef*> made;
};

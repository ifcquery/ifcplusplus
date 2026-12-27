/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2017 Fabian Gerold

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#include "Sections.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace ifcpp
{

namespace
{
	constexpr double PI = 3.14159265358979323846;
	constexpr double STEEL_DENSITY = 7850.0;	// kg/m3

	struct Dimensions { const char* name; double h, b, tw, tf, r; };

	// h, b, tw, tf, r
	const Dimensions I_SECTIONS[] = {
		{ "IPE120", 120, 64, 4.4, 6.3, 7 },   { "IPE140", 140, 73, 4.7, 6.9, 7 },   { "IPE160", 160, 82, 5.0, 7.4, 9 },
		{ "IPE180", 180, 91, 5.3, 8.0, 9 },   { "IPE200", 200, 100, 5.6, 8.5, 12 }, { "IPE220", 220, 110, 5.9, 9.2, 12 },
		{ "IPE240", 240, 120, 6.2, 9.8, 15 }, { "IPE270", 270, 135, 6.6, 10.2, 15 }, { "IPE300", 300, 150, 7.1, 10.7, 15 },
		{ "IPE330", 330, 160, 7.5, 11.5, 18 }, { "IPE360", 360, 170, 8.0, 12.7, 18 }, { "IPE400", 400, 180, 8.6, 13.5, 21 },
		{ "IPE450", 450, 190, 9.4, 14.6, 21 }, { "IPE500", 500, 200, 10.2, 16.0, 21 }, { "IPE550", 550, 210, 11.1, 17.2, 24 },
		{ "IPE600", 600, 220, 12.0, 19.0, 24 },
		{ "HEA100", 96, 100, 5, 8, 12 },      { "HEA120", 114, 120, 5, 8, 12 },     { "HEA140", 133, 140, 5.5, 8.5, 12 },
		{ "HEA160", 152, 160, 6, 9, 15 },     { "HEA180", 171, 180, 6, 9.5, 15 },   { "HEA200", 190, 200, 6.5, 10, 18 },
		{ "HEA220", 210, 220, 7, 11, 18 },    { "HEA240", 230, 240, 7.5, 12, 21 },  { "HEA260", 250, 260, 7.5, 12.5, 24 },
		{ "HEA280", 270, 280, 8, 13, 24 },    { "HEA300", 290, 300, 8.5, 14, 27 },  { "HEA320", 310, 300, 9, 15.5, 27 },
		{ "HEA340", 330, 300, 9.5, 16.5, 27 }, { "HEA360", 350, 300, 10, 17.5, 27 }, { "HEA400", 390, 300, 11, 19, 27 },
		{ "HEA450", 440, 300, 11.5, 21, 27 }, { "HEA500", 490, 300, 12, 23, 27 },   { "HEA550", 540, 300, 12.5, 24, 27 },
		{ "HEA600", 590, 300, 13, 25, 27 },
		{ "HEB100", 100, 100, 6, 10, 12 },    { "HEB120", 120, 120, 6.5, 11, 12 },  { "HEB140", 140, 140, 7, 12, 12 },
		{ "HEB160", 160, 160, 8, 13, 15 },    { "HEB180", 180, 180, 8.5, 14, 15 },  { "HEB200", 200, 200, 9, 15, 18 },
		{ "HEB220", 220, 220, 9.5, 16, 18 },  { "HEB240", 240, 240, 10, 17, 21 },   { "HEB260", 260, 260, 10, 17.5, 24 },
		{ "HEB280", 280, 280, 10.5, 18, 24 }, { "HEB300", 300, 300, 11, 19, 27 },   { "HEB320", 320, 300, 11.5, 20.5, 27 },
		{ "HEB340", 340, 300, 12, 21.5, 27 }, { "HEB360", 360, 300, 12.5, 22.5, 27 }, { "HEB400", 400, 300, 13.5, 24, 27 },
		{ "HEB450", 450, 300, 14, 26, 27 },   { "HEB500", 500, 300, 14.5, 28, 27 }, { "HEB550", 550, 300, 15, 29, 27 },
		{ "HEB600", 600, 300, 15.5, 30, 27 },
	};

	// channels with parallel flanges
	const Dimensions CHANNELS[] = {
		{ "UPE100", 100, 55, 4.5, 7.5, 10 }, { "UPE120", 120, 60, 5, 8, 12 },   { "UPE140", 140, 65, 5, 9, 12 },
		{ "UPE160", 160, 70, 5.5, 9.5, 12 }, { "UPE180", 180, 75, 5.5, 10.5, 12 }, { "UPE200", 200, 80, 6, 11, 13 },
		{ "UPE240", 240, 90, 7, 12.5, 15 },
	};

	SteelSection makeISection(const Dimensions& d)
	{
		SteelSection s;
		s.name = d.name;
		s.kind = SteelSection::I_SHAPE;
		s.h = d.h; s.b = d.b; s.tw = d.tw; s.tf = d.tf; s.r = d.r;
		const double hi = s.h - 2 * s.tf;	// depth between the flanges
		const double r2 = s.r * s.r;
		s.A = 2 * s.b * s.tf + hi * s.tw + (4 - PI) * r2;
		s.Iy = (s.b * std::pow(s.h, 3) - (s.b - s.tw) * std::pow(hi, 3)) / 12 + 0.03 * r2 * r2 + 0.2146 * r2 * std::pow(hi - 0.4468 * s.r, 2);
		s.Iz = (2 * s.tf * std::pow(s.b, 3) + hi * std::pow(s.tw, 3)) / 12 + 0.03 * r2 * r2 + 0.2146 * r2 * std::pow(s.tw + 0.4468 * s.r, 2);
		s.Wely = 2 * s.Iy / s.h;
		s.Wply = s.tw * s.h * s.h / 4 + (s.b - s.tw) * (s.h - s.tf) * s.tf + (4 - PI) / 2 * r2 * hi + (3 * PI - 10) / 3 * r2 * s.r;
		s.Wplz = s.b * s.b * s.tf / 2 + hi * s.tw * s.tw / 4 + r2 * s.r * (10.0 / 3 - PI) + (2 - PI / 2) * s.tw * r2;
		const double alpha = (0.145 + 0.1 * s.r / s.tf) * s.tw / s.tf;
		const double diameter = (std::pow(s.r + s.tw / 2, 2) + std::pow(s.r + s.tf, 2) - r2) / (2 * s.r + s.tf);
		s.It = 2.0 / 3 * (s.b - 0.63 * s.tf) * std::pow(s.tf, 3) + (s.h - 2 * s.tf) * std::pow(s.tw, 3) / 3 + 2 * alpha * std::pow(diameter, 4);
		s.Iw = s.tf * std::pow(s.b, 3) / 24 * std::pow(s.h - s.tf, 2);
		s.Avz = std::max(s.A - 2 * s.b * s.tf + (s.tw + 2 * s.r) * s.tf, hi * s.tw);
		s.surface = (4 * s.b + 2 * s.h - 2 * s.tw - (8 - 2 * PI) * s.r) / 1000;
		return s;
	}

	SteelSection makeChannel(const Dimensions& d)
	{
		SteelSection s;
		s.name = d.name;
		s.kind = SteelSection::CHANNEL;
		s.h = d.h; s.b = d.b; s.tw = d.tw; s.tf = d.tf; s.r = d.r;
		const double hi = s.h - 2 * s.tf;
		const double r2 = s.r * s.r;
		s.A = 2 * s.b * s.tf + hi * s.tw + (4 - PI) / 2 * r2;
		s.Iy = (s.b * std::pow(s.h, 3) - (s.b - s.tw) * std::pow(hi, 3)) / 12 + 0.1073 * r2 * std::pow(hi - 0.4468 * s.r, 2);
		s.Wely = 2 * s.Iy / s.h;
		s.Wply = s.tw * s.h * s.h / 4 + (s.b - s.tw) * (s.h - s.tf) * s.tf;
		// distance of the centroid from the back of the web
		const double ys = (hi * s.tw * s.tw / 2 + s.tf * s.b * s.b) / (hi * s.tw + 2 * s.tf * s.b);
		s.Iz = hi * std::pow(s.tw, 3) / 12 + hi * s.tw * std::pow(ys - s.tw / 2, 2) + 2 * (s.tf * std::pow(s.b, 3) / 12 + s.tf * s.b * std::pow(s.b / 2 - ys, 2));
		s.Wplz = s.Iz / (s.b - ys) * 1.8;
		s.It = (2 * s.b * std::pow(s.tf, 3) + hi * std::pow(s.tw, 3)) / 3;
		s.Avz = hi * s.tw;
		s.surface = (4 * s.b + 2 * s.h - 2 * s.tw) / 1000;
		return s;
	}

	SteelSection makeCircularHollow(const std::string& name, double diameter, double t)
	{
		SteelSection s;
		s.name = name;
		s.kind = SteelSection::CHS;
		s.h = s.b = diameter; s.tw = s.tf = t;
		const double di = diameter - 2 * t;
		s.A = PI / 4 * (diameter * diameter - di * di);
		s.Iy = s.Iz = PI / 64 * (std::pow(diameter, 4) - std::pow(di, 4));
		s.Wely = 2 * s.Iy / diameter;
		s.Wply = s.Wplz = (std::pow(diameter, 3) - std::pow(di, 3)) / 6;
		s.It = 2 * s.Iy;
		s.Avz = 2 * s.A / PI;
		s.surface = PI * diameter / 1000;
		return s;
	}

	SteelSection makeRectangularHollow(const std::string& name, double h, double b, double t)
	{
		SteelSection s;
		s.name = name;
		s.kind = SteelSection::RHS;
		s.h = h; s.b = b; s.tw = s.tf = t;
		s.r = 1.5 * t;	// outer corner radius of hot finished sections, EN 10210-2
		const double ri = t;
		const double corner = (4 - PI) * (s.r * s.r - ri * ri);
		s.A = h * b - (h - 2 * t) * (b - 2 * t) - corner;
		s.Iy = (b * std::pow(h, 3) - (b - 2 * t) * std::pow(h - 2 * t, 3)) / 12 - corner * std::pow(h / 2 - 0.6 * t, 2);
		s.Iz = (h * std::pow(b, 3) - (h - 2 * t) * std::pow(b - 2 * t, 3)) / 12 - corner * std::pow(b / 2 - 0.6 * t, 2);
		s.Wely = 2 * s.Iy / h;
		s.Wply = (b * h * h - (b - 2 * t) * std::pow(h - 2 * t, 2)) / 4 - corner * (h / 2 - 0.6 * t);
		s.Wplz = (h * b * b - (h - 2 * t) * std::pow(b - 2 * t, 2)) / 4 - corner * (b / 2 - 0.6 * t);
		const double enclosed = (h - t) * (b - t);
		s.It = 4 * enclosed * enclosed * t / (2 * (h - t) + 2 * (b - t));
		s.Avz = s.A * h / (b + h);
		s.surface = (2 * h + 2 * b - (8 - 2 * PI) * s.r) / 1000;
		return s;
	}

	SteelSection makeAngle(const std::string& name, double leg, double t)
	{
		SteelSection s;
		s.name = name;
		s.kind = SteelSection::ANGLE;
		s.h = s.b = leg; s.tw = s.tf = t;
		s.r = std::round(leg / 10 + 2);	// root radius of equal leg angles, EN 10056-1 (L90x9: 11, L100x10: 12)
		s.A = t * (2 * leg - t) + 0.2146 * (s.r * s.r - 2 * std::pow(s.r / 2, 2));
		// distance of the centroid from the back of each leg, and second moment of area about an axis parallel to a leg
		const double e = (leg * leg + leg * t - t * t) / (2 * (2 * leg - t));
		s.Iy = s.Iz = (t * std::pow(leg - e, 3) + leg * std::pow(e, 3) - (leg - t) * std::pow(e - t, 3)) / 3;
		s.Wely = s.Iy / (leg - e);
		s.Wply = s.Wplz = 1.8 * s.Wely;
		s.It = (2 * leg - t) * std::pow(t, 3) / 3;
		s.Avz = leg * t;
		s.surface = 4 * leg / 1000;
		return s;
	}

	SteelSection makeFlat(const std::string& name, double width, double t)
	{
		SteelSection s;
		s.name = name;
		s.kind = SteelSection::FLAT;
		s.h = width; s.b = t; s.tw = s.tf = t;
		s.A = width * t;
		s.Iy = t * std::pow(width, 3) / 12;
		s.Iz = width * std::pow(t, 3) / 12;
		s.Wely = t * width * width / 6;
		s.Wply = t * width * width / 4;
		s.Wplz = width * t * t / 4;
		s.It = width * std::pow(t, 3) / 3;
		s.Avz = s.A;
		s.surface = 2 * (width + t) / 1000;
		return s;
	}

	std::map<std::string, SteelSection> createTable()
	{
		std::map<std::string, SteelSection> table;
		for (const Dimensions& d : I_SECTIONS)
		{
			table[d.name] = makeISection(d);
		}
		for (const Dimensions& d : CHANNELS)
		{
			table[d.name] = makeChannel(d);
		}
		return table;
	}

	// Dimensions behind the letters: "RHS140x80x5" has 140, 80 and 5. Empty if the name is not made of these letters and of 'count' numbers
	std::vector<double> dimensions(const std::string& name, const std::string& letters, size_t count)
	{
		std::vector<double> values;
		if (name.compare(0, letters.size(), letters) != 0)
		{
			return values;
		}
		size_t at = letters.size();
		auto digits = [&](double value, double& scale)
		{
			for (; at < name.size() && name[at] >= '0' && name[at] <= '9'; ++at)
			{
				value = value * 10 + (name[at] - '0');
				scale *= 10;
			}
			return value;
		};
		while (at < name.size())
		{
			double scale = 1, unused = 1;
			double value = digits(0, unused);
			if (at < name.size() && name[at] == '.')
			{
				++at;
				value = digits(value, scale);
			}
			values.push_back(value / scale);
			if (at < name.size() && (name[at] != 'x' || ++at == name.size()))
			{
				return {};
			}
		}
		const bool positive = std::all_of(values.begin(), values.end(), [](double v) { return v > 0; });
		return values.size() == count && positive ? values : std::vector<double>();
	}

	SteelSection makeSection(const std::string& name)
	{
		SteelSection s;
		std::vector<double> d = dimensions(name, "CHS", 2);
		if (!d.empty())
		{
			s = makeCircularHollow(name, d[0], d[1]);
		}
		else if (d = dimensions(name, "RHS", 3); !d.empty())
		{
			s = makeRectangularHollow(name, d[0], d[1], d[2]);
		}
		else if (d = dimensions(name, "SHS", 2); !d.empty())
		{
			s = makeRectangularHollow(name, d[0], d[0], d[1]);
		}
		else if (d = dimensions(name, "L", 2); !d.empty())
		{
			s = makeAngle(name, d[0], d[1]);
		}
		else if (d = dimensions(name, "FL", 2); !d.empty())
		{
			s = makeFlat(name, d[0], d[1]);
		}
		else
		{
			throw std::runtime_error("unknown steel section '" + name + "'");
		}
		if (s.kind != SteelSection::FLAT && std::min(s.h, s.b) <= 2 * std::max(s.tw, s.kind == SteelSection::RHS ? s.r : 0.0))
		{
			throw std::runtime_error("steel section '" + name + "': the thickness is too big");
		}
		return s;
	}
}

double SteelSection::iy() const { return std::sqrt(Iy / A); }
double SteelSection::iz() const { return std::sqrt(Iz / A); }

const SteelSection& steelSection(const std::string& name)
{
	static std::mutex mutex;
	static std::map<std::string, SteelSection> table = createTable();
	const std::lock_guard<std::mutex> lock(mutex);
	auto it = table.find(name);
	if (it == table.end())
	{
		it = table.emplace(name, makeSection(name)).first;
	}
	SteelSection& s = it->second;
	if (s.mass == 0)
	{
		s.mass = s.A * 1e-6 * STEEL_DENSITY;
	}
	return s;
}

}

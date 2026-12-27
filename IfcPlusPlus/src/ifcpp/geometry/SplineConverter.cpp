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

#include <algorithm>
#include <cmath>
#include <ifcpp/IFC4X3/Entities.h>

#include "PointConverter.h"
#include "SplineConverter.h"

using namespace IFC4X3;

namespace
{
	constexpr int NUM_TEST_INTERVALS = 6;	// per knot span, to compute angles and to find points

	struct WeightedPoint
	{
		vec3 m_point;			// multiplied with the weight
		double m_weight;
	};

	class BSpline
	{
	public:
		BSpline( const std::vector<vec3>& points, const std::vector<double>& weights, const std::vector<double>& knots, size_t degree ) : m_degree( degree ), m_knots( knots )
		{
			for( size_t ii = 0; ii < points.size(); ++ii )
			{
				const double weight = weights.size() == points.size() ? weights[ii] : 1.0;
				m_points.push_back( { points[ii] * weight, weight } );
			}
			if( m_knots.size() != points.size() + degree + 1 || !std::is_sorted( m_knots.begin(), m_knots.end() ) )
			{
				// uniform knots, where the curve begins and ends at the first and last control point
				m_knots.clear();
				for( size_t ii = 0; ii < points.size() + degree + 1; ++ii )
				{
					m_knots.push_back( static_cast<double>( std::min( std::max( ii, degree ), points.size() ) - degree ) );
				}
			}
			m_buffer.resize( degree + 1 );
		}

		double getBegin() const { return m_knots[m_degree]; }
		double getEnd() const { return m_knots[m_points.size()]; }

		//\brief Parameters where the polynomial changes, including begin and end
		std::vector<double> getSpans() const
		{
			std::vector<double> spans( m_knots.begin() + m_degree, m_knots.begin() + m_points.size() + 1 );
			spans.erase( std::unique( spans.begin(), spans.end() ), spans.end() );
			return spans;
		}

		//\brief De Boor's algorithm
		vec3 getPoint( double parameter )
		{
			const auto it_knot = std::upper_bound( m_knots.begin() + m_degree + 1, m_knots.begin() + m_points.size(), parameter );
			size_t span = it_knot - m_knots.begin() - 1;
			while( span > m_degree && m_knots[span] == m_knots[span + 1] )
			{
				--span;
			}
			std::copy( m_points.begin() + ( span - m_degree ), m_points.begin() + ( span + 1 ), m_buffer.begin() );
			for( size_t level = 1; level <= m_degree; ++level )
			{
				for( size_t ii = m_degree; ii >= level; --ii )
				{
					const double knot = m_knots[span - m_degree + ii];
					const double length = m_knots[span + 1 + ii - level] - knot;
					const double ratio = length > 0 ? ( parameter - knot ) / length : 0.0;
					m_buffer[ii].m_point = m_buffer[ii - 1].m_point * ( 1.0 - ratio ) + m_buffer[ii].m_point * ratio;
					m_buffer[ii].m_weight = m_buffer[ii - 1].m_weight * ( 1.0 - ratio ) + m_buffer[ii].m_weight * ratio;
				}
			}
			const WeightedPoint& result = m_buffer[m_degree];
			return result.m_weight != 0 ? result.m_point / result.m_weight : result.m_point;
		}

		//\brief Returns the parameter of the closest point on the curve
		double findParameter( const vec3& point )
		{
			const std::vector<double> spans = getSpans();
			double closest_parameter = getBegin();
			double step = 0;
			double closest_distance = std::numeric_limits<double>::max();
			for( size_t ii = 0; ii + 1 < spans.size(); ++ii )
			{
				for( int jj = 0; jj <= NUM_TEST_INTERVALS; ++jj )
				{
					const double parameter = spans[ii] + ( spans[ii + 1] - spans[ii] ) * jj / NUM_TEST_INTERVALS;
					const double distance = ( getPoint( parameter ) - point ).length2();
					if( distance < closest_distance )
					{
						closest_distance = distance;
						closest_parameter = parameter;
						step = spans[ii + 1] - spans[ii];
					}
				}
			}

			// bisection
			for( step /= NUM_TEST_INTERVALS; step > ( getEnd() - getBegin() ) * 1e-12; step *= 0.5 )
			{
				for( const double parameter : { std::max( closest_parameter - step, getBegin() ), std::min( closest_parameter + step, getEnd() ) } )
				{
					const double distance = ( getPoint( parameter ) - point ).length2();
					if( distance < closest_distance )
					{
						closest_distance = distance;
						closest_parameter = parameter;
					}
				}
			}
			return closest_parameter;
		}

	private:
		size_t m_degree;
		std::vector<WeightedPoint> m_points;
		std::vector<double> m_knots;
		std::vector<WeightedPoint> m_buffer;
	};

	//\brief Adds the points between two parameters, where begin is lower than end
	void addPoints( BSpline& spline, double begin, double end, const GeometrySettings& settings, std::vector<vec3>& points )
	{
		points.push_back( spline.getPoint( begin ) );
		const std::vector<double> spans = spline.getSpans();
		for( size_t ii = 0; ii + 1 < spans.size(); ++ii )
		{
			const double span_begin = std::max( spans[ii], begin );
			const double span_length = std::min( spans[ii + 1], end ) - span_begin;
			if( span_length <= 0 )
			{
				continue;
			}

			// The sum of the angles between the test points is an approximation of the angle between the directions at begin and end
			vec3 previous_point = points.back();
			vec3 previous_direction;
			double length = 0;
			double angle = 0;
			for( int jj = 1; jj <= NUM_TEST_INTERVALS; ++jj )
			{
				const vec3 point = spline.getPoint( span_begin + span_length * jj / NUM_TEST_INTERVALS );
				const vec3 direction = point - previous_point;
				if( jj > 1 )
				{
					angle += std::atan2( cross( previous_direction, direction ).length(), dot( previous_direction, direction ) );
				}
				length += direction.length();
				previous_point = point;
				previous_direction = direction;
			}
			angle *= NUM_TEST_INTERVALS / ( NUM_TEST_INTERVALS - 1.0 );
			const int num_vertices_per_circle = angle > 0 ? settings.getNumVerticesPerCircleWithRadius( length / angle ) : 1;
			const int num_intervals_angle = static_cast<int>( std::ceil( angle * num_vertices_per_circle / ( 2.0 * M_PI ) - 0.01 ) );
			const int num_intervals = std::max( { num_intervals_angle, settings.getNumVerticesPerControlPoint(), 1 } );
			for( int jj = 1; jj < num_intervals; ++jj )
			{
				points.push_back( spline.getPoint( span_begin + span_length * jj / num_intervals ) );
			}
			points.push_back( previous_point );
		}
	}
}

SplineConverter::SplineConverter( const shared_ptr<GeometrySettings>& geom_settings, const shared_ptr<PointConverter>& point_converter )
	: m_geom_settings( geom_settings ), m_point_converter( point_converter )
{
}

std::vector<double> SplineConverter::getKnots( const std::vector<double>& knots, const std::vector<int>& multiplicities, size_t max_num_knots )
{
	std::vector<double> result;
	for( size_t ii = 0; ii < knots.size() && result.size() <= max_num_knots; ++ii )
	{
		const int multiplicity = ii < multiplicities.size() ? std::max( multiplicities[ii], 0 ) : 1;
		result.insert( result.end(), std::min( static_cast<size_t>( multiplicity ), max_num_knots + 1 ), knots[ii] );
	}
	return result;
}

bool SplineConverter::convertBSplineCurve( const IfcBSplineCurve& bspline_curve, std::vector<vec3>& points, const vec3* begin, const vec3* end, const double* begin_parameter, const double* end_parameter ) const
{
	std::vector<vec3> control_points;
	m_point_converter->convertIfcCartesianPointVector( bspline_curve.m_ControlPointsList, control_points );
	if( !bspline_curve.m_Degree || bspline_curve.m_Degree->m_value < 1 || control_points.size() < 2 )
	{
		return true;
	}

	const size_t degree = std::min( static_cast<size_t>( bspline_curve.m_Degree->m_value ), control_points.size() - 1 );
	std::vector<double> knots;
	if( const IfcBSplineCurveWithKnots* curve_with_knots = fastDynamicCast<const IfcBSplineCurveWithKnots>( &bspline_curve ) )
	{
		knots = getKnots( curve_with_knots->m_Knots, curve_with_knots->m_KnotMultiplicities, control_points.size() + degree + 1 );
	}
	std::vector<double> weights;
	if( const IfcRationalBSplineCurveWithKnots* rational_curve = fastDynamicCast<const IfcRationalBSplineCurveWithKnots>( &bspline_curve ) )
	{
		weights = rational_curve->m_WeightsData;
	}

	BSpline spline( control_points, weights, knots, degree );
	if( ( !begin && !begin_parameter ) || ( !end && !end_parameter ) )
	{
		addPoints( spline, spline.getBegin(), spline.getEnd(), *m_geom_settings, points );
		return true;
	}

	// In most cases, the given points are the end points of the curve
	const vec3 curve_begin = spline.getPoint( spline.getBegin() );
	const vec3 curve_end = spline.getPoint( spline.getEnd() );
	carve::geom::aabb<3> bbox( control_points.begin(), control_points.end() );
	const double tolerance = 1e-4 * ( curve_end - curve_begin ).length() + 1e-6 * bbox.extent.length() + m_geom_settings->getEpsilonMergePoints();
	const bool is_closed = ( curve_end - curve_begin ).length() <= tolerance;
	const auto get_parameter = [&]( const vec3* point, const double* parameter, const vec3& curve_point, double curve_parameter )
	{
		if( !point )
		{
			return std::max( spline.getBegin(), std::min( *parameter, spline.getEnd() ) );
		}
		return ( *point - curve_point ).length() <= tolerance ? curve_parameter : spline.findParameter( *point );
	};
	const double parameter_begin = get_parameter( begin, begin_parameter, curve_begin, spline.getBegin() );
	const double parameter_end = get_parameter( end, end_parameter, curve_end, spline.getEnd() );
	if( !( begin && end ) && parameter_begin == parameter_end )
	{
		addPoints( spline, spline.getBegin(), spline.getEnd(), *m_geom_settings, points );
		return false;
	}
	if( parameter_begin < parameter_end )
	{
		addPoints( spline, parameter_begin, parameter_end, *m_geom_settings, points );
	}
	else if( is_closed )
	{
		// The part contains the point where the curve is closed
		addPoints( spline, parameter_begin, spline.getEnd(), *m_geom_settings, points );
		if( parameter_end > spline.getBegin() )
		{
			points.pop_back();
			addPoints( spline, spline.getBegin(), parameter_end, *m_geom_settings, points );
		}
	}
	else
	{
		// wrong direction in the file
		std::vector<vec3> reversed_points;
		addPoints( spline, parameter_end, parameter_begin, *m_geom_settings, reversed_points );
		points.insert( points.end(), reversed_points.rbegin(), reversed_points.rend() );
	}
	return true;
}

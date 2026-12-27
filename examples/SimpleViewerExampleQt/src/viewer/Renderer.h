/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2026 Fabian Gerold

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#pragma once

#include <map>
#include <memory>
#include <vector>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include "SceneData.h"

/*\brief Class Renderer: draws scenes with OpenGL 3.3. The OpenGL context must be current for all functions.
  Positions are computed relative to the camera with double precision, so models far away from the origin are drawn exactly.
*/
class Renderer : protected QOpenGLFunctions_3_3_Core
{
public:
	struct Camera
	{
		vec3	m_eye;
		vec3	m_view_direction;		// length 1
		vec3	m_right_direction;		// length 1
		vec3	m_up_direction;			// length 1
		double	m_field_of_view = 0.5;	// vertical, [radians]
		int		m_width = 1;			// [pixels]
		int		m_height = 1;
	};

	struct Settings
	{
		bool	m_cull_front_faces = false;
		bool	m_cull_back_faces = true;
		bool	m_sun_light_on = false;
		bool	m_show_lines = true;		// lines of the models. Lines of other scenes are always drawn
	};

	Renderer();
	~Renderer();

	//\brief Returns false if OpenGL 3.3 is not available
	bool initialize();

	//\brief Deletes all OpenGL objects
	void release();

	/*\brief Draws the picture into the current frame buffer
	  \param[in] models Scenes with transparent surfaces and lines that can be hidden. They determine the visible range of distances
	  \param[in] others For example markers. Their batches without box are always drawn
	*/
	void draw( const std::vector<const SceneData*>& models, const std::vector<const SceneData*>& others, const Camera& camera, const Settings& settings );

private:
	struct SceneBuffers;
	struct FrustumPlane
	{
		vec3	m_normal;
		double	m_distance;
	};

	SceneBuffers& getBuffers( const SceneData& scene );
	void deleteBuffers( SceneBuffers& buffers );
	void bindScene( SceneBuffers& buffers, const SceneData& scene, const vec3& eye );
	void setFirstInstance( uint32_t first_instance );
	void drawBatches( const SceneData& scene, const Settings& settings, bool is_model );
	void drawTransparentItems( const std::vector<const SceneData*>& models, const Settings& settings, const vec3& eye, const vec3& view_direction );
	void setCulling( SceneItemType type, const Settings& settings );
	bool isInPicture( const AxisAlignedBox& box ) const;

	bool										m_is_initialized = false;
	std::unique_ptr<QOpenGLShaderProgram>		m_program;
	std::map<uint64_t, std::unique_ptr<SceneBuffers> >	m_buffers;		// key: SceneData::m_id
	std::vector<FrustumPlane>					m_visible_sides;
	vec3										m_eye;
	int											m_kind_location = -1;
};

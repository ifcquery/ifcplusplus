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

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <limits>
#include "Renderer.h"

using carve::geom::dot;

namespace
{
	// Each scene has its own buffers. The texture buffers are bound to these texture units
	enum TextureUnit { UNIT_PARTS, UNIT_STATES, UNIT_MATERIALS, UNIT_CELLS, NUM_UNITS };

	// Values of the uniform u_kind
	enum DrawKind { KIND_SURFACES = 0, KIND_LINES = 1, KIND_POINTS = 2 };

	constexpr double MIN_NEAR_FACTOR = 0.0005;		// the near plane is at least at this part of the distance of the far plane, otherwise the depth buffer is not exact enough

	const char* const VERTEX_SHADER = R"(
		#version 330 core
		layout( location = 0 ) in vec3 a_position;
		layout( location = 1 ) in vec4 a_normal;		// see SceneVertex::m_normal
		layout( location = 2 ) in uint a_part;
		layout( location = 3 ) in vec4 a_row0;			// matrix of the instance
		layout( location = 4 ) in vec4 a_row1;
		layout( location = 5 ) in vec4 a_row2;
		layout( location = 6 ) in uint a_instance_part;
		layout( location = 7 ) in uint a_cell;

		uniform mat4 u_view_projection;		// for positions relative to the camera
		uniform int u_kind;					// 0: surfaces, 1: lines, 2: points
		uniform vec2 u_pixel_size;			// in normalized device coordinates
		uniform usamplerBuffer u_parts;		// object, material
		uniform usamplerBuffer u_states;	// for each object
		uniform samplerBuffer u_materials;	// three values for each material, see SceneMaterial
		uniform samplerBuffer u_cells;		// origin relative to the camera, scale

		out vec3 v_normal;
		out float v_dash_position;			// 0 if the line is not dashed
		out float v_camera_distance;
		flat out vec4 v_ambient_shininess;
		flat out vec4 v_diffuse;
		flat out vec3 v_specular;

		const uint OBJECT_HIDDEN = 1u;
		const uint OBJECT_SELECTED = 2u;

		void main()
		{
			uvec2 part = texelFetch( u_parts, int( a_part + a_instance_part ) ).xy;
			uint state = texelFetch( u_states, int( part.x ) ).x;
			vec4 cell = texelFetch( u_cells, int( a_cell ) );
			vec4 position = vec4( a_position, 1.0 );
			vec3 cell_position = cell.w*vec3( dot( a_row0, position ), dot( a_row1, position ), dot( a_row2, position ) );
			vec3 camera_position = cell.xyz + cell_position;
			v_normal = vec3( dot( a_row0.xyz, a_normal.xyz ), dot( a_row1.xyz, a_normal.xyz ), dot( a_row2.xyz, a_normal.xyz ) );

			uint material = ( state & OBJECT_SELECTED ) != 0u ? 0u : part.y;
			v_ambient_shininess = texelFetch( u_materials, int( 3u*material ) );
			v_diffuse = texelFetch( u_materials, int( 3u*material + 1u ) );
			v_specular = texelFetch( u_materials, int( 3u*material + 2u ) ).xyz;
			float point_size = texelFetch( u_materials, int( 3u*part.y + 2u ) ).w;

			v_dash_position = u_kind == 1 ? dot( a_normal.xyz, cell_position ) : 0.0;
			if( u_kind == 1 )
			{
				camera_position *= 0.9997;		// lines are a bit closer to the camera, so that they are visible on surfaces
			}
			gl_Position = u_view_projection*vec4( camera_position, 1.0 );
			v_camera_distance = gl_Position.w;
			if( u_kind == 2 )
			{
				// each point is a square with a constant size in the picture
				gl_Position.xy += 0.5*abs( point_size )*a_normal.xy*u_pixel_size*gl_Position.w;
			}
			if( u_kind != 0 && point_size < 0.0 )
			{
				gl_Position.z = -gl_Position.w;		// in front of everything else
			}
			if( ( state & OBJECT_HIDDEN ) != 0u )
			{
				gl_Position = vec4( 2.0, 2.0, 2.0, 1.0 );		// outside of the picture
			}
		}
	)";

	const char* const FRAGMENT_SHADER = R"(
		#version 330 core
		in vec3 v_normal;
		in float v_dash_position;
		in float v_camera_distance;
		flat in vec4 v_ambient_shininess;
		flat in vec4 v_diffuse;
		flat in vec3 v_specular;

		uniform int u_kind;
		uniform vec3 u_to_camera;					// opposite of the view direction
		uniform vec3 u_to_sun;
		uniform float u_sun_light;					// 1 if it is switched on, otherwise 0
		uniform float u_pixel_size_at_distance_1;

		out vec4 fragment_color;

		vec3 getLight( vec3 normal, vec3 to_light, vec3 diffuse, vec3 specular )
		{
			float cos_angle = dot( normal, to_light );
			if( cos_angle <= 0.0 )
			{
				return vec3( 0.0 );
			}
			float cos_highlight = max( dot( normal, normalize( to_light + u_to_camera ) ), 0.00001 );
			return cos_angle*diffuse*v_diffuse.rgb + pow( cos_highlight, v_ambient_shininess.w )*specular*v_specular;
		}

		void main()
		{
			if( u_kind != 0 )
			{
				// a dash is between 2 and 4 pixels long. The length is a power of 2, so the pattern does not move if the distance to the camera changes
				float pattern_length = exp2( ceil( log2( 2.0*u_pixel_size_at_distance_1*max( v_camera_distance, 1.0e-6 ) ) ) );
				if( fract( 0.5*v_dash_position/pattern_length ) > 0.5 )
				{
					discard;
				}
				fragment_color = v_diffuse;
				return;
			}
			if( v_ambient_shininess.w < 0.0 )
			{
				fragment_color = v_diffuse;		// without lights
				return;
			}
			vec3 normal = normalize( v_normal )*( gl_FrontFacing ? 1.0 : -1.0 );
			vec3 color = vec3( 0.518, 0.521, 0.481 )*v_ambient_shininess.rgb;
			color += getLight( normal, u_to_camera, vec3( 0.8 ), vec3( 1.0 ) );
			vec3 sun_color = u_sun_light*vec3( 0.5, 0.53, 0.57 );
			color += getLight( normal, u_to_sun, sun_color, sun_color );
			fragment_color = vec4( color, v_diffuse.a );
		}
	)";

	vec3 getCenter( const AxisAlignedBox& box )
	{
		return carve::geom::VECTOR( 0.5*( box.min[0] + box.max[0] ), 0.5*( box.min[1] + box.max[1] ), 0.5*( box.min[2] + box.max[2] ) );
	}
}

//\brief OpenGL objects of a scene
struct Renderer::SceneBuffers
{
	GLuint		m_vertex_array = 0;
	GLuint		m_vertices = 0;
	GLuint		m_instances = 0;
	GLuint		m_indices = 0;
	GLuint		m_texture_buffers[NUM_UNITS] = {};
	GLuint		m_textures[NUM_UNITS] = {};
	uint64_t	m_version = 0;			// SceneData::m_version of the object states and cells
	vec3		m_cells_eye;			// position of the camera for the cells
	bool		m_is_used = false;		// in the current picture
};

Renderer::Renderer() = default;

Renderer::~Renderer() = default;

bool Renderer::initialize()
{
	if( !initializeOpenGLFunctions() )
	{
		std::cerr << "Renderer: OpenGL 3.3 is not available" << std::endl;
		return false;
	}
	m_program = std::make_unique<QOpenGLShaderProgram>();
	if( !m_program->addShaderFromSourceCode( QOpenGLShader::Vertex, VERTEX_SHADER ) || !m_program->addShaderFromSourceCode( QOpenGLShader::Fragment, FRAGMENT_SHADER ) || !m_program->link() )
	{
		std::cerr << "Renderer: " << m_program->log().toStdString() << std::endl;
		m_program.reset();
		return false;
	}
	m_program->bind();
	m_program->setUniformValue( "u_parts", static_cast<GLint>( UNIT_PARTS ) );
	m_program->setUniformValue( "u_states", static_cast<GLint>( UNIT_STATES ) );
	m_program->setUniformValue( "u_materials", static_cast<GLint>( UNIT_MATERIALS ) );
	m_program->setUniformValue( "u_cells", static_cast<GLint>( UNIT_CELLS ) );
	m_kind_location = m_program->uniformLocation( "u_kind" );
	m_program->release();
	m_is_initialized = true;
	return true;
}

void Renderer::release()
{
	for( const auto& [id, buffers] : m_buffers )
	{
		deleteBuffers( *buffers );
	}
	m_buffers.clear();
	m_program.reset();
	m_is_initialized = false;
}

Renderer::SceneBuffers& Renderer::getBuffers( const SceneData& scene )
{
	std::unique_ptr<SceneBuffers>& buffers = m_buffers[scene.m_id];
	if( buffers )
	{
		return *buffers;
	}
	buffers = std::make_unique<SceneBuffers>();
	glGenVertexArrays( 1, &buffers->m_vertex_array );
	glBindVertexArray( buffers->m_vertex_array );

	const auto create_buffer = [this]( GLenum target, const void* data, size_t size )
	{
		GLuint buffer = 0;
		glGenBuffers( 1, &buffer );
		glBindBuffer( target, buffer );
		glBufferData( target, static_cast<GLsizeiptr>( std::max<size_t>( size, 4 ) ), size > 0 ? data : nullptr, GL_STATIC_DRAW );
		return buffer;
	};
	buffers->m_vertices = create_buffer( GL_ARRAY_BUFFER, scene.m_vertices.data(), scene.m_vertices.size()*sizeof( SceneVertex ) );
	glEnableVertexAttribArray( 0 );
	glEnableVertexAttribArray( 1 );
	glEnableVertexAttribArray( 2 );
	glVertexAttribPointer( 0, 3, GL_FLOAT, GL_FALSE, sizeof( SceneVertex ), reinterpret_cast<const void*>( offsetof( SceneVertex, m_position ) ) );
	glVertexAttribPointer( 1, 4, GL_BYTE, GL_TRUE, sizeof( SceneVertex ), reinterpret_cast<const void*>( offsetof( SceneVertex, m_normal ) ) );
	glVertexAttribIPointer( 2, 1, GL_UNSIGNED_INT, sizeof( SceneVertex ), reinterpret_cast<const void*>( offsetof( SceneVertex, m_part ) ) );

	buffers->m_instances = create_buffer( GL_ARRAY_BUFFER, scene.m_instances.data(), scene.m_instances.size()*sizeof( SceneInstance ) );
	for( GLuint location = 3; location <= 7; ++location )
	{
		glEnableVertexAttribArray( location );
		glVertexAttribDivisor( location, 1 );
	}
	buffers->m_indices = create_buffer( GL_ELEMENT_ARRAY_BUFFER, scene.m_indices.data(), scene.m_indices.size()*sizeof( uint32_t ) );
	glBindVertexArray( 0 );

	// the object states and the cells are written in bindScene
	const GLenum formats[NUM_UNITS] = { GL_RG32UI, GL_R32UI, GL_RGBA32F, GL_RGBA32F };
	glGenBuffers( NUM_UNITS, buffers->m_texture_buffers );
	glGenTextures( NUM_UNITS, buffers->m_textures );
	for( int unit = 0; unit < NUM_UNITS; ++unit )
	{
		glBindBuffer( GL_TEXTURE_BUFFER, buffers->m_texture_buffers[unit] );
		if( unit == UNIT_PARTS )
		{
			glBufferData( GL_TEXTURE_BUFFER, static_cast<GLsizeiptr>( std::max<size_t>( scene.m_parts.size(), 1 )*sizeof( ScenePart ) ), scene.m_parts.empty() ? nullptr : scene.m_parts.data(), GL_STATIC_DRAW );
		}
		else if( unit == UNIT_MATERIALS )
		{
			glBufferData( GL_TEXTURE_BUFFER, static_cast<GLsizeiptr>( std::max<size_t>( scene.m_materials.size(), 1 )*sizeof( SceneMaterial ) ), scene.m_materials.empty() ? nullptr : scene.m_materials.data(), GL_STATIC_DRAW );
		}
		glBindTexture( GL_TEXTURE_BUFFER, buffers->m_textures[unit] );
		glTexBuffer( GL_TEXTURE_BUFFER, formats[unit], buffers->m_texture_buffers[unit] );
	}
	glBindBuffer( GL_TEXTURE_BUFFER, 0 );
	buffers->m_version = UINT64_MAX;
	return *buffers;
}

//\brief Binds the buffers, and writes the values that have changed
void Renderer::bindScene( SceneBuffers& buffers, const SceneData& scene, const vec3& eye )
{
	const bool is_changed = buffers.m_version != scene.m_version;
	if( is_changed )
	{
		buffers.m_version = scene.m_version;
		std::vector<uint32_t> states = scene.m_object_states;
		states.resize( std::max<size_t>( scene.m_num_objects, 1 ), 0 );
		glBindBuffer( GL_TEXTURE_BUFFER, buffers.m_texture_buffers[UNIT_STATES] );
		glBufferData( GL_TEXTURE_BUFFER, static_cast<GLsizeiptr>( states.size()*sizeof( uint32_t ) ), states.data(), GL_DYNAMIC_DRAW );
	}

	// the positions relative to the camera are computed with double precision
	if( is_changed || buffers.m_cells_eye != eye )
	{
		buffers.m_cells_eye = eye;
		std::vector<float> cells;
		for( const SceneCell& cell : scene.m_cells )
		{
			const vec3 position = cell.m_origin - eye;
			cells.insert( cells.end(), { static_cast<float>( position.x ), static_cast<float>( position.y ), static_cast<float>( position.z ), static_cast<float>( cell.m_scale ) } );
		}
		cells.resize( std::max<size_t>( cells.size(), 4 ), 0.f );
		glBindBuffer( GL_TEXTURE_BUFFER, buffers.m_texture_buffers[UNIT_CELLS] );
		glBufferData( GL_TEXTURE_BUFFER, static_cast<GLsizeiptr>( cells.size()*sizeof( float ) ), cells.data(), GL_STREAM_DRAW );
	}
	glBindBuffer( GL_TEXTURE_BUFFER, 0 );

	for( int unit = 0; unit < NUM_UNITS; ++unit )
	{
		glActiveTexture( GL_TEXTURE0 + unit );
		glBindTexture( GL_TEXTURE_BUFFER, buffers.m_textures[unit] );
	}
	glBindVertexArray( buffers.m_vertex_array );
	glBindBuffer( GL_ARRAY_BUFFER, buffers.m_instances );
	buffers.m_is_used = true;
}

//\brief OpenGL 3.3 has no parameter for the first instance, so the attributes of the instances begin there
void Renderer::setFirstInstance( uint32_t first_instance )
{
	const size_t offset = first_instance*sizeof( SceneInstance );
	for( GLuint row = 0; row < 3; ++row )
	{
		glVertexAttribPointer( 3 + row, 4, GL_FLOAT, GL_FALSE, sizeof( SceneInstance ), reinterpret_cast<const void*>( offset + row*4*sizeof( float ) ) );
	}
	glVertexAttribIPointer( 6, 1, GL_UNSIGNED_INT, sizeof( SceneInstance ), reinterpret_cast<const void*>( offset + offsetof( SceneInstance, m_part ) ) );
	glVertexAttribIPointer( 7, 1, GL_UNSIGNED_INT, sizeof( SceneInstance ), reinterpret_cast<const void*>( offset + offsetof( SceneInstance, m_cell ) ) );
}

bool Renderer::isInPicture( const AxisAlignedBox& box ) const
{
	if( box.isEmpty() )
	{
		return true;
	}
	return std::all_of( m_visible_sides.begin(), m_visible_sides.end(), [&]( const FrustumPlane& plane )
	{
		double max_distance = plane.m_distance;
		for( int axis = 0; axis < 3; ++axis )
		{
			const double normal = plane.m_normal.v[axis];
			max_distance += normal*( ( normal > 0.0 ? box.max[axis] : box.min[axis] ) - m_eye.v[axis] );
		}
		return max_distance >= 0.0;
	} );
}

void Renderer::setCulling( SceneItemType type, const Settings& settings )
{
	if( type == SceneItemType::CLOSED_SURFACE && ( settings.m_cull_front_faces || settings.m_cull_back_faces ) )
	{
		glEnable( GL_CULL_FACE );
		glCullFace( settings.m_cull_front_faces ? ( settings.m_cull_back_faces ? GL_FRONT_AND_BACK : GL_FRONT ) : GL_BACK );
	}
	else
	{
		glDisable( GL_CULL_FACE );
	}
}

void Renderer::drawBatches( const SceneData& scene, const Settings& settings, bool is_model )
{
	int current_kind = -1;
	for( const SceneBatch& batch : scene.m_batches )
	{
		const bool is_surface = batch.m_type == SceneItemType::CLOSED_SURFACE || batch.m_type == SceneItemType::OPEN_SURFACE;
		const bool is_switched_off = ( batch.m_type == SceneItemType::CLOSED_SURFACE && settings.m_cull_front_faces && settings.m_cull_back_faces )
			|| ( is_model && batch.m_type == SceneItemType::LINES && !settings.m_show_lines );
		if( batch.m_num_indices == 0 || is_switched_off || !isInPicture( batch.m_box ) )
		{
			continue;
		}
		const int kind = is_surface ? KIND_SURFACES : batch.m_type == SceneItemType::LINES ? KIND_LINES : KIND_POINTS;
		if( kind != current_kind )
		{
			current_kind = kind;
			glUniform1i( m_kind_location, kind );
			kind == KIND_SURFACES ? glDisable( GL_BLEND ) : glEnable( GL_BLEND );		// lines and points can be transparent
		}
		setCulling( batch.m_type, settings );
		setFirstInstance( batch.m_first_instance );
		glDrawElementsInstanced( kind == KIND_LINES ? GL_LINES : GL_TRIANGLES, static_cast<GLsizei>( batch.m_num_indices ), GL_UNSIGNED_INT,
			reinterpret_cast<const void*>( batch.m_first_index*sizeof( uint32_t ) ), static_cast<GLsizei>( batch.m_num_instances ) );
	}
}

//\brief Draws the transparent surfaces of all models from back to front, without changing the depth buffer
void Renderer::drawTransparentItems( const std::vector<const SceneData*>& models, const Settings& settings, const vec3& eye, const vec3& view_direction )
{
	struct VisibleItem
	{
		double				m_distance;
		const SceneData*	m_scene;
		const SceneItem*	m_item;
	};
	std::vector<VisibleItem> visible_items;
	for( const SceneData* scene : models )
	{
		for( const uint32_t index : scene->m_transparent_items )
		{
			const SceneItem& item = scene->m_items[index];
			const bool is_switched_off = item.m_type == SceneItemType::CLOSED_SURFACE && settings.m_cull_front_faces && settings.m_cull_back_faces;
			if( !is_switched_off && !( scene->getObjectState( item.m_object ) & OBJECT_HIDDEN ) && isInPicture( item.m_box ) )
			{
				visible_items.push_back( { dot( getCenter( item.m_box ) - eye, view_direction ), scene, &item } );
			}
		}
	}
	if( visible_items.empty() )
	{
		return;
	}
	std::sort( visible_items.begin(), visible_items.end(), []( const VisibleItem& a, const VisibleItem& b ) { return a.m_distance != b.m_distance ? a.m_distance > b.m_distance : a.m_item < b.m_item; } );

	glUniform1i( m_kind_location, KIND_SURFACES );
	glEnable( GL_BLEND );
	glDepthMask( GL_FALSE );
	const SceneData* current_scene = nullptr;
	for( const VisibleItem& visible_item : visible_items )
	{
		if( visible_item.m_scene != current_scene )
		{
			current_scene = visible_item.m_scene;
			bindScene( getBuffers( *current_scene ), *current_scene, eye );
		}
		const SceneItem& item = *visible_item.m_item;
		setCulling( item.m_type, settings );
		setFirstInstance( item.m_instance );
		glDrawElementsInstanced( GL_TRIANGLES, static_cast<GLsizei>( item.m_num_indices ), GL_UNSIGNED_INT, reinterpret_cast<const void*>( item.m_first_index*sizeof( uint32_t ) ), 1 );
	}
	glDepthMask( GL_TRUE );
}

void Renderer::draw( const std::vector<const SceneData*>& models, const std::vector<const SceneData*>& others, const Camera& camera, const Settings& settings )
{
	glClearColor( 0.92f, 0.93f, 0.94f, 1.f );
	glClearDepth( 1.0 );
	glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
	if( !m_is_initialized )
	{
		return;
	}

	// the range of distances contains all models. The coordinate axes can be longer, see GL_DEPTH_CLAMP below
	const vec3& eye = camera.m_eye;
	const vec3& view = camera.m_view_direction;
	double near_distance = std::numeric_limits<double>::max();
	double far_distance = 0.0;
	for( const SceneData* scene : models )
	{
		const AxisAlignedBox box = scene->getBox();
		if( box.isEmpty() )
		{
			continue;
		}
		double min_distance = 0.0;
		double max_distance = 0.0;
		for( int axis = 0; axis < 3; ++axis )
		{
			const double direction = view.v[axis];
			min_distance += direction*( ( direction > 0.0 ? box.min[axis] : box.max[axis] ) - eye.v[axis] );
			max_distance += direction*( ( direction > 0.0 ? box.max[axis] : box.min[axis] ) - eye.v[axis] );
		}
		near_distance = std::min( near_distance, min_distance );
		far_distance = std::max( far_distance, max_distance );
	}
	if( far_distance <= 0.0 )
	{
		near_distance = 0.1;
		far_distance = 1000.0;
	}
	far_distance *= 1.01;
	near_distance = std::clamp( 0.99*near_distance, MIN_NEAR_FACTOR*far_distance, far_distance );

	// matrix for positions relative to the camera, column by column
	const double tan_vertical = std::tan( 0.5*camera.m_field_of_view );
	const double tan_horizontal = tan_vertical*camera.m_width/std::max( camera.m_height, 1 );
	const double depth_factor = ( far_distance + near_distance )/( near_distance - far_distance );
	const double depth_offset = 2.0*far_distance*near_distance/( near_distance - far_distance );
	float matrix[16] = {};
	for( int axis = 0; axis < 3; ++axis )
	{
		matrix[4*axis] = static_cast<float>( camera.m_right_direction.v[axis]/tan_horizontal );
		matrix[4*axis + 1] = static_cast<float>( camera.m_up_direction.v[axis]/tan_vertical );
		matrix[4*axis + 2] = static_cast<float>( -view.v[axis]*depth_factor );
		matrix[4*axis + 3] = static_cast<float>( view.v[axis] );
	}
	matrix[14] = static_cast<float>( depth_offset );

	m_eye = eye;
	m_visible_sides = { { view, -near_distance } };
	for( const double sign : { 1.0, -1.0 } )
	{
		m_visible_sides.push_back( { view*tan_horizontal + camera.m_right_direction*sign, 0.0 } );
		m_visible_sides.push_back( { view*tan_vertical + camera.m_up_direction*sign, 0.0 } );
	}

	const vec3 to_sun = carve::geom::VECTOR( 0.3, -0.5, 0.8 ).normalized();
	m_program->bind();
	glUniformMatrix4fv( m_program->uniformLocation( "u_view_projection" ), 1, GL_FALSE, matrix );
	m_program->setUniformValue( "u_to_camera", static_cast<float>( -view.x ), static_cast<float>( -view.y ), static_cast<float>( -view.z ) );
	m_program->setUniformValue( "u_to_sun", static_cast<float>( to_sun.x ), static_cast<float>( to_sun.y ), static_cast<float>( to_sun.z ) );
	m_program->setUniformValue( "u_sun_light", settings.m_sun_light_on ? 1.f : 0.f );
	m_program->setUniformValue( "u_pixel_size", 2.f/std::max( camera.m_width, 1 ), 2.f/std::max( camera.m_height, 1 ) );
	m_program->setUniformValue( "u_pixel_size_at_distance_1", static_cast<float>( 2.0*tan_vertical/std::max( camera.m_height, 1 ) ) );

	glEnable( GL_DEPTH_TEST );
	glDepthFunc( GL_LEQUAL );
	glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
	for( auto& [id, buffers] : m_buffers )
	{
		buffers->m_is_used = false;
	}
	for( const std::vector<const SceneData*>* scenes : { &models, &others } )
	{
		// the markers are not cut off by the near and far plane, their depth is limited to the range instead
		scenes == &others ? glEnable( GL_DEPTH_CLAMP ) : glDisable( GL_DEPTH_CLAMP );
		for( const SceneData* scene : *scenes )
		{
			bindScene( getBuffers( *scene ), *scene, eye );
			drawBatches( *scene, settings, scenes == &models );
		}
	}
	glDisable( GL_DEPTH_CLAMP );
	drawTransparentItems( models, settings, eye, view );
	glBindVertexArray( 0 );
	glDisable( GL_BLEND );
	glDisable( GL_CULL_FACE );
	m_program->release();

	// the scenes that are not drawn any more are deleted
	for( auto it = m_buffers.begin(); it != m_buffers.end(); )
	{
		if( it->second->m_is_used )
		{
			++it;
			continue;
		}
		deleteBuffers( *it->second );
		it = m_buffers.erase( it );
	}
}

void Renderer::deleteBuffers( SceneBuffers& buffers )
{
	glDeleteVertexArrays( 1, &buffers.m_vertex_array );
	const GLuint gl_buffers[3] = { buffers.m_vertices, buffers.m_instances, buffers.m_indices };
	glDeleteBuffers( 3, gl_buffers );
	glDeleteBuffers( NUM_UNITS, buffers.m_texture_buffers );
	glDeleteTextures( NUM_UNITS, buffers.m_textures );
}

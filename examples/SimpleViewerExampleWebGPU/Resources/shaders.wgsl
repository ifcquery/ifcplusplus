// The structures have the same memory layout as in SceneData.h and Renderer.cpp

struct Frame
{
	view_projection: mat4x4f,		// for positions relative to the camera
	to_camera: vec3f,				// opposite of the view direction
	sun_light: f32,					// 1 if it is switched on, otherwise 0
	pixel_size: vec2f,				// in normalized device coordinates
	pixel_size_at_distance_1: f32,	// in the model
}

struct Material
{
	ambient: vec3f,
	shininess: f32,
	diffuse: vec4f,
	specular: vec3f,
	point_size: f32,
}

@group( 0 ) @binding( 0 ) var<uniform> frame: Frame;
@group( 0 ) @binding( 1 ) var<storage, read> cells: array<vec4f>;			// origin relative to the camera, scale
@group( 0 ) @binding( 2 ) var<storage, read> parts: array<vec2u>;			// object, material
@group( 0 ) @binding( 3 ) var<storage, read> object_states: array<u32>;
@group( 0 ) @binding( 4 ) var<storage, read> materials: array<Material>;

const OBJECT_HIDDEN = 1u;
const OBJECT_SELECTED = 2u;
const SELECTED_MATERIAL = 0u;

struct VertexInput
{
	@location( 0 ) position: vec3f,
	@location( 1 ) normal: vec4f,
	@location( 2 ) part: u32,
	@location( 3 ) matrix_row_0: vec4f,
	@location( 4 ) matrix_row_1: vec4f,
	@location( 5 ) matrix_row_2: vec4f,
	@location( 6 ) instance_part: u32,
	@location( 7 ) cell: u32,
}

struct VertexOutput
{
	@builtin( position ) position: vec4f,
	@location( 0 ) normal: vec3f,
	@location( 1 ) @interpolate( flat ) material: u32,
	@location( 2 ) dash_position: f32,		// always 0 if the line is not dashed
}

fn transformVertex( vertex: VertexInput ) -> VertexOutput
{
	let part = parts[vertex.part + vertex.instance_part];
	let state = object_states[part.x];
	let cell = cells[vertex.cell];
	let position = vec4f( vertex.position, 1.0 );
	let cell_position = cell.w*vec3f( dot( vertex.matrix_row_0, position ), dot( vertex.matrix_row_1, position ), dot( vertex.matrix_row_2, position ) );

	var result: VertexOutput;
	result.position = frame.view_projection*vec4f( cell.xyz + cell_position, 1.0 );
	if( ( state & OBJECT_HIDDEN ) != 0u )
	{
		result.position = vec4f( 2.0, 2.0, 2.0, 1.0 );		// outside of the picture
	}
	result.normal = vec3f( dot( vertex.matrix_row_0.xyz, vertex.normal.xyz ), dot( vertex.matrix_row_1.xyz, vertex.normal.xyz ), dot( vertex.matrix_row_2.xyz, vertex.normal.xyz ) );
	result.material = select( part.y, SELECTED_MATERIAL, ( state & OBJECT_SELECTED ) != 0u );
	result.dash_position = vertex.normal.x*( cell_position.x + cell_position.y + cell_position.z );
	return result;
}

@vertex
fn vertexMain( vertex: VertexInput ) -> VertexOutput
{
	return transformVertex( vertex );
}

// Lines are drawn 0.03 % closer to the camera, so that they are visible on surfaces
@vertex
fn vertexLine( vertex: VertexInput ) -> VertexOutput
{
	var result = transformVertex( vertex );
	result.position.z *= 1.0003;
	return result;
}

// Each point is a square with a constant size in the picture
@vertex
fn vertexPoint( vertex: VertexInput ) -> VertexOutput
{
	var result = transformVertex( vertex );
	let part = parts[vertex.part + vertex.instance_part];
	let size = materials[part.y].point_size;
	if( size < 0.0 )
	{
		result.position.z = result.position.w;		// depth 1 is the nearest one
	}
	result.position += vec4f( 0.5*abs( size )*vertex.normal.xy*frame.pixel_size*result.position.w, 0.0, 0.0 );
	return result;
}

// Same formulas as OpenGL with the settings of SimpleViewerExampleQt
fn getLight( material: Material, normal: vec3f, to_light: vec3f, diffuse: vec3f, specular: vec3f ) -> vec3f
{
	let cos_angle = dot( normal, to_light );
	if( cos_angle <= 0.0 )
	{
		return vec3f( 0.0 );
	}
	let cos_highlight = max( dot( normal, normalize( to_light + frame.to_camera ) ), 0.00001 );
	return cos_angle*diffuse*material.diffuse.rgb + pow( cos_highlight, material.shininess )*specular*material.specular;
}

@fragment
fn fragmentSurface( input: VertexOutput, @builtin( front_facing ) is_front: bool ) -> @location( 0 ) vec4f
{
	let material = materials[input.material];
	if( material.shininess < 0.0 )
	{
		return material.diffuse;
	}
	let normal = normalize( input.normal )*select( -1.0, 1.0, is_front );
	var color = vec3f( 0.518, 0.521, 0.481 )*material.ambient;
	color += getLight( material, normal, frame.to_camera, vec3f( 0.8 ), vec3f( 1.0 ) );
	let sun_color = frame.sun_light*vec3f( 0.5, 0.53, 0.57 );
	color += getLight( material, normal, normalize( vec3f( 0.3, -0.5, 0.8 ) ), sun_color, sun_color );
	return vec4f( color, material.diffuse.a );
}

// Lines and points
@fragment
fn fragmentUnlit( input: VertexOutput ) -> @location( 0 ) vec4f
{
	// a dash is between 2 and 4 pixels long. The length is a power of 2, so that the dashes do not move if the distance to the camera changes
	let distance_to_camera = 1.0/input.position.w;
	let dash_length = exp2( ceil( log2( 2.0*frame.pixel_size_at_distance_1*distance_to_camera ) ) );
	if( fract( 0.5*input.dash_position/dash_length ) > 0.5 )
	{
		discard;
	}
	return materials[input.material].diffuse;
}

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
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <webgpu/wgpu.h>
#endif
#include "Renderer.h"

namespace
{
	constexpr uint32_t NUM_SAMPLES = 4;
	constexpr WGPUTextureFormat DEPTH_FORMAT = WGPUTextureFormat_Depth32Float;
	constexpr double NEAR_PLANE = 0.01;		// [m]. There is no far plane, the depth values are exact enough for all distances

	// same memory layout as in shaders.wgsl
	struct FrameUniforms
	{
		float m_view_projection[16];
		float m_to_camera[3];
		float m_sun_light;
		float m_pixel_size[2];
		float m_pixel_size_at_distance_1;
		float m_unused;
	};
	static_assert( sizeof( SceneVertex ) == 20 && sizeof( SceneInstance ) == 56 && sizeof( ScenePart ) == 8 && sizeof( SceneMaterial ) == 48, "must be the same as in shaders.wgsl" );

	std::string toString( const WGPUStringView& text )
	{
		return !text.data ? std::string() : text.length == WGPU_STRLEN ? std::string( text.data ) : std::string( text.data, text.length );
	}

	WGPUStringView toStringView( const std::string& text )
	{
		return { text.data(), text.size() };
	}

	//\brief Result of functions that don't return it immediately
	template<typename T>
	struct AsyncResult
	{
		bool		m_is_finished = false;
		T			m_object = nullptr;
		std::string	m_message;

		template<typename Status>
		static void callback( Status /*status*/, T object, WGPUStringView message, void* userdata, void* )
		{
			AsyncResult& result = *static_cast<AsyncResult*>( userdata );
			result.m_is_finished = true;
			result.m_object = object;
			result.m_message = toString( message );
		}

		void wait( WGPUInstance instance ) const
		{
			while( !m_is_finished )
			{
				wgpuInstanceProcessEvents( instance );
			}
		}
	};

	double dot( const vec3& a, const vec3& b ) { return carve::geom::dot( a, b ); }

	WGPUInstance createInstance()
	{
		WGPUInstanceDescriptor descriptor = WGPU_INSTANCE_DESCRIPTOR_INIT;
#ifdef _WIN32
		// by default, Vulkan and OpenGL are also initialized, this takes more than half a second
		WGPUInstanceExtras extras = {};
		extras.chain.sType = static_cast<WGPUSType>( WGPUSType_InstanceExtras );
		extras.backends = WGPUInstanceBackend_DX12;
		descriptor.nextInChain = &extras.chain;
#endif
		return wgpuCreateInstance( &descriptor );
	}
}

Renderer::Renderer( const std::string& shader_code, void* window ) : m_instance( createInstance() )
{
	if( !m_instance )
	{
		throw std::runtime_error( "WebGPU is not available" );
	}
	if( window )
	{
		createSurface( window );
	}
	requestAdapter();
	requestDevice();
	createPipelines( shader_code );
	m_frame_buffer = createBuffer( WGPUBufferUsage_Uniform, nullptr, sizeof( FrameUniforms ) );
	throwOnError();
}

Renderer::~Renderer() = default;

void Renderer::createSurface( [[maybe_unused]] void* window )
{
#ifdef _WIN32
	WGPUSurfaceSourceWindowsHWND source = WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
	source.hinstance = GetModuleHandle( nullptr );
	source.hwnd = window;
	WGPUSurfaceDescriptor descriptor = WGPU_SURFACE_DESCRIPTOR_INIT;
	descriptor.nextInChain = &source.chain;
	m_surface.reset( wgpuInstanceCreateSurface( m_instance.get(), &descriptor ) );
#endif
	if( !m_surface )
	{
		throw std::runtime_error( "WebGPU can't draw into this window" );
	}
}

void Renderer::requestAdapter()
{
	WGPURequestAdapterOptions options = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
	options.powerPreference = WGPUPowerPreference_HighPerformance;
	options.compatibleSurface = m_surface.get();
	AsyncResult<WGPUAdapter> result;
	WGPURequestAdapterCallbackInfo callback = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
	callback.mode = WGPUCallbackMode_AllowProcessEvents;
	callback.callback = AsyncResult<WGPUAdapter>::callback<WGPURequestAdapterStatus>;
	callback.userdata1 = &result;
	wgpuInstanceRequestAdapter( m_instance.get(), &options, callback );
	result.wait( m_instance.get() );
	m_adapter.reset( result.m_object );
	if( !m_adapter )
	{
		throw std::runtime_error( "No graphics card for WebGPU found. " + result.m_message );
	}

	WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
	wgpuAdapterGetInfo( m_adapter.get(), &info );
	m_adapter_name = toString( info.device ) + ( info.backendType == WGPUBackendType_Vulkan ? " (Vulkan)" : info.backendType == WGPUBackendType_D3D12 ? " (Direct3D 12)" : "" );
	wgpuAdapterInfoFreeMembers( info );

	if( m_surface )
	{
		// the colors are the same as in the textures, without conversion to sRGB
		WGPUSurfaceCapabilities capabilities = WGPU_SURFACE_CAPABILITIES_INIT;
		wgpuSurfaceGetCapabilities( m_surface.get(), m_adapter.get(), &capabilities );
		const std::vector<WGPUTextureFormat> formats( capabilities.formats, capabilities.formats + capabilities.formatCount );
		wgpuSurfaceCapabilitiesFreeMembers( capabilities );
		if( std::find( formats.begin(), formats.end(), m_texture_format ) == formats.end() )
		{
			m_texture_format = WGPUTextureFormat_RGBA8Unorm;
			if( std::find( formats.begin(), formats.end(), m_texture_format ) == formats.end() )
			{
				throw std::runtime_error( "The graphics card can't draw into this window" );
			}
		}
	}
}

void Renderer::requestDevice()
{
	wgpuAdapterGetLimits( m_adapter.get(), &m_limits );		// by default, the maximum size of a buffer is only 256 MB
	m_limits.nextInChain = nullptr;
	WGPUDeviceDescriptor descriptor = WGPU_DEVICE_DESCRIPTOR_INIT;
	descriptor.requiredLimits = &m_limits;
	descriptor.deviceLostCallbackInfo.mode = WGPUCallbackMode_AllowSpontaneous;
	descriptor.deviceLostCallbackInfo.callback = []( const WGPUDevice*, WGPUDeviceLostReason reason, WGPUStringView, void* userdata, void* )
	{
		if( reason != WGPUDeviceLostReason_Destroyed )
		{
			static_cast<Renderer*>( userdata )->m_is_device_lost = true;
		}
	};
	descriptor.deviceLostCallbackInfo.userdata1 = this;
	descriptor.uncapturedErrorCallbackInfo.callback = []( const WGPUDevice*, WGPUErrorType, WGPUStringView message, void* userdata, void* )
	{
		static_cast<Renderer*>( userdata )->m_error = toString( message );
	};
	descriptor.uncapturedErrorCallbackInfo.userdata1 = this;

	AsyncResult<WGPUDevice> result;
	WGPURequestDeviceCallbackInfo callback = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
	callback.mode = WGPUCallbackMode_AllowProcessEvents;
	callback.callback = AsyncResult<WGPUDevice>::callback<WGPURequestDeviceStatus>;
	callback.userdata1 = &result;
	wgpuAdapterRequestDevice( m_adapter.get(), &descriptor, callback );
	result.wait( m_instance.get() );
	m_device.reset( result.m_object );
	if( !m_device )
	{
		throw std::runtime_error( "The graphics card can't be used with WebGPU. " + result.m_message );
	}
	m_queue.reset( wgpuDeviceGetQueue( m_device.get() ) );
}

void Renderer::createPipelines( const std::string& shader_code )
{
	WGPUShaderSourceWGSL shader_source = WGPU_SHADER_SOURCE_WGSL_INIT;
	shader_source.code = toStringView( shader_code );
	WGPUShaderModuleDescriptor shader_descriptor = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
	shader_descriptor.nextInChain = &shader_source.chain;
	const WebGpuPointer<WGPUShaderModule, wgpuShaderModuleRelease> shader( wgpuDeviceCreateShaderModule( m_device.get(), &shader_descriptor ) );
	throwOnError();

	// frame, cells, parts, object states, materials
	std::array<WGPUBindGroupLayoutEntry, 5> layout_entries;
	for( uint32_t ii = 0; ii < layout_entries.size(); ++ii )
	{
		layout_entries[ii] = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
		layout_entries[ii].binding = ii;
		layout_entries[ii].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
		layout_entries[ii].buffer.type = ii == 0 ? WGPUBufferBindingType_Uniform : WGPUBufferBindingType_ReadOnlyStorage;
	}
	WGPUBindGroupLayoutDescriptor group_layout_descriptor = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
	group_layout_descriptor.entryCount = layout_entries.size();
	group_layout_descriptor.entries = layout_entries.data();
	m_bind_group_layout.reset( wgpuDeviceCreateBindGroupLayout( m_device.get(), &group_layout_descriptor ) );
	const WGPUBindGroupLayout group_layout = m_bind_group_layout.get();
	WGPUPipelineLayoutDescriptor layout_descriptor = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
	layout_descriptor.bindGroupLayoutCount = 1;
	layout_descriptor.bindGroupLayouts = &group_layout;
	const WebGpuPointer<WGPUPipelineLayout, wgpuPipelineLayoutRelease> layout( wgpuDeviceCreatePipelineLayout( m_device.get(), &layout_descriptor ) );

	const auto createAttribute = []( WGPUVertexFormat format, uint64_t offset, uint32_t location )
	{
		WGPUVertexAttribute attribute = WGPU_VERTEX_ATTRIBUTE_INIT;
		attribute.format = format;
		attribute.offset = offset;
		attribute.shaderLocation = location;
		return attribute;
	};
	const WGPUVertexAttribute vertex_attributes[] = {
		createAttribute( WGPUVertexFormat_Float32x3, offsetof( SceneVertex, m_position ), 0 ),
		createAttribute( WGPUVertexFormat_Snorm8x4, offsetof( SceneVertex, m_normal ), 1 ),
		createAttribute( WGPUVertexFormat_Uint32, offsetof( SceneVertex, m_part ), 2 ) };
	const WGPUVertexAttribute instance_attributes[] = {
		createAttribute( WGPUVertexFormat_Float32x4, 0, 3 ),
		createAttribute( WGPUVertexFormat_Float32x4, 16, 4 ),
		createAttribute( WGPUVertexFormat_Float32x4, 32, 5 ),
		createAttribute( WGPUVertexFormat_Uint32, offsetof( SceneInstance, m_part ), 6 ),
		createAttribute( WGPUVertexFormat_Uint32, offsetof( SceneInstance, m_cell ), 7 ) };
	WGPUVertexBufferLayout buffer_layouts[2] = { WGPU_VERTEX_BUFFER_LAYOUT_INIT, WGPU_VERTEX_BUFFER_LAYOUT_INIT };
	buffer_layouts[0].stepMode = WGPUVertexStepMode_Vertex;
	buffer_layouts[0].arrayStride = sizeof( SceneVertex );
	buffer_layouts[0].attributeCount = std::size( vertex_attributes );
	buffer_layouts[0].attributes = vertex_attributes;
	buffer_layouts[1].stepMode = WGPUVertexStepMode_Instance;
	buffer_layouts[1].arrayStride = sizeof( SceneInstance );
	buffer_layouts[1].attributeCount = std::size( instance_attributes );
	buffer_layouts[1].attributes = instance_attributes;

	const auto createPipeline = [&]( const char* vertex_function, const char* fragment_function, WGPUPrimitiveTopology topology, WGPUCullMode cull_mode, bool write_depth )
	{
		// selected objects and the coordinate axes are slightly transparent, also if they are not drawn as transparent surfaces
		WGPUBlendState blend = WGPU_BLEND_STATE_INIT;
		blend.color = { WGPUBlendOperation_Add, WGPUBlendFactor_SrcAlpha, WGPUBlendFactor_OneMinusSrcAlpha };
		blend.alpha = { WGPUBlendOperation_Add, WGPUBlendFactor_One, WGPUBlendFactor_OneMinusSrcAlpha };
		WGPUColorTargetState color_target = WGPU_COLOR_TARGET_STATE_INIT;
		color_target.format = m_texture_format;
		color_target.blend = &blend;
		WGPUFragmentState fragment = WGPU_FRAGMENT_STATE_INIT;
		fragment.module = shader.get();
		fragment.entryPoint = { fragment_function, WGPU_STRLEN };
		fragment.targetCount = 1;
		fragment.targets = &color_target;
		WGPUDepthStencilState depth = WGPU_DEPTH_STENCIL_STATE_INIT;
		depth.format = DEPTH_FORMAT;
		depth.depthWriteEnabled = write_depth ? WGPUOptionalBool_True : WGPUOptionalBool_False;
		depth.depthCompare = WGPUCompareFunction_Greater;		// depth 1 is the near plane, 0 is infinitely far away

		WGPURenderPipelineDescriptor descriptor = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
		descriptor.layout = layout.get();
		descriptor.vertex.module = shader.get();
		descriptor.vertex.entryPoint = { vertex_function, WGPU_STRLEN };
		descriptor.vertex.bufferCount = std::size( buffer_layouts );
		descriptor.vertex.buffers = buffer_layouts;
		descriptor.primitive.topology = topology;
		descriptor.primitive.frontFace = WGPUFrontFace_CCW;
		descriptor.primitive.cullMode = cull_mode;
		descriptor.depthStencil = &depth;
		descriptor.multisample.count = NUM_SAMPLES;
		descriptor.fragment = &fragment;
		return WebGpuPipeline( wgpuDeviceCreateRenderPipeline( m_device.get(), &descriptor ) );
	};
	const WGPUCullMode cull_modes[NUM_CULL_MODES] = { WGPUCullMode_None, WGPUCullMode_Front, WGPUCullMode_Back };
	for( int ii = 0; ii < NUM_CULL_MODES; ++ii )
	{
		m_pipelines_opaque[ii] = createPipeline( "vertexMain", "fragmentSurface", WGPUPrimitiveTopology_TriangleList, cull_modes[ii], true );
		m_pipelines_transparent[ii] = createPipeline( "vertexMain", "fragmentSurface", WGPUPrimitiveTopology_TriangleList, cull_modes[ii], false );
	}
	m_pipeline_lines = createPipeline( "vertexLine", "fragmentUnlit", WGPUPrimitiveTopology_LineList, WGPUCullMode_None, true );
	m_pipeline_points = createPipeline( "vertexPoint", "fragmentUnlit", WGPUPrimitiveTopology_TriangleList, WGPUCullMode_None, true );
	throwOnError();
}

//\param[in] data Can be null
WebGpuBuffer Renderer::createBuffer( WGPUBufferUsage usage, const void* data, uint64_t size )
{
	const uint64_t max_size = usage & WGPUBufferUsage_Storage ? std::min( m_limits.maxBufferSize, m_limits.maxStorageBufferBindingSize ) : m_limits.maxBufferSize;
	if( size > max_size )
	{
		throw std::runtime_error( "The model is too big for the graphics card: " + std::to_string( size >> 20 ) + " MB are necessary for a part of the data, but only " + std::to_string( max_size >> 20 ) + " MB are possible" );
	}
	WGPUBufferDescriptor descriptor = WGPU_BUFFER_DESCRIPTOR_INIT;
	descriptor.usage = usage | WGPUBufferUsage_CopyDst;
	descriptor.size = std::max<uint64_t>( size, 64 );		// empty buffers are not allowed
	WebGpuBuffer buffer( wgpuDeviceCreateBuffer( m_device.get(), &descriptor ) );
	throwOnError();

	// the data is copied in several steps, so that only a small part of it is in the memory twice
	const uint64_t max_step = 32 << 20;
	for( uint64_t begin = 0; data && begin < size; begin += max_step )
	{
		wgpuQueueWriteBuffer( m_queue.get(), buffer.get(), begin, static_cast<const char*>( data ) + begin, std::min( size - begin, max_step ) );
		wgpuQueueSubmit( m_queue.get(), 0, nullptr );
		wgpuInstanceProcessEvents( m_instance.get() );
	}
	throwOnError();
	return buffer;
}

void Renderer::throwOnError()
{
	if( !m_error.empty() )
	{
		const std::string message = std::move( m_error );
		m_error.clear();
		throw std::runtime_error( "WebGPU: " + message );
	}
}

void Renderer::setScene( Layer layer_type, const SceneData* scene )
{
	LayerData& layer = m_layers[layer_type];
	layer = LayerData();
	wgpuInstanceProcessEvents( m_instance.get() );		// deletes the buffers of the previous scene
	if( !scene || scene->m_indices.empty() )
	{
		return;
	}

	const auto createBufferFor = [this]( WGPUBufferUsage usage, const auto& values ) { return createBuffer( usage, values.data(), values.size()*sizeof( values[0] ) ); };
	LayerData new_layer;
	new_layer.m_scene = scene;
	new_layer.m_vertices = createBufferFor( WGPUBufferUsage_Vertex, scene->m_vertices );
	new_layer.m_indices = createBufferFor( WGPUBufferUsage_Index, scene->m_indices );
	new_layer.m_instances = createBufferFor( WGPUBufferUsage_Vertex, scene->m_instances );
	new_layer.m_cells = createBuffer( WGPUBufferUsage_Storage, nullptr, scene->m_cells.size()*4*sizeof( float ) );
	new_layer.m_parts = createBufferFor( WGPUBufferUsage_Storage, scene->m_parts );
	new_layer.m_object_states = createBufferFor( WGPUBufferUsage_Storage, std::vector<uint32_t>( scene->m_num_objects, 0 ) );
	new_layer.m_materials = createBufferFor( WGPUBufferUsage_Storage, scene->m_materials );

	const WGPUBuffer buffers[] = { m_frame_buffer.get(), new_layer.m_cells.get(), new_layer.m_parts.get(), new_layer.m_object_states.get(), new_layer.m_materials.get() };
	std::array<WGPUBindGroupEntry, std::size( buffers )> entries;
	for( uint32_t ii = 0; ii < entries.size(); ++ii )
	{
		entries[ii] = WGPU_BIND_GROUP_ENTRY_INIT;
		entries[ii].binding = ii;
		entries[ii].buffer = buffers[ii];
		entries[ii].size = wgpuBufferGetSize( buffers[ii] );
	}
	WGPUBindGroupDescriptor descriptor = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
	descriptor.layout = m_bind_group_layout.get();
	descriptor.entryCount = entries.size();
	descriptor.entries = entries.data();
	new_layer.m_bind_group.reset( wgpuDeviceCreateBindGroup( m_device.get(), &descriptor ) );
	throwOnError();
	layer = std::move( new_layer );
}

void Renderer::setObjectStates( Layer layer_type, const std::vector<uint32_t>& states )
{
	const LayerData& layer = m_layers[layer_type];
	if( layer.m_scene && !states.empty() )
	{
		wgpuQueueWriteBuffer( m_queue.get(), layer.m_object_states.get(), 0, states.data(), states.size()*sizeof( uint32_t ) );
	}
}

void Renderer::configureSurface( uint32_t width, uint32_t height )
{
	WGPUSurfaceConfiguration configuration = WGPU_SURFACE_CONFIGURATION_INIT;
	configuration.device = m_device.get();
	configuration.format = m_texture_format;
	configuration.usage = WGPUTextureUsage_RenderAttachment;
	configuration.width = width;
	configuration.height = height;
	configuration.presentMode = WGPUPresentMode_Fifo;
	wgpuSurfaceConfigure( m_surface.get(), &configuration );
	m_surface_width = width;
	m_surface_height = height;
	throwOnError();
}

bool Renderer::drawToWindow( const CameraView& camera, const RenderSettings& settings, uint32_t width, uint32_t height )
{
	if( width != m_surface_width || height != m_surface_height )
	{
		configureSurface( width, height );
	}
	WGPUSurfaceTexture surface_texture = WGPU_SURFACE_TEXTURE_INIT;
	wgpuSurfaceGetCurrentTexture( m_surface.get(), &surface_texture );
	const WebGpuTexture texture( surface_texture.texture );
	if( surface_texture.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal && surface_texture.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal )
	{
		m_surface_width = 0;		// configure it again next time
		throwOnError();
		return false;
	}

	const WebGpuTextureView view( wgpuTextureCreateView( texture.get(), nullptr ) );
	draw( camera, settings, view.get(), width, height );
	wgpuSurfacePresent( m_surface.get() );
	wgpuInstanceProcessEvents( m_instance.get() );
	throwOnError();
	return true;
}

void Renderer::createRenderTargets( uint32_t width, uint32_t height )
{
	if( width == m_target_width && height == m_target_height )
	{
		return;
	}
	const auto createView = [&]( WGPUTextureFormat format )
	{
		WGPUTextureDescriptor descriptor = WGPU_TEXTURE_DESCRIPTOR_INIT;
		descriptor.usage = WGPUTextureUsage_RenderAttachment;
		descriptor.size = { width, height, 1 };
		descriptor.format = format;
		descriptor.sampleCount = NUM_SAMPLES;
		const WebGpuTexture texture( wgpuDeviceCreateTexture( m_device.get(), &descriptor ) );
		throwOnError();
		return WebGpuTextureView( wgpuTextureCreateView( texture.get(), nullptr ) );
	};
	m_color_view.reset();
	m_depth_view.reset();
	m_color_view = createView( m_texture_format );
	m_depth_view = createView( DEPTH_FORMAT );
	m_target_width = width;
	m_target_height = height;
}

void Renderer::draw( const CameraView& camera, const RenderSettings& settings, WGPUTextureView target, uint32_t width, uint32_t height )
{
	createRenderTargets( width, height );

	// matrix for positions relative to the camera. The values are stored column by column
	const double tan_vertical = std::tan( 0.5*camera.m_field_of_view );
	const double tan_horizontal = tan_vertical*width/height;
	FrameUniforms frame = {};
	for( int axis = 0; axis < 3; ++axis )
	{
		frame.m_view_projection[4*axis] = static_cast<float>( camera.m_right_direction.v[axis]/tan_horizontal );
		frame.m_view_projection[4*axis + 1] = static_cast<float>( camera.m_up_direction.v[axis]/tan_vertical );
		frame.m_view_projection[4*axis + 3] = static_cast<float>( camera.m_view_direction.v[axis] );
		frame.m_to_camera[axis] = static_cast<float>( -camera.m_view_direction.v[axis] );
	}
	frame.m_view_projection[14] = static_cast<float>( NEAR_PLANE );		// depth = NEAR_PLANE/distance
	frame.m_sun_light = settings.m_sun_light_on ? 1.f : 0.f;
	frame.m_pixel_size[0] = 2.f/width;
	frame.m_pixel_size[1] = 2.f/height;
	frame.m_pixel_size_at_distance_1 = static_cast<float>( 2.0*tan_vertical/height );
	wgpuQueueWriteBuffer( m_queue.get(), m_frame_buffer.get(), 0, &frame, sizeof( frame ) );

	m_eye = camera.m_eye;
	m_frustum_planes = { camera.m_view_direction, camera.m_view_direction*tan_horizontal + camera.m_right_direction, camera.m_view_direction*tan_horizontal - camera.m_right_direction,
		camera.m_view_direction*tan_vertical + camera.m_up_direction, camera.m_view_direction*tan_vertical - camera.m_up_direction };

	WGPURenderPassColorAttachment color_attachment = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
	color_attachment.view = m_color_view.get();
	color_attachment.resolveTarget = target;
	color_attachment.loadOp = WGPULoadOp_Clear;
	color_attachment.storeOp = WGPUStoreOp_Discard;
	color_attachment.clearValue = { 0.92, 0.93, 0.94, 1.0 };
	WGPURenderPassDepthStencilAttachment depth_attachment = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
	depth_attachment.view = m_depth_view.get();
	depth_attachment.depthLoadOp = WGPULoadOp_Clear;
	depth_attachment.depthStoreOp = WGPUStoreOp_Discard;
	depth_attachment.depthClearValue = 0.f;
	WGPURenderPassDescriptor pass_descriptor = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
	pass_descriptor.colorAttachmentCount = 1;
	pass_descriptor.colorAttachments = &color_attachment;
	pass_descriptor.depthStencilAttachment = &depth_attachment;

	const WebGpuPointer<WGPUCommandEncoder, wgpuCommandEncoderRelease> encoder( wgpuDeviceCreateCommandEncoder( m_device.get(), nullptr ) );
	{
		const WebGpuPointer<WGPURenderPassEncoder, wgpuRenderPassEncoderRelease> pass( wgpuCommandEncoderBeginRenderPass( encoder.get(), &pass_descriptor ) );
		for( const LayerData& layer : m_layers )
		{
			if( layer.m_scene )
			{
				updateLayer( layer, camera );
				drawBatches( pass.get(), layer, settings );
			}
		}
		for( const LayerData& layer : m_layers )
		{
			if( layer.m_scene && !layer.m_scene->m_transparent_items.empty() )
			{
				drawTransparentItems( pass.get(), layer, camera, settings );
			}
		}
		wgpuRenderPassEncoderEnd( pass.get() );
	}
	const WebGpuPointer<WGPUCommandBuffer, wgpuCommandBufferRelease> commands( wgpuCommandEncoderFinish( encoder.get(), nullptr ) );
	throwOnError();
	const WGPUCommandBuffer command_buffer = commands.get();
	wgpuQueueSubmit( m_queue.get(), 1, &command_buffer );
	throwOnError();
}

//\brief The positions relative to the camera are computed with double precision
void Renderer::updateLayer( const LayerData& layer, const CameraView& camera )
{
	std::vector<float> cells;
	for( const SceneCell& cell : layer.m_scene->m_cells )
	{
		const vec3 position = cell.m_origin - camera.m_eye;
		for( const double value : { position.x, position.y, position.z, cell.m_scale } )
		{
			cells.push_back( static_cast<float>( value ) );
		}
	}
	wgpuQueueWriteBuffer( m_queue.get(), layer.m_cells.get(), 0, cells.data(), cells.size()*sizeof( float ) );
}

bool Renderer::isInPicture( const AxisAlignedBox& box ) const
{
	return std::all_of( m_frustum_planes.begin(), m_frustum_planes.end(), [&]( const vec3& normal )
	{
		double max_distance = 0.0;
		for( int axis = 0; axis < 3; ++axis )
		{
			max_distance += normal.v[axis]*( ( normal.v[axis] > 0.0 ? box.max[axis] : box.min[axis] ) - m_eye.v[axis] );
		}
		return max_distance >= 0.0;
	} );
}

void Renderer::drawBatches( WGPURenderPassEncoder pass, const LayerData& layer, const RenderSettings& settings )
{
	wgpuRenderPassEncoderSetBindGroup( pass, 0, layer.m_bind_group.get(), 0, nullptr );
	wgpuRenderPassEncoderSetVertexBuffer( pass, 0, layer.m_vertices.get(), 0, WGPU_WHOLE_SIZE );
	wgpuRenderPassEncoderSetVertexBuffer( pass, 1, layer.m_instances.get(), 0, WGPU_WHOLE_SIZE );
	wgpuRenderPassEncoderSetIndexBuffer( pass, layer.m_indices.get(), WGPUIndexFormat_Uint32, 0, WGPU_WHOLE_SIZE );

	const bool is_model = &layer == &m_layers[MODEL_LAYER];
	const bool cull_all = settings.m_cull_front_faces && settings.m_cull_back_faces;
	WGPURenderPipeline current_pipeline = nullptr;
	for( const SceneBatch& batch : layer.m_scene->m_batches )
	{
		WGPURenderPipeline pipeline = m_pipelines_opaque[CULL_NONE].get();
		if( batch.m_type == SceneItemType::CLOSED_SURFACE )
		{
			pipeline = m_pipelines_opaque[settings.m_cull_front_faces ? CULL_FRONT : settings.m_cull_back_faces ? CULL_BACK : CULL_NONE].get();
		}
		else if( batch.m_type != SceneItemType::OPEN_SURFACE )
		{
			pipeline = batch.m_type == SceneItemType::LINES ? m_pipeline_lines.get() : m_pipeline_points.get();
		}
		const bool is_switched_off = ( batch.m_type == SceneItemType::CLOSED_SURFACE && cull_all ) || ( batch.m_type == SceneItemType::LINES && is_model && !settings.m_show_curves );
		if( is_switched_off || ( is_model && !isInPicture( batch.m_box ) ) )
		{
			continue;
		}
		if( pipeline != current_pipeline )
		{
			wgpuRenderPassEncoderSetPipeline( pass, pipeline );
			current_pipeline = pipeline;
		}
		wgpuRenderPassEncoderDrawIndexed( pass, batch.m_num_indices, batch.m_num_instances, batch.m_first_index, 0, batch.m_first_instance );
	}
}

//\brief Draws the surfaces from back to front
void Renderer::drawTransparentItems( WGPURenderPassEncoder pass, const LayerData& layer, const CameraView& camera, const RenderSettings& settings )
{
	const std::vector<SceneItem>& items = layer.m_scene->m_items;
	const bool cull_all = settings.m_cull_front_faces && settings.m_cull_back_faces;
	std::vector<std::pair<double, const SceneItem*> > visible_items;
	for( const uint32_t index : layer.m_scene->m_transparent_items )
	{
		const SceneItem& item = items[index];
		if( isInPicture( item.m_box ) && !( cull_all && item.m_type == SceneItemType::CLOSED_SURFACE ) )
		{
			const vec3 box_min = carve::geom::VECTOR( item.m_box.min[0], item.m_box.min[1], item.m_box.min[2] );
			const vec3 box_max = carve::geom::VECTOR( item.m_box.max[0], item.m_box.max[1], item.m_box.max[2] );
			visible_items.emplace_back( dot( ( box_min + box_max )*0.5 - camera.m_eye, camera.m_view_direction ), &item );
		}
	}
	std::sort( visible_items.begin(), visible_items.end(), []( const auto& a, const auto& b ) { return a.first != b.first ? a.first > b.first : a.second < b.second; } );

	wgpuRenderPassEncoderSetBindGroup( pass, 0, layer.m_bind_group.get(), 0, nullptr );
	wgpuRenderPassEncoderSetVertexBuffer( pass, 0, layer.m_vertices.get(), 0, WGPU_WHOLE_SIZE );
	wgpuRenderPassEncoderSetVertexBuffer( pass, 1, layer.m_instances.get(), 0, WGPU_WHOLE_SIZE );
	wgpuRenderPassEncoderSetIndexBuffer( pass, layer.m_indices.get(), WGPUIndexFormat_Uint32, 0, WGPU_WHOLE_SIZE );
	const WGPURenderPipeline pipeline_closed = m_pipelines_transparent[settings.m_cull_front_faces ? CULL_FRONT : settings.m_cull_back_faces ? CULL_BACK : CULL_NONE].get();
	WGPURenderPipeline current_pipeline = nullptr;
	for( const auto& [distance, item] : visible_items )
	{
		const WGPURenderPipeline pipeline = item->m_type == SceneItemType::CLOSED_SURFACE ? pipeline_closed : m_pipelines_transparent[CULL_NONE].get();
		if( pipeline != current_pipeline )
		{
			wgpuRenderPassEncoderSetPipeline( pass, pipeline );
			current_pipeline = pipeline;
		}
		wgpuRenderPassEncoderDrawIndexed( pass, item->m_num_indices, 1, item->m_first_index, 0, item->m_instance );
	}
}

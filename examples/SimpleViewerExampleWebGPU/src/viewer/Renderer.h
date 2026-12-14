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

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <webgpu/webgpu.h>
#include "SceneData.h"

//\brief Objects of WebGPU are released automatically
template<auto release>
struct WebGpuDeleter
{
	template<typename T>
	void operator()( T* object ) const { release( object ); }
};
template<typename T, auto release>
using WebGpuPointer = std::unique_ptr<std::remove_pointer_t<T>, WebGpuDeleter<release> >;

using WebGpuBuffer = WebGpuPointer<WGPUBuffer, wgpuBufferRelease>;
using WebGpuPipeline = WebGpuPointer<WGPURenderPipeline, wgpuRenderPipelineRelease>;
using WebGpuTexture = WebGpuPointer<WGPUTexture, wgpuTextureRelease>;
using WebGpuTextureView = WebGpuPointer<WGPUTextureView, wgpuTextureViewRelease>;

//\brief Position of the camera. The direction vectors have the length 1
struct CameraView
{
	vec3	m_eye;
	vec3	m_view_direction;
	vec3	m_right_direction;
	vec3	m_up_direction;
	double	m_field_of_view = 0.0;		// vertical [rad]
};

struct RenderSettings
{
	bool	m_cull_front_faces = false;
	bool	m_cull_back_faces = true;
	bool	m_sun_light_on = false;
	bool	m_show_curves = true;
};

/*\brief Class Renderer: draws scenes with WebGPU. All functions throw a std::runtime_error if there is a problem with WebGPU or with the graphics card.
  Only the function createSurface depends on the operating system.
*/
class Renderer
{
public:
	enum Layer { MODEL_LAYER, MARKER_LAYER, NUM_LAYERS };
	enum ObjectState : uint32_t { OBJECT_HIDDEN = 1, OBJECT_SELECTED = 2 };		// see shaders.wgsl

	/*
	  \param[in] shader_code Content of shaders.wgsl
	  \param[in] window Handle of the window for drawToWindow (HWND). Can be null
	*/
	Renderer( const std::string& shader_code, void* window );
	~Renderer();
	Renderer( const Renderer& ) = delete;
	Renderer& operator=( const Renderer& ) = delete;

	//\brief Copies a scene to the memory of the graphics card, all its objects are visible. The scene must exist as long as it is drawn. It can be null
	void setScene( Layer layer, const SceneData* scene );

	//\param[in] states Combination of ObjectState values for each object of the scene
	void setObjectStates( Layer layer, const std::vector<uint32_t>& states );

	//\brief Returns false if the window can't be used at the moment, for example because it is being resized
	bool drawToWindow( const CameraView& camera, const RenderSettings& settings, uint32_t width, uint32_t height );

	//\brief Draws into a texture with the format getTextureFormat()
	void draw( const CameraView& camera, const RenderSettings& settings, WGPUTextureView target, uint32_t width, uint32_t height );

	//\brief true if the graphics card can't be used any more, for example after an update of the graphics driver. A new Renderer is necessary in this case
	bool isDeviceLost() const { return m_is_device_lost; }

	WGPUDevice getDevice() const { return m_device.get(); }
	WGPUTextureFormat getTextureFormat() const { return m_texture_format; }

	//\brief Name of the graphics card, and of the interface that is used for it
	const std::string& getAdapterName() const { return m_adapter_name; }

private:
	struct LayerData
	{
		const SceneData*	m_scene = nullptr;
		WebGpuBuffer		m_vertices;
		WebGpuBuffer		m_indices;
		WebGpuBuffer		m_instances;
		WebGpuBuffer		m_cells;
		WebGpuBuffer		m_parts;
		WebGpuBuffer		m_object_states;
		WebGpuBuffer		m_materials;
		WebGpuPointer<WGPUBindGroup, wgpuBindGroupRelease>	m_bind_group;
	};
	enum CullMode { CULL_NONE, CULL_FRONT, CULL_BACK, NUM_CULL_MODES };

	void createSurface( void* window );
	void requestAdapter();
	void requestDevice();
	void createPipelines( const std::string& shader_code );
	WebGpuBuffer createBuffer( WGPUBufferUsage usage, const void* data, uint64_t size );
	void createRenderTargets( uint32_t width, uint32_t height );
	void configureSurface( uint32_t width, uint32_t height );
	void updateLayer( const LayerData& layer, const CameraView& camera );
	void drawBatches( WGPURenderPassEncoder pass, const LayerData& layer, const RenderSettings& settings );
	void drawTransparentItems( WGPURenderPassEncoder pass, const LayerData& layer, const CameraView& camera, const RenderSettings& settings );
	bool isInPicture( const AxisAlignedBox& box ) const;
	void throwOnError();

	std::string													m_error;			// message of the last error
	bool														m_is_device_lost = false;
	WebGpuPointer<WGPUInstance, wgpuInstanceRelease>			m_instance;
	WebGpuPointer<WGPUSurface, wgpuSurfaceRelease>				m_surface;
	WebGpuPointer<WGPUAdapter, wgpuAdapterRelease>				m_adapter;
	WebGpuPointer<WGPUDevice, wgpuDeviceRelease>				m_device;
	WebGpuPointer<WGPUQueue, wgpuQueueRelease>					m_queue;
	std::string													m_adapter_name;
	WGPULimits													m_limits = WGPU_LIMITS_INIT;
	WGPUTextureFormat											m_texture_format = WGPUTextureFormat_BGRA8Unorm;

	WebGpuPointer<WGPUBindGroupLayout, wgpuBindGroupLayoutRelease>	m_bind_group_layout;
	std::array<WebGpuPipeline, NUM_CULL_MODES>					m_pipelines_opaque;
	std::array<WebGpuPipeline, NUM_CULL_MODES>					m_pipelines_transparent;
	WebGpuPipeline												m_pipeline_lines;
	WebGpuPipeline												m_pipeline_points;

	WebGpuBuffer												m_frame_buffer;
	std::array<LayerData, NUM_LAYERS>							m_layers;
	WebGpuTextureView											m_color_view;		// with several samples for each pixel
	WebGpuTextureView											m_depth_view;
	uint32_t													m_target_width = 0;
	uint32_t													m_target_height = 0;
	uint32_t													m_surface_width = 0;
	uint32_t													m_surface_height = 0;
	vec3														m_eye;
	std::array<vec3, 5>											m_frustum_planes;	// planes through the camera, the normal vectors point to the visible side
};

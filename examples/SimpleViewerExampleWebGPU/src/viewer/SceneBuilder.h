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

#include <vector>
#include <ifcpp/geometry/GeometryInputData.h>
#include <ifcpp/model/StatusCallback.h>
#include "SceneData.h"

/*\brief Class SceneBuilder: creates the 3D scene from the geometry of a GeometryConverter. It does not depend on Qt or WebGPU.
  Small meshes are combined, so that a model with many objects can be drawn fast. Bigger meshes that are used several times are stored only once.
*/
class SceneBuilder : public StatusCallback
{
public:
	/*
	  \param[in] product_shapes Geometry of the objects, the index is the number of the object. Elements can be null
	  \param[out] scene
	  \return false if it is canceled
	*/
	bool createScene( const std::vector<shared_ptr<ProductShapeData> >& product_shapes, SceneData& scene );
};

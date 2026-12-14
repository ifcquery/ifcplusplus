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

#pragma once

#include <shared_mutex>
#include <unordered_map>
#include <ifcpp/model/BasicTypes.h>
#include <ifcpp/model/GlobalDefines.h>
#include <ifcpp/model/StatusCallback.h>
#include "ProfileConverter.h"

/// \brief ProfileCache: converts profiles, and stores the result if a profile is used several times. getProfile can be called by several threads at the same time
class IFCQUERY_EXPORT ProfileCache : public StatusCallback
{
public:
	using ProfileLoops = ProfileConverter::ProfileLoops;

	explicit ProfileCache(const shared_ptr<CurveConverter>& curveConverter);

	/// Returns the parts of a profile with their boundaries, see ProfileConverter. The result is empty if the profile is not valid
	shared_ptr<const std::vector<ProfileLoops> > getProfile(const shared_ptr<IFC4X3::IfcProfileDef>& profile);
	void clearProfileCache();

private:
	ProfileConverter m_profile_converter;
	std::unordered_map<shared_ptr<IFC4X3::IfcProfileDef>, shared_ptr<const std::vector<ProfileLoops> > > m_profiles;
	std::shared_mutex m_mutex_profiles;
};

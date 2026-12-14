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

#include "ProfileCache.h"

using namespace IFC4X3;

ProfileCache::ProfileCache(const shared_ptr<CurveConverter>& curveConverter) : m_profile_converter(curveConverter)
{
	m_profile_converter.setMessageTarget(this);
}

void ProfileCache::clearProfileCache()
{
	const std::unique_lock<std::shared_mutex> lock(m_mutex_profiles);
	m_profiles.clear();
}

shared_ptr<const std::vector<ProfileCache::ProfileLoops> > ProfileCache::getProfile(const shared_ptr<IfcProfileDef>& profile)
{
	// one reference is in the model, and one in the solid. Most profiles are used by only one solid
	const bool isShared = profile.use_count() > 2;
	if (isShared)
	{
		const std::shared_lock<std::shared_mutex> lock(m_mutex_profiles);
		const auto it = m_profiles.find(profile);
		if (it != m_profiles.end())
		{
			return it->second;
		}
	}

	const shared_ptr<std::vector<ProfileLoops> > parts = std::make_shared<std::vector<ProfileLoops> >();
	m_profile_converter.convertIfcProfileDef(profile, *parts);
	if (!isShared)
	{
		return parts;
	}
	const std::unique_lock<std::shared_mutex> lock(m_mutex_profiles);
	return m_profiles.emplace(profile, parts).first->second;
}

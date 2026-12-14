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

#include <memory>
#include <string>
#include <string_view>

/*\class MappedFile
  \brief Read-only access to the content of a file. The operating system loads the parts of the file that are accessed, so
  no memory needs to be allocated for the content. Only files on network drives, and files that can not be mapped, are read into a buffer.
  As long as this object exists, the file must not be shortened by another program. Windows prevents this, on Linux it would end the program.
*/
class MappedFile
{
public:
	//\param[in] path Path in UTF-8, or in the encoding of the operating system
	explicit MappedFile( const std::string& path );
	~MappedFile();
	MappedFile( const MappedFile& ) = delete;
	MappedFile& operator=( const MappedFile& ) = delete;

	bool isOpen() const { return m_is_open; }

	//\brief The content can be accessed as long as this object exists
	std::string_view content() const { return m_content; }

private:
	bool m_is_open = false;
	std::string_view m_content;
	std::unique_ptr<char[]> m_buffer;		// content of a file that is not mapped
};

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
#include <cstdint>
#include "MappedFile.h"

#ifdef _WIN32

#include <filesystem>
#include <system_error>
#include "ReaderUtil.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

static HANDLE openFile( const std::wstring& path )
{
	return CreateFileW( path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr );
}

//\brief If the connection to a network drive is lost, access to a mapped file terminates the program
static bool isRemoteFile( HANDLE file )
{
	FILE_REMOTE_PROTOCOL_INFO info;
	return GetFileInformationByHandleEx( file, FileRemoteProtocolInfo, &info, sizeof( info ) ) != 0;
}

static std::unique_ptr<char[]> readFile( HANDLE file, size_t size )
{
	std::unique_ptr<char[]> buffer( new char[size] );
	for( size_t pos = 0; pos < size; )
	{
		const DWORD block_size = static_cast<DWORD>( std::min<size_t>( size - pos, 1 << 26 ) );
		DWORD num_read = 0;
		if( !ReadFile( file, buffer.get() + pos, block_size, &num_read, nullptr ) || num_read == 0 )
		{
			return nullptr;
		}
		pos += num_read;
	}
	return buffer;
}

MappedFile::MappedFile( const std::string& path )
{
	HANDLE file = openFile( string2wstring( path ) );
	if( file == INVALID_HANDLE_VALUE )
	{
		try
		{
			// std::filesystem::path expects the current code page
			file = openFile( std::filesystem::path( path ).wstring() );
		}
		catch( const std::system_error& )
		{
			// the path is not valid in the current code page
		}
	}
	if( file == INVALID_HANDLE_VALUE )
	{
		return;
	}

	LARGE_INTEGER file_size;
	if( GetFileSizeEx( file, &file_size ) )
	{
		const size_t size = static_cast<size_t>( file_size.QuadPart );
		const char* address = nullptr;
		if( size > 0 && !isRemoteFile( file ) )
		{
			if( HANDLE mapping = CreateFileMappingW( file, nullptr, PAGE_READONLY, 0, 0, nullptr ) )
			{
				address = static_cast<const char*>( MapViewOfFile( mapping, FILE_MAP_READ, 0, 0, 0 ) );
				CloseHandle( mapping );
			}
		}
		if( !address )
		{
			m_buffer = readFile( file, size );
			address = m_buffer.get();
		}
		if( address )
		{
			m_content = std::string_view( address, size );
			m_is_open = true;
		}
	}
	CloseHandle( file );
}

MappedFile::~MappedFile()
{
	if( !m_buffer && !m_content.empty() )
	{
		UnmapViewOfFile( m_content.data() );
	}
}

#else

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#ifdef __linux__
#include <sys/vfs.h>
#endif
#include <unistd.h>

//\brief If the connection to a network drive is lost, access to a mapped file terminates the program
static bool isRemoteFile( [[maybe_unused]] int file )
{
#ifdef __linux__
	struct statfs info;
	if( fstatfs( file, &info ) == 0 )
	{
		switch( static_cast<uint32_t>( info.f_type ) )
		{
		case 0x00006969:	// NFS
		case 0x0000517B:	// SMB
		case 0x00C36400:	// CEPH
		case 0x01021997:	// 9P
		case 0x65735546:	// FUSE, for example sshfs
		case 0xFE534D42:	// SMB2
		case 0xFF534D42:	// CIFS
			return true;
		}
	}
#endif
	return false;
}

static std::unique_ptr<char[]> readFile( int file, size_t size )
{
	std::unique_ptr<char[]> buffer( new char[size] );
	for( size_t pos = 0; pos < size; )
	{
		const ssize_t num_read = read( file, buffer.get() + pos, std::min<size_t>( size - pos, 1 << 26 ) );
		if( num_read <= 0 )
		{
			return nullptr;
		}
		pos += num_read;
	}
	return buffer;
}

MappedFile::MappedFile( const std::string& path )
{
	const int file = open( path.c_str(), O_RDONLY );
	if( file < 0 )
	{
		return;
	}

	struct stat file_info;
	if( fstat( file, &file_info ) == 0 && S_ISREG( file_info.st_mode ) )
	{
		const size_t size = static_cast<size_t>( file_info.st_size );
		const void* address = size > 0 && !isRemoteFile( file ) ? mmap( nullptr, size, PROT_READ, MAP_PRIVATE, file, 0 ) : MAP_FAILED;
		if( address == MAP_FAILED )
		{
			// empty file, network drive, or a file system that does not support mapping
			m_buffer = readFile( file, size );
			address = m_buffer.get();
		}
		if( address )
		{
			m_content = std::string_view( static_cast<const char*>( address ), size );
			m_is_open = true;
		}
	}
	close( file );
}

MappedFile::~MappedFile()
{
	if( !m_buffer && !m_content.empty() )
	{
		munmap( const_cast<char*>( m_content.data() ), m_content.size() );
	}
}

#endif

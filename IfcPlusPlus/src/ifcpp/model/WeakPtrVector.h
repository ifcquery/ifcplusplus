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

#include <cstddef>
#include <cstdint>
#include <new>
#include <utility>
#include <vector>
#include "ifcpp/model/BasicTypes.h"

/*\class WeakPtrVector
  \brief List of weak pointers for the inverse attributes of the entities, with the same usage as std::vector<weak_ptr<T> >.
  Most entities have several inverse attributes and most of them are empty. An empty list needs 8 bytes instead of 24, because
  the size is stored in the same memory block as the elements.
*/
template<typename T>
class WeakPtrVector
{
public:
	using value_type = weak_ptr<T>;
	using size_type = size_t;
	using iterator = value_type*;
	using const_iterator = const value_type*;

	WeakPtrVector() = default;
	WeakPtrVector( const WeakPtrVector& other ) { append( other.begin(), other.end() ); }
	WeakPtrVector( WeakPtrVector&& other ) noexcept : m_block( other.m_block ) { other.m_block = nullptr; }
	WeakPtrVector( const std::vector<value_type>& other ) { append( other.data(), other.data() + other.size() ); }
	~WeakPtrVector()
	{
		clear();
		::operator delete( m_block );
	}

	WeakPtrVector& operator=( WeakPtrVector other ) noexcept
	{
		swap( other );
		return *this;
	}

	operator std::vector<value_type>() const { return std::vector<value_type>( begin(), end() ); }

	iterator begin() { return elements( m_block ); }
	iterator end() { return begin() + size(); }
	const_iterator begin() const { return elements( m_block ); }
	const_iterator end() const { return begin() + size(); }

	size_t size() const { return m_block ? m_block->m_size : 0; }
	size_t capacity() const { return m_block ? m_block->m_capacity : 0; }
	bool empty() const { return size() == 0; }

	value_type& operator[]( size_t ii ) { return begin()[ii]; }
	const value_type& operator[]( size_t ii ) const { return begin()[ii]; }
	value_type& front() { return *begin(); }
	const value_type& front() const { return *begin(); }
	value_type& back() { return *( end() - 1 ); }
	const value_type& back() const { return *( end() - 1 ); }

	void push_back( const value_type& value ) { emplace_back( value ); }
	void push_back( value_type&& value ) { emplace_back( std::move( value ) ); }

	template<typename... Args>
	value_type& emplace_back( Args&&... args )
	{
		// args can refer to an element of this list, so create the new element before the memory is moved
		value_type value( std::forward<Args>( args )... );
		if( size() == capacity() )
		{
			reserve( empty() ? 1 : 2*size() );
		}
		value_type* element = new( end() ) value_type( std::move( value ) );
		++m_block->m_size;
		return *element;
	}

	iterator erase( const_iterator first, const_iterator last )
	{
		iterator target = begin() + ( first - begin() );
		if( first != last )
		{
			iterator position = target;
			for( iterator source = begin() + ( last - begin() ); source != end(); ++source, ++position )
			{
				*position = std::move( *source );
			}
			destroyFrom( position );
		}
		return target;
	}
	iterator erase( const_iterator position ) { return erase( position, position + 1 ); }

	void clear()
	{
		if( m_block )
		{
			destroyFrom( begin() );
		}
	}

	void reserve( size_t num_elements )
	{
		if( num_elements <= capacity() )
		{
			return;
		}
		Block* block = static_cast<Block*>( ::operator new( sizeof( Block ) + num_elements*sizeof( value_type ) ) );
		block->m_size = static_cast<uint32_t>( size() );
		block->m_capacity = static_cast<uint32_t>( num_elements );
		value_type* target = elements( block );
		for( value_type& element : *this )
		{
			new( target ) value_type( std::move( element ) );
			element.~value_type();
			++target;
		}
		::operator delete( m_block );
		m_block = block;
	}

	void swap( WeakPtrVector& other ) noexcept { std::swap( m_block, other.m_block ); }

private:
	// header of the memory block, followed by the elements
	struct Block
	{
		uint32_t m_size;
		uint32_t m_capacity;
	};
	static_assert( sizeof( Block ) % alignof( value_type ) == 0, "elements behind the header need to be aligned" );

	static value_type* elements( Block* block ) { return block ? reinterpret_cast<value_type*>( block + 1 ) : nullptr; }

	void append( const_iterator first, const_iterator last )
	{
		reserve( last - first );
		for( ; first != last; ++first )
		{
			emplace_back( *first );
		}
	}

	void destroyFrom( iterator first )
	{
		for( iterator it = first; it != end(); ++it )
		{
			it->~value_type();
		}
		m_block->m_size = static_cast<uint32_t>( first - begin() );
	}

	Block* m_block = nullptr;
};

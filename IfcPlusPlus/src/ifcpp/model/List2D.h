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
#include <initializer_list>
#include <vector>

//\brief One row of a List2D. It only points to the numbers in the list, so it is cheap to copy.
template<typename T>
class List2DRow
{
public:
	List2DRow( T* row_begin, size_t row_size ) : m_begin( row_begin ), m_size( row_size ) {}
	size_t size() const { return m_size; }
	bool empty() const { return m_size == 0; }
	T& operator[]( size_t column ) const { return m_begin[column]; }
	T& front() const { return m_begin[0]; }
	T& back() const { return m_begin[m_size - 1]; }
	T* begin() const { return m_begin; }
	T* end() const { return m_begin + m_size; }

private:
	T* m_begin;
	size_t m_size;
};

/*\class List2D
  \brief Two-dimensional list of numbers, for example the points of IfcCartesianPointList3D or the triangles of IfcTriangulatedFaceSet.
  All numbers are stored in one block of memory, without a separate allocation for each row. The begin of the rows is only stored if
  the rows have different lengths.
*/
template<typename T>
class List2D
{
public:
	template<typename List, typename Row>
	class RowIterator
	{
	public:
		RowIterator( List* list, size_t row ) : m_list( list ), m_row( row ) {}
		Row operator*() const { return ( *m_list )[m_row]; }
		RowIterator& operator++() { ++m_row; return *this; }
		bool operator!=( const RowIterator& other ) const { return m_row != other.m_row; }

	private:
		List* m_list;
		size_t m_row;
	};
	using iterator = RowIterator<List2D, List2DRow<T> >;
	using const_iterator = RowIterator<const List2D, List2DRow<const T> >;

	List2D() = default;
	List2D( std::initializer_list<std::initializer_list<T> > rows )
	{
		for( const std::initializer_list<T>& row : rows )
		{
			push_back( row );
		}
	}

	//\brief number of rows
	size_t size() const { return m_num_rows; }
	bool empty() const { return m_num_rows == 0; }

	List2DRow<T> operator[]( size_t row ) { return List2DRow<T>( m_values.data() + rowBegin( row ), rowBegin( row + 1 ) - rowBegin( row ) ); }
	List2DRow<const T> operator[]( size_t row ) const { return List2DRow<const T>( m_values.data() + rowBegin( row ), rowBegin( row + 1 ) - rowBegin( row ) ); }
	iterator begin() { return iterator( this, 0 ); }
	iterator end() { return iterator( this, m_num_rows ); }
	const_iterator begin() const { return const_iterator( this, 0 ); }
	const_iterator end() const { return const_iterator( this, m_num_rows ); }

	//\brief append a complete row, for example std::vector<T>
	template<typename Row>
	void push_back( const Row& row )
	{
		m_values.insert( m_values.end(), row.begin(), row.end() );
		endRow();
	}
	void push_back( std::initializer_list<T> row )
	{
		m_values.insert( m_values.end(), row.begin(), row.end() );
		endRow();
	}

	//\brief append a single number to the current row, which needs to be finished with endRow()
	void addValue( T value ) { m_values.push_back( value ); }
	void endRow()
	{
		const size_t row_length = m_values.size() - rowBegin( m_num_rows );
		if( m_num_rows == 0 )
		{
			m_row_length = row_length;
		}
		else if( m_row_begin.empty() && row_length != m_row_length )
		{
			// first row with a different length
			for( size_t row = 0; row <= m_num_rows; ++row )
			{
				m_row_begin.push_back( static_cast<uint32_t>( row*m_row_length ) );
			}
		}
		++m_num_rows;
		if( !m_row_begin.empty() )
		{
			m_row_begin.push_back( static_cast<uint32_t>( m_values.size() ) );
		}
	}

	void reserve( size_t num_values ) { m_values.reserve( num_values ); }

	void clear()
	{
		m_values.clear();
		m_row_begin.clear();
		m_num_rows = 0;
		m_row_length = 0;
	}

	//\brief all numbers, row by row
	const std::vector<T>& values() const { return m_values; }

private:
	size_t rowBegin( size_t row ) const { return m_row_begin.empty() ? row*m_row_length : m_row_begin[row]; }

	std::vector<T> m_values;
	std::vector<uint32_t> m_row_begin;	// begin of each row and end of the last one, empty if all rows have the same length
	size_t m_num_rows = 0;
	size_t m_row_length = 0;
};

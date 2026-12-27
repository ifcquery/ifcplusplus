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

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>
#include "ParallelLoop.h"

/*\class IdMap
  \brief Map with integer ids as keys, for example for the entities of a model. It has the same usage as std::unordered_map<int, T>.
  The elements are stored in blocks, in the order in which they have been inserted. Compared to one memory allocation for each element,
  this is faster and needs less memory, and the order of the elements does not depend on a hash function. A new element takes the place
  of a removed one, if there is one. As in std::unordered_map, references to elements stay valid if other elements are inserted or removed.
*/
template<typename T>
class IdMap
{
public:
	using key_type = int;
	using mapped_type = T;
	using value_type = std::pair<const int, T>;
	using size_type = size_t;

	template<typename Map, typename Element>
	class Iterator
	{
	public:
		using iterator_category = std::forward_iterator_tag;
		using value_type = std::pair<const int, T>;
		using difference_type = ptrdiff_t;
		using pointer = Element*;
		using reference = Element&;

		Iterator() = default;
		Iterator( Map* map, size_t position ) : m_map( map ), m_position( position ) { skipRemovedElements(); }

		//\brief conversion from iterator to const_iterator
		template<typename OtherMap, typename OtherElement, typename = std::enable_if_t<std::is_convertible<OtherMap*, Map*>::value> >
		Iterator( const Iterator<OtherMap, OtherElement>& other ) : m_map( other.m_map ), m_position( other.m_position ) {}

		reference operator*() const { return *m_map->element( m_position ); }
		pointer operator->() const { return m_map->element( m_position ); }
		Iterator& operator++()
		{
			++m_position;
			skipRemovedElements();
			return *this;
		}
		Iterator operator++( int )
		{
			Iterator copy( *this );
			++( *this );
			return copy;
		}

		template<typename OtherMap, typename OtherElement>
		bool operator==( const Iterator<OtherMap, OtherElement>& other ) const { return m_position == other.m_position; }
		template<typename OtherMap, typename OtherElement>
		bool operator!=( const Iterator<OtherMap, OtherElement>& other ) const { return m_position != other.m_position; }

	private:
		template<typename OtherMap, typename OtherElement>
		friend class Iterator;
		friend class IdMap;

		void skipRemovedElements()
		{
			while( m_position < m_map->m_num_positions && m_map->element( m_position )->first == REMOVED_ID )
			{
				const size_t block = m_position/BLOCK_SIZE;
				const bool is_empty_block = m_map->m_blocks[block]->m_num_elements == 0;
				m_position = is_empty_block ? ( std::min )( ( block + 1 )*BLOCK_SIZE, m_map->m_num_positions ) : m_position + 1;
			}
		}

		Map* m_map = nullptr;
		size_t m_position = 0;
	};
	using iterator = Iterator<IdMap, value_type>;
	using const_iterator = Iterator<const IdMap, const value_type>;

	IdMap() = default;
	IdMap( const IdMap& other ) { insert( other.begin(), other.end() ); }
	IdMap( IdMap&& other ) noexcept { swap( other ); }
	~IdMap() { clear(); }

	IdMap& operator=( IdMap other ) noexcept
	{
		swap( other );
		return *this;
	}

	iterator begin() { return iterator( this, 0 ); }
	iterator end() { return iterator( this, m_num_positions ); }
	const_iterator begin() const { return const_iterator( this, 0 ); }
	const_iterator end() const { return const_iterator( this, m_num_positions ); }

	// The elements are stored in buckets of neighbouring elements, which can be processed in different threads
	size_t bucket_count() const { return ( m_num_positions + BLOCK_SIZE - 1 )/BLOCK_SIZE; }
	iterator begin( size_t bucket ) { return iterator( this, bucket < bucket_count() ? bucket*BLOCK_SIZE : m_num_positions ); }
	iterator end( size_t bucket ) { return begin( bucket + 1 ); }
	const_iterator begin( size_t bucket ) const { return const_iterator( this, bucket < bucket_count() ? bucket*BLOCK_SIZE : m_num_positions ); }
	const_iterator end( size_t bucket ) const { return begin( bucket + 1 ); }

	size_t size() const { return m_num_positions - m_removed_positions.size(); }
	bool empty() const { return size() == 0; }

	iterator find( int id )
	{
		const uint32_t position = findPosition( id );
		return position == EMPTY ? end() : iterator( this, position );
	}
	const_iterator find( int id ) const
	{
		const uint32_t position = findPosition( id );
		return position == EMPTY ? end() : const_iterator( this, position );
	}
	size_t count( int id ) const { return findPosition( id ) == EMPTY ? 0 : 1; }

	T& operator[]( int id ) { return emplace( id, T() ).first->second; }
	T& at( int id ) { return element( checkPosition( findPosition( id ) ) )->second; }
	const T& at( int id ) const { return element( checkPosition( findPosition( id ) ) )->second; }

	//\brief Adds an element if there is no element with the same id. Otherwise, the second value of the result is false
	std::pair<iterator, bool> emplace( int id, T value ) { return tryEmplace( id, value ); }

	//\brief Same as emplace, but value is only moved if there is no element with the same id
	std::pair<iterator, bool> tryEmplace( int id, T& value )
	{
		const size_t slot = findSlot( id );
		uint32_t position = slot < m_index.size() ? m_index[slot] : EMPTY;
		if( position != EMPTY )
		{
			return std::make_pair( iterator( this, position ), false );
		}

		if( m_removed_positions.empty() )
		{
			position = static_cast<uint32_t>( m_num_positions );
			if( m_num_positions == m_blocks.size()*BLOCK_SIZE )
			{
				m_blocks.emplace_back( new Block );
			}
			++m_num_positions;
		}
		else
		{
			position = m_removed_positions.back();
			m_removed_positions.pop_back();
			element( position )->~value_type();
		}
		new( address( position ) ) value_type( id, std::move( value ) );
		++m_blocks[position/BLOCK_SIZE]->m_num_elements;
		addToIndex( slot, position );
		return std::make_pair( iterator( this, position ), true );
	}

	std::pair<iterator, bool> insert( const value_type& value ) { return emplace( value.first, value.second ); }

	template<typename InputIterator>
	void insert( InputIterator first, InputIterator last )
	{
		for( ; first != last; ++first )
		{
			emplace( first->first, first->second );
		}
	}

	//\brief Removes an element and returns the next one
	iterator erase( const_iterator it )
	{
		const uint32_t position = static_cast<uint32_t>( it.m_position );
		value_type* removed = element( position );
		m_index[findSlot( removed->first )] = m_is_hash_table ? REMOVED : EMPTY;
		removed->~value_type();
		new( address( position ) ) value_type( REMOVED_ID, T() );
		--m_blocks[position/BLOCK_SIZE]->m_num_elements;
		m_removed_positions.push_back( position );
		return iterator( this, position );
	}
	iterator erase( iterator it ) { return erase( const_iterator( it ) ); }
	size_t erase( int id )
	{
		const uint32_t position = findPosition( id );
		if( position == EMPTY )
		{
			return 0;
		}
		erase( const_iterator( this, position ) );
		return 1;
	}

	void clear()
	{
		// In most files, entities refer to entities in front of them, so begin with the last one: if the first one was removed before the others, it would only be
		// destroyed at the end, by a chain of nested destructor calls. BuildingModel has already destroyed the entities in several threads when this is called
		while( m_num_positions > 0 )
		{
			--m_num_positions;
			element( m_num_positions )->~value_type();
		}
		m_blocks.clear();
		m_removed_positions.clear();
		m_index = std::vector<uint32_t>();
		m_is_hash_table = false;
		m_num_used_slots = 0;
		m_num_expected = 0;
	}

	/*\brief Moves the elements of all lists into the map, in several threads. This is only possible if the map is empty, if the ids are in ascending order, and without large gaps between them.
	  Most files are like this. Otherwise, the map does not change, and the result is false. */
	bool insertAscending( const std::vector<std::vector<std::pair<int, T> >*>& lists )
	{
		size_t num_elements = 0;
		int64_t previous_id = -1;		// last id of the previous lists
		std::vector<size_t> first_positions;
		first_positions.reserve( lists.size() );
		for( const std::vector<std::pair<int, T> >* list : lists )
		{
			first_positions.push_back( num_elements );
			if( list->empty() )
			{
				continue;
			}
			if( list->front().first <= previous_id )
			{
				return false;
			}
			previous_id = list->back().first;
			num_elements += list->size();
		}
		const size_t num_ids = static_cast<size_t>( previous_id + 1 );
		if( m_num_positions > 0 || num_elements == 0 || needsHashTable( num_ids, num_elements ) )
		{
			return false;
		}

		std::atomic<bool> is_ascending( true );
		parallelFor( lists.size(), 8, [&]( size_t ii )
			{
				const auto isDescending = []( const std::pair<int, T>& a, const std::pair<int, T>& b ) { return a.first >= b.first; };
				if( std::adjacent_find( lists[ii]->begin(), lists[ii]->end(), isDescending ) != lists[ii]->end() )
				{
					is_ascending = false;
				}
			} );
		if( !is_ascending )
		{
			return false;
		}

		// all memory is allocated before the map changes
		std::vector<uint32_t> index( num_ids + num_ids/2, EMPTY );
		std::vector<std::unique_ptr<Block> > blocks( ( num_elements + BLOCK_SIZE - 1 )/BLOCK_SIZE );
		for( size_t block = 0; block < blocks.size(); ++block )
		{
			blocks[block].reset( new Block );
			blocks[block]->m_num_elements = ( std::min )( num_elements - block*BLOCK_SIZE, BLOCK_SIZE );
		}
		m_index.swap( index );
		m_blocks.swap( blocks );
		m_is_hash_table = false;
		m_num_used_slots = num_elements;
		parallelFor( lists.size(), 1, [&]( size_t ii )
			{
				size_t position = first_positions[ii];
				for( std::pair<int, T>& it : *lists[ii] )
				{
					new( address( position ) ) value_type( it.first, std::move( it.second ) );
					m_index[it.first] = static_cast<uint32_t>( position );
					++position;
				}
			} );
		m_num_positions = num_elements;
		return true;
	}

	//\brief Avoids that the index is rebuilt several times when num_elements elements are inserted
	void reserve( size_t num_elements )
	{
		m_num_expected = num_elements;
		m_blocks.reserve( num_elements/BLOCK_SIZE + 1 );
	}

	void swap( IdMap& other ) noexcept
	{
		std::swap( m_blocks, other.m_blocks );
		std::swap( m_num_positions, other.m_num_positions );
		std::swap( m_removed_positions, other.m_removed_positions );
		std::swap( m_index, other.m_index );
		std::swap( m_is_hash_table, other.m_is_hash_table );
		std::swap( m_num_used_slots, other.m_num_used_slots );
		std::swap( m_num_expected, other.m_num_expected );
	}

private:
	static constexpr size_t BLOCK_SIZE = 1024;
	static constexpr int REMOVED_ID = ( std::numeric_limits<int>::min )();		// parentheses: windows.h defines macros min and max
	static constexpr uint32_t EMPTY = 0xFFFFFFFF;		// slot of the index without element
	static constexpr uint32_t REMOVED = 0xFFFFFFFE;		// slot of the hash table which had an element

	struct Block
	{
		size_t m_num_elements = 0;		// without removed elements
		alignas( value_type ) unsigned char m_memory[BLOCK_SIZE*sizeof( value_type )];
	};

	void* address( size_t position ) const { return m_blocks[position/BLOCK_SIZE]->m_memory + ( position % BLOCK_SIZE )*sizeof( value_type ); }
	value_type* element( size_t position ) const { return std::launder( static_cast<value_type*>( address( position ) ) ); }

	static uint32_t checkPosition( uint32_t position )
	{
		if( position == EMPTY )
		{
			throw std::out_of_range( "IdMap: id not found" );
		}
		return position;
	}

	// ------------------------------------ index: position of the element for each id ------------------------------------
	// If there are no large gaps between the ids, the index is an array with one slot for each id. Otherwise, it is a hash table.

	static bool needsHashTable( size_t num_ids, size_t num_elements ) { return num_ids > 8*num_elements + 8192; }

	size_t hashSlot( int id ) const
	{
		const uint32_t hash = static_cast<uint32_t>( id )*2654435769u;
		return ( hash ^ ( hash >> 15 ) ) & ( m_index.size() - 1 );
	}

	//\brief Returns the slot with the position of the element, or an empty slot, or the size of the index
	size_t findSlot( int id ) const
	{
		if( !m_is_hash_table )
		{
			return id >= 0 && static_cast<size_t>( id ) < m_index.size() ? id : m_index.size();
		}
		size_t slot = hashSlot( id );
		while( m_index[slot] != EMPTY && ( m_index[slot] == REMOVED || element( m_index[slot] )->first != id ) )
		{
			slot = ( slot + 1 ) & ( m_index.size() - 1 );
		}
		return slot;
	}

	uint32_t findPosition( int id ) const
	{
		const size_t slot = findSlot( id );
		return slot < m_index.size() ? m_index[slot] : EMPTY;
	}

	//\param[in] slot Result of findSlot for the id of the new element
	void addToIndex( size_t slot, uint32_t position )
	{
		const bool is_full = m_is_hash_table && 2*m_num_used_slots >= m_index.size();
		if( slot == m_index.size() || is_full )
		{
			rebuildIndex();
			return;
		}
		m_index[slot] = position;
		++m_num_used_slots;
	}

	void rebuildIndex()
	{
		int min_id = ( std::numeric_limits<int>::max )();
		int max_id = 0;
		for( const value_type& it : *this )
		{
			min_id = it.first < min_id ? it.first : min_id;
			max_id = it.first > max_id ? it.first : max_id;
		}

		const size_t num_elements = size() > m_num_expected ? size() : m_num_expected;
		const size_t num_ids = static_cast<size_t>( max_id ) + 1;
		const bool is_hash_table = min_id < 0 || needsHashTable( num_ids, num_elements );
		size_t num_slots = num_ids + num_ids/2;
		if( is_hash_table )
		{
			num_slots = 16;
			while( num_slots < 3*num_elements ) { num_slots *= 2; }
		}
		else if( num_slots < num_elements )
		{
			num_slots = num_elements;
		}

		// if there is not enough memory, the index stays empty, and it is built again when the next element is inserted
		m_index = std::vector<uint32_t>();
		m_is_hash_table = false;
		m_index.assign( num_slots, EMPTY );
		m_is_hash_table = is_hash_table;
		m_num_used_slots = size();
		for( size_t position = 0; position < m_num_positions; ++position )
		{
			const int id = element( position )->first;
			if( id != REMOVED_ID )
			{
				m_index[findSlot( id )] = static_cast<uint32_t>( position );
			}
		}
	}

	std::vector<std::unique_ptr<Block> > m_blocks;
	size_t m_num_positions = 0;						// including removed elements
	std::vector<uint32_t> m_removed_positions;		// used for the next elements that are inserted
	std::vector<uint32_t> m_index;
	bool m_is_hash_table = false;
	size_t m_num_used_slots = 0;
	size_t m_num_expected = 0;
};

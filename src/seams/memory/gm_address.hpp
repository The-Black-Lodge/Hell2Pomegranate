// Hell2Pomegranate platform seam for ReturnOfModdingBase src/memory/gm_address.hpp @ 693360501a.
// The value part of upstream's gmAddress (offset/as/as_func/conversions). Byte-pattern scanning and the x86
// rip()/get_call() helpers are left out: Mac code finds functions by symbol name (#4).
#pragma once

#include <cstdint>

struct gmAddress
{
	uint64_t m_value = 0;

	gmAddress() = default;

	gmAddress(uint64_t value) :
	    m_value(value)
	{
	}

	gmAddress offset(int32_t offset) const
	{
		return m_value + offset;
	}

	template<typename T>
	T as() const
	{
		return (T)m_value;
	}

	template<typename T>
	T* as_func() const
	{
		return as<T*>();
	}

	gmAddress& operator=(uint64_t value)
	{
		m_value = value;
		return *this;
	}

	operator uint64_t() const
	{
		return m_value;
	}

	operator void*() const
	{
		return (void*)m_value;
	}
};

// Hell2Pomegranate: borrowed from ReturnOfModdingBase src/lua/bindings/toml/DataTypes/DateAndTime/dateAndTime.cpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "Hell2Pomegranate:".
#include <lua/bindings/toml/DataTypes/DateAndTime/dateAndTime.hpp>

std::ostream& operator<<(std::ostream& os, const TOMLDate& date)
{
	os << date.date;
	return os;
}

std::ostream& operator<<(std::ostream& os, const TOMLTime& time)
{
	os << time.time;
	return os;
}

std::ostream& operator<<(std::ostream& os, const TOMLTimeOffset& timeOffset)
{
	os << timeOffset.timeOffset;
	return os;
}

std::ostream& operator<<(std::ostream& os, const TOMLDateTime& dateTime)
{
	os << dateTime.asDateTime();
	return os;
}

#ifndef UTIL_TIME
#define UTIL_TIME

#include<chrono>

using namespace std;
using namespace std::chrono;

class CUtilTime
{
public:
	CUtilTime() : m_begin(high_resolution_clock::now()) {}
	virtual ~CUtilTime(){}
	void reset() { m_begin = high_resolution_clock::now(); }
	
	void update() { m_begin = high_resolution_clock::now();}
	//输出从时间元年(1970-01-01)的时间间隔 微秒
	int64_t micro_now() const
	{
		return duration_cast<chrono::microseconds>(high_resolution_clock::now().time_since_epoch()).count();
	}
	//默认输出毫秒
	int64_t elapsed() const
	{
		return duration_cast<chrono::milliseconds>(high_resolution_clock::now() - m_begin).count();
	}
	//微秒
	int64_t elapsed_micro() const
	{
		return duration_cast<chrono::microseconds>(high_resolution_clock::now().time_since_epoch()).count();
		//return duration_cast<chrono::microseconds>(high_resolution_clock::now() - m_begin).count();
	}
	//纳秒
	int64_t elapsed_nano() const
	{
	    return duration_cast<chrono::nanoseconds>(high_resolution_clock::now().time_since_epoch()).count();
	}
	//秒
	int64_t elapsed_seconds() const
	{
		return duration_cast<chrono::seconds>(high_resolution_clock::now() - m_begin).count();
	}
	//分
	int64_t elapsed_minutes() const
	{
		return duration_cast<chrono::minutes>(high_resolution_clock::now() - m_begin).count();
	}
	//时
	int64_t elapsed_hours() const
	{
		return duration_cast<chrono::hours>(high_resolution_clock::now() - m_begin).count();
	}
private:
	time_point<high_resolution_clock> m_begin;
};

#endif
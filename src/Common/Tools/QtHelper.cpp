/*!
 * \file WtHelper.cpp
 * \project	WonderTrader
 *
 * \author Wesley
 * \date 2020/03/30
 * 
 * \brief 
 */
#include "QtHelper.h"

#include "Common/Base/StrUtil.hpp"
#include "Common/Base/StdUtils.hpp"

#include <filesystem>

#ifdef _MSC_VER
#include <direct.h>
#else	//UNIX
#include <unistd.h>
#endif

uint32_t WtHelper::_cur_date = 0;
uint32_t WtHelper::_cur_time = 0;
uint32_t WtHelper::_cur_secs = 0;
uint32_t WtHelper::_cur_tdate = 0;
std::string WtHelper::_inst_dir;
std::string WtHelper::_gen_dir = "./generated/";
std::string WtHelper::_out_dir;


std::string WtHelper::getCWD()
{
	static std::string _cwd;
	if(_cwd.empty())
	{
		char   buffer[256];
#ifdef _MSC_VER
		_getcwd(buffer, 255);
#else	//UNIX
		getcwd(buffer, 255);
#endif
		_cwd = StrUtil::standardisePath(buffer);
	}	
	return _cwd;
}

std::string WtHelper::getModulePath(const char* moduleName, const char* subDir, bool isCWD /* = true */)
{
	std::stringstream ss;
	ss << (isCWD?getCWD():getInstDir()) << subDir << "/" << moduleName;
	return ss.str();
}

const char* WtHelper::getStraDataDir()
{
	static std::string folder = StrUtil::standardisePath(_gen_dir) + "stradata/";
	if (!StdFile::exists(folder.c_str()))
		std::filesystem::create_directories(folder);
	return folder.c_str();
}

const char* WtHelper::getExecDataDir()
{
	static std::string folder = StrUtil::standardisePath(_gen_dir) + "execdata/";
	if (!StdFile::exists(folder.c_str()))
		std::filesystem::create_directories(folder);
	return folder.c_str();
}

const char* WtHelper::getStraUsrDatDir()
{
	static std::string folder = StrUtil::standardisePath(_gen_dir) + "userdata/";
	if (!StdFile::exists(folder.c_str()))
		std::filesystem::create_directories(folder);
	return folder.c_str();
}

const char* WtHelper::getPortifolioDir()
{
	static std::string folder = StrUtil::standardisePath(_gen_dir) + "portfolio/";
	if (!StdFile::exists(folder.c_str()))
		std::filesystem::create_directories(folder);
	return folder.c_str();
}

void WtHelper::setOutputDir(const char* out_dir)
{
	_out_dir = StrUtil::standardisePath(std::string(out_dir));
}

const char* WtHelper::getOutputDir()
{
	if (!_out_dir.empty())
	{
		if (!StdFile::exists(_out_dir.c_str()))
			std::filesystem::create_directories(_out_dir);
		return _out_dir.c_str();
	}

	static std::string folder = StrUtil::standardisePath(_gen_dir) + "outputs/";
	if (!StdFile::exists(folder.c_str()))
		std::filesystem::create_directories(folder);
	return folder.c_str();
}

const char* WtHelper::getBaseDir()
{
	static std::string folder = StrUtil::standardisePath(_gen_dir);
	if (!StdFile::exists(folder.c_str()))
		std::filesystem::create_directories(folder);
	return folder.c_str();
}
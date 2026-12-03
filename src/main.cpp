
#include "TradeExecution/QtRunner/QtRunner.h"
#include "Common/Tools/WTSLogger.h"
#include "Common/Base/cppcli.hpp"


int main(int argc, char* argv[])
{
	// 1. 命令行参数解析
	cppcli::Option opt(argc, argv);
	auto lParam = opt("-l", "--logcfg", "logging configuration filepath, logcfg.yaml as default", false);
	auto cParam = opt("-c", "--config", "configuration filepath, config.yaml as default", false);
	auto hParam = opt("-h", "--help", "gain help doc", false)->asHelpParam();

	opt.parse();

	if (hParam->exists())
		return 0;

	// 2. 读取日志配置文件
	std::string log_filename;
	if (lParam->exists())
		log_filename = lParam->get<std::string>();
	else
		log_filename = "./logcfg.yaml";
	
	// 4. 读取业务配置文件
	std::string cfg_filename;
	if (cParam->exists())
		cfg_filename = cParam->get<std::string>();
	else
		cfg_filename = "./config.yaml";

	// 4. 初始化核心组件QtRunner并设置业务配置
	QtRunner runner;
	runner.init(log_filename);

	if (!runner.config(cfg_filename))
		return 1;

	// 5. 运行QtRunner
	runner.run(false);
	return 0;
}
#pragma once

#include <functional>
#include <memory>
#include <unordered_map>
#include <string>
#include <boost/beast.hpp>
#include <json/value.h>

#include "Singleton.h"

class HttpConnection;

using HttpHandler = std::function<void(std::shared_ptr<HttpConnection>)>;

class LogicSystem :public Singleton<LogicSystem>
{
	friend class Singleton<LogicSystem>;
public:
	~LogicSystem();
	bool handleGet(std::string url, std::shared_ptr<HttpConnection>);
	bool handlePost(std::string url, std::shared_ptr<HttpConnection>);
private:
	LogicSystem();
	void regGet(std::string url, HttpHandler handler);
	void regPost(std::string url, HttpHandler handler);
	
	std::unordered_map<std::string, HttpHandler> get_handlers_;
	std::unordered_map<std::string, HttpHandler> post_handlers_;
};
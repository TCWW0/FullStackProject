#pragma once

#include <boost/beast.hpp>
#include <boost/asio.hpp>
#include <boost/url.hpp>
#include <string>
#include <unordered_map>
#include <memory>

#include "const.h"
#include <json/value.h>
#include <json/reader.h>

using namespace boost::beast;
using namespace boost::asio::ip;

//这一个是提供给外界的注册函数，对应的获取当前的json的元数据进行解析
using JsonBusinessHandler = std::function<bool(const Json::Value&, Json::Value&)>;

//本类只是挂载到对应的ioc上，不会影响其的声明周期
class HttpConnection:public std::enable_shared_from_this< HttpConnection>
{
	friend bool handleJsonRequest(std::shared_ptr<HttpConnection>,
		JsonBusinessHandler);
public:
	//friend class LoginSystem;
	HttpConnection(boost::asio::io_context& ioc);
	tcp::socket& getSocket();
	void start();

private:
	tcp::socket socket_;
	boost::beast::flat_buffer buffer_;
	http::response<http::dynamic_body> response_;
	http::request<http::dynamic_body> request_;

	std::string url_;
	std::unordered_map<std::string, std::string> params_;
	boost::asio::steady_timer timer_;

private:
	void parseUrl();
	void hanldeReq();
	void startTimeout();
	void writeResponse();
};
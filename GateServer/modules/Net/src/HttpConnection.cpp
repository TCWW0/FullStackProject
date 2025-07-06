#include "HttpConnection.h"
#include "Logger.h"
#include "LoginSystem.h"

HttpConnection::HttpConnection(boost::asio::io_context& ioc)
	:socket_(ioc),timer_(ioc.get_executor()),buffer_(8192)
{
}

tcp::socket& HttpConnection::getSocket()
{
	return socket_;
}

//使用我们自己封装的这个能够保证对应的回调函数只会在上下文存在时回调被执行
void HttpConnection::start()
{
	auto self = shared_from_this();
	http::async_read(socket_, buffer_, request_, [self](boost::beast::error_code ec,size_t bytstransferred) {
		if (ec) {
			LOG_ERROR("Http read error ,message is %s", ec.message().c_str());
			return;
		}
		boost::ignore_unused(bytstransferred);
		self->startTimeout();
		self->hanldeReq();
	});

}

void HttpConnection::parseUrl()
{
	auto target = request_.target();

	auto result = boost::urls::parse_relative_ref(target);
	if (result.has_error()) {
		LOG_ERROR("URL parse error: %s", result.error().message().c_str());
		return;
	}

	boost::urls::url_view uv = result.value();

	url_ = std::string(uv.path());
	params_.clear();
	for (auto const& p : uv.params()) {
		params_[std::string(p.key)] = std::string(p.value);
	}
}

void HttpConnection::hanldeReq()
{
	Defer defer([self=shared_from_this()]() {
		self->writeResponse();
	});
	response_.version(request_.version());
	response_.keep_alive(false);
	parseUrl();
	bool success = false;
	//if (request_.method() == boost::beast::http::verb::get) {
	//	//TODO,实现往下面的逻辑节点中投递
	//	
	//	
	//}
	//if (request_.method() == boost::beast::http::verb::post) {
	//}
	auto method = request_.method();
	switch (method)
	{
		case boost::beast::http::verb::get:
			success = LoginSystem::GetInstance().handleGet(url_, shared_from_this());
			break;
		case boost::beast::http::verb::post:
			success = LoginSystem::GetInstance().handlePost(url_, shared_from_this());
			break;
		default:
			boost::beast::ostream(response_.body()) << "url not found\r\n";
			break;
	}
	if (!success) {
		response_.result(boost::beast::http::status::not_found);
		response_.set(boost::beast::http::field::content_type, "type_plain");

		return;
	}
	response_.result(boost::beast::http::status::ok);
	response_.set(boost::beast::http::field::server, "GateServer");

	return;
}

void HttpConnection::startTimeout()
{
	auto self = shared_from_this();
	timer_.expires_after(std::chrono::seconds(60));		//超时时间为1分钟
	timer_.async_wait([self](boost::system::error_code ec) {
		if (!ec) {
			LOG_INFO("The message processing took too long and was killed");
			self->socket_.close();
		}
	});
	
}

void HttpConnection::writeResponse()
{
	auto self = shared_from_this();
	response_.content_length(response_.body().size());
	boost::beast::http::async_write(socket_, response_, [self](boost::beast::error_code ec, std::size_t bytes_transferred) {
		if (ec) {
			LOG_ERROR("Error write to peer socket");
		}
		self->socket_.shutdown(tcp::socket::shutdown_send, ec);
		self->timer_.cancel();
	});
}

//该api提供了一个统一的接口，但是同时也限制了对应的回调可以做的事，就是值能写对应的rsp参数中的内容
//请注意，对应的这个api在破坏封装性的同时，也是约束了下面的封装性，对应破坏的可以在这一层中找到
bool handleJsonRequest(std::shared_ptr<HttpConnection>conn, JsonBusinessHandler handler)
{
	conn->response_.set(http::field::content_type, "text/json");

	auto body_str = boost::beast::buffers_to_string(conn->request_.body().data());
	Json::Value req_json;
	Json::Reader reader;

	Json::Value rsp_json;
	if (!reader.parse(body_str, req_json)) {
		LOG_DEBUG("Failed to parse JSON data!");
		rsp_json["error"] = ErrorCodes::Error_Json;
		boost::beast::ostream(conn->response_.body()) << rsp_json.toStyledString();
		return true;
	}

	bool ok = handler(req_json, rsp_json);
	if (!ok && !rsp_json.isMember("error")) {
		rsp_json["error"] = ErrorCodes::Unknown;  // fallback error
	}

	boost::beast::ostream(conn->response_.body()) << rsp_json.toStyledString();
	return true;
}

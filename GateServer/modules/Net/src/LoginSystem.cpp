#include "LoginSystem.h"
#include "HttpConnection.h"
#include "Logger.h"
#include "MySQLMgr.h"

LoginSystem::LoginSystem()
{
	LOG_INFO("LoginSystem start successfully");
	regGet("/get_test", [](std::shared_ptr<HttpConnection> conn) {
		return handleJsonRequest(conn, [](const Json::Value& req, Json::Value& rsp) -> bool {
			rsp["text"] = "Hello World";
			return true;
		});
	});

	regPost("/get_varifycode", [](std::shared_ptr<HttpConnection> conn) {

	});

	/* 对于这个服务，压测后的数据其对应的处理响应时间在15ms左右
	* 注意，15ms是只涉及到对应的数据库的查询的，没有涉及实际的数据库写入
	* 之后可以去进行对应的数据库写入的测试
	*/
	regPost("/user_register", [](std::shared_ptr<HttpConnection> conn) {
		return handleJsonRequest(conn, [](const Json::Value& req, Json::Value& rsp) -> bool {
			// 从 req 中解析注册信息
			auto regInfo = UserRegistrationDTO::from_json(req);

			// 业务校验：确认密码是否匹配
			if (!regInfo.confirmPwd()) {
				rsp["error"] = ErrorCodes::PasswdErr;
				return false;
			}

			// TODO: 验证码逻辑

			// 执行注册逻辑，返回用户ID或错误码
			int code = MySQLMgr::GetInstance().regUser(regInfo);
			if (code <= 0) {
				rsp["error"] = ErrorCodes::UserExist;
				return false;
			}

			// 成功时设置响应数据
			rsp["error"] = 0;
			rsp["email"] = regInfo.email;
			rsp["uid"] = code;
			rsp["user"] = regInfo.username;
			rsp["passwd"] = regInfo.password;
			rsp["confirm"] = regInfo.confirm_password;
			rsp["varifycode"] = req["varifycode"].asString();

			return true;
			});
		});

}

LoginSystem::~LoginSystem()
{
}

bool LoginSystem::handleGet(std::string url, std::shared_ptr<HttpConnection> conn)
{
	auto iter = get_handlers_.find(url);
	if (iter == get_handlers_.end()) {
		LOG_DEBUG("UnValid URL,Check the client");
		return false;
	}
	get_handlers_[url](conn);
	return true;
}

bool LoginSystem::handlePost(std::string url, std::shared_ptr<HttpConnection> conn)
{
	auto iter = post_handlers_.find(url);
	if (iter == post_handlers_.end()) {
		LOG_DEBUG("UnValid URL,Check the client");
		return false;
	}
	post_handlers_[url](conn);
	return true;
}



void LoginSystem::regGet(std::string url, HttpHandler handler)
{
	get_handlers_.insert(std::make_pair(url, handler));
}

void LoginSystem::regPost(std::string url, HttpHandler handler)
{
	post_handlers_.insert(std::make_pair(url, handler));
}

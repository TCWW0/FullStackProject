#pragma once
#include "boost/asio.hpp"
#include <mutex>
#include <map>
#include <memory>

using boost::asio::ip::tcp;

class CSession;
class CServer :public std::enable_shared_from_this<CServer>
{
public:
	CServer(boost::asio::io_context& ioc, short port);
	void Start();
	void removeSession(const std::string& uuid);


private:
	void HandleAccept(std::shared_ptr<CSession> session, const boost::system::error_code& ec);
	std::mutex mutex_;
	boost::asio::io_context& ioc_;
	tcp::acceptor acceptor_;
	short port_;
	std::map<std::string, std::shared_ptr<CSession>> uid_to_session_;

};
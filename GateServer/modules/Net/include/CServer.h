#pragma once
#include <boost/asio.hpp>
#include <memory>

using namespace boost::asio::ip;

class CServer : public std::enable_shared_from_this<CServer>
{
public:
	CServer(boost::asio::io_context& ioc,short port);
	void run();

private:
	void startAccept();
	tcp::acceptor acceptor_;
	short port_;
};
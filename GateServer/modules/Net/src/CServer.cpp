#include "CServer.h"
#include "AsioServicePool.h"
#include "Logger.h"
#include "HttpConnection.h"

CServer::CServer(boost::asio::io_context& ioc, short port)
	:acceptor_(ioc,boost::asio::ip::tcp::endpoint(tcp::v4(),port)),port_(port)
{
}

void CServer::run()
{
	startAccept();
}

void CServer::startAccept()
{
	auto self = shared_from_this();
	auto& service = AsioServicePool::GetInstance().getService();
	std::shared_ptr<HttpConnection> connection = std::make_shared< HttpConnection>(service);
	acceptor_.async_accept(connection->getSocket(), [self,connection](boost::system::error_code ec) {
		try {
			if (ec) {
				//LOG_ERROR("Error accepted the new connection,message is %s", ec.message().c_str());
				self->startAccept();
				return;
			}
			LOG_DEBUG("Accepted the msg,begin to handle");
			self->startAccept();
			connection->start();
			return;
		}
		catch (std::exception& exp) {
			LOG_INFO("Exception: %s", exp.what());
		}
		
	});
}

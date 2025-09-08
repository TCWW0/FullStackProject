#include <iostream>
#include <boost/asio.hpp>
#include "StatusGrpcImpl.h"
#include "RegisterServiceImpl.h"
#include "ConfigMgr.h"
#include "RedisMgr.h"

void runServer()
{
	auto& cfg = ConfigMgr::Inst();

	std::string server_address(cfg["StatusServer"]["Host"] + ":" + cfg["StatusServer"]["Port"]);
	StatusGrpcImpl service;
	RegisterGrpcImpl registerService;

	grpc::ServerBuilder builder;
	builder.AddListeningPort(server_address, grpc::InsecureServerCredentials());
	builder.RegisterService(&service);
	builder.RegisterService(&registerService);

	std::unique_ptr<grpc::Server> server(builder.BuildAndStart());
	std::cout << "RPC Server listening on " << server_address << std::endl;

	boost::asio::io_context io_context;
	boost::asio::signal_set signals(io_context, SIGINT, SIGTERM);

	signals.async_wait([&server, &io_context](const boost::system::error_code& error, int signal_number) {
		if (!error) {
			std::cout << "Shutting down server..." << std::endl;
			server->Shutdown();
			io_context.stop(); 
		}
		});

	std::thread([&io_context]() { io_context.run(); }).detach();

	server->Wait();
}

int main()
{
	try {
		runServer();
	}
	catch (std::exception const& e) {
		std::cerr << "Error: " << e.what() << std::endl;
		return EXIT_FAILURE;
	}
    return 0;
}
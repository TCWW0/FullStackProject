#include <iostream>
#include "AsioServicePool.h"
#include "ConfigMgr.h"
#include "CServer.h"
#include "Logger.h"
using namespace std;

inline static void GlobalStartup() {
    AsioServicePool::GetInstance().run();
}

int main()
{
    GlobalStartup();
    ConfigMgr fConfig = ConfigMgr::Inst();
    string port = fConfig["GateServer"]["Port"];

    boost::asio::io_context service{ 1 };

    try {
            boost::asio::signal_set signals(service, SIGINT, SIGTERM);
            signals.async_wait([&service](const boost::system::error_code& error, int signal_number) {
                if (error) {
                    return;
                }
                service.stop();
            });
            short gate_port = static_cast<short>(atoi(port.c_str()));
            std::make_shared<CServer>(service, gate_port)->run();
            LOG_INFO("GateServer listen the port: %s", port.c_str());
            service.run();
    }
    catch (std::exception const& e)
    {
        LOG_ERROR("Error: %s", e.what());
        return EXIT_FAILURE;
    }
   
    return 0;
}
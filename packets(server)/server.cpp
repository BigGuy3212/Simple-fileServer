#include<kamNet/kamNet.h>
#include<iostream>
#include"server.h"
#include<thread>
#include<windows.h>
#include<wininet.h>

#pragma comment(lib, "wininet.lib")

using namespace kamNet;

std::atomic<bool> shouldStop(false);

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow)
//int main() 
{
	Server server;
	
	if (server.windowInit());
	{
		std::thread network([&server](void) {
			Network::init();
			while (!shouldStop.load())
			{
				server.Frame();
			}
		});

		std::thread counter([&server](void) {
			while (!shouldStop.load())
			{
				if (server.IsColockRunning())
				{
					server.count();
					std::this_thread::sleep_for(std::chrono::seconds(1));
				}
			}
			});
		
		while (server.IsRunning())
		{
			server.windowFrame();
		}

		server.windowShutdown();

		shouldStop.store(true);

		network.join();
		counter.join();
	}

	Network::shutdown();

	return 0;
}
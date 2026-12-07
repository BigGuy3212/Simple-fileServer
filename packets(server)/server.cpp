#include<kamNet/kamNet.h>
#include<iostream>
#include"server.h"
#include<thread>
#include<windows.h>
#include<wininet.h>

#pragma comment(lib, "wininet.lib")

using namespace kamNet;

const char* ip_address = "0.0.0.0";
unsigned short port = 4800;

std::atomic<bool> shouldStop(false);

std::string GetExternalIpAddress()
{
	std::string Address = "";

	HINTERNET hInternett = InternetOpenA("IPFecher", INTERNET_OPEN_TYPE_DIRECT, NULL, NULL, 0);
	if (!hInternett)
		return "OpenInternett failed";

	HINTERNET hUrl = InternetOpenUrlA(hInternett, "https://api.ipify.org", NULL, 0, INTERNET_FLAG_RELOAD, 0);
	if (!hUrl) {
		InternetCloseHandle(hInternett);
		return "Error: InternetOpenUrl failed.";
	}

	char buf[17];
	DWORD bytesRead = 0;

	if (InternetReadFile(hUrl, buf, sizeof(buf) - 1, &bytesRead))
	{
		if (bytesRead > 0)
		{
			buf[bytesRead] = '\0';

			Address.resize(16);

			for (int i = 0; i < 16; i++)
			{
				if (buf[i] != '\0')
				{
					Address[i] = buf[i];
				}
				else
				{
					break;
				}
			}
		}
	}
	else
	{
		return "InternetReadFile failed";
	}

	InternetCloseHandle(hUrl);
	InternetCloseHandle(hInternett);

	return Address;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow)
//int main() 
{
	
	Server server;

	ServerInfo info{};

	info.ip = GetExternalIpAddress();
	info.port = port;
	info.name = "Local-Server";
	
	if (server.init(IPEndpoint(ip_address, port), info))
	{
		std::thread network([&server](void) {
			while (!shouldStop.load())
			{
				server.Frame();
			}
		});
		
		while (server.IsRunning())
		{
			server.windowFrame();
		}

		server.windowShutdown();

		shouldStop.store(true);

		network.join();
	}

	Network::shutdown();

	return 0;
}
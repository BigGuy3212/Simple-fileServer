#pragma once

#include<kamNet/kamNet.h>
#include<vector>
#include<fstream>
#include<SDL3/SDL.h>
#include<RmlUi/Core/Context.h>
#include<RmlUi/Core/Core.h>
#include<RmlUi/Core/Log.h>
#include"RmlUi_Backend.h"
#include"RmlUi_Platform_SDL.h"
#include"RmlUi_Renderer_SDL_GPU.h"
#include<RmlUi/Debugger.h>
#include<RmlUi/Core.h>
#include"Shell.h"
#include<functional>
#include<filesystem>
#include<windows.h>
#include<shobjidl.h>
#include<commdlg.h>
#include<wininet.h>
#include<iphlpapi.h>
#include<WS2tcpip.h>
#include<thread>
#include<format>
#include<algorithm>
#include<cctype>

using namespace kamNet;

class Server
{
public:
	bool init(IPEndpoint ip, int mode);
	void Frame();
	void sendFile(std::string path, TCPconnection& connection);
	bool IsRunning();
	void windowFrame();
	bool windowInit();
	void windowShutdown();
	bool IsColockRunning();
	void count();
private:
	void StopCounter();
	void CloseConnection(int connectionIndex, std::string reason);
	bool ProcessPacket(std::shared_ptr<Packet> packet);
	void writeToFile(std::string& data);
	void loadEventListeners();
	void GetItems(std::filesystem::path scanDir);
	bool isNum(std::string str_num);
	bool isValidPort(std::string port);
	std::string GetElapsedTime(long long seconds);
	unsigned short stous(std::string string);
	unsigned long long uptimeSec = 0;
	std::string GetExternalIP();
	std::string GetLocalIP();
	int connectionIndex = 0;
	bool isRunning = false;
	bool isNetworkRunning = false;
	bool isClockRunning = false;
	Socket listeningSocket;
	std::vector<TCPconnection> connections;
	std::vector<WSAPOLLFD> masterFD;
	std::vector<WSAPOLLFD> useFD;
	std::string latestFile;
	std::string buf;
	std::ofstream file;
	int amountOfConnections = 0;
protected:
	Rml::Context* context = nullptr;
	Rml::ElementDocument* document = nullptr;
	std::filesystem::path OpenFileExplorer(int mode);
	std::filesystem::path filesPath;
	std::vector<std::string> dirs;
	std::vector<std::string> files;
	std::string latesDirRead{ "" };
	std::string listeningPort;
	std::string serverName;
	std::string specificIP;
};

class EventListener : public Rml::EventListener
{
public:
	EventListener(std::function<void()> func);

	void ProcessEvent(Rml::Event& event) override
	{
		function();
	}

	std::function<void()> function;
};

class Console
{
public:
	Console(Rml::Element* console, Rml::ElementDocument* document);
	Console() {};
	void log(std::string line);
	void clear();
	std::string idenifier{ "" };
private:
	Rml::Element* console;
	Rml::ElementDocument* document;
	int amountOfLogs = 0;
};
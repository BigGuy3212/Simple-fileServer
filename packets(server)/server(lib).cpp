#include"server.h"
#include<iostream>
#include<kamNet/kamNet.h>

using namespace kamNet;

unsigned int packetsRecived = 0;
unsigned int packetsSent = 0;

Console console;

bool Server::init(IPEndpoint ip)
{
	masterFD.clear();
	connections.clear();

	if (!windowInit())
	{
		return false;
	}

	if (Network::init())
	{
		listeningSocket = Socket(ip.GetIpVersion());

		if (listeningSocket.CreateSocket() == KResult::K_Sucess)
		{
			if (listeningSocket.Listen(ip) == KResult::K_Sucess)
			{
				std::string ipVersion = (listeningSocket.GetIpVersion()) ? "IPv4" : "Ipv6";
				console.log("Socket succesfully listening on port " + std::to_string(ip.GetPort()) + "!");
				console.log("Server IP version: " + ipVersion);
				WSAPOLLFD listeningSocketFD = {};
				listeningSocketFD.fd = listeningSocket.GetHandle();
				listeningSocketFD.events = POLLRDNORM;
				listeningSocketFD.revents = 0;

				masterFD.push_back(listeningSocketFD);

				this->GetItems(filesPath.string());

				return true;
			}
			else
			{
				console.log("New connection Denied");
			}
		}
		else
		{
			console.log("Socket failed to listen on port!");
		}
		listeningSocket.CloseSocket();
	}
	else
	{
			console.log("Failed to create socket!");
	}

	return false;
}

void Server::Frame()
{
	for (int i = 0; i < connections.size(); i++)
	{
		if (connections[i].pm_outgoing.HasPendingPackets())
		{
			masterFD[i + 1].events = POLLRDNORM | POLLWRNORM;
		}
	}

	useFD = masterFD;

	if (WSAPoll(useFD.data(), useFD.size(), 1) > 0)
	{
		WSAPOLLFD listeningSocketFD = useFD[0];
		if (listeningSocketFD.revents & POLLRDNORM)
		{
			Socket newSocket;
			IPEndpoint newConnectionEndpoint;
			if (listeningSocket.Accept(newSocket, &newConnectionEndpoint) == KResult::K_Sucess)
			{
				connections.emplace_back(TCPconnection(newSocket, newConnectionEndpoint));
				TCPconnection& newConnection = connections[connections.size() - 1];
				console.log(newConnection.toString() + " - new connection accepted");
				WSAPOLLFD newConnectionFD = {};
				newConnectionFD.fd = newSocket.GetHandle();
				newConnectionFD.events = POLLRDNORM;
				newConnectionFD.revents = 0;
				masterFD.push_back(newConnectionFD);

				std::shared_ptr<Packet> stringPacket = std::make_shared<Packet>(packetType::PT_info);
				*stringPacket << std::string("Welcome to the server\n");

				std::shared_ptr<Packet> serverInfo = std::make_shared<Packet>(packetType::PT_serverInfo);
				*serverInfo << std::string("name");

				newConnection.pm_outgoing.Append(stringPacket);
				newConnection.pm_outgoing.Append(serverInfo);
			}
			else
			{
				console.log("Failed to accept connection");
			}
		}

		for (int i = useFD.size() - 1; i >= 1; i--)
		{
			connectionIndex = i - 1;

			TCPconnection& connection = connections[connectionIndex];

			if (useFD[i].revents & POLLERR)
			{
				CloseConnection(connectionIndex, "Poll error");

				continue;
			}

			if (useFD[i].revents & POLLHUP)
			{
				CloseConnection(connectionIndex, "Poll hangup");

				continue;
			}

			if (useFD[i].revents & POLLNVAL)
			{
				CloseConnection(connectionIndex, "Invalid socket");

				continue;
			}

			if (useFD[i].revents & POLLRDNORM)
			{

				int bytesRecived = 0;

				if (connection.pm_incoming.currentTask == PacketManagerTask::ProcessPacketSize)
				{
					bytesRecived = recv(useFD[i].fd, (char*) & connection.pm_incoming.currentPacketSize + connection.pm_incoming.currentPacketExtractionOffset, sizeof(uint16_t) - connection.pm_incoming.currentPacketExtractionOffset, 0);
				}
				else
				{
					bytesRecived = recv(useFD[i].fd, (char*)&connection.buffer + connection.pm_incoming.currentPacketExtractionOffset, connection.pm_incoming.currentPacketSize - connection.pm_incoming.currentPacketExtractionOffset, 0);
				}

				

				if (bytesRecived == 0)
				{
					CloseConnection(connectionIndex, "Recv == 0");

					continue;
				}

				if (bytesRecived == SOCKET_ERROR)
				{
					int error = WSAGetLastError();
					if (error != WSAEWOULDBLOCK)
					{
						CloseConnection(connectionIndex, "Recv < 0");
						continue;
					}

				}

				if (bytesRecived > 0)
				{
					connection.pm_incoming.currentPacketExtractionOffset += bytesRecived;
					if (connection.pm_incoming.currentTask == PacketManagerTask::ProcessPacketSize)
					{
						if (connection.pm_incoming.currentPacketExtractionOffset == sizeof(uint16_t))
						{
							connection.pm_incoming.currentPacketSize = ntohs(connection.pm_incoming.currentPacketSize);
							if (connection.pm_incoming.currentPacketSize > kamNet::MaxPacketSize)
							{
								CloseConnection(connectionIndex, "Packet too large!");
								continue;
							}
							connection.pm_incoming.currentPacketExtractionOffset = 0;
							connection.pm_incoming.currentTask = PacketManagerTask::ProcessPacketContents;
						}
					}
					else
					{
						if (connection.pm_incoming.currentPacketExtractionOffset == connection.pm_incoming.currentPacketSize)
						{
							std::shared_ptr<Packet> packet = std::make_shared<Packet>();

							packet->buf.resize(connection.pm_incoming.currentPacketSize);
							memcpy(&packet->buf[0], &connection.buffer, connection.pm_incoming.currentPacketSize);

							connection.pm_incoming.Append(packet);

							connection.pm_incoming.currentPacketSize = 0;
							connection.pm_incoming.currentPacketExtractionOffset = 0;
							connection.pm_incoming.currentTask = PacketManagerTask::ProcessPacketSize;
						}
					}
				}
			}

			if (useFD[i].revents & POLLWRNORM)
			{
				PacketManager& pm = connection.pm_outgoing;

				while (pm.HasPendingPackets())
				{
					if (pm.currentTask == PacketManagerTask::ProcessPacketSize)
					{
						pm.currentPacketSize = pm.Retrive()->buf.size();
						uint16_t bigEndiaPacketSize = htons(pm.currentPacketSize);
						int bytesSent = send(useFD[i].fd, (char*)(&bigEndiaPacketSize) + pm.currentPacketExtractionOffset, sizeof(uint16_t) - pm.currentPacketExtractionOffset, 0);
						if (bytesSent > 0)
						{
							pm.currentPacketExtractionOffset += bytesSent;
						}

						if (pm.currentPacketExtractionOffset == sizeof(uint16_t))
						{
							pm.currentPacketExtractionOffset = 0;
							pm.currentTask = PacketManagerTask::ProcessPacketContents;
						}
						else
						{
							break;
						}
					}
					else
					{
						char* pBuffer = &pm.Retrive()->buf[0];

						int bytesSent = send(useFD[i].fd, (char*)(pBuffer) + pm.currentPacketExtractionOffset, pm.currentPacketSize - pm.currentPacketExtractionOffset, 0);
						if (bytesSent > 0)
						{
							pm.currentPacketExtractionOffset += bytesSent;
						}

						if (pm.currentPacketExtractionOffset == pm.currentPacketSize)
						{
							pm.currentPacketExtractionOffset = 0;
							pm.currentTask = PacketManagerTask::ProcessPacketSize;
							pm.pop();
						}
						else
						{
							break;
						}
					}
				}

				if (!pm.HasPendingPackets())
				{
					masterFD[i].events = POLLRDNORM;
				}
			}
		}
	}

	for (int i = connections.size() - 1; i >= 0; i--)
	{
		while (connections[i].pm_incoming.HasPendingPackets())
		{
			std::shared_ptr<Packet> frontPacket = connections[i].pm_incoming.Retrive();
			if (!ProcessPacket(frontPacket))
			{
				CloseConnection(i, "Failed to process incoming packet!\n");
				break;
			}
			connections[i].pm_incoming.pop();
		}
	}
}

void Server::CloseConnection(int connectionIndex, std::string reason)
{
	TCPconnection& connection = connections[connectionIndex];
	console.log("[" + reason + "] - Connection lost: " + connection.toString());
	masterFD.erase(masterFD.begin() + (connectionIndex + 1));
	useFD.erase(useFD.begin() + (connectionIndex + 1));
	connection.Close();

	connections.erase(connections.begin() + connectionIndex);
}

bool Server::ProcessPacket(std::shared_ptr<Packet> packet)
{
	switch (packet->GetPacketType())
	{
	case packetType::PT_info:
	{
		std::string chatmessage;
		*packet >> chatmessage;
		console.log("Info: " + chatmessage);
		break;
	}
	case packetType::PT_upload:
	{
		std::string request;
		*packet >> request;

		latestFile = filesPath.string() + "/" + request;

		file = std::ofstream(latestFile, std::ios::binary | std::ios::ate);

		console.log("Uploading file - " + request);

		break;
	}

	case packetType::PT_file:
	{
		*packet >> buf;

		writeToFile(buf);

		packetsRecived++;
		
		break;
	}

	case packetType::PT_download:
	{
		std::string path;

		*packet >> path;

		sendFile(filesPath.string() + "/" + path, connections[connectionIndex]);

		break;
	}

	case packetType::PT_fileEnd:
	{
		file.close();

		console.log("Recived " + std::to_string(packetsRecived) + " packets");

		packetsRecived = 0;

		break;
	}
	case packetType::PT_GetFiles:
	{
		std::string pathToScan;

		*packet >> pathToScan;

		console.log(filesPath.string() + "/" + pathToScan);

		if (pathToScan != latesDirRead)
		{
			if (pathToScan == "./")
			{
				dirs.clear();
				files.clear();
				GetItems(filesPath.string());
				latesDirRead = pathToScan;
			}
			else
			{
				dirs.clear();
				files.clear();
				GetItems(filesPath.string() + "/" + pathToScan);
				latesDirRead = pathToScan;
			}
		}

		for (int i = 0; i < dirs.size(); i++)
		{
			std::shared_ptr<Packet> dir = std::make_shared<Packet>(packetType::PT_FolderDisplay);
			*dir << dirs[i];

			connections[connectionIndex].pm_outgoing.Append(dir);
		}

		for (int i = 0; i < files.size(); i++)
		{
			std::shared_ptr<Packet> file = std::make_shared<Packet>(packetType::PT_FileDisplay);
			*file << files[i];

			connections[connectionIndex].pm_outgoing.Append(file);
		}

		break;
	}

	default:
		console.log("Unknown Packet type!" + packet->GetPacketType());
		return false;
	}
	return true;
}

void Server::writeToFile(std::string& data)
{
	if (file.is_open())
	{
		file.write(data.data(), data.size());
	}
}

void Server::sendFile(std::string path, TCPconnection& connection)
{
	console.log("sending file");

	std::filesystem::path filepath{ path };

	std::shared_ptr<Packet> request = std::make_shared<Packet>(packetType::PT_upload);
	*request << std::string(filepath.filename().string());

	connection.pm_outgoing.Append(request);

	int bytesRead = 0;

	std::ifstream file(path, std::ios::ate | std::ios::binary);

	if (!file.is_open())
	{
		console.log("Could not open file!");
	}

	std::streamsize size = file.tellg();

	std::vector<std::byte> bytes(size);

	file.seekg(0, std::ios::beg);

	file.read(reinterpret_cast<char*>(bytes.data()), size);

	const char* buf = reinterpret_cast<const char*>(bytes.data());
	unsigned char packet_buf[40];
	std::string str_buf;

	for(int i = 0;size >= bytesRead; i++)
	{
		std::shared_ptr<Packet> packet = std::make_shared<Packet>(packetType::PT_file);

		for (int j = 0; j < 40; j++)
		{
			packet_buf[j] = buf[bytesRead];

			bytesRead++;
		}

		str_buf.assign(reinterpret_cast<char*>(packet_buf), sizeof(packet_buf));
		*packet << str_buf;

		connection.pm_outgoing.Append(packet);

		packetsSent++;
	}

	file.close();

	str_buf.clear();
	bytes.clear();

	std::shared_ptr<Packet> endFile = std::make_shared<Packet>(packetType::PT_fileEnd);
	*endFile << std::string("end of file");

	connection.pm_outgoing.Append(endFile);

	console.log("Sent " + std::to_string(packetsSent) + " packets");

	packetsSent = 0;
}

bool Server::IsRunning()
{
	return isRunning;
}

bool Server::windowInit()
{
	isRunning = true;

	Shell::Initialize();

	Backend::Initialize("Simple fileServer", 1280, 960, false);

	Rml::SetSystemInterface(Backend::GetSystemInterface());
	Rml::SetRenderInterface(Backend::GetRenderInterface());

	if (!Rml::Initialise())
	{
		return false;
	}

	context = Rml::CreateContext("main", Rml::Vector2i(1280, 960));

	document = context->LoadDocument("serverUI/document.rml");

	Rml::DataModelConstructor constructor = context->CreateDataModel("ServerConfig");



	document->Show();

	console = Console(document->GetElementById("terminal"), document);
	console.idenifier = ">>> ";

	loadEventListeners();

	return true;
}

void Server::windowFrame()
{
	isRunning = Backend::ProcessEvents(context, &Shell::ProcessKeyDownShortcuts, true);

	context->Update();

	Backend::BeginFrame();
	context->Render();
	Backend::PresentFrame();
}

void Server::windowShutdown()
{
	Rml::Shutdown();
	Backend::Shutdown();
}

void Server::loadEventListeners()
{
	//Clear console
	Rml::Element* clearConsole = document->GetElementById("clearConsole");

	EventListener* clearConsoleListener = new EventListener([this]() {
		console.clear();
		});

	clearConsole->AddEventListener(Rml::EventId::Click, clearConsoleListener);
}

Console::Console(Rml::Element* console, Rml::ElementDocument* document)
{
	this->console = console;
	this->document = document;
}

void Console::log(std::string line)
{
	if (amountOfLogs > 11)
	{
		console->RemoveChild(document->GetElementById("console"));
		console->RemoveChild(document->GetElementById("nextLine"));
		amountOfLogs--;
	}

	Rml::ElementPtr textObj = document->CreateElement("p");
	Rml::ElementPtr text = document->CreateTextNode(idenifier + line);
	textObj->AppendChild(std::move(text));
	textObj->SetId("console");

	console->AppendChild(std::move(textObj));
	Rml::ElementPtr nextline = document->CreateElement("br");
	nextline->SetId("nextLine");
	console->AppendChild(std::move(nextline));

	amountOfLogs++;
}

void Console::clear()
{
	for (int i = 0; i < amountOfLogs; i++)
	{
		console->RemoveChild(document->GetElementById("console"));
	}
}

EventListener::EventListener(std::function<void()> func)
{
	function = func;
}

std::filesystem::path Server::OpenFileExplorer(int mode)
{
	std::wstring path = L"";

	HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	if (SUCCEEDED(hr)) {
		IFileOpenDialog* pFileOpen;

		hr = CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_ALL, IID_IFileOpenDialog, reinterpret_cast<void**>(&pFileOpen));
		if (SUCCEEDED(hr)) {

			if (mode == 0)
			{
				COMDLG_FILTERSPEC filter[] = { { L"All files", L"*.*" } };

				pFileOpen->SetFileTypes(ARRAYSIZE(filter), filter);
				pFileOpen->SetFileTypeIndex(1);
			}
			else
			{
				DWORD options;
				pFileOpen->GetOptions(&options);
				pFileOpen->SetOptions(options | FOS_PICKFOLDERS);
			}

			hr = pFileOpen->Show(NULL);

			if (SUCCEEDED(hr)) {
				IShellItem* pItem;
				hr = pFileOpen->GetResult(&pItem);
				if (SUCCEEDED(hr)) {
					PWSTR pszFilePath;
					hr = pItem->GetDisplayName(SIGDN_FILESYSPATH, &pszFilePath);

					if (SUCCEEDED(hr)) {
						path = pszFilePath;
						CoTaskMemFree(pszFilePath);
					}
					pItem->Release();
				}
			}
			pFileOpen->Release();
		}
		CoUninitialize();
	}

	if (path != L"")
	{
		return std::filesystem::path(path);
	}
	else
	{
		return std::filesystem::path("");
	}
}

void Server::GetItems(std::filesystem::path scanDir)
{
	for (const auto& folder : std::filesystem::directory_iterator(scanDir))
	{
		if (folder.is_directory())
		{
			dirs.push_back(folder.path().filename().string());
		}
		else if (folder.is_regular_file())
		{
			files.push_back(folder.path().filename().string());
		}
	}
}
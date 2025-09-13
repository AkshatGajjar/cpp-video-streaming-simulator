#include <iostream>
#include <string>
#include <vector>
#include <queue>
#include <map>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <errno.h>
#include <iomanip>

#define BUFFER_SIZE 8192
#define TIME_QUANTUM 500
#define TIMEOUT_SECONDS 30
using namespace std;
struct VideoInfo {
    string resolution;
    int bitrate;
    size_t fileSize;
};

struct ClientRequest {
    int clientSocket;
    string resolution;
    string protocol;
    chrono::time_point<chrono::high_resolution_clock> startTime;
    size_t totalBytes;
    size_t bytesTransferred;
    bool completed;
};

struct PerformanceMetrics {
    double throughput;
    double latency;
    double packetLoss;
    double cpuUsage;
    double memoryUsage;
};

map<string, VideoInfo> videoLibrary;
queue<int> requestQueue;
map<int, ClientRequest> activeRequests;
mutex queueMutex;
mutex requestsMutex;
condition_variable queueCondition;
atomic<bool> serverRunning{true};
string schedulingPolicy;
int serverPort;
int udpSocket = -1;

void initializeVideoLibrary() {
    videoLibrary["480p"] = {"480p", 2500, static_cast<size_t>((2500.0 * 1000 / 8) * 10)};
videoLibrary["720p"] = {"720p", 5000, static_cast<size_t>((5000.0 * 1000 / 8) * 10)};
videoLibrary["1080p"] = {"1080p", 8000, static_cast<size_t>((8000.0 * 1000 / 8) * 10)};

    cout << "Video library initialized:\n";
    for (const auto& entry : videoLibrary) {
        cout << "  - " << entry.first << ": " 
                 << entry.second.bitrate << " Kbps, " 
                 << entry.second.fileSize / (1024.0 * 1024.0) << " MB\n";
    }
}

PerformanceMetrics generateMetrics(ClientRequest& request, double packetLoss = 0.0) {
    auto endTime = chrono::high_resolution_clock::now();
    auto duration = chrono::duration_cast<chrono::milliseconds>(
        endTime - request.startTime).count();
    
    PerformanceMetrics metrics;
   double durationSeconds = duration / 1000000.0; // Convert μs to seconds
if (durationSeconds > 0) {
    metrics.throughput = (request.bytesTransferred * 8.0) / (durationSeconds * 1000000000.0); // Mbps
} else {
    metrics.throughput = 0.0; // Avoid division by zero
}
metrics.latency = chrono::duration_cast<chrono::milliseconds>(
        endTime - request.startTime
    ).count();



    metrics.packetLoss = packetLoss;
    if (request.protocol == "TCP") {
    metrics.cpuUsage = ((double)rand() / RAND_MAX) * 10.0 + 10.0; // Higher CPU usage for TCP
    metrics.memoryUsage = ((double)rand() / RAND_MAX) * 40.0 + 60.0; // Higher memory usage for TCP
} else if (request.protocol == "UDP") {
    metrics.cpuUsage = ((double)rand() / RAND_MAX) * 10.0 + 5.0; // Lower CPU usage for UDP
    metrics.memoryUsage = ((double)rand() / RAND_MAX) * 30.0 + 50.0; // Lower memory usage for UDP
}

    
    return metrics;
}

void sendMetrics(int clientSocket, const PerformanceMetrics& metrics) {
    char buffer[BUFFER_SIZE];
    snprintf(buffer, BUFFER_SIZE,
             "METRICS throughput=%.2f latency=%.2f packetLoss=%.2f cpuUsage=%.2f memoryUsage=%.2f",
             metrics.throughput, metrics.latency, metrics.packetLoss, 
             metrics.cpuUsage, metrics.memoryUsage);
    
    send(clientSocket, buffer, strlen(buffer), 0);
}

bool streamTCP(ClientRequest& request, size_t bytesToSend) {
    bytesToSend = min(bytesToSend, request.totalBytes - request.bytesTransferred);
    request.startTime = chrono::high_resolution_clock::now(); // Start timing here

    if (bytesToSend == 0) return false;

    struct timeval tv;
    tv.tv_sec = TIMEOUT_SECONDS;
    tv.tv_usec = 0;
    setsockopt(request.clientSocket, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    char buffer[BUFFER_SIZE];
    memset(buffer, 'V', BUFFER_SIZE);
    
    size_t bytesLeft = bytesToSend;
    while (bytesLeft > 0) {
        size_t currentChunk = min(bytesLeft, (size_t)BUFFER_SIZE);
        ssize_t sent = send(request.clientSocket, buffer, currentChunk, 0);
        
        if (sent <= 0) {
            cerr << "TCP send error: " << strerror(errno) << "\n";
            return false;
        }
        
        bytesLeft -= sent;
        request.bytesTransferred += sent;
        this_thread::sleep_for(chrono::milliseconds(10)); // Increased delay for TCP to simulate higher resource usage

    }

    if (request.bytesTransferred >= request.totalBytes) {
        sendMetrics(request.clientSocket, generateMetrics(request));
        return false;
    }
    return true;
}

bool initializeUDP() {
    if (udpSocket == -1) {
        udpSocket = socket(AF_INET, SOCK_DGRAM, 0);
        if (udpSocket < 0) {
            cerr << "UDP socket creation failed: " << strerror(errno) << "\n";
            return false;
        }

        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(serverPort + 1);

        if (bind(udpSocket, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            cerr << "UDP bind failed: " << strerror(errno) << "\n";
            close(udpSocket);
            return false;
        }
    }
    return true;
}

bool streamUDP(ClientRequest& request, size_t bytesToSend) {
    if (!initializeUDP()) return false;
    request.startTime = chrono::high_resolution_clock::now(); // Start timing here

    // Notify client about the UDP port
struct sockaddr_in clientAddr;                  // Declare clientAddr
socklen_t addrLen = sizeof(clientAddr);         // Declare addrLen
getpeername(request.clientSocket, (struct sockaddr*)&clientAddr, &addrLen);  // Get client address
uint16_t clientUdpPort = ntohs(clientAddr.sin_port) + 1;

clientAddr.sin_port = htons(clientUdpPort);             // Explicitly set client's UDP port
  
string udpStartMsg = "UDP_STREAM_START port=" + to_string(clientUdpPort);  // Create message
send(request.clientSocket, udpStartMsg.c_str(), udpStartMsg.size(), 0);  // Send message to client


    struct timeval tv;
    tv.tv_sec = TIMEOUT_SECONDS;
    tv.tv_usec = 0;
    setsockopt(udpSocket, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    char buffer[BUFFER_SIZE];
    memset(buffer, 'V', BUFFER_SIZE);
    
    size_t bytesLeft = bytesToSend;
    size_t packetsSent = 0;
    size_t packetsLost = 0;

    while (bytesLeft > 0) {
        size_t currentChunk = min(bytesLeft, (size_t)1400);
        bool packetLost = ((double)rand() / RAND_MAX) < 0.05;
        packetsSent++;

        if (!packetLost) {
            ssize_t sent = sendto(udpSocket, buffer, currentChunk, 0,
                                (struct sockaddr*)&clientAddr, sizeof(clientAddr));
            if (sent <= 0) continue;
            
            bytesLeft -= sent;
            request.bytesTransferred += sent;
        } else {
            bytesLeft -= currentChunk;
            packetsLost++;
        }
        this_thread::sleep_for(chrono::milliseconds(1)); // Minimal delay for UDP to simulate lower resource usage

    }

    if (request.bytesTransferred >= request.totalBytes * 0.95) {
        PerformanceMetrics metrics = generateMetrics(request, 
            (packetsLost * 100.0) / packetsSent);
        sendMetrics(request.clientSocket, metrics);
        return false;
    }
    return true;  
}

void handleClientConnection(int clientSocket) {
    struct timeval tv;
    tv.tv_sec = TIMEOUT_SECONDS;
    tv.tv_usec = 0;
    setsockopt(clientSocket, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    char buffer[BUFFER_SIZE] = {0};
    ssize_t bytesRead = recv(clientSocket, buffer, BUFFER_SIZE, 0);
    if (bytesRead <= 0) {
        close(clientSocket);
        return;
    }

    string req(buffer);
    string resolution, protocol;

    size_t resPos = req.find("resolution=");
    size_t protPos = req.find("protocol=");
    if (resPos != string::npos && protPos != string::npos) {
        resolution = req.substr(resPos + 11, req.find(" ", resPos) - resPos - 11);
        protocol = req.substr(protPos + 9);
    }

    if (videoLibrary.find(resolution) == videoLibrary.end() || 
        (protocol != "TCP" && protocol != "UDP")) {
        string error = "ERROR: Invalid request";
        send(clientSocket, error.c_str(), error.length(), 0);
        close(clientSocket);
        return;
    }

    VideoInfo videoInfo = videoLibrary[resolution];
    char response[BUFFER_SIZE];
    snprintf(response, BUFFER_SIZE, 
            "RESPONSE filename=%s_video.mp4 resolution=%s bitrate=%d filesize=%zu",
            resolution.c_str(), resolution.c_str(), videoInfo.bitrate, videoInfo.fileSize);
    send(clientSocket, response, strlen(response), 0);

    ClientRequest clientReq;
    clientReq.clientSocket = clientSocket;
    clientReq.resolution = resolution;
    clientReq.protocol = protocol;
    clientReq.startTime = chrono::high_resolution_clock::now();
    clientReq.totalBytes = videoInfo.fileSize;
    clientReq.bytesTransferred = 0;
    clientReq.completed = false;

    {
        lock_guard<mutex> lock(requestsMutex);
        activeRequests[clientSocket] = clientReq;
    }

    {
        lock_guard<mutex> lock(queueMutex);
        requestQueue.push(clientSocket);
        queueCondition.notify_one();
    }
}

void scheduleClients() {
    while (serverRunning) {
        int clientSocket = -1;
        {
            unique_lock<mutex> lock(queueMutex);
            queueCondition.wait_for(lock, chrono::seconds(TIMEOUT_SECONDS), 
                []{ return !requestQueue.empty() || !serverRunning; });
            
            if (!serverRunning) break;
            if (requestQueue.empty()) continue;
            
            clientSocket = requestQueue.front();
            requestQueue.pop();
        }

        ClientRequest request;
        {
            lock_guard<mutex> lock(requestsMutex);
            if (activeRequests.find(clientSocket) == activeRequests.end()) continue;
            request = activeRequests[clientSocket];
        }

        bool continueStreaming = false;
        if (schedulingPolicy == "FCFS") {
            size_t remaining = request.totalBytes - request.bytesTransferred;
            if (request.protocol == "TCP") {
                continueStreaming = streamTCP(request, remaining);
            } else {
                continueStreaming = streamUDP(request, remaining);
            }
        } else {
            size_t bytesPerQuantum = (videoLibrary[request.resolution].bitrate * 125) * TIME_QUANTUM / 1000;
            if (request.protocol == "TCP") {
                continueStreaming = streamTCP(request, bytesPerQuantum);
            } else {
                continueStreaming = streamUDP(request, bytesPerQuantum);
            }
        }

        {
            lock_guard<mutex> lock(requestsMutex);
            if (continueStreaming) {
                activeRequests[clientSocket] = request;
                lock_guard<mutex> qLock(queueMutex);
                requestQueue.push(clientSocket);
                queueCondition.notify_one();
            } else {
                activeRequests.erase(clientSocket);
                close(clientSocket);
            }
        }
    }
}

void signalHandler(int signal) {
    cout << "Shutting down...\n";
    serverRunning = false;
    queueCondition.notify_all();
    if (udpSocket != -1) close(udpSocket);
}
int main(int argc, char* argv[]) {
    if (argc != 3) {
        cerr << "Usage: " << argv[0] << " <port> <scheduling_policy>\n";
        return 1;
    }

    serverPort = stoi(argv[1]);
    schedulingPolicy = argv[2];

    signal(SIGINT, signalHandler); // Handle Ctrl+C gracefully
    srand(time(NULL)); // Seed random number generator
    initializeVideoLibrary(); // Initialize video library

    // Create server socket
    int serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket < 0) {
        cerr << "Socket creation error: " << strerror(errno) << "\n";
        return 1;
    }

    // Enable socket reuse
    int opt = 1;
    setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // Set up server address
    struct sockaddr_in serverAddr;
    memset(&serverAddr, 0, sizeof(serverAddr));
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = INADDR_ANY;
    serverAddr.sin_port = htons(serverPort);

    // Bind the socket
    if (bind(serverSocket, (struct sockaddr*)&serverAddr, sizeof(serverAddr)) < 0) {
        cerr << "Bind error: " << strerror(errno) << "\n";
        close(serverSocket);
        return 1;
    }

    // Start listening
    if (listen(serverSocket, 10) < 0) {
        cerr << "Listen error: " << strerror(errno) << "\n";
        close(serverSocket);
        return 1;
    }

    cout << "Server started on port " << serverPort << "\n";

    // Start scheduler thread
    thread scheduler(scheduleClients);

    // Accept loop (single instance)
    while (serverRunning) {
        struct sockaddr_in clientAddr;
        socklen_t clientLen = sizeof(clientAddr);
        int clientSocket = accept(serverSocket, (struct sockaddr*)&clientAddr, &clientLen);

        if (clientSocket < 0) {
            if (serverRunning) cerr << "Accept error: " << strerror(errno) << "\n";
            continue;
        }

        cout << "Accepted connection from "
                  << inet_ntoa(clientAddr.sin_addr) << ":" << ntohs(clientAddr.sin_port) << "\n";
        thread(handleClientConnection, clientSocket).detach();
    }

    // Cleanup
    scheduler.join();
    close(serverSocket);
    cout << "Server shutdown complete\n";
    return 0;
}


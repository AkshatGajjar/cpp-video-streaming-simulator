#include <iostream>
#include <string>
#include <cstring>
#include <chrono>
#include <thread>
#include <fstream>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/time.h>
#include <sys/select.h>
#include <errno.h>
#include <iomanip>
using namespace std;
#define BUFFER_SIZE 8192

// Performance metrics structure
struct PerformanceMetrics {
    double throughput; // Mbps
    double latency; // ms
    double packetLoss; // percentage (UDP only)
    double cpuUsage; // percentage
    double memoryUsage; // MB
};

// Function prototypes
bool connectToServer(const  string& serverIP, int serverPort, int& socket_fd);
bool requestVideo(int socket_fd, const  string& resolution, const  string& protocol);
bool receiveVideoTCP(int socket_fd);
bool receiveVideoUDP(int socket_fd, const  string& serverIP, int serverPort);
void displayMetrics(const PerformanceMetrics& metrics);
bool parseMetrics(const char* buffer, PerformanceMetrics& metrics);
void setSocketTimeout(int socket_fd, int seconds);
void setNonBlocking(int sockfd);
void setBlocking(int sockfd);

// Connect to server
bool connectToServer(const  string& serverIP, int serverPort, int& socket_fd) {
    // Create socket
    socket_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_fd < 0) {
         cerr << "Error: Socket creation failed: " << strerror(errno) <<  endl;
        return false;
    }
    
    // Set up server address
    struct sockaddr_in serverAddr;
    memset(&serverAddr, 0, sizeof(serverAddr));
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(serverPort);
    
    // Convert IP address to binary
    if (inet_pton(AF_INET, serverIP.c_str(), &serverAddr.sin_addr) <= 0) {
         cerr << "Error: Invalid address/ Address not supported: " << strerror(errno) <<  endl;
        close(socket_fd);
        return false;
    }
    
    // Connect to server
    if (connect(socket_fd, (struct sockaddr*)&serverAddr, sizeof(serverAddr)) < 0) {
         cerr << "Error: Connection failed: " << strerror(errno) <<  endl;
        close(socket_fd);
        return false;
    }
    
    return true;
}

// Set socket to non-blocking mode
void setNonBlocking(int sockfd) {
    int flags = fcntl(sockfd, F_GETFL, 0);
    fcntl(sockfd, F_SETFL, flags | O_NONBLOCK);
}

// Set socket to blocking mode
void setBlocking(int sockfd) {
    int flags = fcntl(sockfd, F_GETFL, 0);
    fcntl(sockfd, F_SETFL, flags & ~O_NONBLOCK);
}

// Request video from server
bool requestVideo(int socket_fd, const  string& resolution, const  string& protocol) {
    // Prepare request message (Type 1)
     string request = "REQUEST resolution=" + resolution + " protocol=" + protocol;
    
    // Send request
    if (send(socket_fd, request.c_str(), request.length(), 0) < 0) {
         cerr << "Error: Failed to send request: " << strerror(errno) <<  endl;
        return false;
    }
    
     cout << "Sent request: " << request <<  endl;
    
    // Receive response (Type 2)
    char buffer[BUFFER_SIZE] = {0};
    ssize_t bytesRead = recv(socket_fd, buffer, BUFFER_SIZE, 0);
    
    if (bytesRead <= 0) {
         cerr << "Error: Failed to receive response: " << strerror(errno) <<  endl;
        return false;
    }
    
     string response(buffer);
    
    // Check if response is an error
    if (response.find("ERROR") == 0) {
         cerr << "Server error: " << response <<  endl;
        return false;
    }
    
    // Parse response
     string filename;
     string responseResolution;
    int bitrate = 0;
    size_t filesize = 0;
    
    // Parse each parameter in the response
    size_t filenamePos = response.find("filename=");
    if (filenamePos !=  string::npos) {
        filenamePos += 9; // Length of "filename="
        size_t filenameEnd = response.find(" ", filenamePos);
        filename = response.substr(filenamePos, (filenameEnd !=  string::npos) ? filenameEnd - filenamePos :  string::npos);
    }
    
    size_t resolutionPos = response.find("resolution=");
    if (resolutionPos !=  string::npos) {
        resolutionPos += 11; // Length of "resolution="
        size_t resolutionEnd = response.find(" ", resolutionPos);
        responseResolution = response.substr(resolutionPos, (resolutionEnd !=  string::npos) ? resolutionEnd - resolutionPos :  string::npos);
    }
    
    size_t bitratePos = response.find("bitrate=");
    if (bitratePos !=  string::npos) {
        bitratePos += 8; // Length of "bitrate="
        size_t bitrateEnd = response.find(" ", bitratePos);
         string bitrateStr = response.substr(bitratePos, (bitrateEnd !=  string::npos) ? bitrateEnd - bitratePos :  string::npos);
        try {
            bitrate =  stoi(bitrateStr);
        } catch (const  exception& e) {
             cerr << "Error parsing bitrate: " << e.what() <<  endl;
            // Use default values based on resolution
            if (resolution == "480p") bitrate = 2500;
            else if (resolution == "720p") bitrate = 5000;
            else if (resolution == "1080p") bitrate = 8000;
        }
    }
    
    size_t filesizePos = response.find("filesize=");
    if (filesizePos !=  string::npos) {
        filesizePos += 9; // Length of "filesize="
        try {
            filesize =  stoull(response.substr(filesizePos));
        } catch (const  exception& e) {
             cerr << "Error parsing filesize: " << e.what() <<  endl;
        }
    }
    
     cout << "Server will stream: " << filename <<  endl;
     cout << "Resolution: " << responseResolution <<  endl;
     cout << "Bitrate: " << bitrate << " Kbps" <<  endl;
     cout << "File size: " <<  fixed <<  setprecision(2)
          << filesize / (1024.0 * 1024.0) << " MB" <<  endl;

    return true;
}

// Set socket timeout
void setSocketTimeout(int socket_fd, int seconds) {
    struct timeval tv;
    tv.tv_sec = seconds;
    tv.tv_usec = 0;
    setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
}

// Receive video stream using TCP
bool receiveVideoTCP(int socket_fd) {
     cout << "Receiving video stream via TCP..." <<  endl;
    
    // Use select() for better control over timeouts
    fd_set readSet;
    struct timeval tv;
    char buffer[BUFFER_SIZE];
    size_t totalBytesReceived = 0;
    auto startTime =  chrono::high_resolution_clock::now();
    int timeoutCount = 0;
    const int MAX_TIMEOUTS = 5;
    
    while (timeoutCount < MAX_TIMEOUTS) {
        FD_ZERO(&readSet);
        FD_SET(socket_fd, &readSet);
        
        // Set timeout for select
        tv.tv_sec = 2;  // Check every 2 seconds
        tv.tv_usec = 0;
        
        int ready = select(socket_fd + 1, &readSet, NULL, NULL, &tv);
        
        if (ready < 0) {
             cerr << "Select error: " << strerror(errno) <<  endl;
            break;
        } else if (ready == 0) {
            // Timeout - print message and increment counter
            timeoutCount++;
             cout << "Waiting for data... (" << timeoutCount << "/" << MAX_TIMEOUTS << ")" <<  endl;
            continue;
        }
        
        // Reset timeout counter since we got activity
        timeoutCount = 0;
        
        // Data is available, read it
        memset(buffer, 0, BUFFER_SIZE);
        ssize_t bytesRead = recv(socket_fd, buffer, BUFFER_SIZE, 0);
        
        if (bytesRead <= 0) {
            if (bytesRead < 0) {
                 cerr << "Error receiving data: " << strerror(errno) <<  endl;
            }
            break;
        }
        
        // Check if we received performance metrics
        buffer[bytesRead] = '\0'; // Ensure null termination for string operations
        if (strncmp(buffer, "METRICS", 7) == 0) {
            // Parse metrics
            PerformanceMetrics metrics;
            if (parseMetrics(buffer, metrics)) {
                displayMetrics(metrics);
            }
            break;
        }
        
        // Process video data
        totalBytesReceived += bytesRead;
        
        // Print progress every 1MB
        if (totalBytesReceived % (1024 * 1024) < BUFFER_SIZE) {
             cout << "Received: " << totalBytesReceived / (1024 * 1024) << " MB" <<  endl;
        }
    }
    
    auto endTime =  chrono::high_resolution_clock::now();
    auto duration =  chrono::duration_cast< chrono::milliseconds>(endTime - startTime).count();
    
     cout << "TCP Streaming completed" <<  endl;
     cout << "Total received: " << totalBytesReceived / (1024 * 1024) << " MB in " 
              << duration / 1000.0 << " seconds" <<  endl;
    
    return totalBytesReceived > 0;
}

// Function to handle UDP stream start notification and get port
bool handleUDPStreamStart(int tcpSocket, int& assignedPort) {
    // Set non-blocking mode for TCP socket
    setNonBlocking(tcpSocket);
    
    // Poll for UDP_STREAM_START message with timeout
    char buffer[BUFFER_SIZE] = {0};
    auto startTime =  chrono::high_resolution_clock::now();
    auto timeout =  chrono::seconds(5);
    bool received = false;
    
    while (!received) {
        ssize_t bytesRead = recv(tcpSocket, buffer, BUFFER_SIZE, 0);
        
        if (bytesRead > 0) {
            buffer[bytesRead] = '\0'; // Ensure null termination
            
            // Check for UDP_STREAM_START message with port
            if (strncmp(buffer, "UDP_STREAM_START", 16) == 0) {
                // Parse assigned port
                if (sscanf(buffer, "UDP_STREAM_START port=%d", &assignedPort) == 1) {
                     cout << "Received UDP stream initiation signal with port " << assignedPort <<  endl;
                    received = true;
                    break;
                } else {
                     cerr << "Invalid UDP_STREAM_START format: " << buffer <<  endl;
                }
            } else {
                 cerr << "Unexpected message: " << buffer <<  endl;
            }
        } else if (bytesRead < 0) {
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                 cerr << "Error receiving UDP start signal: " << strerror(errno) <<  endl;
                setBlocking(tcpSocket); // Return to blocking mode before exiting
                return false;
            }
            // EAGAIN/EWOULDBLOCK is expected with non-blocking socket
        }
        
        // Check timeout
        auto now =  chrono::high_resolution_clock::now();
        if (now - startTime > timeout) {
             cerr << "Timeout waiting for UDP stream initiation" <<  endl;
            setBlocking(tcpSocket); // Return to blocking mode before exiting
            return false;
        }
        
        // Small sleep to prevent CPU hogging
         this_thread::sleep_for( chrono::milliseconds(100));
    }
    
    // Return to blocking mode
    setBlocking(tcpSocket);
    return true;
}

// Create and configure UDP socket for receiving with dynamic port
bool setupUDPSocket(int& udpSocket, int assignedPort) {
    // Create UDP socket
    udpSocket = socket(AF_INET, SOCK_DGRAM, 0);
    if (udpSocket < 0) {
         cerr << "Error: UDP socket creation failed: " << strerror(errno) <<  endl;
        return false;
    }
    
    // Enable socket reuse
    int opt = 1;
    if (setsockopt(udpSocket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
         cerr << "Error: Failed to set UDP socket options: " << strerror(errno) <<  endl;
        close(udpSocket);
        return false;
    }
    
    // Bind to the assigned port
    struct sockaddr_in clientAddr;
    memset(&clientAddr, 0, sizeof(clientAddr));
    clientAddr.sin_family = AF_INET;
    clientAddr.sin_addr.s_addr = INADDR_ANY;
    clientAddr.sin_port = htons(assignedPort); // Use the port from UDP_STREAM_START
clientAddr.sin_addr.s_addr = INADDR_ANY;   // Bind to all interfaces

clientAddr.sin_addr.s_addr = INADDR_ANY;   // Bind to all interfaces

    if (bind(udpSocket, (struct sockaddr*)&clientAddr, sizeof(clientAddr)) < 0) {
         cerr << "Error: Failed to bind UDP socket to port " << assignedPort 
                  << ": " << strerror(errno) <<  endl;
        close(udpSocket);
        return false;
    }
    
     cout << "UDP socket bound to dynamically assigned port " << assignedPort <<  endl;
    return true;
}

// Receive video stream using UDP
bool receiveVideoUDP(int tcpSocket, const  string& serverIP, int serverPort) {
    // Get dynamically assigned port from server
    int assignedPort = -1;
    if (!handleUDPStreamStart(tcpSocket, assignedPort)) {
        return false;
    }
    
    // Set up UDP socket with assigned port
    int udpSocket;
    if (!setupUDPSocket(udpSocket, assignedPort)) {
        return false;
    }
    
    // Start receiving UDP data
     cout << "Starting UDP video streaming..." <<  endl;
    
    char buffer[BUFFER_SIZE];
    size_t totalBytesReceived = 0;
    auto startTime =  chrono::high_resolution_clock::now();
    int timeoutCount = 0;
    const int MAX_TIMEOUTS = 5;
    
    // Set up server address for receiving
    struct sockaddr_in serverAddr;
    memset(&serverAddr, 0, sizeof(serverAddr));
    serverAddr.sin_family = AF_INET;
    inet_pton(AF_INET, serverIP.c_str(), &serverAddr.sin_addr);
    memset(&serverAddr, 0, sizeof(serverAddr));
socklen_t serverAddrLen = sizeof(serverAddr);
    
    
    // Use select for better timeout control
    fd_set readfds;
    struct timeval tv;
    
    // Receive video data
    while (timeoutCount < MAX_TIMEOUTS) {
        // Set up select
        FD_ZERO(&readfds);
        FD_SET(udpSocket, &readfds);
        FD_SET(tcpSocket, &readfds);
        
        // Timeout for select
        tv.tv_sec = 2;
        tv.tv_usec = 0;
        
        int maxfd =  max(tcpSocket, udpSocket) + 1;
        int activity = select(maxfd, &readfds, NULL, NULL, &tv);
        
        if (activity < 0) {
             cerr << "Select error: " << strerror(errno) <<  endl;
            break;
        }
        
        if (activity == 0) {
            // Timeout - no data available
            timeoutCount++;
             cout << "UDP receive timeout " << timeoutCount << "/" << MAX_TIMEOUTS <<  endl;
            continue;
        }
        
        // Check if TCP socket has data (could be metrics)
        if (FD_ISSET(tcpSocket, &readfds)) {
            memset(buffer, 0, BUFFER_SIZE);
            ssize_t bytesRead = recv(tcpSocket, buffer, BUFFER_SIZE, 0);
            
            if (bytesRead > 0) {
                if (strncmp(buffer, "METRICS", 7) == 0) {
                    // Parse metrics
                    PerformanceMetrics metrics;
                    if (parseMetrics(buffer, metrics)) {
                        displayMetrics(metrics);
                        close(udpSocket);
                        return true;
                    }
                } else {
                    // cout << "Received unexpected TCP data: " << buffer <<  endl;
                }
            }
        }
        
        // Check if UDP socket has data
        if (FD_ISSET(udpSocket, &readfds)) {
            memset(buffer, 0, BUFFER_SIZE);
            ssize_t bytesRead = recvfrom(udpSocket, buffer, BUFFER_SIZE, 0, 
                                       (struct sockaddr*)&serverAddr, &serverAddrLen);
            
            if (bytesRead > 0) {
                // Reset timeout counter
                timeoutCount = 0;
                
                // Process received data
                totalBytesReceived += bytesRead;
                
                // Print progress
                if (totalBytesReceived % (1024 * 1024) < BUFFER_SIZE) {
                     cout << "Received: " << totalBytesReceived / (1024 * 1024) << " MB" <<  endl;
                }
            }
        }
    }
    
    // Get metrics from TCP socket if we haven't already
    if (timeoutCount >= MAX_TIMEOUTS) {
        // Set explicit timeout for final metrics check
        setSocketTimeout(tcpSocket, 5);
        
        memset(buffer, 0, BUFFER_SIZE);
        ssize_t bytesRead = recv(tcpSocket, buffer, BUFFER_SIZE, 0);
        
        if (bytesRead > 0 && strncmp(buffer, "METRICS", 7) == 0) {
            // Parse metrics
            PerformanceMetrics metrics;
            if (parseMetrics(buffer, metrics)) {
                displayMetrics(metrics);
            }
        } else {
             cout << "No final metrics received from server" <<  endl;
        }
    }
    
    auto endTime =  chrono::high_resolution_clock::now();
    auto duration =  chrono::duration_cast< chrono::milliseconds>(endTime - startTime).count();
    
     cout << "UDP Streaming completed" <<  endl;
     cout << "Total received: " << totalBytesReceived / (1024 * 1024) << " MB in " 
              << duration / 1000.0 << " seconds" <<  endl;
    
    close(udpSocket);
    return totalBytesReceived > 0;
}

// Parse performance metrics from server response
bool parseMetrics(const char* buffer, PerformanceMetrics& metrics) {
    return sscanf(buffer, "METRICS throughput=%lf latency=%lf packetLoss=%lf cpuUsage=%lf memoryUsage=%lf",
                 &metrics.throughput, &metrics.latency, &metrics.packetLoss, 
                 &metrics.cpuUsage, &metrics.memoryUsage) == 5;
}

// Display performance metrics
void displayMetrics(const PerformanceMetrics& metrics) {
     cout << "\n--- Performance Metrics ---" <<  endl;
     cout << "Throughput: " << metrics.throughput << " Mbps" <<  endl;
     cout << "Latency: " << metrics.latency << " ms" <<  endl;
     cout << "Packet Loss: " << metrics.packetLoss << "%" <<  endl;
     cout << "CPU Usage: " << metrics.cpuUsage << "%" <<  endl;
     cout << "Memory Usage: " << metrics.memoryUsage << " MB" <<  endl;
     cout << "---------------------------" <<  endl;
}

int main(int argc, char* argv[]) {
    // Check command line arguments
    if (argc != 5) {
         cerr << "Usage: " << argv[0] << " <Server_IP> <Server_Port> <Mode: TCP/UDP> <Resolution: 480p/720p/1080p>" <<  endl;
        return 1;
    }
    
    // Parse command line arguments
     string serverIP = argv[1];
    int serverPort =  stoi(argv[2]);
     string protocol = argv[3];
     string resolution = argv[4];
    
    // Validate protocol
    if (protocol != "TCP" && protocol != "UDP") {
         cerr << "Invalid protocol. Use TCP or UDP." <<  endl;
        return 1;
    }
    
    // Validate resolution
    if (resolution != "480p" && resolution != "720p" && resolution != "1080p") {
         cerr << "Invalid resolution. Use 480p, 720p, or 1080p." <<  endl;
        return 1;
    }
    
     cout << "Video Streaming Client" <<  endl;
     cout << "======================" <<  endl;
     cout << "Server: " << serverIP << ":" << serverPort <<  endl;
     cout << "Protocol: " << protocol <<  endl;
     cout << "Resolution: " << resolution <<  endl;
    
    // Phase 1: Connection Phase
    int socketFd;
    if (!connectToServer(serverIP, serverPort, socketFd)) {
        return 1;
    }
    
     cout << "Connected to server" <<  endl;
    
    // Request video
    if (!requestVideo(socketFd, resolution, protocol)) {
        close(socketFd);
        return 1;
    }
    
    // Phase 2: Video Streaming Phase
    bool success = false;
    if (protocol == "TCP") {
        success = receiveVideoTCP(socketFd);
    } else {
        success = receiveVideoUDP(socketFd, serverIP, serverPort);
    }
    
    // Close socket
    close(socketFd);
    
    return success ? 0 : 1;
}


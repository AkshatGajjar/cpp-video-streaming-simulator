# C++ Video Streaming Simulator

A comprehensive client-server application written in C++ that simulates a video streaming service. The primary objective of this project is to analyze and compare the performance of **TCP** and **UDP** protocols under different server-side CPU scheduling policies.

## Key Features

-   **Dual Protocol Support**: Implements streaming over both reliable, connection-oriented **TCP** and fast, best-effort **UDP**.
-   **Multithreaded Server**: Utilizes `std::thread`, `std::mutex`, and `std::condition_variable` to handle multiple client connections concurrently and process requests from a shared queue.
-   **CPU Scheduling Policies**: Implements and compares two classic scheduling algorithms on the server to manage client requests:
    -   **First-Come-First-Serve (FCFS)**: Processes requests in the order they are received.
    -   **Round-Robin (RR)**: Allocates a fixed time quantum to each client request to ensure fair resource distribution.
-   **In-Depth Performance Analysis**: The simulation measures and reports key performance metrics for each streaming session:
    -   Throughput (Mbps)
    -   Latency (ms)
    -   Packet Loss (%)
    -   CPU & Memory Usage (%) (Simulated)
-   **Virtualized Environment Testing**: Designed and validated across multiple network configurations to simulate real-world scenarios:
    -   Host-to-Host
    -   VM-to-Host
    -   Host-to-VM
    -   VM-to-VM (using VMware)

## Technologies Used

-   **Language**: C++11
-   **Networking**: POSIX Sockets API (TCP/IP & UDP)
-   **Concurrency**: C++ Standard Library (`<thread>`, `<mutex>`, `<condition_variable>`)
-   **Testing Environment**: VMware for virtualization

## Getting Started

Follow these instructions to compile and run the project on your local machine.

### Prerequisites

You will need a modern C++ compiler that supports the C++11 standard, such as `g++`.

-   **Linux (Ubuntu/Debian)**:
    ```sh
    sudo apt-get update
    sudo apt-get install build-essential
    ```
-   **macOS**: Install Xcode Command Line Tools.
-   **Windows**: Use Windows Subsystem for Linux (WSL).

### Compilation

Open your terminal, navigate to the project directory, and run the following commands to compile the server and client executables.

```sh
# Compile the server (requires the pthread library for std::thread)
g++ -o server server.cpp -std=c++11 -pthread

# Compile the client
g++ -o client client.cpp -std=c++11
```

This will create two executable files: `server` and `client`.

### Usage

1.  **Start the Server**

    First, run the server executable, specifying a port number and a scheduling policy (`FCFS` or `RR`).

    **Format:**
    ```sh
    ./server <port> <scheduling_policy>
    ```

    **Example:**
    ```sh
    ./server 8080 FCFS
    ```
    The server is now running and waiting for client connections.

2.  **Start the Client**

    In a new terminal window, run the client executable. You need to provide the server's IP address, port, the desired protocol (`TCP` or `UDP`), and the video resolution.

    **Format:**
    ```sh
    ./client <server_ip> <server_port> <protocol> <resolution>
    ```

    **Example (connecting to a server on the same machine):**
    ```sh
    ./client 127.0.0.1 8080 TCP 720p
    ```

    **Another Example (UDP):**
    ```sh
    ./client 127.0.0.1 8080 UDP 1080p
    ```
    The client will connect, request the video, and after the simulated stream is complete, it will print the performance metrics received from the server.

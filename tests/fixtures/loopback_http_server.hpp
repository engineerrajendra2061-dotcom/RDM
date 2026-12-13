#pragma once

#include <atomic>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace rdm::test {

struct HttpRequest {
    std::string method;
    std::string target;
    std::map<std::string, std::string> headers;
};

struct HttpTestReply {
    int status_code{200};
    std::string status_text{"OK"};
    std::map<std::string, std::string> headers;
    std::string body;
    bool send_content_length{true};
    bool send_body{true};
};

class LoopbackHttpServer {
public:
    using Handler = std::function<HttpTestReply(const HttpRequest&)>;

    explicit LoopbackHttpServer(Handler handler) : handler_(std::move(handler)) {
        Start();
    }

    ~LoopbackHttpServer() {
        Stop();
    }

    LoopbackHttpServer(const LoopbackHttpServer&) = delete;
    LoopbackHttpServer& operator=(const LoopbackHttpServer&) = delete;

    [[nodiscard]] std::uint16_t Port() const noexcept { return port_; }
    [[nodiscard]] std::string BaseUrl() const {
        return "http://127.0.0.1:" + std::to_string(port_);
    }

    void Stop() {
        if (!running_.exchange(false)) {
            return;
        }
        if (thread_.joinable()) {
            thread_.join();
        }
        CloseSocket(listen_fd_);
#if defined(_WIN32)
        listen_fd_ = INVALID_SOCKET;
        WSACleanup();
#else
        listen_fd_ = -1;
#endif
    }

private:
#if defined(_WIN32)
    using SocketHandle = SOCKET;
    static void CloseSocket(SocketHandle s) {
        if (s != INVALID_SOCKET) {
            closesocket(s);
        }
    }
    SocketHandle listen_fd_{INVALID_SOCKET};
#else
    using SocketHandle = int;
    static void CloseSocket(SocketHandle s) {
        if (s >= 0) {
            ::close(s);
        }
    }
    SocketHandle listen_fd_{-1};
#endif

    void Start() {
#if defined(_WIN32)
        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            throw std::runtime_error("WSAStartup failed");
        }
#endif
        listen_fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
#if defined(_WIN32)
        if (listen_fd_ == INVALID_SOCKET) {
#else
        if (listen_fd_ < 0) {
#endif
            throw std::runtime_error("Failed to create loopback socket");
        }

        int opt = 1;
        ::setsockopt(listen_fd_, SOL_SOCKET, SO_REUSEADDR,
                     reinterpret_cast<const char*>(&opt), sizeof(opt));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;

        if (::bind(listen_fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
            CloseSocket(listen_fd_);
            throw std::runtime_error("Failed to bind loopback socket");
        }
        if (::listen(listen_fd_, 32) != 0) {
            CloseSocket(listen_fd_);
            throw std::runtime_error("Failed to listen on loopback socket");
        }

        socklen_t len = sizeof(addr);
        if (::getsockname(listen_fd_, reinterpret_cast<sockaddr*>(&addr), &len) != 0) {
            CloseSocket(listen_fd_);
            throw std::runtime_error("getsockname failed");
        }
        port_ = ntohs(addr.sin_port);
        running_.store(true);

        thread_ = std::thread([this]() { ServeLoop(); });
    }

    static std::string ToLower(std::string_view input) {
        std::string out;
        out.reserve(input.size());
        for (char ch : input) {
            out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
        }
        return out;
    }

    void HandleClient(SocketHandle client) {
        std::string raw;
        char buf[4096];
        while (raw.find("\r\n\r\n") == std::string::npos && raw.size() < 65536) {
            const auto n = ::recv(client, buf, sizeof(buf), 0);
            if (n <= 0) {
                break;
            }
            raw.append(buf, static_cast<std::size_t>(n));
        }

        const std::size_t hdr_end = raw.find("\r\n\r\n");
        if (hdr_end == std::string::npos) {
            CloseSocket(client);
            return;
        }

        std::istringstream iss(raw.substr(0, hdr_end));
        std::string req_line;
        std::getline(iss, req_line);
        if (!req_line.empty() && req_line.back() == '\r') {
            req_line.pop_back();
        }

        HttpRequest req;
        {
            std::istringstream line_ss(req_line);
            std::string version;
            line_ss >> req.method >> req.target >> version;
        }

        std::string line;
        while (std::getline(iss, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            const std::size_t colon = line.find(':');
            if (colon != std::string::npos) {
                std::string k = ToLower(line.substr(0, colon));
                std::string v = line.substr(colon + 1);
                while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) {
                    v.erase(v.begin());
                }
                req.headers.emplace(std::move(k), std::move(v));
            }
        }

        const HttpTestReply reply = handler_(req);

        std::ostringstream out;
        out << "HTTP/1.1 " << reply.status_code << " " << reply.status_text << "\r\n";
        for (const auto& [k, v] : reply.headers) {
            out << k << ": " << v << "\r\n";
        }
        if (reply.send_content_length &&
            reply.headers.find("Content-Length") == reply.headers.end()) {
            out << "Content-Length: " << reply.body.size() << "\r\n";
        }
        out << "Connection: close\r\n\r\n";
        if (reply.send_body && req.method != "HEAD") {
            out << reply.body;
        }

        const std::string serialized = out.str();
        std::size_t sent = 0;
        while (sent < serialized.size()) {
#if defined(_WIN32)
            const int chunk = static_cast<int>(serialized.size() - sent);
#else
            const std::size_t chunk = serialized.size() - sent;
#endif
            const auto n = ::send(client, serialized.data() + sent, chunk, 0);
            if (n <= 0) {
                break;
            }
            sent += static_cast<std::size_t>(n);
        }
        CloseSocket(client);
    }

    void ServeLoop() {
        while (running_.load()) {
#if defined(_WIN32)
            fd_set readfds;
            FD_ZERO(&readfds);
            FD_SET(listen_fd_, &readfds);
            timeval tv{0, 50000};
            const int ready = ::select(0, &readfds, nullptr, nullptr, &tv);
#else
            pollfd pfd{};
            pfd.fd = listen_fd_;
            pfd.events = POLLIN;
            const int ready = ::poll(&pfd, 1, 50);
#endif
            if (ready <= 0) {
                continue;
            }
            sockaddr_in peer{};
            socklen_t peer_len = sizeof(peer);
            SocketHandle client = ::accept(listen_fd_, reinterpret_cast<sockaddr*>(&peer), &peer_len);
#if defined(_WIN32)
            if (client == INVALID_SOCKET) {
#else
            if (client < 0) {
#endif
                continue;
            }
            std::thread([this, client]() { HandleClient(client); }).detach();
        }
    }

    Handler handler_;
    std::uint16_t port_{0};
    std::atomic<bool> running_{false};
    std::thread thread_;
};

}  // namespace rdm::test

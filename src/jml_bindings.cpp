#include "jml_bindings.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  pragma comment(lib, "ws2_32.lib")
   using socket_t = SOCKET;
   static inline void close_sock(socket_t s) { closesocket(s); }
   static inline bool sock_invalid(socket_t s) { return s == INVALID_SOCKET; }
   struct WsaInit {
       WsaInit() { WSADATA d{}; WSAStartup(MAKEWORD(2,2), &d); }
       ~WsaInit() { WSACleanup(); }
   };
   static WsaInit _wsa;
#else
#  include <netdb.h>
#  include <sys/socket.h>
#  include <unistd.h>
   using socket_t = int;
   static inline void close_sock(socket_t s) { ::close(s); }
   static inline bool sock_invalid(socket_t s) { return s < 0; }
#endif

namespace micronaut::jml {
namespace {
using Json = nlohmann::json;

// Minimal blocking HTTP/1.1 POST. No chunked encoding, no redirects, timeout via SO_RCVTIMEO.
static std::string http_post(const std::string& host, int port, const std::string& path,
                              const std::string& body, int timeout_ms) {
    // Resolve
    struct addrinfo hints{}, *res = nullptr;
    hints.ai_family   = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    const auto port_str = std::to_string(port);
    if (getaddrinfo(host.c_str(), port_str.c_str(), &hints, &res) != 0 || !res)
        throw std::runtime_error("jml: cannot resolve " + host + ":" + port_str);
    struct Guard { addrinfo* p; ~Guard() { freeaddrinfo(p); } } guard{res};

    socket_t sock = ::socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (sock_invalid(sock)) throw std::runtime_error("jml: socket creation failed");
    struct SockGuard { socket_t s; ~SockGuard() { close_sock(s); } } sg{sock};

    // Connect timeout via SO_RCVTIMEO / SO_SNDTIMEO
#ifdef _WIN32
    DWORD tv = static_cast<DWORD>(timeout_ms);
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
#else
    struct timeval tv{ timeout_ms / 1000, (timeout_ms % 1000) * 1000 };
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif

    if (::connect(sock, res->ai_addr, static_cast<int>(res->ai_addrlen)) != 0)
        throw std::runtime_error("jml: cannot connect to " + host + ":" + port_str);

    // Send request
    std::ostringstream req;
    req << "POST " << path << " HTTP/1.1\r\n"
        << "Host: " << host << ":" << port << "\r\n"
        << "Content-Type: application/json\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Connection: close\r\n\r\n"
        << body;
    const auto req_str = req.str();
    const char* ptr = req_str.data();
    std::size_t left = req_str.size();
    while (left > 0) {
        const auto n = ::send(sock, ptr, static_cast<int>(left), 0);
        if (n <= 0) throw std::runtime_error("jml: send failed");
        ptr  += n;
        left -= static_cast<std::size_t>(n);
    }

    // Receive response
    std::string response;
    char buf[4096];
    for (;;) {
        const auto n = ::recv(sock, buf, sizeof(buf), 0);
        if (n <= 0) break;
        response.append(buf, static_cast<std::size_t>(n));
        if (response.size() > 64 * 1024 * 1024) break; // 64 MiB safety cap
    }

    // Strip HTTP headers
    const auto sep = response.find("\r\n\r\n");
    if (sep == std::string::npos) return response;
    return response.substr(sep + 4);
}

static std::string ndjson_to_text(const std::string& body) {
    // Ollama /api/generate returns NDJSON: one JSON object per line, each with "response" field.
    // Concatenate all "response" values.
    std::istringstream stream(body);
    std::string line, result;
    while (std::getline(stream, line)) {
        if (line.empty()) continue;
        try {
            const auto obj = Json::parse(line);
            if (obj.contains("response") && obj["response"].is_string())
                result += obj["response"].get<std::string>();
        } catch (...) {}
    }
    return result;
}
} // namespace

ModelConfig default_config() {
    ModelConfig cfg;
    if (const char* h = std::getenv("MICRONAUT_JML_HOST")) if (*h) cfg.host = h;
    if (const char* p = std::getenv("MICRONAUT_JML_PORT")) if (*p) {
        try { cfg.port = std::stoi(p); } catch (...) {}
    }
    if (const char* m = std::getenv("MICRONAUT_JML_MODEL")) if (*m) cfg.model = m;
    return cfg;
}

std::optional<std::string> model_call(const std::string& prompt,
                                      const ModelConfig& cfg_in,
                                      std::string* error) {
    ModelConfig cfg = cfg_in;
    if (cfg.host.empty()) cfg = default_config();
    try {
        const Json body = {
            {"model", cfg.model},
            {"prompt", prompt},
            {"stream", true},
            {"keep_alive", cfg.keep_alive},
        };
        const auto raw = http_post(cfg.host, cfg.port, "/api/generate",
                                   body.dump(), cfg.timeout_ms);
        const auto text = ndjson_to_text(raw);
        if (text.empty()) {
            if (error) *error = "jml: model returned empty response";
            return std::nullopt;
        }
        return text;
    } catch (const std::exception& ex) {
        if (error) *error = std::string("jml: ") + ex.what();
        return std::nullopt;
    }
}

std::string extract_think(const std::string& response, std::string* remaining) {
    const std::string open  = "<think>";
    const std::string close = "</think>";
    const auto start = response.find(open);
    if (start == std::string::npos) {
        if (remaining) *remaining = response;
        return {};
    }
    const auto end = response.find(close, start + open.size());
    if (end == std::string::npos) {
        if (remaining) *remaining = response;
        return {};
    }
    const auto think_content = response.substr(start + open.size(), end - start - open.size());
    if (remaining) {
        auto rest = response.substr(end + close.size());
        // Trim leading whitespace from rest
        const auto first = rest.find_first_not_of(" \t\r\n");
        *remaining = first == std::string::npos ? std::string{} : rest.substr(first);
    }
    return think_content;
}

std::optional<std::vector<float>> embed_encode(const std::string& text, std::string* error) {
    // Routes to Ollama POST /api/embed — same seam as model_call().
    // The vector lane (XCFE-gated, stdin-only) is not the right path here: retrieval
    // is not an admission event. If a future deployment policy requires XCFE admission,
    // the change is inside this function; call sites are unaffected.
    ModelConfig cfg = default_config();
    try {
        const Json body = {{"model", cfg.model}, {"input", text}};
        const auto raw = http_post(cfg.host, cfg.port, "/api/embed",
                                   body.dump(), cfg.timeout_ms);
        const auto resp = Json::parse(raw);
        if (!resp.contains("embeddings") || !resp["embeddings"].is_array() || resp["embeddings"].empty())
            throw std::runtime_error("no embeddings in Ollama response");
        const auto& vec = resp["embeddings"][0];
        if (!vec.is_array() || vec.empty())
            throw std::runtime_error("empty embedding vector in Ollama response");

        // Emit local audit record — same fields a XCFE binding record would need.
        const std::size_t text_hash = std::hash<std::string>{}(text);
        std::fprintf(stderr, "{\"embed_audit\":{\"text_hash\":\"%zx\",\"model\":\"%s\","
                     "\"dim\":%zu,\"source\":\"embed_tag\"}}\n",
                     text_hash, cfg.model.c_str(), static_cast<std::size_t>(vec.size()));

        std::vector<float> result;
        result.reserve(vec.size());
        for (const auto& v : vec) result.push_back(v.get<float>());
        return result;
    } catch (const std::exception& ex) {
        if (error) *error = std::string("embed: ") + ex.what();
        return std::nullopt;  // explicit failure — never a silent zero vector
    }
}

} // namespace micronaut::jml

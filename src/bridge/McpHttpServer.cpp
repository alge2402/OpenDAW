#ifdef _WIN32
#include <winsock2.h>
#else
#include <netinet/in.h>
#include <sys/socket.h>
#endif
#include "McpHttpServer.h"
#include "McpHttpIdentity.h"
#include <opendaw/bridge/ManagedMcpSettings.h>
#include <opendaw/bridge/LocalIpc.h>
#include <opendaw/UpdateGate.h>
#include <mbedtls/platform_util.h>
extern "C" {
#include <mbedtls/constant_time.h>
}
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cerrno>
#include <climits>
#include <iostream>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace opendaw::bridge
{
namespace
{
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
constexpr std::size_t maxHeaderBytes = 8192;
std::atomic<bool> stopping{};
static_assert(std::atomic<bool>::is_always_lock_free);
void stop(int) { stopping.store(true, std::memory_order_relaxed); }

bool matches(std::string_view value, std::string_view alphabet)
{
    return !value.empty() && value.find_first_not_of(alphabet) == std::string_view::npos;
}

bool number(std::string_view text, unsigned& result)
{
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), result);
    return !text.empty() && parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size();
}

std::string lower(std::string_view text)
{
    std::string value(text);
    for (auto& ch : value) if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
    return value;
}

bool allowedAddress(std::string_view address)
{
    bool loopback = false;
    return managedMcp::privateAddress(address, loopback);
}

struct Options
{
    std::string bind = "127.0.0.1", host, port, path, cert, key;
    std::string authorization, authReference, bridgeProof;
    juce::String epoch;
    bool allowWrites{}, managed{}, tls{true}, validateOnly{}, loopbackHttp{};
};

Options optionsFor(int argc, char** argv)
{
    Options result;
    std::map<std::string_view, std::string*> values{
        {"--bind", &result.bind}, {"--host", &result.host}, {"--port", &result.port},
        {"--path", &result.path}, {"--cert", &result.cert}, {"--key", &result.key}};
    for (int i = 2; i < argc; ++i)
    {
        const std::string_view arg(argv[i]);
        if (arg == "--allow-writes" && !result.allowWrites)
        {
            result.allowWrites = true;
            continue;
        }
        const auto entry = values.find(arg);
        if (entry == values.end() || i + 1 == argc || std::string_view(argv[i + 1]).starts_with("--"))
            throw std::invalid_argument("Invalid or repeated HTTPS option");
        *entry->second = argv[++i];
        values.erase(entry);
    }
    unsigned port{};
    if (!number(result.port, port) || port > 65535 || !allowedAddress(result.bind) ||
        result.path.empty() || result.path.front() != '/' || result.path.size() > 128 ||
        !matches(result.path, "/abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.~") ||
        result.cert.empty() || result.key.empty())
        throw std::invalid_argument("Provide a port (0 for auto), path, PEM certificate and PEM key, and a loopback or private IPv4 bind address");
    if (result.host.empty()) result.host = result.bind;
    if (!matches(result.host, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-.") ||
        result.host.size() > 253)
        throw std::invalid_argument("Invalid HTTPS host");
    result.host = lower(result.host);
    const auto token = juce::SystemStats::getEnvironmentVariable("OPENDAW_MCP_HTTP_TOKEN", {}).toStdString();
    if (token.size() != 64 || !matches(token, "0123456789abcdef"))
        throw std::invalid_argument("OPENDAW_MCP_HTTP_TOKEN must contain 32 random bytes encoded as lowercase hex");
    result.authorization = "Bearer " + token;
    return result;
}

Options managedOptions()
{
    std::string input;
    for (int c; (c = std::cin.get()) != '\n';)
    {
        if (c == EOF || input.size() >= 12288) throw std::invalid_argument("CONFIG");
        input.push_back(static_cast<char>(c));
    }
    struct Wipe { std::string& value; ~Wipe() { mbedtls_platform_zeroize(value.data(), value.size()); } } wipe{input};
    Json request;
    managedMcp::Settings settings;
    if (!juce::CharPointer_UTF8::isValidString(input.data(), static_cast<int>(input.size())) ||
        !decode(juce::String::fromUTF8(input.data(), static_cast<int>(input.size())), request) ||
        !managedMcp::Settings::parse(request["settings"], settings)) throw std::invalid_argument("CONFIG");
    if (const auto* error = settings.validate()) throw std::invalid_argument(error);

    Options options;
    options.managed = true;
    options.validateOnly = bool(request["validateOnly"]);
    options.tls = settings.tls();
    options.allowWrites = settings.writable;
    options.loopbackHttp = settings.mode == managedMcp::local && !settings.tls();
    options.bind = settings.bind().toStdString();
    options.host = settings.host().toStdString();
    options.port = std::to_string(settings.port);
    options.path = managedMcp::endpoint;
    options.cert = settings.certificate.toStdString();
    options.key = settings.key.toStdString();
    options.epoch = request["epoch"].toString();
    if (!options.validateOnly && juce::Uuid(options.epoch).isNull()) throw std::invalid_argument("IPC");
    if (settings.authentication && !options.validateOnly)
    {
        const auto token = request["token"].toString();
        if (!managedMcp::validToken(token)) throw std::invalid_argument("TOKEN");
        options.authorization = "Bearer " + token.toStdString();
        if (options.loopbackHttp && options.allowWrites &&
            httpIdentity::isReference(request["settings"]["tokenReference"].toString()) &&
            httpIdentity::isDigest(request["bridgeProof"].toString()))
        {
            options.authReference = request["settings"]["tokenReference"].toString().toStdString();
            options.bridgeProof = request["bridgeProof"].toString().toStdString();
        }
    }
    return options;
}

bool bridgeReady(const Options& options, bool checkEpoch)
{
    if (!checkEpoch)
    {
        // The listener's heartbeat must outlive a temporarily busy GUI. The
        // local access endpoint reads only the bridge admission flag.
        const auto status = localExchange(object({{"command", managedMcp::readinessCommand}}),
                                          400, LocalChannel::accessPing);
        if (bool(status["ok"])) return bool(status["data"]["enabled"]);
    }

    // At startup verify the owning bridge epoch. This is also the fallback
    // for headless and older bridge owners without the readiness endpoint.
    Request probe;
    probe.clientId = "opendaw-managed-listener";
    probe.name = "get_application_info";
    probe.arguments = object({});
    probe.requestId = juce::Uuid().toString();
    const auto reply = localExchange(requestJson(probe), 400);
    return bool(reply["ok"]) && bool(reply["data"]["access"]["read"]) &&
           (!checkEpoch || reply["data"]["bridge_epoch"].toString() == options.epoch);
}

void require(int code, const char* message)
{
    if (code != 0) throw std::runtime_error(message);
}

struct Tls
{
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context random;
    mbedtls_ssl_config config;
    mbedtls_x509_crt cert;
    mbedtls_pk_context key;

    Tls()
    {
        mbedtls_entropy_init(&entropy);
        mbedtls_ctr_drbg_init(&random);
        mbedtls_ssl_config_init(&config);
        mbedtls_x509_crt_init(&cert);
        mbedtls_pk_init(&key);
    }
    ~Tls()
    {
        mbedtls_ssl_config_free(&config);
        mbedtls_pk_free(&key);
        mbedtls_x509_crt_free(&cert);
        mbedtls_ctr_drbg_free(&random);
        mbedtls_entropy_free(&entropy);
    }
    std::string expiry() const
    {
        const auto& time = cert.valid_to;
        return juce::String::formatted("%04d-%02d-%02dT%02d:%02d:%02dZ",
            time.year, time.mon, time.day, time.hour, time.min, time.sec).toStdString();
    }

    static juce::MemoryBlock pemFile(const std::string& path, const char* error)
    {
        const juce::File file(juce::String::fromUTF8(path.c_str()));
        juce::MemoryBlock bytes;
        if (!file.existsAsFile() || file.getSize() <= 0 || file.getSize() > 262144 ||
            !file.loadFileAsData(bytes) || bytes.getSize() > 262144) throw std::invalid_argument(error);
        const char end = 0;
        bytes.append(&end, 1);
        return bytes;
    }

    void load(const Options& options)
    {
        constexpr unsigned char purpose[] = "OpenDAW-MCP-HTTPS";
        require(mbedtls_ctr_drbg_seed(&random, mbedtls_entropy_func, &entropy, purpose, sizeof(purpose) - 1),
                "Could not initialize TLS randomness");
        if (options.managed)
        {
            const auto certificate = pemFile(options.cert, "CERT_LOAD");
            require(mbedtls_x509_crt_parse(&cert, static_cast<const unsigned char*>(certificate.getData()),
                certificate.getSize()), "CERT_LOAD");
            auto keyBytes = pemFile(options.key, "KEY_LOAD");
            const auto status = mbedtls_pk_parse_key(&key, static_cast<const unsigned char*>(keyBytes.getData()),
                keyBytes.getSize(), nullptr, 0, mbedtls_ctr_drbg_random, &random);
            mbedtls_platform_zeroize(keyBytes.getData(), keyBytes.getSize());
            require(status, "KEY_LOAD");
            if (mbedtls_x509_time_is_past(&cert.valid_to)) throw std::invalid_argument("CERT_EXPIRED");
            if (mbedtls_x509_time_is_future(&cert.valid_from)) throw std::invalid_argument("CERT_FUTURE");
            uint32_t flags = 0;
            (void)mbedtls_x509_crt_verify(&cert, &cert, nullptr, options.host.c_str(), &flags, nullptr, nullptr);
            if ((flags & MBEDTLS_X509_BADCERT_CN_MISMATCH) != 0) throw std::invalid_argument("CERT_NAME");
            if (mbedtls_pk_check_pair(&cert.pk, &key, mbedtls_ctr_drbg_random, &random) != 0)
                throw std::invalid_argument("CERT_PAIR");
        }
        else
        {
            require(mbedtls_x509_crt_parse_file(&cert, options.cert.c_str()), "Could not load PEM certificate");
            require(mbedtls_pk_parse_keyfile(&key, options.key.c_str(), nullptr, mbedtls_ctr_drbg_random, &random),
                    "Could not load PEM private key");
        }
        require(mbedtls_pk_check_pair(&cert.pk, &key, mbedtls_ctr_drbg_random, &random),
                "TLS certificate and key do not match");
        require(mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM,
                MBEDTLS_SSL_PRESET_DEFAULT), "Could not configure TLS");
        mbedtls_ssl_conf_rng(&config, mbedtls_ctr_drbg_random, &random);
        mbedtls_ssl_conf_min_tls_version(&config, MBEDTLS_SSL_VERSION_TLS1_2);
        require(mbedtls_ssl_conf_own_cert(&config, &cert, &key), "Could not set TLS identity");
    }
};

struct Socket
{
    mbedtls_net_context net;
    Socket() { mbedtls_net_init(&net); }
    ~Socket() { mbedtls_net_free(&net); }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
};

struct Connection
{
    mbedtls_ssl_context ssl;
    Socket& socket;
    std::mutex& tlsMutex;
    Clock::time_point deadline = Clock::now() + 10s;

    bool encrypted;

    Connection(Socket& peer, Tls* tls, std::mutex& crypto) : socket(peer), tlsMutex(crypto), encrypted(tls != nullptr)
    {
        mbedtls_ssl_init(&ssl);
        if (!tls) return;
        std::lock_guard lock(tlsMutex);
        if (mbedtls_ssl_setup(&ssl, &tls->config) != 0)
        {
            mbedtls_ssl_free(&ssl);
            throw std::runtime_error("TLS setup failed");
        }
        mbedtls_ssl_set_bio(&ssl, &socket.net, mbedtls_net_send, mbedtls_net_recv, nullptr);
    }
    ~Connection()
    {
        if (!encrypted) return;
        std::lock_guard lock(tlsMutex);
        mbedtls_ssl_free(&ssl);
    }

    int step(auto action)
    {
        // TLS 1.3 uses process-wide PSA state in this Mbed TLS build.
        // Only serialize nonblocking library calls, never socket waits or dispatch.
        if (!encrypted) return action();
        std::lock_guard lock(tlsMutex);
        return action();
    }

    int io(auto action)
    {
        while (!stopping && Clock::now() < deadline)
        {
            const auto code = step(action);
            if (code != MBEDTLS_ERR_SSL_WANT_READ && code != MBEDTLS_ERR_SSL_WANT_WRITE) return code;
            const auto event = code == MBEDTLS_ERR_SSL_WANT_READ ? MBEDTLS_NET_POLL_READ : MBEDTLS_NET_POLL_WRITE;
            if (mbedtls_net_poll(&socket.net, event, 100) < 0) break;
        }
        return -1;
    }
    bool append(std::string& data, std::size_t limit)
    {
        std::array<unsigned char, 4096> bytes{};
        const auto length = std::min(bytes.size(), limit);
        const auto count = io([&] { return encrypted ? mbedtls_ssl_read(&ssl, bytes.data(), length)
                                                    : mbedtls_net_recv(&socket.net, bytes.data(), length); });
        if (count <= 0) return false;
        data.append(reinterpret_cast<const char*>(bytes.data()), std::size_t(count));
        return true;
    }
    void send(std::string_view data)
    {
        while (!data.empty())
        {
            const auto* bytes = reinterpret_cast<const unsigned char*>(data.data());
            const auto length = std::min<std::size_t>(data.size(), 4096);
            const auto count = io([&] { return encrypted ? mbedtls_ssl_write(&ssl, bytes, length)
                                                        : mbedtls_net_send(&socket.net, bytes, length); });
            if (count <= 0) return;
            data.remove_prefix(std::size_t(count));
        }
        if (encrypted && io([&] { return mbedtls_ssl_close_notify(&ssl); }) != 0) return;
        if (!encrypted)
        {
#if defined(_WIN32)
            ::shutdown(static_cast<SOCKET>(socket.net.fd), SD_SEND);
#else
            ::shutdown(socket.net.fd, SHUT_WR);
#endif
        }
        // A rejected request can still have a body in flight. Drain a bounded
        // tail so closing the TCP socket does not reset the delivered response.
        deadline = std::min(deadline, Clock::now() + 250ms);
        std::array<unsigned char, 4096> discarded{};
        for (std::size_t remaining = maxMessageBytes + maxHeaderBytes; remaining > 0;)
        {
            const auto count = io([&] { return mbedtls_net_recv(&socket.net, discarded.data(),
                std::min(discarded.size(), remaining)); });
            if (count <= 0) break;
            remaining -= std::size_t(count);
        }
    }
};

std::string_view take(std::string_view& text, std::string_view separator)
{
    const auto end = text.find(separator);
    const auto value = text.substr(0, end);
    text.remove_prefix(end == text.npos ? text.size() : end + separator.size());
    return value;
}

std::string_view trim(std::string_view text)
{
    const auto first = text.find_first_not_of(" \t");
    if (first == text.npos) return {};
    return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

McpHttpResponse route(Connection& peer, const Options& options, const McpHttpHandler& handler)
{
    std::string input;
    auto end = input.find("\r\n\r\n");
    while (end == input.npos)
    {
        if (input.size() == maxHeaderBytes) return {431};
        if (!peer.append(input, maxHeaderBytes - input.size())) return {400};
        end = input.find("\r\n\r\n");
    }
    std::string_view head(input.data(), end);
    auto line = take(head, "\r\n");
    McpHttpRequest request;
    request.method = take(line, " ");
    const auto target = take(line, " ");
    if (line != "HTTP/1.1") return {400};
    while (!head.empty())
    {
        auto field = take(head, "\r\n");
        if (field.find(':') == field.npos) return {400};
        const auto name = lower(take(field, ":"));
        if (!matches(name, "abcdefghijklmnopqrstuvwxyz0123456789!#$%&'*+-.^`_|~") ||
            std::any_of(field.begin(), field.end(), [](unsigned char ch) {
                return (ch < 32 && ch != '\t') || ch == 127;
            }) || !request.headers.emplace(name, trim(field)).second) return {400};
    }
    const auto host = lower(request.header("host"));
    if ((host != options.host + ":" + options.port && !((options.port == (options.tls ? "443" : "80")) && host == options.host)) ||
        request.headers.contains("origin")) return {403};
    if (options.loopbackHttp && (request.headers.contains("forwarded") ||
        request.headers.contains("x-forwarded-for") || request.headers.contains("x-forwarded-host") ||
        request.headers.contains("x-forwarded-proto"))) return {403};
    if (target != options.path) return {404};
    const auto auth = request.header("authorization");
    if (!options.authorization.empty() && (auth.size() != options.authorization.size() ||
        mbedtls_ct_memcmp(auth.data(), options.authorization.data(), auth.size()) != 0))
        return {401, {}, "WWW-Authenticate: Bearer realm=\"OpenDAW MCP\"\r\n"};
    request.headers.erase("authorization");
    if (request.headers.contains("transfer-encoding") || request.headers.contains("expect") ||
        request.headers.contains("content-encoding")) return {400};

    unsigned length{};
    if (request.headers.contains("content-length"))
    {
        if (!number(request.header("content-length"), length)) return {400};
        if (length > maxMessageBytes) return {413};
    }
    else if (request.method == "POST") return {411};
    if (request.method != "POST" && length) return {400};
    const auto contentType = request.header("content-type");
    auto content = std::string_view(contentType);
    if (request.method == "POST" && lower(trim(take(content, ";"))) != "application/json") return {415};
    const auto total = end + 4 + length;
    if (input.size() > total) return {400};
    while (input.size() < total)
        if (!peer.append(input, total - input.size())) return {400};
    request.body = input.substr(end + 4);
    const auto transport = options.tls ? McpHttpTransport::https
        : !options.loopbackHttp ? McpHttpTransport::lanHttp
        : options.authorization.empty() ? McpHttpTransport::loopbackSession : McpHttpTransport::loopbackToken;
    McpHttpPolicy policy{transport, options.allowWrites, {}, {}, {}};
    if (auto key = request.headers.extract("x-opendaw-client-key"); !key.empty())
    {
        auto& value = key.mapped();
        const auto verifier = httpIdentity::verifier(juce::String(value)).toStdString();
        mbedtls_platform_zeroize(value.data(), value.size());
        if (transport != McpHttpTransport::loopbackToken || options.authReference.empty())
            return {403};
        if (verifier.empty()) return {401};
        policy.verifier = verifier;
        policy.reference = options.authReference;
        policy.bridgeProof = options.bridgeProof;
    }
    return handler(request, std::move(policy));
}

std::string serialize(const McpHttpResponse& response)
{
    static const std::map<int, std::string_view> statuses{
        {200, "OK"}, {202, "Accepted"}, {204, "No Content"}, {400, "Bad Request"}, {401, "Unauthorized"},
        {403, "Forbidden"}, {404, "Not Found"}, {405, "Method Not Allowed"}, {406, "Not Acceptable"},
        {411, "Length Required"}, {413, "Content Too Large"}, {415, "Unsupported Media Type"},
        {431, "Request Header Fields Too Large"}, {500, "Internal Server Error"}, {503, "Service Unavailable"}};
    return "HTTP/1.1 " + std::to_string(response.status) + " " + std::string(statuses.at(response.status)) +
           "\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n" +
           response.headers + (response.body.empty() ? "" : "Content-Type: application/json\r\n") +
           (response.status == 204 ? "" : "Content-Length: " + std::to_string(response.body.size()) + "\r\n") +
           "\r\n" + response.body;
}
}

std::string McpHttpRequest::header(std::string_view name) const
{
    const auto entry = headers.find(name);
    return entry == headers.end() ? std::string{} : entry->second;
}

namespace
{
void bindEndpoint(Socket& listener, const Options& options)
{
#if defined(_WIN32)
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) throw std::runtime_error("BIND");
    struct SocketLibrary { ~SocketLibrary() { WSACleanup(); } };
    static const SocketLibrary cleanup;
    const auto descriptor = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (descriptor == INVALID_SOCKET) throw std::runtime_error("BIND");
    if (descriptor > INT_MAX) { closesocket(descriptor); throw std::runtime_error("BIND"); }
    listener.net.fd = static_cast<int>(descriptor);
    BOOL exclusive = TRUE;
    if (setsockopt(descriptor, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive),
                   sizeof(exclusive)) != 0) throw std::runtime_error("BIND");
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<unsigned short>(std::stoi(options.port)));
    address.sin_addr.s_addr = inet_addr(options.bind.c_str());
    if (::bind(descriptor, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0)
    {
        const auto code = WSAGetLastError();
        throw std::runtime_error(code == WSAEADDRINUSE || code == WSAEACCES ? "PORT_BUSY" : "BIND");
    }
    if (::listen(descriptor, 16) != 0) throw std::runtime_error("BIND");
#else
    if (mbedtls_net_bind(&listener.net, options.bind.c_str(), options.port.c_str(), MBEDTLS_NET_PROTO_TCP) != 0)
        throw std::runtime_error(errno == EADDRINUSE ? "PORT_BUSY" : "BIND");
#endif
    require(mbedtls_net_set_nonblock(&listener.net), "BIND");
}

int serve(Options options, const McpHttpHandler& handler)
{
    std::vector<std::unique_ptr<Tls>> tls(4);
    if (options.tls)
        for (auto& worker : tls)
        {
            worker = std::make_unique<Tls>();
            worker->load(options);
            if (options.validateOnly) break;
        }
    if (options.validateOnly)
    {
        std::cout << "CERT_OK " << (tls[0] ? tls[0]->expiry() : "-") << std::endl;
        return 0;
    }
    if (options.managed)
    {
        // EOF is an out-of-band stop request. It also covers loss of the GUI parent.
        std::thread([] { while (std::cin.get() != EOF) {} stop(0); }).detach();
        if (!bridgeReady(options, true)) throw std::runtime_error("IPC");
        if (stopping) return 0;
    }
#if !defined(_WIN32)
    std::signal(SIGPIPE, SIG_IGN);
#endif
    std::signal(SIGINT, stop);
    std::signal(SIGTERM, stop);
#if defined(_WIN32)
    std::signal(SIGBREAK, stop);
#endif
    Socket listener;
    bindEndpoint(listener, options);
    sockaddr_in bound{};
#if defined(_WIN32)
    int size = sizeof(bound);
#else
    socklen_t size = sizeof(bound);
#endif
    require(getsockname(listener.net.fd, reinterpret_cast<sockaddr*>(&bound), &size), "BIND");
    options.port = std::to_string(ntohs(bound.sin_port));
    std::mutex tlsMutex;
    std::vector<std::jthread> workers;
    for (const auto& context : tls)
        workers.emplace_back([&, config = context.get()](std::stop_token shutdown)
        {
            while (!shutdown.stop_requested() && !stopping)
            {
                if (mbedtls_net_poll(&listener.net, MBEDTLS_NET_POLL_READ, 100) <= 0) continue;
                Socket socket;
                std::array<unsigned char, 16> address{};
                std::size_t addressSize{};
                if (mbedtls_net_accept(&listener.net, &socket.net, address.data(), address.size(), &addressSize) != 0 ||
                    mbedtls_net_set_nonblock(&socket.net) != 0 || stopping) continue;
                if (options.loopbackHttp && (addressSize != 4 || address.front() != 127)) continue;
                try
                {
                    Connection peer(socket, config, tlsMutex);
                    if (config && peer.io([&] { return mbedtls_ssl_handshake(&peer.ssl); }) != 0) continue;
                    McpHttpResponse response{500};
                    try { response = route(peer, options, handler); } catch (...) {}
                    peer.send(serialize(response));
                }
                catch (...) {}
            }
        });
    if (options.managed)
        std::cout << "READY " << (tls[0] ? tls[0]->expiry() : "-") << std::endl;
    else
        std::cout << "https://" << options.host << ':' << options.port << options.path << std::endl;
    int missed = 0;
    auto nextCheck = Clock::now() + 2s;
    while (!stopping)
    {
        std::this_thread::sleep_for(50ms);
        if(update::pending()){stop(0);break;}
        if (options.managed && Clock::now() >= nextCheck)
        {
            missed = bridgeReady(options, false) ? 0 : missed + 1;
            if (missed >= 3)
            {
                stop(0);
                throw std::runtime_error("IPC");
            }
            nextCheck = Clock::now() + 2s;
        }
    }
    return 0;
}
}

int runMcpHttps(int argc, char** argv, const McpHttpHandler& handler)
{
    try { return serve(optionsFor(argc, argv), handler); }
    catch (const std::exception& error)
    {
        std::cerr << "OpenDAW MCP HTTPS: " << error.what() << '\n';
        return 2;
    }
}

int runManagedMcp(const McpHttpHandler& handler)
{
    try { return serve(managedOptions(), handler); }
    catch (const std::exception& error)
    {
        const std::string_view code(error.what());
        constexpr std::array allowed{"CONFIG", "ADDRESS", "AUTH_REQUIRED", "TLS_REQUIRED", "WRITES_TLS", "TLS_FILES",
            "TOKEN", "CERT_LOAD", "KEY_LOAD", "CERT_PAIR", "CERT_EXPIRED", "CERT_FUTURE", "CERT_NAME",
            "PORT_BUSY", "BIND", "IPC"};
        const auto known = std::find(allowed.begin(), allowed.end(), code);
        std::cout << "ERROR " << (known == allowed.end() ? "INTERNAL" : *known) << std::endl;
        return 2;
    }
}
}

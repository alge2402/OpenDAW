#pragma once

#include <functional>
#include <map>
#include <string>
#include <string_view>

namespace opendaw::bridge
{
struct McpHttpRequest
{
    std::string method, body;
    std::map<std::string, std::string, std::less<>> headers;
    std::string header(std::string_view name) const;
};

struct McpHttpResponse
{
    int status;
    std::string body{}, headers{};
};

enum class McpHttpTransport { https, lanHttp, loopbackToken, loopbackSession };
struct McpHttpPolicy
{
    McpHttpTransport transport;
    bool allowWrites;
    std::string verifier, reference, bridgeProof;
};

using McpHttpHandler = std::function<McpHttpResponse(const McpHttpRequest&, McpHttpPolicy)>;
int runMcpHttps(int argc, char** argv, const McpHttpHandler& handler);
int runManagedMcp(const McpHttpHandler& handler);
}

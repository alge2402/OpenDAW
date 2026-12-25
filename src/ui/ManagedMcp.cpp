#include <opendaw/ui/ManagedMcp.h>
#include "ManagedMcpProcess.h"
#include "../bridge/ClusterSecurity.h"
#include "../bridge/McpHttpIdentity.h"
#include <mbedtls/platform_util.h>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>

namespace opendaw::ui
{
namespace
{
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
using bridge::managedMcp::validToken;

bool knownError(const juce::String& value)
{
    static const juce::StringArray known{"CONFIG","ADDRESS","AUTH_REQUIRED","TLS_REQUIRED","WRITES_TLS","TLS_FILES",
        "TOKEN","CERT_LOAD","KEY_LOAD","CERT_PAIR","CERT_EXPIRED","CERT_FUTURE","CERT_NAME","PORT_BUSY","BIND","IPC","INTERNAL"};
    return known.contains(value);
}

bool validReference(const juce::String& text)
{
    return text.startsWith("token-") && text.length() == 38 && text.substring(6).containsOnly("0123456789abcdef");
}
}

struct ManagedMcp::Impl
{
    struct Task { Action action; Settings settings; juce::String token, epoch; };
    explicit Impl(const std::filesystem::path& preference, juce::String proof)
        : storage(preference.empty() ? std::filesystem::path{} : preference.parent_path() / "mcp-server"),
          bridgeProof(std::move(proof)),
          worker([this](std::stop_token abort) { run(abort); }) {}

    ~Impl() { worker.request_stop(); wake.notify_one(); }

    const std::filesystem::path storage;
    const juce::String bridgeProof;
    mutable std::mutex mutex;
    std::condition_variable wake;
    Status shared;
    juce::String sharedToken;
    std::optional<Task> task;

    Status state;
    juce::String token, reference;
    std::unique_ptr<ManagedMcpProcess> child;
    std::string output;
    Clock::time_point deadline{};
    std::jthread worker;

    void publish()
    {
        std::lock_guard lock(mutex);
        shared = state;
        shared.tokenReference = reference;
        sharedToken = token;
    }

    void fail(const juce::String& reason)
    {
        state.phase = Phase::error;
        state.certificateCheck = false;
        state.error = reason;
        publish();
    }

    juce::String readToken() const
    {
        if (!validReference(reference)) throw std::runtime_error("invalid token reference");
        auto secret = bridge::cluster::detail::readPrivate(storage / reference.toStdString(), true, 4096);
        const auto value = juce::String::fromUTF8(secret.data(), static_cast<int>(secret.size()));
        mbedtls_platform_zeroize(secret.data(), secret.size());
        if (!validToken(value)) throw std::runtime_error("invalid token");
        return value;
    }

    void load()
    {
        using namespace bridge;
        const char* error = "PROFILE";
        try
        {
            if (!storage.empty() && std::filesystem::exists(storage))
            {
                cluster::detail::secureDirectory(storage);
                error = "LOAD";
                if (std::filesystem::exists(storage / "settings.json"))
                {
                    Json saved;
                    Settings loaded;
                    const auto raw = cluster::detail::readPrivate(storage / "settings.json", false, 12288);
                    if (!decode(juce::String::fromUTF8(raw.c_str()), saved) || !Settings::parse(saved, loaded))
                        throw std::runtime_error("invalid settings");
                    state.settings = std::move(loaded);
                    const auto storedReference = saved["tokenReference"].toString();
                    if (validReference(storedReference)) reference = storedReference;
                    if (state.settings.authentication &&
                        (state.settings.enabled || storedReference.isNotEmpty() || !saved["tokenReference"].isString()))
                    {
                        error = "TOKEN_READ";
                        token = readToken();
                    }
                }
            }
        }
        catch (...)
        {
            state.settings.enabled = false;
            state.error = error;
            state.phase = Phase::error;
            token.clear();
        }
        state.hasToken = token.isNotEmpty() || (!state.settings.authentication && validReference(reference));
        state.loaded = true;
        publish();
    }

    const char* save(const Settings& settings, const juce::String& tokenEdit)
    {
        using namespace bridge;
        auto nextReference = reference;
        const bool changed = settings.authentication && tokenEdit.isNotEmpty() && tokenEdit != token;
        const char* error = "PROFILE";
        try
        {
            if (!storage.empty())
            {
                std::filesystem::create_directories(storage.parent_path());
                cluster::detail::secureDirectory(storage);
                if (changed)
                {
                    error = "TOKEN_WRITE";
                    nextReference = "token-" + juce::Uuid().toString();
                    if (!validReference(nextReference)) throw std::runtime_error("invalid reference");
                    auto temporaryCleartext = tokenEdit.toStdString();
                    struct Wipe { std::string& value; ~Wipe() { mbedtls_platform_zeroize(value.data(), value.size()); } }
                        wipe{temporaryCleartext};
                    cluster::detail::writePrivate(storage / nextReference.toStdString(), temporaryCleartext, true);
                }
                error = "SAVE";
                auto config = settings.json();
                config.getDynamicObject()->setProperty("tokenReference", nextReference);
                cluster::detail::writePrivate(storage / "settings.json", encode(config).toStdString());
            }
        }
        catch (...)
        {
            if (!storage.empty() && changed && nextReference != reference && validReference(nextReference))
            {
                std::error_code ec;
                std::filesystem::remove(storage / nextReference.toStdString(), ec);
            }
            return error;
        }
        if (!storage.empty() && changed && validReference(reference))
        {
            std::error_code ec;
            std::filesystem::remove(storage / reference.toStdString(), ec);
        }
        if (changed) token = tokenEdit;
        reference = nextReference;
        state.settings = settings;
        state.hasToken = token.isNotEmpty() || (!settings.authentication && validReference(reference));
        return nullptr;
    }

    void stopChild()
    {
        if (!child) return;
        state.phase = Phase::stopping;
        state.certificateCheck = false;
        publish();
        child->closeInput();
        const auto limit = Clock::now() + 9s;
        while (child->running() && Clock::now() < limit)
        {
            std::string discarded;
            child->read(discarded);
            std::this_thread::sleep_for(30ms);
        }
        child.reset();
    }

    void perform(Task item)
    {
        const auto action = item.action;
        if (action == Action::stop)
        {
            stopChild();
            state.phase = Phase::disabled;
            state.error.clear();
            auto disabled = state.settings;
            disabled.enabled = false;
            if (const auto* error = save(disabled, {})) { fail(error); return; }
            publish();
            return;
        }

        const bool checkOnly = action == Action::validateCertificate;
        const bool shouldStart = action == Action::start || (action == Action::apply && child && state.phase == Phase::active);
        if ((checkOnly || action == Action::start) && child) return;
        if (const auto* error = item.settings.validate())
        {
            if (child) { state.error = error; publish(); }
            else fail(error);
            return;
        }
        if (!item.settings.authentication) item.token.clear();
        const auto reject = [this](const char* error)
        {
            if (child) { state.error = error; publish(); }
            else fail(error);
        };
        if (!checkOnly && item.settings.authentication && item.token.isEmpty() && token.isEmpty() && validReference(reference))
        {
            try { token = readToken(); }
            catch (...) { reject("TOKEN_READ"); return; }
        }
        if (!checkOnly && ((item.token.isNotEmpty() && !validToken(item.token)) ||
            (shouldStart && item.settings.authentication && !validToken(item.token.isEmpty() ? token : item.token))))
        {
            reject("TOKEN");
            return;
        }
        if (shouldStart && juce::Uuid(item.epoch).isNull())
        {
            if (child) { state.error = "IPC"; publish(); }
            else fail("IPC");
            return;
        }

        if (!checkOnly)
        {
            item.settings.enabled = shouldStart;
            if (const auto* error = save(item.settings, item.token))
            {
                reject(error);
                return;
            }
        }
        if (child) stopChild();
        state.error.clear();
        state.expiry.clear();
        state.certificateCheck = checkOnly;
        state.phase = shouldStart ? Phase::starting : Phase::disabled;
        publish();
        if (!checkOnly && !shouldStart) return;

        auto workerSettings = item.settings.json();
        workerSettings.getDynamicObject()->setProperty("tokenReference",reference);
        auto boot = bridge::object({{"settings", workerSettings},{"epoch", item.epoch},{"validateOnly", checkOnly}});
        if (!checkOnly && item.settings.authentication)
            boot.getDynamicObject()->setProperty("token", token);
        if (!checkOnly && item.settings.mode == bridge::managedMcp::local && !item.settings.tls()
            && item.settings.authentication && item.settings.writable && validReference(reference))
            boot.getDynamicObject()->setProperty("bridgeProof",bridgeProof);
        auto payload = bridge::encode(boot).toStdString() + '\n';
        child = std::make_unique<ManagedMcpProcess>();
        const bool started = child->start(ManagedMcp::executable(), payload);
        mbedtls_platform_zeroize(payload.data(), payload.size());
        if (!started)
        {
            child.reset();
            fail(ManagedMcp::executable().existsAsFile() ? "SPAWN" : "MISSING");
            return;
        }
        output.clear();
        deadline = Clock::now() + 10s;
    }

    void poll()
    {
        if (!child) return;
        const bool alive = child->running();
        child->read(output);
        for (auto end = output.find('\n'); end != std::string::npos; end = output.find('\n'))
        {
            const auto event = juce::String::fromUTF8(output.data(), static_cast<int>(end)).trim();
            output.erase(0, end + 1);
            if (event.startsWith("ERROR "))
            {
                const auto code = event.substring(6);
                stopChild();
                fail(knownError(code) ? code : juce::String("INTERNAL"));
                return;
            }
            const auto meta = event.fromFirstOccurrenceOf(" ", false, false);
            const bool validExpiry = meta.length() == 20 && meta.containsOnly("0123456789-:TZ");
            if (meta != "-" && !validExpiry) continue;
            if (state.certificateCheck && event.startsWith("CERT_OK "))
            {
                state.expiry = validExpiry ? meta : juce::String{};
                state.certificateCheck = false;
                // A check-only child exits immediately and owns no listener.
                deadline = Clock::now() + 3s;
                publish();
            }
            if (state.phase == Phase::starting && event.startsWith("READY ") && alive)
            {
                state.phase = Phase::active;
                state.expiry = validExpiry ? meta : juce::String{};
                publish();
            }
        }
        if (output.size() > 4096) output.clear();
        if (!alive)
        {
            child.reset();
            if (state.certificateCheck || state.phase == Phase::active || state.phase == Phase::starting)
                fail("EXIT");
        }
        else if (state.phase != Phase::active && Clock::now() >= deadline)
        {
            stopChild();
            fail("TIMEOUT");
        }
    }

    void run(std::stop_token abort)
    {
        load();
        while (!abort.stop_requested())
        {
            std::optional<Task> current;
            {
                std::unique_lock lock(mutex);
                wake.wait_for(lock, 40ms, [&] { return abort.stop_requested() || task.has_value(); });
                current = std::move(task);
                task.reset();
            }
            if (abort.stop_requested()) break;
            if (current) perform(std::move(*current));
            poll();
        }
        stopChild();
    }
};

ManagedMcp::ManagedMcp(const std::filesystem::path& preference, juce::String proof)
    : impl_(std::make_unique<Impl>(preference,std::move(proof))) {}
ManagedMcp::~ManagedMcp() = default;

ManagedMcp::Status ManagedMcp::status() const
{
    std::lock_guard lock(impl_->mutex);
    return impl_->shared;
}

juce::String ManagedMcp::token() const
{
    std::lock_guard lock(impl_->mutex);
    return impl_->sharedToken;
}

void ManagedMcp::request(Action action, Settings config, juce::String tokenEdit, juce::String epoch)
{
    {
        std::lock_guard lock(impl_->mutex);
        impl_->task = Impl::Task{action, std::move(config), std::move(tokenEdit), std::move(epoch)};
    }
    impl_->wake.notify_one();
}

void ManagedMcp::prepareShutdown()
{
    impl_->worker.request_stop();
    impl_->wake.notify_one();
}

juce::String ManagedMcp::generateToken()
{
    mbedtls_entropy_context entropy;
    mbedtls_entropy_init(&entropy);
    std::array<unsigned char, 32> bytes{};
    const auto result = mbedtls_entropy_func(&entropy, bytes.data(), bytes.size());
    mbedtls_entropy_free(&entropy);
    auto output = result == 0 ? juce::String::toHexString(bytes.data(), static_cast<int>(bytes.size()), 0) : juce::String{};
    mbedtls_platform_zeroize(bytes.data(), bytes.size());
    return output;
}

juce::File ManagedMcp::executable()
{
#if JUCE_WINDOWS
    const auto* name = "OpenDAW-MCP-Server.exe";
#else
    const auto* name = "OpenDAW-MCP-Server";
#endif
    return juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile(name);
}

juce::String ManagedMcp::openCode(const Settings& settings, bool stdio, bool version1, bool httpClientKey)
{
    using namespace bridge;
    Json server;
    if (stdio)
    {
        auto environment = object({{"OPENDAW_MCP_READ_ONLY","1"}});
        const auto suffix = juce::SystemStats::getEnvironmentVariable("OPENDAW_AI_PIPE_SUFFIX", {});
        if (suffix.isNotEmpty()) environment.getDynamicObject()->setProperty("OPENDAW_AI_PIPE_SUFFIX", suffix);
#if JUCE_LINUX
        const auto libs = executable().getSiblingFile("lib");
        if (libs.isDirectory()) environment.getDynamicObject()->setProperty("LD_LIBRARY_PATH", libs.getFullPathName());
#endif
        auto command = array();
        command.append(executable().getFullPathName());
        server = object({{"type","local"},{"command",command},{"environment",environment}});
    }
    else
    {
        server = object({{"type","remote"},{"url",settings.url()},{"oauth",false}});
        if (!version1) server.getDynamicObject()->setProperty("protocol","legacy");
        if (settings.authentication)
        {
            auto headers = object({{"Authorization","Bearer {env:OPENDAW_MCP_HTTP_TOKEN}"}});
            if (httpClientKey && settings.mode == managedMcp::local && !settings.tls() && settings.writable)
                headers.getDynamicObject()->setProperty(httpIdentity::header,
                    juce::String("{env:") + httpIdentity::variable + "}");
            server.getDynamicObject()->setProperty("headers",headers);
        }
    }
    const auto servers = object({{stdio ? "opendaw-local" : "opendaw-server",server}});
    return juce::JSON::toString(object({{"mcp", version1 ? servers : object({{"servers",servers}})}}));
}
}

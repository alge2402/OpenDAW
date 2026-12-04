#pragma once
#include <opendaw/bridge/ClusterJobs.h>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <thread>
namespace opendaw::bridge::cluster
{
// File preparation/transfer only. The existing MasterSync owns all project authority.
// No method is called by an audio callback; all file and hash work stays on thread_.
class SharedAssets final
{
public:
    explicit SharedAssets(std::filesystem::path);
    ~SharedAssets();
    Json prepare(const std::string& path,const std::string& token,const Json& expected={});
    std::string resolve(const Json& descriptor,const std::string& token);
    bool recover(const Json& descriptor,const std::string& token,bool fetchMissing=true);
    bool missing(const Json& descriptor,const std::string& token) const;
    void receive(const std::string& token,const Json&);
    struct Packet {std::string token;Json body;};
    std::vector<Packet> drain();
    juce::String error(const std::string&) const;
    Json progress() const;
    void pause(const std::string& token,bool);
    void revoke();
    void revoke(const std::string& token);
private:
    struct Ready {Json descriptor;std::string path;bool fresh{};};
    struct Work {std::string token,path;Json packet;};
    struct Transfer {std::string token,hash;std::filesystem::path part;std::uint64_t bytes{},offset{};double asked{};};
    static constexpr std::uint64_t maxAsset=512ull<<20,maxCache=1ull<<30;
    std::filesystem::path root_;mutable std::mutex mutex_;std::condition_variable wake_;
    std::deque<Work> work_;std::deque<Packet> output_;
    std::map<std::string,Ready> paths_,hashes_;std::set<std::string> preparing_,requested_;
    std::map<std::string,std::set<std::string>> allowed_;std::map<std::string,juce::String> errors_;
    std::map<std::string,Transfer> transfers_;std::uint64_t cacheBytes_{},reserved_{};bool revoke_{};
    std::map<std::string,double> retryAfter_;
    struct Progress {std::string token,hash,name,direction,state;std::uint64_t done{},total{};double started{},updated{};};
    std::map<std::string,Progress> progress_;
    std::set<std::string> paused_;
    std::set<std::string> restoring_,verified_,missing_;
    std::jthread thread_;
    void run(std::stop_token);
    void prepareFile(const Work&,std::stop_token);
    void packet(const Work&,std::stop_token);
    void emit(const std::string&,Json);
    void ask(Transfer&);
    void update(const std::string& token,const std::string& hash,const std::string& name,
                const char* direction,const char* state,std::uint64_t done,std::uint64_t total);
};
}

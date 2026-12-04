#include <opendaw/bridge/ClusterJobDiagnostic.h>
#include <fstream>
#include <filesystem>
#include <thread>
#if JUCE_WINDOWS
#include <windows.h>
#else
#include <signal.h>
#include <unistd.h>
#endif
using namespace opendaw::bridge;
using namespace opendaw::bridge::cluster;
int main(int argc,char** argv)
{
    std::filesystem::path dir;for(int i=1;i+1<argc;i+=2)if(std::string(argv[i])=="--job")dir=std::filesystem::u8path(argv[i+1]);
    const auto spec=juce::JSON::parse(juce::File(juce::String(dir.string())).getChildFile("manifest.json").loadFileAsString());
    const auto mode=spec["parameters"]["fault"].toString();
    if(mode=="timeout"||mode=="cancelled"){std::this_thread::sleep_for(std::chrono::seconds(20));return 0;}
    if(mode=="compute_failed")return 7;
    if(mode=="abort")
    {
       #if JUCE_WINDOWS
        TerminateProcess(GetCurrentProcess(),0xc0000005u);
       #else
        kill(getpid(),SIGKILL);
       #endif
        return 10;
    }
    if(mode=="missing_result")return 0;
    if(mode=="invalid_result"){std::ofstream(dir/"result")<<"{}";return 0;}
    if(mode=="malicious_diagnostic")
    {std::ofstream(dir/"diagnostic.json")<<"{\"code\":\"audio_decode_failed\",\"phase\":\"analysis\",\"message\":\"C:/Users/Private/private-key.pem\",\"stderr\":\"SECRET\"}";return 9;}
    if(mode=="oversized_diagnostic"){std::ofstream(dir/"diagnostic.json")<<std::string(5000,'x');return 8;}
    if(mode=="memory_limit")return 4;
    return 6;
}

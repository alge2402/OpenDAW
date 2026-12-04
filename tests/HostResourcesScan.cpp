#include <opendaw/bridge/HostResources.h>
#include <fstream>
#include <iostream>
#include <thread>
#include <set>
using namespace opendaw::bridge;
using namespace opendaw::bridge::cluster;
int main(int argc,char** argv)
{
    try
    {
        if(argc!=3)throw std::runtime_error("Source directory and isolated output directory required");
        const auto source=std::filesystem::canonical(std::filesystem::u8path(argv[1]));
        const auto output=std::filesystem::absolute(std::filesystem::u8path(argv[2]));
        if(output==source || output.string().starts_with(source.string()+std::string(1,std::filesystem::path::preferred_separator)))throw std::runtime_error("Output must be outside the original library");
        std::filesystem::create_directories(output);
        auto audio=std::make_unique<opendaw::engine::AudioEngine>();opendaw::control::CommandService commands(*audio);
        const auto node=juce::Uuid().toString();HostResources resources(commands,node,output/"scan-profile",[](auto&,auto&){return false;},[](auto&){return std::uint64_t{};});
        auto error=resources.addSoundFontDirectory(source);if(error.isNotEmpty())throw std::runtime_error(error.toStdString());
        error=resources.scanSoundFonts();if(error.isNotEmpty())throw std::runtime_error(error.toStdString());
        const auto start=std::chrono::steady_clock::now();
        do
        {
            resources.pump();
            if(std::chrono::steady_clock::now()-start>std::chrono::minutes(45))throw std::runtime_error("Catalogue timeout");
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        while(bool(resources.localSoundFontSources()["scanning"]));
        const auto catalog=resources.catalog(node,"soundfonts");const auto rows=catalog["rows"];
        std::ofstream(output/"soundfont-catalog.json")<<juce::JSON::toString(catalog,true).toStdString();
        std::ofstream csv(output/"soundfont-catalog.csv",std::ios::binary);csv<<"\xef\xbb\xbfhost;library;category;file;internal_name;bank;program;preset;bytes;sha256;status;available\n";
        auto quote=[](juce::String s){return ("\""+s.replace("\"","\"\"")+"\"").toStdString();};
        std::set<std::string> files,errors;std::size_t presets{};
        for(const auto& row:*rows.getArray())
        {
            const auto key=(row["library"].toString()+"/"+row["category"].toString()+"/"+row["file"].toString()).toStdString();files.insert(key);
            if(bool(row["available"]))++presets;else errors.insert(key);
            bool first=true;for(const auto* field:{"host","library","category","file","name","bank","program","preset","bytes","sha256","status","available"})
            {if(!first)csv<<';';first=false;csv<<quote(row[field].toString());}csv<<'\n';
        }
        const auto summary=object({{"host",node},{"computer",juce::SystemStats::getComputerName()},{"files",int(files.size())},{"presets",int(presets)},{"errors",int(errors.size())},{"seconds",std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()},{"scanError",catalog["error"]}});
        std::ofstream(output/"summary.json")<<juce::JSON::toString(summary,true).toStdString();std::cout<<juce::JSON::toString(summary,true)<<'\n';
        return catalog["error"].toString().isEmpty()?0:1;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

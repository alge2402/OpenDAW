#include <opendaw/bridge/Bridge.h>
#include <opendaw/bridge/ClusterAudio.h>
#include "WaveFixtures.h"
#include <fstream>
#include <iostream>
#include <thread>
using namespace opendaw;using namespace bridge;
namespace
{
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
Json call(Bridge& bridge,const char* name,Json args,const char* client="c2-client")
{
    const auto token=juce::Uuid().toString();if(tool(name)->access){args.getDynamicObject()->setProperty("request_id",token);args.getDynamicObject()->setProperty("expected_revision","0");args.getDynamicObject()->setProperty("bridge_epoch",bridge.epoch());}
    Request request;request.clientId=client;request.requestId=token;request.name=name;request.arguments=args;auto pending=bridge.post(requestJson(request));bridge.pump();return pending->wait();
}
}
int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"Case and QA root required");const std::string mode=argv[1];const auto root=std::filesystem::absolute(std::filesystem::u8path(argv[2]))/juce::Uuid().toString().toStdString();std::filesystem::create_directories(root);
        if(mode=="schemas")
        {
            const auto rows=juce::JSON::parse(juce::File(OPENDAW_PRE_C2_SCHEMAS).loadFileAsString());check(rows.isArray()&&rows.size()==242,"Actual shipped C1 catalog frozen");for(const auto& row:*rows.getArray()){const auto* current=tool(row["name"].toString());check(current&&encode(current->schema)==encode(row["inputSchema"]),"All 242 preceding schemas preserved exactly");}check(tools().size()==419,"Exactly eight additive C2 tools");unsigned retired{};for(const auto& t:tools())if(retiredLightGuideTool(t.name))++retired;check(retired==4,"Four retired compatibility entries retained");return 0;
        }
        engine::AudioEngine audio;control::CommandService commands(audio,root/"instruments",root/"samplers");Bridge bridge(commands,root/"cluster-node-id");const auto source=root/"input.wav";fixtures::wave(source,48000,1,std::vector<float>(48000,.1f));
        auto args=object({{"path",juce::String(fixtures::utf8(source))},{"execution","local"}});
        bridge.setPolicy({true,false,false,false,root});check(call(bridge,"submit_cluster_analysis",args.clone())["code"].toString()=="permission_denied","Read permission cannot launch external compute");
        bridge.setPolicy({true,true,false,true,root});
        if(mode=="audio_error")
        {
            const auto invalid=root/"private-sensitive-name.ogg";std::ofstream(invalid)<<"unknown audio content";
            auto badArgs=args.clone();badArgs.getDynamicObject()->setProperty("path",juce::String(fixtures::utf8(invalid)));
            const auto response=call(bridge,"submit_cluster_analysis",badArgs);check(bool(response["ok"]),"MCP returns queued ID for background preflight");const auto id=response["data"]["job_id"].toString();
            Json row;const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
            while(std::chrono::steady_clock::now()<deadline){row=call(bridge,"get_cluster_job",object({{"job_id",id}}));if(row["data"]["state"].toString()=="Failed")break;std::this_thread::sleep_for(std::chrono::milliseconds(10));}
            check(row["data"]["diagnostic"]["category"].toString()=="unsupported_audio_format","MCP job exposes structured input error");
            const auto result=call(bridge,"get_cluster_job_result",object({{"job_id",id}}));check(!bool(result["ok"])&&result["diagnostic"]["code"].toString()=="unsupported_audio_format","MCP result failure retains reason");
            check(!encode(row).contains("private-sensitive-name")&&!encode(result).contains(fixtures::utf8(root)),"MCP diagnostics omit private names/absolute paths");
            bridge.shutdown();return 0;
        }
        if(mode=="permissions"){auto outside=args.clone();outside.getDynamicObject()->setProperty("path",juce::String(fixtures::utf8(root.parent_path()/"outside.wav")));check(call(bridge,"submit_cluster_analysis",outside)["code"].toString()=="permission_denied","Unapproved path rejected");}
        const auto submitted=call(bridge,"submit_cluster_analysis",args.clone());check(bool(submitted["ok"]),"Authorized local offline job queued");const auto id=submitted["data"]["job_id"].toString();
        if(mode=="writer")check(call(bridge,"submit_cluster_analysis",args.clone(),"other-client")["code"].toString()=="writer_conflict","C2 respects common single writer");
        check(call(bridge,"get_cluster_job",object({{"job_id",id}}),"other-client")["code"].toString()=="not_found","Other client cannot inspect result handle");
        bridge.setPolicy({true,true,false,false,root});check(call(bridge,"get_cluster_job",object({{"job_id",id}}))["code"].toString()=="not_found","Revocation retires result owner epoch");
        check(commands.snapshot().revision==0,"C2 never changes project revision");bridge.shutdown();std::cout<<"PASS C2 MCP "<<mode<<'\n';return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

#include "MediaImporter.h"
namespace opendaw::control
{
MediaImporter::MediaImporter(std::shared_ptr<engine::StreamingCache> cache):streaming_(std::move(cache)),worker_([this](std::stop_token stop){run(stop);}){}
MediaImporter::~MediaImporter()
{
    worker_.request_stop();worker_.join();ImportRequest* r=nullptr;while(requests_.pop(r))delete r;
    ImportCompletion* c=nullptr;while(results_.pop(c))delete c;
    while(failed_.pop(r))delete r;std::function<void(std::stop_token)>* task=nullptr;while(background_.pop(task))delete task;
}
bool MediaImporter::background(std::function<void(std::stop_token)> task)
{auto owned=std::make_unique<std::function<void(std::stop_token)>>(std::move(task));if(!background_.push(owned.get()))return false;owned.release();return true;}
bool CommandService::prepareSamplerAudio(std::function<void(std::stop_token)> task){return importer_->background(std::move(task));}
bool MediaImporter::submit(std::unique_ptr<ImportRequest> request)
{
    if(!requests_.push(request.get()))return false;request.release();return true;
}
std::unique_ptr<ImportCompletion> MediaImporter::poll(){ImportCompletion* result=nullptr;results_.pop(result);return std::unique_ptr<ImportCompletion>(result);}
std::unique_ptr<ImportRequest> MediaImporter::pollFailed(){ImportRequest* result=nullptr;failed_.pop(result);return std::unique_ptr<ImportRequest>(result);}
void MediaImporter::run(std::stop_token stop)
{
    while(!stop.stop_requested())
    {
        std::function<void(std::stop_token)>* raw=nullptr;if(background_.pop(raw)){std::unique_ptr<std::function<void(std::stop_token)>> task(raw);try{(*task)(stop);}catch(...){}continue;}
        ImportRequest* pointer=nullptr;if(!requests_.pop(pointer)){std::this_thread::sleep_for(std::chrono::milliseconds(3));continue;}
        std::unique_ptr<ImportRequest> request(pointer);
        try
        {
            auto completion=std::make_unique<ImportCompletion>();completion->request=*request;
            const auto absolute=std::filesystem::absolute(completion->request.path).lexically_normal();const auto utf8=absolute.u8string();
            completion->path.assign(reinterpret_cast<const char*>(utf8.data()),utf8.size());
            completion->wave=engine::readSamplerFile(absolute,streaming_,stop);
            while(!stop.stop_requested())
            {
                if(results_.push(completion.get())){completion.release();break;}
                std::this_thread::sleep_for(std::chrono::milliseconds(3));
            }
        }
        catch(...)
        {
            while(!stop.stop_requested())
            {
                if(failed_.push(request.get())){request.release();break;}
                std::this_thread::sleep_for(std::chrono::milliseconds(3));
            }
        }
    }
}
}

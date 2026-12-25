#pragma once
#include <opendaw/bridge/Protocol.h>
#include <opendaw/model/DirectoryAccess.h>
#include <set>
namespace opendaw::bridge
{
// Opt-in profiles. Historical grants keep their original exact-approval policy.
struct McpProfile
{
    enum Kind {legacy=0,readOnly=1,music=2,production=3,custom=4};
    enum Feature : unsigned {effects=1,render=2,save=4,createFiles=8,overwriteFiles=16};
    int kind{};unsigned groups{},features{};std::vector<std::filesystem::path> roots;
    static bool valid(const Json& value)
    {
        if(!value.isObject() || !value["kind"].isInt() || int(value["kind"])<1 || int(value["kind"])>4 || !value["features"].isInt() || (unsigned(int(value["features"]))&~31u) || !value["roots"].isArray() || value["roots"].size()>16)return false;
        for(const auto& root:*value["roots"].getArray())if(!root.isString() || root.toString().isEmpty() || root.toString().length()>4096)return false;
        if(int(value["kind"])==readOnly && int(value["features"])!=0)return false;
        if(int(value["kind"])==music && int(value["features"])!=0)return false;return true;
    }
    static Json make(int kind,unsigned features,const std::vector<std::filesystem::path>& roots)
    {
        auto paths=array();for(const auto& p:roots){const auto s=p.u8string();paths.append(juce::String::fromUTF8(reinterpret_cast<const char*>(s.data()),int(s.size())));}
        return object({{"kind",kind},{"features",int(features)},{"roots",paths}});
    }
    static bool ordinaryDeletion(const juce::String& name)
    {
        static const std::set<juce::String> allowed{"delete_track","track_delete","delete_clip","delete_note","delete_notes","delete_midi_event","delete_midi_events","delete_automation_point","delete_master_automation_point","delete_track_automation_point","delete_automation_points","delete_automation_segment","delete_automation_target_points","remove_automation_point","remove_midi_note","delete_marker","delete_midi_clip","delete_audio_clip","midi_delete_notes","midi_delete_events","automation_delete_range","automation_remove_points","automation_set_lane","set_automation_points","plugin_delete_automation_point","edit_clips","cut_clips","edit_submix"};return allowed.contains(name);
    }
    // Narrow automatic file set: all paths still pass the hardened DirectoryAccess
    // capability and the actual exclusive/atomic writer. No arbitrary file actions.
    static bool createsFile(const juce::String& name){return renderTool(name) || saveTool(name);}
    static bool renderTool(const juce::String& name){return name=="export_audio" || name=="export_stems";}
    static bool saveTool(const juce::String& name){return name=="save_project" || name=="save_project_as" || name=="save_project_copy";}
    static bool effectTool(const juce::String& name){return !name.contains("midi") && (name.contains("plugin") || name.contains("effect") || name.contains("fx_") || name.contains("_fx"));}
    static Json denied(const juce::String& group)
    {auto out=failure("permission_denied","Missing permission group: "+group);out.getDynamicObject()->setProperty("missing_group",group);return out;}
    static Json check(const Json& profile,const Request& request,unsigned access)
    {
        const auto name=request.name;const auto features=unsigned(int(profile["features"]));
        if(int(profile["kind"])==readOnly)return denied("read_only_profile");
        if((effectTool(name) || request.arguments["target_id"].toString().startsWith("vst3:")) && !(features&effects))return denied("effects_and_plugin_parameters");
        if(renderTool(name) && !(features&render))return denied("render_and_export");
        if(saveTool(name) && !(features&save))return denied("save_project");
        if(name=="edit_batch" || name=="delete_batch")
        {
            if(!request.arguments["operations"].isArray())return denied("valid_batch");
            for(const auto& row:*request.arguments["operations"].getArray())
            {Request child;child.name=row["tool"].toString();child.arguments=row["arguments"];const auto* definition=tool(child.name);if(!definition || child.name.contains("batch"))return denied("non_recursive_music_batch");auto denied=check(profile,child,effectiveToolAccess(*definition,child.arguments,true));if(denied.isObject())return denied;}
        }
        // The preset token resolves to an already pinned read-only snapshot.
        // Dispatch checks its source against both grants again before applying.
        if((access&external) && name!="load_vst3_preset" && name!="load_sampler_sample"
            && name!="load_sampler_samples" && name!="soundfont_import_samples")
        {
            if(!createsFile(name))return denied("explicit_file_operation");
            if(!(features&createFiles))return denied("create_new_files_in_approved_folders");
            // save_project has no path argument; its actual target is checked in
            // Bridge before this helper is called.
            if(!request.arguments["path"].isString())return denied("explicit_approved_destination");
            std::vector<std::filesystem::path> roots;for(const auto& root:*profile["roots"].getArray())roots.push_back(std::filesystem::u8path(root.toString().toStdString()));
            model::DirectoryAccess accessScope(roots);const auto path=std::filesystem::u8path(request.arguments["path"].toString().toStdString());
            if(!accessScope.allows(path))return denied("destination_inside_this_clients_approved_folders");
            std::error_code ec;const bool exists=std::filesystem::exists(path,ec);if(ec)return denied("valid_destination");
            if(exists && (!(features&overwriteFiles) || renderTool(name)))return denied("overwrite_existing_files");
            if(exists && !(access&destructive) && !saveTool(name))return denied("explicit_overwrite_operation");
        }
        if((access&destructive) && !(access&external) && !ordinaryDeletion(name) && !soundFontAssignment(name) && name!="edit_batch" && name!="delete_batch")return denied("explicit_destructive_operation");
        return {};
    }
};
}

// Opt-in local QA. Input files are read in place. All generated files must
// stay in the private QA directory because they contain the source audio.
namespace
{
void localSampleQaCase(Environment& e,bool soundFont)
{
    const auto plan = juce::JSON::parse(juce::File(pathText(e.root / "plan.json")).loadFileAsString());
    check(plan["samples"].isArray() && plan["samples"].size()==6,"Six explicit local sample paths");
    check(plan["effects"].isArray() && plan["effects"].size()==5,"Five explicit local VST3 bundle paths");
    const auto library = std::filesystem::u8path(plan["sample_root"].toString().toStdString());
    check(std::filesystem::is_directory(library),"Approved local sample root");
    auto policy=e.bridge.policy();
    policy.directory.clear();
    policy.directories={e.root,library};
    e.bridge.setPolicy(policy);

    const auto scanner=std::filesystem::u8path(plan["scanner"].toString().toStdString());
    auto host=std::make_shared<plugins::Vst3Host>(e.root/"plugins",scanner);
    host->connect(&e.commands);
    e.commands.setPluginController(host.get());
    e.engine->setPluginFactory(host);
    struct Release
    {
        Environment& e;
        plugins::Vst3Host& host;
        ~Release()
        {
            e.bridge.shutdown();
            e.commands.shutdownAudioExport();
            e.commands.setPluginController(nullptr);
            host.connect(nullptr);
            e.engine->shutdown();
            e.engine->setPluginFactory({});
            host.drainDisposals();
        }
    } release{e,*host};
    check(e.engine->prepare(48000),"Prepare private software audio callback");
    auto wait=[&](auto condition,const char* why)
    {
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(60);
        do {
            juce::MessageManager::getInstance()->runDispatchLoopUntil(3);
            e.bridge.pump();
            if(condition())return;
        } while(std::chrono::steady_clock::now()<deadline);
        throw std::runtime_error(why);
    };
    std::vector<std::string> effects;
    for(const auto& item:*plan["effects"].getArray())effects.push_back(item.toString().toStdString());
    check(host->action({control::PluginActionKind::rescan,0,effects},e.commands.snapshot().revision).ok(),"Start isolated plugin scanning");
    wait([&]{return host->scanProgress().state==control::PluginOperationState::completed;},"Fresh VST3 catalog");

    const auto track=e.create(soundFont?"Battery SoundFont":"Battery Native Sampler");
    auto invoke=[&](const char* name,Json arguments=object({})){
        auto result=e.call(name,arguments);good(result);return result["data"];
    };
    std::array<float,256> left{},right{};
    if(soundFont)
    {
        auto status=[&]{return invoke("get_soundfont_editor");};
        auto revision=[&]{return status()["editor_revision"];};
        auto completed=[&]{
            wait([&]{return !bool(status()["busy"]);},"SoundFont operation did not settle");
            check(status()["job_state"]==Json("completed"),encode(status()).toStdString());
        };
        auto edit=[&](const char* scope,const char* action,Json a=object({})){
            auto* values=a.getDynamicObject();
            values->setProperty("scope",scope);values->setProperty("action",action);
            values->setProperty("expected_editor_revision",revision());
            return invoke("edit_soundfont_editor",a);
        };
        auto file=[&](const char* action,const std::filesystem::path& path){
            invoke("soundfont_file",object({{"action",action},{"path",pathText(path)},
                {"expected_editor_revision",revision()}}));
            completed();
        };
        edit("project","new");
        edit("project","metadata",object({{"name","Battery private QA"}}));
        invoke("soundfont_import_samples",object({{"paths",plan["samples"]},{"first_note",36},
            {"expected_editor_revision",revision()}}));
        completed();
        const auto instruments=invoke("get_soundfont_editor",object({{"section","instruments"}}))["items"];
        const auto presets=invoke("get_soundfont_editor",object({{"section","presets"}}))["items"];
        check(instruments.size()==1 && presets.size()==1,"Batch generated one instrument and preset");
        const auto instrument=instruments[0]["id"],preset=presets[0]["id"];
        const auto zones=invoke("get_soundfont_editor",object({{"section","zones"},{"instrument_id",instrument}}))["items"];
        check(zones.size()==6,"Six source samples mapped to six SF2 zones");
        for(const auto& zone:*zones.getArray())
        {
            const auto note=int(zone["root_key"]);
            auto values=object({{"instrument_id",instrument},{"id",zone["id"]},{"attenuation",60},
                {"pan",note%2?70:-70},{"attack",-10000},{"release",-3400}});
            if(note==39 || note==40)
            {
                auto generators=array();
                generators.append(object({{"kind",57},{"amount",1}}));
                values.getDynamicObject()->setProperty("generators",generators);
            }
            edit("zone","put",values);
        }
        edit("preset","put",object({{"id",preset},{"name","Battery private QA"},{"bank",128},{"program",9}}));
        auto preview=[&](const char* action,int note)
        {
            auto a=object({{"action",action},{"expected_editor_revision",revision()}});
            if(juce::String(action)=="prepare")a.getDynamicObject()->setProperty("preset_id",preset);
            if(note>=0)a.getDynamicObject()->setProperty("note",note);
            invoke("soundfont_editor_preview",a);
        };
        preview("prepare",-1);completed();e.engine->render(left.data(),right.data(),256);
        float previewPeak{};
        for(int note=36;note<42;++note)
        {
            preview("note_on",note);
            for(int block=0;block<16;++block)
            {
                e.engine->render(left.data(),right.data(),256);
                for(const float value:left)previewPeak=std::max(previewPeak,std::abs(value));
            }
            preview("note_off",note);
        }
        check(previewPeak>.001f,"Measured SoundFont preview audio");
        preview("stop",-1);
        std::cout<<"preview_peak="<<previewPeak<<std::endl;
        file("save",e.root/"BatteryPrivate.odsfproj");
        const auto font=e.root/"BatteryPrivate.sf2";
        file("export",font);
        file("inspect",font);
        const auto inspection=invoke("get_soundfont_editor",object({{"section","inspection"}}));
        check(int(inspection["presets"])==1 && int(inspection["samples"])>=6,"Exported bank inspects through MCP");
        const auto node=e.bridge.localNodeId();
        auto& resources=e.bridge.clusterMasterSync().hostResources();
        const auto sourceError=resources.addSoundFontDirectory(e.root);
        check(sourceError.isEmpty(),"Configure private local SoundFont source: "+sourceError.toStdString());
        auto hostTarget=[&]{
            const auto catalog=invoke("cluster_list_tracks",object({{"host_id",node}}));
            return object({{"host_id",node},{"host_revision",catalog["revision"]},
                {"host_generation",catalog["projectGeneration"]},{"song_id",catalog["song"]}});
        };
        invoke("soundfont_scan_library",hostTarget());
        Json row;
        wait([&]{
            const auto library=invoke("soundfont_search_presets",object({{"host_id",node},{"bank",128},{"program",9}}));
            if(library["rows"].size()!=1)return false;
            row=library["rows"][0];return true;
        },"Index exported private bank");
        auto a=hostTarget();auto* values=a.getDynamicObject();
        values->setProperty("track_id",track);values->setProperty("sha256",row["sha256"]);
        values->setProperty("bank",128);values->setProperty("program",9);
        const auto job=invoke("soundfont_assign_to_track",a)["operation_id"];
        wait([&]{return invoke("cluster_get_operation",object({{"operation_id",job}}))["status"]==Json("completed");},
            "Assign private SoundFont through existing local host operation");
    }
    else
    {
        invoke("assign_sampler_instrument",object({{"track_id",track}}));
        invoke("set_sampler_settings",object({{"track_id",track},{"drumkit",true},{"voices",16}}));
        good(e.terminal(e.call("load_sampler_samples",object({{"track_id",track},{"paths",plan["samples"]},
            {"first_note",36},{"one_shot",true}}))));
        const auto zones=invoke("list_sampler_zones",object({{"track_id",track}}))["items"];
        check(zones.size()==6,"Six native zones");
        for(int index=0;index<zones.size();++index)
        {
            const int choke=(index==3 || index==4)?1:0;
            invoke("update_sampler_zone",object({{"track_id",track},{"zone_id",zones[index]["zone_id"]},
                {"gain",.55},{"choke_group",choke}}));
        }
    }
    constexpr int ticksPerBar=3840,bars=16;
    const auto clip=invoke("create_midi_clip",object({{"track_id",track},{"name","Battery private pattern"},
        {"bar",1},{"length_ticks",ticksPerBar*bars}}))["id"];
    for(int measure=0;measure<bars;++measure)
        for(int step=0;step<8;++step)
        {
            constexpr int pattern[]{36,39,37,39,38,40,36,41};
            invoke("add_midi_note",object({{"clip_id",clip},{"pitch",pattern[step]},
                {"start_tick",measure*ticksPerBar+step*480},{"length_ticks",240},{"velocity",step%2?95:116},
                {"channel",soundFont?10:1}}));
        }
    for(const auto& plugin:effects)
    {
        const auto name=pathText(std::filesystem::u8path(plugin).stem());
        const auto catalog=invoke("list_available_fx_plugins",object({{"search",name}}))["items"];
        check(catalog.size()==1 && bool(catalog[0]["available"]),"MCP scanner availability for "+name.toStdString());
        const auto slot=invoke("add_track_fx",object({{"track_id",track},{"plugin_class_id",catalog[0]["plugin_class_id"]}}))["id"];
        wait([&]{return bool(invoke("get_track_fx",object({{"track_id",track},{"slot_id",slot}}))["loaded"]);},
            "VST3 native graph insertion");
        std::cout<<"loaded="<<name<<std::endl;
    }
    constexpr int markerIn=960,markerOut=ticksPerBar*bars;
    invoke("set_tempo",object({{"bpm",128}}));
    invoke("set_loop_region",object({{"in_tick",markerIn},{"out_tick",markerOut}}));
    invoke("set_auto_stop_at_out",object({{"enabled",true}}));
    invoke("set_loop_enabled",object({{"enabled",false}}));
    auto render=[&]{e.engine->render(left.data(),right.data(),256);};
    wait([&]{return e.engine->buildStatus()->revision==e.commands.snapshot().revision && !e.engine->buildStatus()->building;},
        "Prepare final drum graph");
    render();invoke("play");
    double peak{};
    for(int block=0;block<6000;++block)
    {
        render();
        for(const float value:left)peak=std::max(peak,std::abs(double(value)));
        if(e.engine->telemetry().positionTicks>=markerOut)break;
    }
    const auto transport=invoke("get_transport");
    check(peak>.001 && !bool(transport["playing"]) && double(transport["tick"])==markerOut
        && transport["last_stop_reason"]==Json("out_marker"),"Audio and sample-exact stop at 16-bar OUT");
    invoke("set_loop_enabled",object({{"enabled",true}}));
    wait([&]{return e.engine->buildStatus()->revision==e.commands.snapshot().revision && !e.engine->buildStatus()->building;},
        "Prepare graph with enabled loop");
    render();
    check(e.commands.execute(control::Seek{markerOut-8}).ok(),"Position the transport before OUT to test loop wrap");
    invoke("play");
    for(int block=0;block<3;++block)render();
    const auto loop=invoke("get_transport");
    check(bool(loop["playing"]) && double(loop["tick"])>=markerIn && double(loop["tick"])<markerIn+100,
        "Loop resumes at the explicit IN: "+encode(loop).toStdString());
    invoke("stop");
    invoke("set_loop_enabled",object({{"enabled",false}}));
    const auto session=e.root/"BatteryPrivate.opendaw";
    good(e.terminal(e.call("save_project_copy",object({{"path",pathText(session)}}))));
    const auto mix=e.root/"BatteryPrivateMix.wav";
    const auto exportJob=invoke("export_audio",object({{"path",pathText(mix)},{"format","wav"},{"region",true},
        {"sample_rate",48000},{"bits",24},{"tail_seconds",1.0},{"realtime_pacing",false}}))["operation_id"];
    Json result;
    wait([&]{result=invoke("get_export_status",object({{"operation_id",exportJob}}));return result["status"]!=Json("running");},
        "Offline render of actual local plugins");
    check(result["status"]==Json("completed"),encode(result).toStdString());
    const auto decoded=engine::readWaveFile(mix);
    check(decoded.ok() && decoded.audio->frames>1000000 && !decoded.audio->samples.empty(),"Offline WAV decodes");
    double renderedPeak{},energy{};
    for(const float x:decoded.audio->samples)
    {
        check(std::isfinite(x),"Finite rendered sample");
        renderedPeak=std::max(renderedPeak,std::abs(double(x)));
        energy+=double(x)*x;
    }
    check(renderedPeak>.001,"Offline WAV contains processed audio");
    std::cout<<"software_pcm_peak="<<peak<<" wav_frames="<<decoded.audio->frames<<" wav_peak="<<renderedPeak
        <<" wav_rms="<<std::sqrt(energy/decoded.audio->samples.size())<<std::endl;
}
}

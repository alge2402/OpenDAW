namespace
{
void mcpVst3StressHost(const std::filesystem::path& root)
{
    juce::ScopedJuceInitialiser_GUI gui;
    diagnostics::configure(root/"diagnostics");
    struct FlushDiagnostics{~FlushDiagnostics(){diagnostics::shutdown();}} flush;
    Environment e(root,root/"profile"/"cluster-node-id");
    const auto plan=juce::JSON::parse(juce::File(pathText(root/"plan.json")).loadFileAsString());
    auto host=std::make_shared<plugins::Vst3Host>(root/"plugins",std::filesystem::u8path(plan["scanner"].toString().toStdString()));
    if(const auto* modules=plan["isolate"].getArray())
    {
        std::vector<std::string> isolated;
        for(const auto& module:*modules)isolated.push_back(module.toString().toStdString());
        host->isolatedModules(std::move(isolated));
    }
    if(plan.hasProperty("load_ms"))host->instanceTimeout(std::chrono::milliseconds(int(plan["load_ms"])));
    if(plan.hasProperty("preflight_ms"))
        host->preflightTimeout(std::chrono::milliseconds(int(plan["preflight_ms"])));
    host->connect(&e.commands);
    e.commands.setPluginController(host.get());
    e.engine->setPluginFactory(host);
    check(e.engine->prepare(48000),"Prepare private callback");

    std::jthread audio([&](std::stop_token stop)
    {
        std::array<float,256> left{},right{};
        auto next=std::chrono::steady_clock::now();
        while(!stop.stop_requested())
        {
            const auto start=std::chrono::steady_clock::now();
            e.engine->render(left.data(),right.data(),256);
            e.engine->recordDeviceCallback(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count(),256);
            next=std::max(next+std::chrono::microseconds(5333),std::chrono::steady_clock::now());
            std::this_thread::sleep_until(next);
        }
    });
    struct Release
    {
        Environment& e;
        plugins::Vst3Host& host;
        std::jthread& audio;
        ~Release()
        {
            audio.request_stop();audio.join();
            e.bridge.shutdown();
            e.commands.shutdownAudioExport();
            e.commands.setPluginController(nullptr);
            host.connect(nullptr);
            e.engine->shutdown();
            e.engine->setPluginFactory({});
            host.drainDisposals();
        }
    } release{e,*host,audio};

    std::vector<std::string> paths;
    for(const auto& item:*plan["modules"].getArray())paths.push_back(item.toString().toStdString());
    const auto source=e.bridge.clusterMasterSync().hostResources().addSoundFontDirectory(root);
    check(source.isEmpty(),"Configure isolated SoundFont catalog: "+source.toStdString());
    check(host->action({control::PluginActionKind::scan,0,paths},e.commands.snapshot().revision).ok(),"Start isolated plugin scan");
    std::ofstream(root/"ready.txt")<<"ready";
    const auto until=std::chrono::steady_clock::now()+std::chrono::minutes(25);
    auto nextStatus=std::chrono::steady_clock::now();
    for(;;)
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil(3);
        e.bridge.pump();
        e.commands.pollImports();
        e.commands.pollPluginWrites();
        if(std::filesystem::exists(root/"stop.txt"))break;
        const auto now=std::chrono::steady_clock::now();
        if(now>=until)throw std::runtime_error("MCP stress host exceeded its run budget");
        if(now>=nextStatus)
        {
            const auto build=e.commands.audioBuildStatus();
            const auto stats=e.engine->deviceCallbackStats();
            const auto scan=host->scanProgress();
            auto rows=array();
            if(const auto progress=host->loadProgress())for(const auto& row:*progress)
                rows.append(object({{"slot",id(row.slot)},{"name",juce::String(row.name)},{"phase",juce::String(row.phase)},
                    {"state",int(row.state)},{"operation_id",juce::String(row.operationId)},{"message",juce::String(row.message)}}));
            const auto data=object({{"revision",id(build->revision)},{"building",build->building},{"pending",build->pluginsPending},
                {"active_revision",id(e.engine->telemetry().activeRevision)},{"calls",double(stats.calls)},
                {"max_callback_us",double(stats.maxUs)},{"deadline_misses",double(stats.deadlineMisses)},
                {"scanner",int(scan.state)},{"loads",rows}});
            juce::File(pathText(root/"host-status.json")).replaceWithText(encode(data));
            nextStatus=now+std::chrono::milliseconds(200);
        }
    }
}
}

#include <opendaw/bridge/Bridge.h>
#include <algorithm>

namespace opendaw::bridge
{
namespace
{
Json dspOk(Json data) {return object({{"ok",true},{"data",data}});}

const char* modeName(engine::DspMode mode)
{
    using enum engine::DspMode;
    switch(mode)
    {
        case serial: return "SERIAL";
        case automatic: return "AUTO";
        case manual: return "MANUAL";
    }
    return "SERIAL";
}

engine::DspMode parseMode(const Json& value)
{
    const auto text=value.toString();
    if (text=="AUTO") return engine::DspMode::automatic;
    if (text=="MANUAL") return engine::DspMode::manual;
    return engine::DspMode::serial;
}

const char* changeName(engine::DspChangeState state)
{
    using enum engine::DspChangeState;
    switch(state)
    {
        case applied: return "applied";
        case pending: return "pending";
        case awaitingStop: return "awaiting_stop";
        case awaitingWorker: return "awaiting_worker";
        case poolUnavailable: return "pool_unavailable";
        case deadlineMiss: return "deadline_miss";
        case suspended: return "pool_suspended";
    }
    return "pending";
}

const char* waitFailureName(engine::DspWaitFailure failure)
{
    using enum engine::DspWaitFailure;
    switch(failure)
    {
        case none: return "none";
        case beforeDispatch: return "before_dispatch";
        case deadline: return "deadline";
        case pollLimit: return "poll_limit";
        case cancelled: return "cancelled";
    }
    return "none";
}

Json taskTiming(const engine::DspTaskTiming& task, const control::CommandService& commands, std::uint64_t revision)
{
    if (!task.startedUs) return {};
    const auto& identity=task.identity;
    const auto nullableIndex=[](std::size_t n){return n==engine::noDspNode?Json():Json(int(n));};
    Json pluginName, trackId;
    if (revision==identity.revision && identity.slot)
    {
        constexpr auto limit=control::CommandService::maxPageSize;
        for (std::size_t offset=0;offset<model::maxPluginSlots;offset+=limit)
        {
            const auto page=commands.pluginSlots(offset,limit,revision);
            const auto at=std::find_if(page.items.begin(),page.items.end(),[&](const auto& slot){return slot.id==identity.slot;});
            if(at!=page.items.end())
            {
                pluginName=juce::String(at->description.name);
                trackId=id(at->channel);
                break;
            }
            if(page.items.size()<limit)break;
        }
    }
    return object({{"graph_revision",id(identity.revision)},{"node_id",int(identity.node)},
        {"plugin_slot_id",identity.slot?id(identity.slot):Json()},{"plugin_name",pluginName},
        {"track_id",trackId},{"track_index",nullableIndex(identity.track)},
        {"insert_index",nullableIndex(identity.insert)},{"submitted_us",id(task.submittedUs)},
        {"started_us",id(task.startedUs)},{"finished_us",task.finishedUs?id(task.finishedUs):Json()},
        {"queue_us",id(task.startedUs-task.submittedUs)},
        {"execution_us",task.finishedUs?id(task.finishedUs-task.startedUs):Json()},
        {"worker_deadline_us",id(task.deadlineUs)}});
}

const char* preferenceName(engine::DspPreferenceState state)
{
    using enum engine::DspPreferenceState;
    switch(state)
    {
        case unavailable: return "unavailable";
        case defaults: return "defaults";
        case saved: return "saved";
        case invalid: return "invalid";
    }
    return "unavailable";
}

const char* stopName(engine::TransportStopReason reason)
{
    using enum engine::TransportStopReason;
    switch(reason)
    {
        case none: return "none";
        case requested: return "requested";
        case outMarker: return "out_marker";
        case timelineLimit: return "timeline_limit";
        case engineFault: return "engine_fault";
    }
    return "none";
}

const char* faultName(engine::RenderFault fault)
{
    using enum engine::RenderFault;
    switch(fault)
    {
        case none: return "none";
        case invalidBuffer: return "invalid_buffer";
        case eventOverload: return "event_overload";
        case graphFailure: return "graph_failure";
        case dspDeadline: return "dsp_deadline";
    }
    return "none";
}

const char* nodeName(engine::DspNodeKind kind)
{
    using enum engine::DspNodeKind;
    switch(kind)
    {
        case midiSource: return "midi_source";
        case audioSource: return "audio_source";
        case sampler: return "sampler";
        case soundFont: return "soundfont";
        case vst3Instrument: return "vsti";
        case insert: return "insert";
        case submixInput: return "submix_input";
        case trackOutput: return "track_output";
        case clusterReturn: return "cluster_return";
        case clusterMix: return "cluster_mix";
        case masterInput: return "master_input";
        case masterOutput: return "master_output";
    }
    return "unknown";
}

constexpr std::array categoryFields{
    std::pair{"audio_tracks",&engine::DspCategories::audioTracks},
    std::pair{"sampler",&engine::DspCategories::sampler},
    std::pair{"soundfont",&engine::DspCategories::soundFont},
    std::pair{"vsti",&engine::DspCategories::vst3Instruments},
    std::pair{"vst_fx",&engine::DspCategories::vst3Effects}
};

Json categories(const engine::DspCategories& cfg)
{
    auto result=object({});
    for (const auto& [key,field]:categoryFields)
        result.getDynamicObject()->setProperty(key,cfg.*field);
    return result;
}

Json workspaceSettings(control::CommandService& commands)
{
    const auto config=commands.dspConfiguration();
    const auto active=commands.dspStatus();
    const auto online=commands.deviceState();
    const auto exportStatus=commands.audioExportStatus();
    const auto estimated=commands.estimateOfflineDspWorkers(config,engine::AudioExportOptions{}.sampleRate);
    const auto state=commands.dspPreferenceState();
    const auto persisted=object({
        {"version",1},{"realtime_mode",modeName(config.realtime.mode)},{"offline_mode",modeName(config.offline.mode)},
        {"realtime_workers",int(std::max(1u,config.realtime.manualWorkers))},
        {"offline_workers",int(std::max(1u,config.offline.manualWorkers))},{"audio_tracks",config.categories.audioTracks},
        {"sampler",config.categories.sampler},{"soundfont",config.categories.soundFont},{"vsti",config.categories.vst3Instruments},
        {"vst_fx",config.categories.vst3Effects},{"allow_live_change",commands.allowsLiveDspChange()}});
    return object({
        {"settings_revision",id(active.settingsRevision)},{"preference_state",preferenceName(state)},
        {"saved_configuration",state==engine::DspPreferenceState::saved ? persisted : Json()},
        {"realtime",object({{"mode",modeName(config.realtime.mode)},{"active_mode",modeName(active.appliedMode)},
            {"configured_workers",int(config.realtime.manualWorkers)},{"effective_workers",int(active.effectiveWorkers)},
            {"device_running",online && online->phase==engine::DevicePhase::running}})},
        {"offline",object({{"mode",modeName(config.offline.mode)},{"configured_workers",int(config.offline.manualWorkers)},
            {"estimated_workers",int(estimated)},{"estimate_rate_hz",int(engine::AudioExportOptions{}.sampleRate)},
            {"effective_workers",exportStatus.effectiveDspWorkers<0?Json():Json(exportStatus.effectiveDspWorkers)},
            {"export_running",exportStatus.running},{"export_id",exportStatus.id?id(exportStatus.id):Json()}})},
        {"categories",categories(config.categories)},{"allow_live_change",commands.allowsLiveDspChange()}});
}

Json optionalCount(const std::optional<std::uint64_t>& value)
{return value?id(*value):Json();}

Json graphInfo(const control::CommandService& commands,const Json& args)
{
    const auto build=commands.audioBuildStatus();
    if (!build || !build->dspDetails)
        return failure("graph_unavailable","No completed DSP plan is available. Poll after graph preparation.");
    if (args.hasProperty("graph_version") && args["graph_version"].toString()!=id(build->serial).toString())
        return failure("stale_graph","The compiled DSP plan changed. Restart pagination.");
    const auto& details=*build->dspDetails;
    const auto& plan=details.plan;
    const auto offset=std::size_t(int(args["offset"]));
    const auto limit=args.hasProperty("limit")?std::size_t(int(args["limit"])):16u;
    const auto next=[](std::size_t end,std::size_t count){return end<count?Json(int(end)):Json();};
    const auto active=commands.engineTelemetry().activeRevision;
    auto items=array();
    auto response=object({{"graph_version",id(build->serial)},{"graph_revision",id(plan.revision)},
        {"active_graph_revision",id(active)},{"same_project_revision_as_active",!build->staged && active==plan.revision},
        {"node_count",int(plan.nodes.size())},{"dependency_groups",int(plan.groups.size())},
        {"parallel_eligible_nodes",int(details.parallelNodes)},{"largest_worker_group",int(build->dspPlan.largestWorkerGroup)}});
    if (args.hasProperty("node_id"))
    {
        if (!args.hasProperty("edge_type"))return failure("invalid_arguments","Specify edge_type with node_id");
        const auto node=std::size_t(int(args["node_id"]));
        if (node>=plan.nodes.size())return failure("node_not_found","Node is absent from this version of the plan");
        const auto& item=plan.nodes[node];
        const auto& edges=args["edge_type"].toString()=="audio"?item.audioInputs:item.prerequisites;
        const auto end=std::min(edges.size(),offset+limit);
        for (auto index=offset;index<end;++index)items.append(int(edges[index]));
        response.getDynamicObject()->setProperty("node_id",int(node));
        response.getDynamicObject()->setProperty("edge_type",args["edge_type"]);
        response.getDynamicObject()->setProperty("next_offset",next(end,edges.size()));
    }
    else
    {
        if (args.hasProperty("edge_type"))return failure("invalid_arguments","edge_type requires node_id");
        const auto end=std::min(plan.nodes.size(),offset+limit);
        for (auto index=offset;index<end;++index)
        {
            const auto& node=plan.nodes[index];
            const auto edges=[](const auto& list)
            {
                auto values=array();
                for (std::size_t index=0;index<std::min<std::size_t>(8,list.size());++index)
                    values.append(int(list[index]));
                return values;
            };
            const auto nullableIndex=[](std::size_t n){return n==engine::noDspNode?Json():Json(int(n));};
            items.append(object({{"node_id",int(index)},{"kind",nodeName(node.kind)},{"group",nullableIndex(details.group[index])},
                {"track_index",nullableIndex(node.track)},{"plugin_slot_id",node.slot?id(node.slot):Json()},
                {"resource_owner_node",nullableIndex(node.resourceOwner)},{"coordinator_only",node.coordinatorOnly},
                {"worker_eligible",bool(details.workerEligible[index])},{"audio_inputs",edges(node.audioInputs)},
                {"audio_input_count",int(node.audioInputs.size())},{"prerequisites",edges(node.prerequisites)},
                {"prerequisite_count",int(node.prerequisites.size())}}));
        }
        response.getDynamicObject()->setProperty("next_offset",next(end,plan.nodes.size()));
    }
    response.getDynamicObject()->setProperty("items",items);
    return dspOk(response);
}
}

void Bridge::observeDspTransition()
{
    const auto current=commands_.dspStatus();
    if (dspOperations_.empty() || dspOperations_.back().id!=current.settingsRevision)
    {
        const auto prior=dspOperations_.empty()?0:dspOperations_.back().realtimeRevision;
        const bool changed=current.requestedRealtimeRevision!=prior;
        dspOperations_.push_back({current.settingsRevision,current.requestedRealtimeRevision,current.requestedMode,
            commands_.dspConfiguration().offline.mode,changed?"pending":"completed",
            changed?"awaiting_callback_boundary":"settings_saved",!changed});
        if (dspOperations_.size()>32) dspOperations_.pop_front();
    }
    for (auto& operation:dspOperations_)
    {
        if (operation.terminal) continue;
        if (operation.realtimeRevision==current.activeRealtimeRevision)
        {
            operation.state="completed";
            operation.reason="applied_at_callback_boundary";
            operation.terminal=true;
        }
        else if (operation.realtimeRevision!=current.requestedRealtimeRevision)
        {
            operation.state="superseded";
            operation.reason="newer_settings_revision";
            operation.terminal=true;
        }
        else if (current.change==engine::DspChangeState::poolUnavailable)
        {
            operation.state="failed";
            operation.reason="pool_unavailable";
            operation.terminal=true;
        }
        else
        {
            const auto device=commands_.deviceState();
            const bool running=device && device->phase==engine::DevicePhase::running;
            const bool deferred=!running || current.change==engine::DspChangeState::awaitingStop ||
                current.change==engine::DspChangeState::awaitingWorker;
            operation.state=deferred?"deferred":"pending";
            operation.reason=!running?"device_not_running":deferred?changeName(current.change):"awaiting_callback_boundary";
        }
    }
}

Json Bridge::dispatchDsp(const Request& request)
{
    const auto& name=request.name;
    const auto& a=request.arguments;
    if (dspWriteTool(name) && !request.dspApproved)
        return failure("permission_denied","Global DSP settings require a verified, exact local approval");

    const auto transition=[&](std::uint64_t operationId)->Json
    {
        observeDspTransition();
        const auto current=commands_.dspStatus();
        const auto entry=std::find_if(dspOperations_.begin(),dspOperations_.end(),
            [operationId](const auto& op){return op.id==operationId;});
        if (entry==dspOperations_.end()) return {};
        return object({{"operation_id",id(entry->id)},{"status",entry->state},{"reason",entry->reason},
            {"terminal",entry->terminal},{"requested_mode",modeName(entry->requested)},{"active_mode",modeName(current.appliedMode)},
            {"offline_mode",modeName(entry->offline)},{"active_realtime_revision",id(current.activeRealtimeRevision)}});
    };
    if (name=="get_cpu_topology")
    {
        const auto cpu=commands_.dspCapabilities();
        static const auto model=juce::SystemStats::getCpuModel();
        const auto known=[](unsigned count){return count?Json(int(count)):Json();};
        return dspOk(object({{"cpu_model",model.isNotEmpty()?Json(model):Json()},{"physical_cores",known(cpu.physicalCores)},
            {"logical_processors",known(cpu.logicalProcessors)},{"processor_groups",known(cpu.processorGroups)},
            {"available_cores",known(cpu.availableCores)},{"available_logical_processors",known(cpu.availableProcessors)},
            {"available_processor_groups",known(cpu.availableGroups)},{"realtime_worker_limit",int(cpu.realtimeWorkerLimit)},
            {"offline_worker_limit",int(cpu.offlineWorkerLimit)}}));
    }
    if (name=="get_dsp_engine_status")
    {
        const auto status=commands_.dspStatus();
        const auto engine=commands_.engineTelemetry();
        const auto device=commands_.deviceState();
        const bool ready=device && device->phase==engine::DevicePhase::running;
        const auto callbacks=commands_.deviceCallbackStats();
        const auto config=commands_.dspConfiguration();
        const auto exportStatus=commands_.audioExportStatus();
        return dspOk(object({{"requested_mode",modeName(status.requestedMode)},{"active_mode",modeName(status.appliedMode)},
            {"change",changeName(status.change)},{"active_realtime_workers",int(status.effectiveWorkers)},
            {"offline_mode",modeName(config.offline.mode)},{"offline_estimated_workers",int(commands_.estimateOfflineDspWorkers(config,engine::AudioExportOptions{}.sampleRate))},
            {"offline_effective_workers",exportStatus.effectiveDspWorkers<0?Json():Json(exportStatus.effectiveDspWorkers)},{"offline_export_running",exportStatus.running},
            {"playing",engine.playing},{"last_stop_reason",stopName(commands_.lastStopReason())},{"device_running",ready},
            {"sample_rate_hz",ready?Json(device->config.sampleRate):Json()},
            {"buffer_frames",ready?Json(device->config.bufferSize):Json()},
            {"callback_budget_us",ready && device->config.sampleRate>0 ?
                Json(callbacks.budgetUs?double(callbacks.budgetUs):1.e6*device->config.bufferSize/device->config.sampleRate):Json()},
            {"active_graph_revision",id(engine.activeRevision)},{"settings_revision",id(status.settingsRevision)}}));
    }
    if (name=="get_dsp_settings") return dspOk(workspaceSettings(commands_));
    if (name=="get_dsp_mode_transition_status")
    {
        auto operation=commands_.dspStatus().settingsRevision;
        if(a.hasProperty("operation_id")) unsignedId(a["operation_id"],operation);
        auto result=transition(operation);
        return result.isObject()?dspOk(result):failure("operation_not_found","DSP operation is outside the retained history");
    }
    if (name=="get_dsp_graph_info") return graphInfo(commands_,a);
    if (name=="get_dsp_performance" || name=="get_dsp_worker_status" || name=="get_dsp_diagnostics")
    {
        const auto& reading=commands_.dspTelemetry(true);
        const auto& pool=reading.pool;
        if (name=="get_dsp_worker_status")
        {
            const auto wanted=unsigned(int(a["worker_id"]));
            if (wanted>pool.workers) return failure("worker_not_found","Worker is absent from the current pool");
            auto rows=array();
            const auto snapshot=commands_.snapshot();
            for(unsigned index=0;index<pool.workers;++index)
            {
                if(wanted && wanted!=index+1)continue;
                const auto& worker=pool.worker[index];
                rows.append(object({{"worker_id",int(index+1)},{"state",worker.active?"active":"idle"},
                    {"utilization_percent",100.*reading.workerLoad[index]},{"processed_tasks",id(worker.tasks)},
                    {"mean_us",worker.tasks?Json(double(worker.busyNanoseconds)/worker.tasks/1000.):Json()},
                    {"max_us",double(worker.maxNanoseconds)/1000.},{"overdue",id(worker.overdue)},
                    {"realtime_priority",worker.realtimePriority},{"fault",worker.overdue?"overdue_task":"none"},
                    {"thread_id",worker.threadId?id(worker.threadId):Json()},
                    {"active_task",worker.active?taskTiming(worker.currentTask,commands_,snapshot.revision):Json()},
                    {"last_late_task",taskTiming(worker.lateTask,commands_,snapshot.revision)}}));
            }
            return dspOk(object({{"pool_generation",id(pool.poolId)},{"effective_workers",int(pool.status.effectiveWorkers)},
                {"sampled_at_us",id(reading.sampledAtUs)},{"workers",rows}}));
        }
        if (name=="get_dsp_diagnostics")
        {
            auto events=array();
            const auto historyVersion=reading.eventCount
                ? reading.events[(reading.nextEvent+reading.events.size()-1)%reading.events.size()].timeUs : 0;
            if (a.hasProperty("history_version") && a["history_version"].toString()!=id(historyVersion).toString())
                return failure("stale_diagnostics","DSP history changed. Restart pagination.");
            const auto offset=std::size_t(int(a["offset"]));
            const auto end=std::min(reading.eventCount,offset+(a.hasProperty("limit")?std::size_t(int(a["limit"])):16u));
            for(auto index=offset;index<end;++index)
            {
                const auto& ev=reading.events[(reading.nextEvent+reading.events.size()-1-index)%reading.events.size()];
                events.append(object({{"time_us",id(ev.timeUs)},{"code",ev.code},{"count",id(ev.count)}}));
            }
            return dspOk(object({{"measurement_generation",id(reading.generation)},{"pool_generation",id(pool.poolId)},
                {"render_fault",faultName(commands_.engineTelemetry().fault)},{"change",changeName(commands_.dspStatus().change)},
                {"last_stop_reason",stopName(commands_.lastStopReason())},{"late_dsp_nodes",id(reading.lateNodes)},
                {"callback_deadlines",id(reading.callbackMisses)},{"worker_deadlines",id(reading.workerMisses)},
                {"last_worker_wait_failure",waitFailureName(pool.lastWaitFailure)},
                {"native_vst3_state_lock_conflicts",optionalCount(reading.stateLockConflicts)},
                {"history_size",int(reading.eventCount)},{"history_version",id(historyVersion)},{"events",events},
                {"next_offset",end<reading.eventCount?Json(int(end)):Json()}}));
        }

        const auto timing=[&](double value){return reading.sampleCount?Json(value):Json();};
        return dspOk(object({{"measurement_generation",id(reading.generation)},{"pool_generation",id(pool.poolId)},
            {"sampled_at_us",id(reading.sampledAtUs)},{"window_ms",1000},{"sample_count",int(reading.sampleCount)},
            {"first_callback_us",reading.sampleCount?id(reading.firstCallbackUs):Json()},
            {"last_callback_us",reading.sampleCount?id(reading.lastCallbackUs):Json()},
            {"callback_load_percent",timing(100.*reading.load)},{"mean_callback_us",timing(reading.meanUs)},
            {"callback_budget_us",timing(reading.budgetUs)},{"p50_us",timing(double(reading.p50Us))},
            {"p95_us",timing(double(reading.p95Us))},{"p99_us",timing(double(reading.p99Us))},
            {"max_callback_us",timing(double(reading.maxUs))},{"callbacks_since_reset",id(reading.callbacks)},
            {"callback_deadlines",id(reading.callbackMisses)},{"worker_deadlines",id(reading.workerMisses)},
            {"driver_dropouts",optionalCount(reading.driverDropouts)},{"discarded_node_frames",id(reading.discardedFrames)},
            {"muted_frames",id(reading.mutedFrames)},{"processed_nodes",id(reading.tasks)},
            {"parallel_starts",id(reading.parallelStarts)},{"lost_samples",id(reading.missingSamples)}}));
    }

    if (name=="reset_dsp_performance_counters")
        return dspOk(object({{"measurement_generation",id(commands_.resetDspTelemetry())}}));

    auto config=commands_.dspConfiguration();
    auto live=commands_.allowsLiveDspChange();
    const auto status=commands_.dspStatus();
    std::uint64_t expected{};
    if (!unsignedId(a["expected_dsp_revision"],expected) || expected!=status.settingsRevision)
        return failure("stale_dsp_revision","DSP settings changed. Refresh get_dsp_settings before changing them.");
    const auto capabilities=commands_.dspCapabilities();
    bool invalidWorkers=false, changedField=false;
    const auto count=[&](engine::DspModeConfig& scope,const Json& value,unsigned limit)
    {
        if (value.isVoid())return;
        changedField=true;
        const auto wanted=unsigned(int(value));
        if(!wanted || wanted>limit)invalidWorkers=true;
        else scope.manualWorkers=wanted;
    };
    const auto mode=[&](engine::DspModeConfig& scope,const Json& value)
    {
        if (value.isVoid())return;
        changedField=true;
        scope.mode=parseMode(value);
    };

    if(name=="set_dsp_processing_mode" || name=="set_dsp_worker_count")
    {
        const bool offline=a["scope"].toString()=="offline";
        auto& scope=offline?config.offline:config.realtime;
        mode(scope,a["mode"]);
        count(scope,a["worker_count"],offline?capabilities.offlineWorkerLimit:capabilities.realtimeWorkerLimit);
        if(offline && a.hasProperty("allow_live_change"))
            return failure("invalid_arguments","allow_live_change belongs to realtime processing");
    }
    else if(name=="set_dsp_category_enabled")
    {
        for(const auto& [key,field]:categoryFields)
            if(a["category"].toString()==key)
            {
                config.categories.*field=bool(a["enabled"]);
                changedField=true;
                break;
            }
    }
    else if(name=="set_dsp_settings")
    {
        mode(config.realtime,a["realtime_mode"]);
        mode(config.offline,a["offline_mode"]);
        count(config.realtime,a["realtime_workers"],capabilities.realtimeWorkerLimit);
        count(config.offline,a["offline_workers"],capabilities.offlineWorkerLimit);
        for(const auto& [key,field]:categoryFields)
            if(a.hasProperty(key))
            {
                config.categories.*field=bool(a[key]);
                changedField=true;
            }
    }
    else return failure("unknown_tool","Unknown DSP command");

    if(a.hasProperty("allow_live_change"))
    {
        changedField=true;
        live=bool(a["allow_live_change"]);
    }
    if(!changedField)return failure("invalid_arguments","Provide at least one DSP setting");
    if(invalidWorkers ||
        (config.realtime.mode==engine::DspMode::manual && !capabilities.realtimeWorkerLimit) ||
        (config.offline.mode==engine::DspMode::manual && !capabilities.offlineWorkerLimit))
    {
        auto error=failure("invalid_worker_count","The specified worker count or MANUAL scope exceeds this engine's available capacity");
        error.getDynamicObject()->setProperty("realtime_worker_limit",int(capabilities.realtimeWorkerLimit));
        error.getDynamicObject()->setProperty("offline_worker_limit",int(capabilities.offlineWorkerLimit));
        return error;
    }
    observeDspTransition();
    if((config!=commands_.dspConfiguration() || live!=commands_.allowsLiveDspChange() ||
        commands_.dspPreferenceState()!=engine::DspPreferenceState::saved) && !commands_.saveDspConfiguration(config,live))
        return failure("dsp_save_failed","OpenDAW could not atomically save the DSP profile");
    const auto operation=commands_.dspStatus().settingsRevision;
    auto state=transition(operation);
    return dspOk(object({{"operation_id",id(operation)},{"status",state["status"]},{"transition",state},
        {"settings",workspaceSettings(commands_)}}));
}
}

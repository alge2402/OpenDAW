#include "Kontakt8State.h"
#include "ClusterSecurity.h"
#include "McpPermissions.h"
#include <opendaw/bridge/Bridge.h>
#include <algorithm>
#include <thread>

namespace opendaw::bridge
{
namespace
{
namespace fs = std::filesystem;
constexpr auto kontaktClass = "5653544E694B386B6F6E74616B742038";
constexpr int requestLifetimeSeconds = 300;

juce::String displayPath(const fs::path& path)
{
    const auto text = path.generic_u8string();
    return juce::String::fromUTF8(reinterpret_cast<const char*>(text.data()), int(text.size()));
}

bool kontakt(const model::PluginDescription& description, const std::string& classId)
{
    return description.instrument && description.name == "Kontakt 8"
        && description.vendor == "Native Instruments" && juce::String(classId).equalsIgnoreCase(kontaktClass);
}

Json ok(Json data)
{ return object({{"ok",true},{"data",data}}); }

Json controlFailure(control::Result result)
{ return failure(result.error == control::Error::busy ? "busy" : "kontakt_operation_failed", control::errorMessage(result.error)); }

juce::String categoryFor(const juce::String& library, const fs::path& path)
{
    const auto term = (library + " " + displayPath(path)).toLowerCase();
    if (library == "The Grandeur" || library == "Alicias Keys" || library == "The Gentleman"
        || library == "The Giant" || library == "The Maverick" || library == "Noire"
        || term.contains("acoustic piano"))
        return "acoustic piano";
    if (term.contains("electric piano") || term.contains("electric keys")) return "electric piano";
    if (term.contains("piano")) return "piano";
    if (term.contains("string")) return "strings";
    if (term.contains("drum")) return "drums";
    if (term.contains("bass")) return "bass";
    return {};
}

Kontakt8State::File describe(const fs::path& file, const fs::path& root, bool snapshot)
{
    auto content = file.parent_path();
    auto scope = content;
    juce::String instrumentFolder;
    for (auto cursor = content; cursor != root && cursor != cursor.root_path(); cursor = cursor.parent_path())
    {
        const auto folder = displayPath(cursor.filename()).toLowerCase();
        if ((!snapshot && folder == "instruments") || (snapshot && folder == "snapshots"))
        {
            scope = cursor.parent_path();
            if (snapshot)
            {
                const auto relative = file.lexically_relative(cursor);
                if (relative.begin() != relative.end() && *relative.begin() != file.filename())
                    instrumentFolder = displayPath(*relative.begin());
            }
            break;
        }
    }
    auto name = displayPath(scope.filename());
    if (name.endsWithIgnoreCase(" Library")) name = name.dropLastCharacters(8);
    return {file,scope,juce::Uuid().toString(),displayPath(file.stem()),name,
            snapshot ? juce::String{} : categoryFor(name,file.lexically_relative(scope)),instrumentFolder};
}

void scanCatalog(const std::shared_ptr<Kontakt8State::Catalog>& catalog,
                 const std::shared_ptr<model::DirectoryAccess>& access)
{
    try
    {
        constexpr unsigned maxEntries = 100000;
        std::error_code error;
        unsigned visited{};
        const auto end = fs::recursive_directory_iterator{};
        for (auto cursor = fs::recursive_directory_iterator(catalog->root,fs::directory_options::skip_permission_denied,error);
             cursor != end && !error && access->active(); cursor.increment(error))
        {
            if (++visited > maxEntries)
            {
                catalog->truncated = true;
                break;
            }
            const auto path = cursor->path();
            const auto entry = cursor->symlink_status(error);
            if (error) break;
            if (fs::is_symlink(entry) || fs::is_directory(entry))
            {
                const auto name = displayPath(path.filename()).toLowerCase();
                if (fs::is_symlink(entry) || cursor.depth() >= 9 || name == "samples" || name == "documentation"
                    || name == "previews" || name == "resources" || name == ".git")
                    cursor.disable_recursion_pending();
                else if (!access->allows(path,true))
                    cursor.disable_recursion_pending();
                continue;
            }
            if (!fs::is_regular_file(entry)) continue;
            const auto extension = displayPath(path.extension()).toLowerCase();
            if (extension != ".nki" && extension != ".nksn") continue;
            if (displayPath(path).length() > 4096 || !access->allows(path)) continue;
            auto& target = extension == ".nki" ? catalog->instruments : catalog->snapshots;
            if (target.size() >= (extension == ".nki" ? 5000u : 30000u))
            {
                catalog->truncated = true;
                continue;
            }
            target.push_back(describe(path,catalog->root,extension == ".nksn"));
        }
        catalog->failed = bool(error) || !access->active();
        for (auto* files : {&catalog->instruments,&catalog->snapshots})
            std::sort(files->begin(),files->end(),[](const auto& a, const auto& b)
            {
                if (a.library != b.library) return a.library < b.library;
                return a.path < b.path;
            });
    }
    catch (...) { catalog->failed = true; }
    catalog->ready.store(true,std::memory_order_release);
}

bool belongsTo(const Kontakt8State::File& snapshot, const Kontakt8State::File& instrument)
{
    return snapshot.libraryRoot == instrument.libraryRoot
        && snapshot.instrumentFolder.equalsIgnoreCase(instrument.name);
}

juce::String luaQuote(const juce::String& value)
{
    juce::String quoted = "\"";
    const auto bytes = value.toStdString();
    for (const auto raw : bytes)
    {
        const auto byte = static_cast<unsigned char>(raw);
        if (byte < 32 || byte >= 127 || byte == '"' || byte == '\\')
            quoted << "\\" << juce::String(int(byte)).paddedLeft('0',3);
        else
            quoted << juce::String::charToString(byte);
    }
    return quoted + "\"";
}

juce::String scriptFor(const Kontakt8State::Load& load, const fs::path& instrument, const fs::path& snapshot,
                      const juce::String& expectedName)
{
    juce::String script;
    script << "-- OpenDAW: run only in the Kontakt 8 editor opened for the selected track.\n"
           << "if os.time() > " << juce::String(load.expires) << " then error('OpenDAW request expired') end\n"
           << "local receipt = " << luaQuote(displayPath(load.receipt)) << "\n"
           << "local previous = io.open(receipt, 'rb')\n"
           << "if previous then previous:close(); error('OpenDAW request already used') end\n"
           << "local output = assert(io.open(receipt, 'wb'))\n"
           << "local ok, detail = pcall(function()\n";
    if (expectedName.isNotEmpty())
        script << "  assert(Kontakt.get_num_instruments() == 1, 'Expected exactly one instrument')\n"
               << "  local slot = Kontakt.get_instrument_indices()[1]\n"
               << "  assert(Kontakt.get_instrument_name(slot) == " << luaQuote(expectedName) << ", 'Unexpected instrument')\n";
    else
        script << "  assert(Kontakt.get_num_instruments() == 0, 'Existing rack left intact')\n"
               << "  local slot = Kontakt.load_instrument(" << luaQuote(displayPath(instrument)) << ")\n"
               << "  assert(Kontakt.get_num_instruments() == 1, 'Instrument load could not be verified')\n";
    if (!snapshot.empty())
        script << "  Kontakt.load_snapshot(slot, " << luaQuote(displayPath(snapshot)) << ")\n";
    script << "  local name = Kontakt.get_instrument_name(slot)\n"
           << "  assert(type(name) == 'string' and #name > 0, 'No instrument name reported')\n"
           << "  return (name:gsub('[%c]', ' ')):sub(1,240)\nend)\n"
           << "output:write(" << luaQuote(load.operation) << ", '\\n', ok and 'ok' or 'error', '\\n', "
           << "tostring(detail):gsub('[%c]', ' '):sub(1,320), '\\nEND\\n')\n"
           << "output:close()\n";
    return script;
}
}

void Kontakt8State::discardLoad()
{
    if (!load) return;
    std::error_code error;
    fs::remove(load->script,error);
    fs::remove(load->receipt,error);
    load.reset();
}

void Bridge::discardKontaktLoad()
{
    kontakt8_->discardLoad();
    commands_.holdNativePluginNotifications(0);
}

void Bridge::pollKontakt8()
{
#if JUCE_WINDOWS
    auto& operation = kontakt8_->load;
    if (!operation) return;
    if (operation->epoch != epoch_ || operation->generation != commands_.projectGeneration()
        || operation->revision != commands_.snapshot().revision
        || operation->instance != commands_.vst3Instance(operation->slot)
        || operation->expires < juce::Time::currentTimeMillis()/1000)
    {
        discardKontaktLoad();
        return;
    }
    if (!operation->openPending) return;
    operation->openPending = false;
    const auto project = commands_.clusterProject();
    const auto slot = std::find_if(project->plugins.begin(),project->plugins.end(),[&](const auto& candidate)
    {
        return candidate.id == operation->slot && candidate.channel == operation->track
            && kontakt(candidate.description,candidate.classId) && candidate.enabled;
    });
    if (slot == project->plugins.end())
    {
        operation->editorError = "The selected Kontakt slot changed";
        return;
    }
    const auto operationId=operation->operation;
    const auto result = commands_.execute(control::PluginAction{control::PluginActionKind::editor,slot->id});
    if (!result.ok() && operation && operation->operation==operationId)
        operation->editorError = control::errorMessage(result.error);
#endif
}

Json Bridge::dispatchKontakt8(const Request& request)
{
    const auto& name = request.name;
    const auto& args = request.arguments;
    auto& state = *kontakt8_;
    const auto allowed = [&](const fs::path& path)
    {
        return policy_.allowExternal && directoryAccess_ && directoryAccess_->allows(path,true)
            && mcpPermissions_->canReadKontaktContent(request,path);
    };
    const auto present = [&](const fs::path& path)
    {
        std::error_code error;
        return fs::is_regular_file(fs::symlink_status(path,error)) && !error && allowed(path);
    };
    const auto listed = [&](const std::vector<Kontakt8State::File>& rows, const juce::String& key) -> const Kontakt8State::File*
    {
        const auto at = std::find_if(rows.begin(),rows.end(),[&](const auto& item) { return item.key == key; });
        return at == rows.end() ? nullptr : &*at;
    };
    const auto query = args["query"].toString();
    const auto offset = int(args["offset"]);
    const auto limit = args.hasProperty("limit") ? int(args["limit"]) : 20;
    if (name == "kontakt8_search_instruments")
    {
        const auto root = fs::u8path(args["root"].toString().toStdString()).lexically_normal();
        std::error_code error;
        if (!allowed(root) || !fs::is_directory(root,error))
            return failure("path_denied","Select an approved local Kontakt library directory");
        if (state.catalog && !state.catalog->ready.load(std::memory_order_acquire))
        {
            if (state.catalog->root != root) return failure("catalog_busy","Another Kontakt catalog scan is running");
            return ok(object({{"state","scanning"}}));
        }
        if (!state.catalog || state.catalog->root != root || state.catalog->epoch != epoch_ || bool(args["refresh"]))
        {
            auto catalog = std::make_shared<Kontakt8State::Catalog>();
            catalog->root = root;
            catalog->epoch = epoch_;
            std::thread(scanCatalog,catalog,directoryAccess_).detach();
            state.catalog = std::move(catalog);
            return ok(object({{"state","scanning"}}));
        }
        if (state.catalog->failed) return failure("catalog_failed","Kontakt directory scan was interrupted or unreadable");
        const auto library = args["library"].toString();
        const auto category = args["category"].toString();
        auto items = array();
        int matches{};
        for (const auto& item : state.catalog->instruments)
        {
            if ((query.isNotEmpty() && !(item.name+" "+item.library+" "+item.category).containsIgnoreCase(query))
                || (library.isNotEmpty() && !item.library.containsIgnoreCase(library))
                || (category.isNotEmpty() && !item.category.containsIgnoreCase(category)))
                continue;
            if (matches++ < offset || items.size() >= limit) continue;
            if (!present(item.path)) continue;
            const auto hasSnapshots = std::any_of(state.catalog->snapshots.begin(),state.catalog->snapshots.end(),
                [&](const auto& snapshot) { return belongsTo(snapshot,item); });
            items.append(object({{"instrument_id",item.key},{"name",item.name},{"library",item.library},
                {"category",item.category},{"format","nki"},{"snapshots_listed",hasSnapshots},
                {"availability","file_present"},{"load_method","kontakt_editor_lua"}}));
        }
        return ok(object({{"state","ready"},{"items",items},{"truncated",state.catalog->truncated},
            {"next_offset",offset+limit < matches ? Json(offset+limit) : Json{}}}));
    }
    const auto catalog = state.catalog;
    const bool catalogReady = catalog && catalog->epoch == epoch_ && catalog->ready.load(std::memory_order_acquire) && !catalog->failed;
    const auto* instrument = catalogReady ? listed(catalog->instruments,args["instrument_id"].toString()) : nullptr;
    if (name == "kontakt8_list_snapshots")
    {
        if (!instrument || !present(instrument->path)) return failure("instrument_unavailable","Refresh the approved catalog and choose a current instrument ID");
        auto items = array();
        int matches{};
        for (const auto& snapshot : catalog->snapshots)
            if (belongsTo(snapshot,*instrument) && (query.isEmpty() || snapshot.name.containsIgnoreCase(query)))
            {
                if (matches++ < offset || items.size() >= limit || !present(snapshot.path)) continue;
                items.append(object({{"snapshot_id",snapshot.key},{"name",snapshot.name},{"format","nksn"}}));
            }
        return ok(object({{"items",items},{"truncated",catalog->truncated},
            {"next_offset",offset+limit < matches ? Json(offset+limit) : Json{}}}));
    }
#if !JUCE_WINDOWS
    return failure("kontakt_platform_unavailable","This integration requires native Kontakt 8 VST3 on Windows");
#else
    if (!commands_.pluginsAvailable()) return failure("plugin_host_unavailable","The local VST3 host is unavailable");
    const auto project = commands_.clusterProject();
    const auto generation = commands_.projectGeneration();
    const auto now = juce::Time::currentTimeMillis()/1000;
    if (state.load && (state.load->epoch != epoch_ || state.load->expires < now || state.load->generation != generation
        || state.load->revision != commands_.snapshot().revision
        || state.load->instance != commands_.vst3Instance(state.load->slot)))
        discardKontaktLoad();
    std::erase_if(state.confirmed,[&](const auto& item) { return item.second.generation != generation; });

    std::optional<control::PluginEntry> found;
    if (name == "kontakt8_find_plugin" || name == "kontakt8_attach")
    {
        for (std::size_t at=0;;)
        {
            const auto page = commands_.pluginCatalog(at,128);
            if (!page.result.ok()) return controlFailure(page.result);
            for (const auto& entry : page.items)
                if (kontakt(entry.description,entry.classId) && entry.metadataValidated && entry.processValidated)
                {
                    if (found) return failure("kontakt_ambiguous","More than one validated Kontakt 8 installation matches");
                    found = entry;
                }
            if (!page.nextOffset) break;
            at = *page.nextOffset;
        }
        if (name == "kontakt8_find_plugin")
        {
            if (!found)
                return failure("kontakt_not_in_catalog","Run the VST3 scanner and check the Kontakt 8 installation and architecture");
            return ok(object({{"name","Kontakt 8"},{"version",juce::String(found->version)},
                {"class_id",kontaktClass},{"plugin_key",juce::String(found->description.key)},{"available",true}}));
        }
    }
    std::uint64_t trackId{};
    unsignedId(args["track_id"],trackId);
    const auto target = track(trackId);
    if (!target || target->kind != model::TrackKind::midi)
        return failure("midi_track_required","Select an existing MIDI track by its ID");
    const auto slot = std::find_if(project->plugins.begin(),project->plugins.end(),
        [&](const auto& item) { return item.channel == trackId && item.instrument; });
    if (slot != project->plugins.end() && !kontakt(slot->description,slot->classId))
        return failure("track_instrument_occupied","The target track already owns a different instrument");
    if (slot == project->plugins.end())
    {
        if (name != "kontakt8_attach") return failure("kontakt_not_attached","Attach Kontakt 8 to the MIDI track first");
        if (!found) return failure("kontakt_not_in_catalog","Run the VST3 scanner and validate the native Kontakt 8 installation");
        if (target->instrument.kind != model::InstrumentKind::sine)
            return failure("track_instrument_occupied","Use an empty instrument track; the assigned SoundFont or sampler is preserved");
        const auto load = commands_.execute(control::PluginTransaction{{control::LoadPlugin{trackId,0,true,found->description,found->classId}}},request.revision);
        return load.ok() ? ok(object({{"state","loading"},{"slot_id",id(load.id)},{"track_id",id(trackId)}})) : controlFailure(load);
    }
    const auto slotId = slot->id;
    const auto statuses = commands_.pluginStatuses();
    const auto runtime = std::find_if(statuses.begin(),statuses.end(),[&](const auto& item) { return item.slot == slotId; });
    const bool loaded = runtime != statuses.end() && runtime->loaded && slot->enabled;
    const bool pending = state.load && state.load->slot == slotId;
    auto previous = state.confirmed.find(trackId);
    // The host can recapture opaque state after parameter or editor notifications.
    // Keep the historical confirmation for this slot; the Lua handoff checks the live rack again.
    if (previous != state.confirmed.end() && previous->second.slot != slotId)
        state.confirmed.erase(previous);
    const auto confirmed = state.confirmed.find(trackId);
    const auto owns = [&](const Kontakt8State::Load& load)
    {
        const auto [session,principal]=mcpPermissions_->presetOperationOwner(request);
        return session.isNotEmpty() && (load.principal.isNotEmpty() ? load.principal==principal : load.session==session);
    };
    if (name == "kontakt8_get_status" || name == "kontakt8_attach")
    {
        const auto reported = confirmed == state.confirmed.end() ? Kontakt8State::Confirmed{} : confirmed->second;
        auto current = object({{"state",loaded ? (pending ? "waiting_for_user" : "plugin_ready") : "plugin_not_ready"},
            {"track_id",id(trackId)},{"slot_id",id(slotId)},{"instance_ready",loaded},{"enabled",slot->enabled},
            {"missing",runtime != statuses.end() && runtime->missing},{"runtime_message",runtime != statuses.end() ? juce::String(runtime->message) : juce::String{}},
            {"last_confirmed_instrument",reported.name},{"last_applied_snapshot",reported.snapshot}});
        if (pending && owns(*state.load))
        {
            auto* fields = current.getDynamicObject();
            fields->setProperty("operation_id",state.load->operation);
            fields->setProperty("local_script",displayPath(state.load->script));
            if (state.load->editorError.isNotEmpty())
            {
                fields->setProperty("state","editor_failed");
                fields->setProperty("editor_error",state.load->editorError);
            }
        }
        return ok(current);
    }
    if (!loaded) return failure("kontakt_not_ready","The verified Kontakt slot is disabled, missing, or still instantiating");
    if (commands_.engineTelemetry().playing) return failure("transport_running","Stop playback before changing the Kontakt rack");
    if (name == "kontakt8_prepare_load")
    {
        if (state.load) return failure("kontakt_busy","Finish the current Kontakt operation or wait for its five-minute expiry");
        if (!instrument || !present(instrument->path)) return failure("instrument_unavailable","Choose a current instrument ID from the approved catalog");
        const auto* snapshot = args.hasProperty("snapshot_id") ? listed(catalog->snapshots,args["snapshot_id"].toString()) : nullptr;
        if (args.hasProperty("snapshot_id") && (!snapshot || !belongsTo(*snapshot,*instrument) || !present(snapshot->path)))
            return failure("snapshot_unavailable","Choose a snapshot listed for the selected instrument");
        const auto snapshotOnly = bool(args["snapshot_only"]);
        if (snapshotOnly && (!snapshot || confirmed == state.confirmed.end()
            || confirmed->second.source != displayPath(instrument->path)))
            return failure("instrument_unconfirmed","A snapshot change requires an instrument confirmed on this slot in this project session");
        if (clusterStorage_.empty()) return failure("profile_unavailable","The local profile is required for the Kontakt handoff");
        Kontakt8State::Load load;
        const auto [session,principal]=mcpPermissions_->presetOperationOwner(request);
        if(session.isEmpty())return failure("permission_denied","An authorized MCP session is required for this handoff");
        load.session=session;
        load.principal=principal;
        load.epoch=epoch_;
        load.revision=commands_.snapshot().revision;
        load.instance=commands_.vst3Instance(slotId);
        if(!load.instance)return failure("kontakt_not_ready","The native Kontakt instance is unavailable");
        const auto authority=mcpAuthorityRevision_;
        const auto captured = commands_.snapshotNativeInstrument(slotId,load.before);
        if (!captured.ok()) return controlFailure(captured);
        if(state.load || !owns(load) || authority!=mcpAuthorityRevision_ || load.epoch!=epoch_ || load.revision!=commands_.snapshot().revision
            || load.instance!=commands_.vst3Instance(slotId))
            return failure("kontakt_operation_unavailable","The session or target changed while preparing Kontakt");
        load.operation = juce::Uuid().toString();
        load.track = trackId;
        load.slot = slotId;
        load.generation = generation;
        load.expires = now + requestLifetimeSeconds;
        load.openPending = true;
        load.sourcePath = instrument->path;
        if (snapshot) load.snapshotPath = snapshot->path;
        load.instrument = displayPath(instrument->path);
        load.snapshot = snapshot ? snapshot->name : juce::String{};
        const auto folder = clusterStorage_/"kontakt8";
        load.script = folder/(load.operation.toStdString()+".lua");
        load.receipt = folder/(load.operation.toStdString()+".receipt");
        try
        {
            cluster::detail::secureDirectory(folder);
            const auto script = scriptFor(load,instrument->path,snapshot ? snapshot->path : fs::path{},
                snapshotOnly ? confirmed->second.name : juce::String{});
            cluster::detail::writePrivate(load.script,script.toStdString());
        }
        catch (...) { return failure("kontakt_handoff_failed","Could not create the local Kontakt operation file"); }
        state.load = std::move(load);
        commands_.holdNativePluginNotifications(slotId);
        return ok(object({{"state","waiting_for_user"},{"operation_id",state.load->operation},{"slot_id",id(slotId)},
            {"local_script",displayPath(state.load->script)},{"expires_in_seconds",requestLifetimeSeconds},
            {"instruction","In the Kontakt editor for this track, run the generated file with Run Lua script (F11), then call kontakt8_finish_load."}}));
    }
    if (name == "kontakt8_finish_load")
    {
        if (!pending || state.load->track != trackId || state.load->operation != args["operation_id"].toString()
            || !owns(*state.load))
            return failure("kontakt_operation_unavailable","Use the current operation from the same authorized client and track");
        const auto job = *state.load;
        if (!present(job.sourcePath) || (!job.snapshotPath.empty() && !present(job.snapshotPath)))
        {
            discardKontaktLoad();
            return failure("path_denied","Kontakt content is no longer within the approved scope");
        }
        std::error_code error;
        if (!fs::exists(job.receipt,error))
            return failure("kontakt_waiting_for_user","Run the prepared script in the designated Kontakt editor");
        juce::StringArray receipt;
        try
        {
            const auto bytes = cluster::detail::readPrivate(job.receipt,false,1024);
            receipt = juce::StringArray::fromLines(juce::String::fromUTF8(bytes.data(),int(bytes.size())));
        }
        catch (...) { return failure("kontakt_receipt_unreadable","The Kontakt receipt is unreadable or still being written"); }
        if (receipt[0] != job.operation || receipt[3] != "END")
            return failure("kontakt_receipt_incomplete","Wait for Kontakt to finish the Lua operation");
        if (receipt[1] != "ok" || receipt[2].isEmpty())
        {
            discardKontaktLoad();
            return failure("kontakt_load_failed","Kontakt reported a load error. Check the rack for an occupied slot, license, or missing content.");
        }
        std::vector<std::uint8_t> after;
        const auto captured = commands_.snapshotNativeInstrument(slotId,after);
        if (!captured.ok()) return controlFailure(captured);
        if(!state.load || state.load->operation!=job.operation || !owns(job) || job.epoch!=epoch_
            || job.revision!=commands_.snapshot().revision || job.instance!=commands_.vst3Instance(slotId))
            return failure("kontakt_operation_unavailable","The session or target changed while capturing Kontakt");
        if (after.empty() || after == job.before)
        {
            discardKontaktLoad();
            return failure("kontakt_target_unconfirmed","The designated Kontakt slot did not change. Check which editor ran the script.");
        }
        const auto committed = commands_.execute(control::PluginAction{control::PluginActionKind::capture,slotId},request.revision);
        if (!committed.ok()) return controlFailure(committed);
        const auto saved = commands_.clusterProject();
        const auto savedSlot = std::find_if(saved->plugins.begin(),saved->plugins.end(),
            [&](const auto& item) { return item.id == slotId; });
        if (savedSlot == saved->plugins.end() || savedSlot->state.empty())
            return failure("kontakt_state_unconfirmed","Kontakt responded, but the project has no captured state for this slot");
        state.confirmed[trackId] = {job.instrument,receipt[2],job.snapshot,slotId,generation};
        const auto response = ok(object({{"state","instrument_confirmed"},{"slot_id",id(slotId)},
            {"instrument",receipt[2]},{"snapshot_applied",job.snapshot},{"project_state_captured",true}}));
        discardKontaktLoad();
        return response;
    }
    return failure("unknown_kontakt_operation","Unknown Kontakt operation");
#endif
}
}

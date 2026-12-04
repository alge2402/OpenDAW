// Included after the existing real-TLS Pair fixture; no alternate analyzer.
void clusterAudioCase(const std::string& mode,const std::filesystem::path& root)
{
    const auto faultExe=std::filesystem::u8path(OPENDAW_C2_FAULT);
    if(mode=="audio_diagnostic_safety")
    {
        auto hostile=object({{"code","C:/private/key.pem"},{"phase","/home/private"},{"message","SECRET"},{"stderr",juce::String::repeatedString("secret",10000)}});
        const auto safe=safeJobDiagnostic(hostile);check(encode(safe).length()<1024&&!encode(safe).contains("SECRET")&&!encode(safe).contains("private"),"Closed diagnostic vocabulary removes paths and unbounded peer content");return;
    }
    if(mode.starts_with("audio_process_"))
    {
        const auto fault=mode.substr(14);auto params=object({{"fault",juce::String(fault)}});auto spec=object({{"jobId",juce::Uuid().toString()},{"jobType","analysis"},{"parameters",params},{"ramBytes",id(512ull<<20)},{"timeoutSeconds",fault=="timeout"?1:10}});write(root/"manifest.json",spec);
        auto exe=fault=="compute_unavailable"?root/"absent-compute":fault=="process_start"?root/"not-executable":faultExe;
        if(fault=="process_start"){std::ofstream(exe)<<"not a program";}
        std::stop_source stop;if(fault=="cancelled")stop.request_stop();
        try{audioJobExecutor(exe)(spec,{},root/"result",stop.get_token(),[](double){});throw std::runtime_error("Fault process unexpectedly accepted");}
        catch(const JobFailure& error)
        {
            const auto expected=fault=="malicious_diagnostic"?"audio_decode_failed":fault=="oversized_diagnostic"||fault=="abort"?"compute_failed":fault.c_str();
            check(error.diagnostic["code"].toString()==expected,"Actual child boundary reports exact fault category");check(!encode(error.diagnostic).contains("Private")&&!encode(error.diagnostic).contains("SECRET"),"Child diagnostics cannot inject private paths");
            if(fault=="compute_failed")check(int(error.diagnostic["exitCode"])==7,"Real exit code retained");
            if(fault=="abort")
            {
               #if JUCE_LINUX
                check(int(error.diagnostic["signal"])==9&&int(error.diagnostic["exitCode"])==137,"Actual SIGKILL wait status retained, never reported as successful exit zero");
               #elif JUCE_WINDOWS
                check(std::uint32_t(int(error.diagnostic["exitCode"]))==0xc0000005u,"Actual abrupt Windows termination status retained");
               #endif
            }
            write(root/"diagnostic.json.test",error.diagnostic);return;
        }
    }
    if(mode=="audio_invalid_result")
    {
        write(root/"result",object({}));try{validateAudioJobResult(object({{"jobType","analysis"}}),root/"result");}catch(...){return;}throw std::runtime_error("Invalid result accepted");
    }
    if(mode=="audio_status_invalid_result")
    {
        Jobs jobs(root/"jobs",juce::Uuid().toString(),false,audioJobExecutor(faultExe),validateAudioJobResult);
        auto r=analysis(wave(root,.01),"local");r.parameters.getDynamicObject()->setProperty("fault","invalid_result");const auto id=jobs.submit(r);
        until([&]{return jobs.get(id)["state"].toString()=="Failed";},"Invalid child output becomes terminal job failure");const auto row=jobs.get(id);
        check(row["diagnostic"]["category"].toString()=="invalid_result"&&row["phase"].toString()=="result_validation"&&jobs.resultFile(id).empty(),"Invalid result is never published and has a precise phase");write(root/"outcome.json",row);return;
    }
    Pair pair(root);auto source=wave(root,.2,16);std::string expected;
    if(mode=="audio_original_ogg_flac")
    {source=std::filesystem::u8path(OPENDAW_C2_OGG_FLAC);check(contentHash(source,512ull<<20)=="cbbfedf274c2db644c338917e0c1334aed95b82a4f365c6a0a1c1ed8f9eae1ec","Exact unchanged failed user fixture");expected="ogg_flac_unsupported";}
    else if(mode=="audio_empty"){source=root/"empty";std::ofstream out(source);expected="audio_decode_failed";}
    else if(mode=="audio_bad_header"){source=root/"bad-header";std::ofstream(source)<<"RIFFbad";expected="audio_decode_failed";}
    else if(mode=="audio_unknown"){source=root/"unknown";std::ofstream(source)<<"unsupported audio content";expected="unsupported_audio_format";}
    else if(mode=="audio_truncated"){std::filesystem::resize_file(source,50);expected="audio_decode_failed";}
    else if(mode=="audio_nonfinite"){fixtures::wave(source,48000,1,{.1f,std::numeric_limits<float>::quiet_NaN(),.2f});expected="audio_decode_failed";}
    else if(mode=="audio_rate_limit"){fixtures::wave(source,4000,1,{.1f,.2f});expected="audio_limits";}
    else if(mode=="audio_frame_limit"){fixtures::wave(source,48000,1,{.1f});expected="audio_decode_failed";}
    else if(mode=="audio_duration_limit")
    {
        fixtures::wave(source,8000,1,{.1f,.2f},16,false);const std::uint64_t bytes=(8000ull*1800+1)*2;
        {std::fstream out(source,std::ios::binary|std::ios::in|std::ios::out);out.seekp(4);fixtures::put(out,36+bytes,4);out.seekp(40);fixtures::put(out,bytes,4);}std::filesystem::resize_file(source,44+bytes);expected="audio_limits";
    }
    else if(mode=="audio_memory_minimum")
    {
        auto r=analysis(source,pair.wid);r.ramBytes=64ull<<20;const auto row=complete(*pair.cj,pair.cj->submit(r));check(row["state"].toString()=="Completed","Actual OS-constrained compute succeeds at the minimum RAM budget");return;
    }
    else if(mode=="audio_file_limit")
    {const auto oversized=root/"oversized";{std::ofstream(oversized).put('x');}std::filesystem::resize_file(oversized,(512ull<<20)+1);source=oversized;expected="input_limit";}
    else if(mode=="audio_pcm24")source=wave(root,.2,24);
    else if(mode=="audio_float32")source=wave(root,.2,32);
    else if(mode=="audio_short"){fixtures::wave(source,48000,1,{.1f,-.1f});}
    else if(mode=="audio_silence"){fixtures::wave(source,44100,1,std::vector<float>(44100,0));}
    else if(mode=="audio_192k"){fixtures::wave(source,192000,2,std::vector<float>(38400,.05f));}
    else if(mode=="audio_flac"||mode=="audio_vorbis"||mode=="audio_mp3"||mode=="audio_aiff")
    {
        const auto destination=root/(mode=="audio_flac"?"native.flac":mode=="audio_vorbis"?"vorbis.ogg":mode=="audio_mp3"?"layer3.mp3":"pcm.aiff");
        juce::ChildProcess encoder;check(encoder.start(juce::StringArray{"ffmpeg","-v","error","-nostdin","-i",juce::String(fixtures::utf8(source)),juce::String(fixtures::utf8(destination))},0)&&encoder.waitForProcessToFinish(10000)&&encoder.getExitCode()==0,"Independent fixture encoder succeeds");source=destination;
    }
    auto request=analysis(source,pair.wid);request.localFallback=true;const auto id=pair.cj->submit(request);check(id.isNotEmpty(),"Audio test accepted by coordinator");
    if(!expected.empty())
    {
        until([&]{return pair.cj->get(id)["state"].toString()=="Failed";},"Invalid audio reaches terminal failure");const auto row=pair.cj->get(id);
        check(row["diagnostic"]["code"].toString()==juce::String(expected),"Precise audio fault category");check(row["diagnostic"]["jobId"].toString()==id&&row["diagnostic"]["workerId"].toString()==pair.wid,"Job/worker identity in safe diagnostics");
        if(mode!="audio_nonfinite"){check(pair.wj->status()["jobs"].size()==0,"Invalid/unsupported input rejected before TLS offer");check(double(row["progress"])==0,"No transfer progress for preflight rejection");}
        if(mode=="audio_original_ogg_flac")check(row["fallbackJobId"].toString().isEmpty(),"Known unsupported input does not create pointless local fallback");
        write(root/"outcome.json",row);if(mode=="audio_file_limit"||mode=="audio_duration_limit")std::filesystem::remove(source);return;
    }
    const auto remote=complete(*pair.cj,id);const auto local=analyzer::metricsJson(analyzer::analyzeAudioFile(source,false));compareMetrics(remote["result"]["metrics"],local);
    check(remote["result"]["metrics"]["sample_rate"]==local["sample_rate"]&&remote["result"]["metrics"]["frames"]==local["frames"]&&remote["result"]["metrics"]["channels"]==local["channels"],"Metadata survives actual TLS result transport");
    if(mode=="audio_short"||mode=="audio_silence")check(!bool(local["loudness_reliable"])&&!bool(local["lra_reliable"]),"Short/silent reliability rules preserved");
    write(root/"outcome.json",remote);
}

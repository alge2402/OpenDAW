"""Black-box DSP RPC, local approval, persistence and Windows/Linux GUI owner."""
import json
import os
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time
import uuid

from McpProtocolTests import Client
from McpHttpsTests import SecretAudit, collect, control, tool, wait_for
from ManagedMcpTransportTests import NetworkClient, configuration, free_port, url, worker

READS = (
    "get_cpu_topology", "get_dsp_engine_status", "get_dsp_settings", "get_dsp_worker_status",
    "get_dsp_performance", "get_dsp_graph_info", "get_dsp_diagnostics", "get_dsp_mode_transition_status",
)
WRITES = (
    "set_dsp_processing_mode", "set_dsp_worker_count", "set_dsp_category_enabled",
    "set_dsp_settings", "reset_dsp_performance_counters",
)


@contextmanager
def connection(executable, env):
    client = Client(executable, env=env)
    try:
        client.initialize()
        yield client
    finally:
        client.close()


def data(client, name, args=None):
    value = tool(client, name, args)
    assert value["ok"], (name, value)
    return value["data"]


class LocalOwner:
    def __init__(self, client, directory):
        self.client = client
        self.directory = directory

    def arguments(self, name, fields, **override):
        app = data(self.client, "get_application_info")
        settings = data(self.client, "get_dsp_settings")
        revision = tool(self.client, "get_project_info")["revision"]
        result = dict(fields, request_id=uuid.uuid4().hex,
                      expected_revision=revision, bridge_epoch=app["bridge_epoch"])
        if name in WRITES and name != "reset_dsp_performance_counters":
            result["expected_dsp_revision"] = settings["settings_revision"]
        result.update(override)
        return result

    def apply(self, name, fields=None, *, exact=False, approve=True, **override):
        args = self.arguments(name, fields or {}, **override)
        result = tool(self.client, name, args)
        if exact:
            assert result.get("code") == "approval_required", (name, result)
        if result.get("code") == "approval_required":
            control(self.directory, "approve" if approve else "reject", result["approval_id"])
            result = tool(self.client, name, args)
        return result, args


def settled(client, operation, status="completed"):
    def poll():
        value = data(client,"get_dsp_mode_transition_status",{"operation_id": operation})
        if value["terminal"]:
            assert value["status"] == status, value
            return value
        return None

    return wait_for(poll)


def run_cases(server, root, env):
    with connection(server, env) as client:
        listing = collect(client)
        by_name = {item["name"]: item for item in listing}
        assert len(by_name) == len(listing)
        for name in READS + WRITES:
            item = by_name[name]
            assert item["description"] and item["inputSchema"]["additionalProperties"] is False
            assert item["outputSchema"]["properties"]["data"]["type"] == "object"
            assert item["annotations"]["readOnlyHint"] == (name in READS)
        (root/"catalog.json").write_text(json.dumps(listing,ensure_ascii=False,indent=2),encoding="utf-8")

        owner = LocalOwner(client, root)
        app = data(client,"get_application_info")
        control(root,"music-profile",app["mcp_permissions"]["session_id"])
        initial = data(client,"get_dsp_settings")
        assert initial["realtime"]["mode"] == initial["offline"]["mode"] == "SERIAL"
        cpu = data(client,"get_cpu_topology")
        assert cpu["available_logical_processors"] >= 1
        status = data(client,"get_dsp_engine_status")
        assert status["sample_rate_hz"] == 48000 and status["buffer_frames"] == 64
        assert data(client,"get_dsp_worker_status")["workers"] == []
        assert data(client,"get_dsp_diagnostics")["history_size"] <= 64
        graph = data(client,"get_dsp_graph_info",{"limit":1})
        assert graph["node_count"] > 1 and len(graph["items"]) == 1
        following = data(client,"get_dsp_graph_info",{"graph_version":graph["graph_version"], "offset":graph["next_offset"], "limit":1})
        assert following["items"][0]["node_id"] != graph["items"][0]["node_id"]
        edges = data(client,"get_dsp_graph_info",{"graph_version":graph["graph_version"],"node_id":0,"edge_type":"audio"})
        assert isinstance(edges["items"], list)
        assert tool(client,"get_dsp_graph_info",{"graph_version":"0"})["code"] == "stale_graph"

        invalid = owner.arguments("set_dsp_processing_mode",{"scope":"realtime","mode":"BROKEN"})
        assert client.call("tools/call",{"name":"set_dsp_processing_mode","arguments":invalid})["error"]["code"] == -32602
        invalid = owner.arguments("set_dsp_worker_count",{"scope":"realtime","worker_count":0})
        assert client.call("tools/call",{"name":"set_dsp_worker_count","arguments":invalid})["error"]["code"] == -32602
        if cpu["realtime_worker_limit"] < 32:
            invalid,_ = owner.apply("set_dsp_settings",{"offline_mode":"AUTO","realtime_workers":cpu["realtime_worker_limit"]+1},exact=True)
            assert invalid["code"] == "invalid_worker_count"
            assert data(client,"get_dsp_settings") == initial and not (root/"dsp.json").exists()
        rejected,_ = owner.apply("set_dsp_category_enabled",{"category":"soundfont","enabled":False},exact=True,approve=False)
        assert rejected["code"] == "permission_denied"
        assert data(client,"get_dsp_settings") == initial

        updated,args = owner.apply("set_dsp_settings",{"realtime_mode":"MANUAL","realtime_workers":2,
                                   "offline_mode":"MANUAL","offline_workers":1,"vst_fx":False},exact=True)
        assert updated["ok"], updated
        operation = updated["data"]["operation_id"]
        settled(client,operation)
        assert tool(client,"set_dsp_settings",args)["data"]["operation_id"] == operation
        assert tool(client,"set_dsp_settings",dict(args,offline_workers=2))["code"] == "request_id_conflict"
        saved = json.loads((root/"dsp.json").read_bytes())
        assert saved["realtime_mode"] == saved["offline_mode"] == "MANUAL" and saved["vst_fx"] is False
        state = data(client,"get_dsp_settings")
        assert state["realtime"]["effective_workers"] == 2 and state["offline"]["estimated_workers"] == 1
        assert state["saved_configuration"] == saved
        def published_worker():
            response = tool(client,"get_dsp_worker_status",{"worker_id":2})
            if response["ok"]:
                return response["data"]
            assert response["code"] == "worker_not_found", response
            return None

        # The operation completes at the DSP boundary. Worker telemetry is
        # published on its separate sampling interval.
        worker_status = wait_for(published_worker)
        assert worker_status["workers"][0]["worker_id"] == 2
        assert tool(client,"get_dsp_worker_status",{"worker_id":3})["code"] == "worker_not_found"

        control(root,"monitor","open")
        control(root,"gui-state")
        time.sleep(.25)
        control(root,"gui-state")
        gui = json.loads((root/"gui-state.json").read_bytes())
        assert all("MANUAL" in value for value in gui.values()), gui
        control(root,"gui-offline-auto")
        assert wait_for(lambda:data(client,"get_dsp_settings")["offline"]["mode"]=="AUTO")
        stale,_ = owner.apply("set_dsp_settings",{"offline_mode":"SERIAL"},exact=True,expected_dsp_revision=initial["settings_revision"])
        assert stale["code"]=="stale_dsp_revision"
        control(root,"settings-close")

        updated,_ = owner.apply("set_dsp_worker_count",{"scope":"realtime","worker_count":3},exact=True)
        assert updated["ok"]
        settled(client,updated["data"]["operation_id"])
        assert data(client,"get_dsp_engine_status")["active_realtime_workers"] == 3
        assert owner.apply("play")[0]["ok"]
        deferred,_ = owner.apply("set_dsp_processing_mode",{"scope":"realtime","mode":"SERIAL"},exact=True)
        assert deferred["ok"] and deferred["data"]["status"] in ("pending","deferred"), deferred
        deferred_id=deferred["data"]["operation_id"]
        assert wait_for(lambda:data(client,"get_dsp_mode_transition_status",{"operation_id":deferred_id})["status"]=="deferred")
        assert data(client,"get_dsp_engine_status")["active_mode"] == "MANUAL"
        assert owner.apply("stop")[0]["ok"]
        settled(client,deferred_id)
        assert data(client,"get_dsp_engine_status")["active_mode"] == "SERIAL"

        reset,_ = owner.apply("reset_dsp_performance_counters",exact=True)
        assert reset["ok"]
        generation = reset["data"]["measurement_generation"]
        assert wait_for(lambda:data(client,"get_dsp_performance")["sample_count"]>0)
        perf = data(client,"get_dsp_performance")
        assert perf["measurement_generation"] == generation and perf["p50_us"] <= perf["p95_us"] <= perf["p99_us"] <= perf["max_callback_us"]
        assert perf["driver_dropouts"] == "0"

        updated,_ = owner.apply("set_dsp_category_enabled",{"category":"vst_fx","enabled":True},exact=True)
        assert updated["ok"]
        settled(client,updated["data"]["operation_id"])
        assert owner.apply("play")[0]["ok"]
        with connection(server,env) as read_client:
            second = data(read_client,"get_application_info")
            control(root,"readonly-profile",second["mcp_permissions"]["session_id"])
            peer = LocalOwner(read_client,root)
            denied,_=peer.apply("set_dsp_settings",{"offline_mode":"SERIAL"})
            assert denied["code"] in ("permission_denied","writer_conflict")
            def load(c):
                elapsed=[]
                for index in range(32):
                    started=time.perf_counter()
                    data(c, READS[index%len(READS)])
                    elapsed.append(1000*(time.perf_counter()-started))
                return elapsed
            with ThreadPoolExecutor(max_workers=2) as executor:
                first=executor.submit(load,client)
                second=executor.submit(load,read_client)
                samples=sorted(first.result()+second.result())
            (root/"load.json").write_text(json.dumps({"calls":len(samples),"median_ms":statistics.median(samples),
                "max_ms":samples[-1],"p95_ms":samples[60],"performance":data(client,"get_dsp_performance")},indent=2),encoding="utf8")
        assert owner.apply("stop")[0]["ok"]

        settings=configuration(port=free_port("127.0.0.1"))
        with worker(server,env,settings,app["bridge_epoch"]) as (state,_):
            assert state=="READY -",state
            http=NetworkClient(url(settings),None,None,SecretAudit())
            http.initialize()
            assert data(http,"get_dsp_settings")["settings_revision"]==data(client,"get_dsp_settings")["settings_revision"]
            args=owner.arguments("reset_dsp_performance_counters",{})
            denied=tool(http,"reset_dsp_performance_counters",args)
            assert not denied["ok"] and (denied.get("reason")=="transport_read_only" or denied.get("code")=="permission_denied"),denied

        restore,_=owner.apply("set_dsp_settings",{"realtime_mode":"SERIAL","offline_mode":"SERIAL",
                                                "realtime_workers":4,"offline_workers":4,"vst_fx":True},exact=True)
        assert restore["ok"]
        settled(client,restore["data"]["operation_id"])
        control(root,"monitor","close")
        print("DSP tools",len(READS)+len(WRITES),"catalog",len(listing),"STDIO and read-only HTTP PASS")


def main():
    app, server, output = map(Path,sys.argv[1:])
    output.mkdir(parents=True,exist_ok=True)
    root = Path(tempfile.mkdtemp(prefix="run-",dir=output)).resolve()
    profile=root/"profile"
    profile.mkdir()
    env=dict(os.environ,OPENDAW_QA_DSP_MCP_DIR=str(root),OPENDAW_PROFILE_DIRECTORY=str(profile),
             OPENDAW_TEST_MODE="1",OPENDAW_AI_PIPE_SUFFIX="dsp-test-"+uuid.uuid4().hex)
    log=root/"app.log"
    print("DSP MCP evidence",root,flush=True)
    with log.open("wb") as stream, subprocess.Popen([app,"--device-thread-test","dsp_mcp"],
        env=env,stdout=stream,stderr=subprocess.STDOUT) as process:
        try:
            wait_for(lambda:(root/"ready.txt").exists())
            run_cases(server,root,env)
        finally:
            if process.poll() is None:
                control(root,"stop")
                try: process.wait(timeout=12)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
    assert process.returncode==0,log.read_text(encoding="utf-8",errors="replace")
    assert b"JUCE Assertion failure" not in log.read_bytes()


if __name__=="__main__":
    main()

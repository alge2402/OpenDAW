"""Real app + stdio MCP regression for ordered native track FX."""
from pathlib import Path
import json, os, subprocess, sys, time, uuid
from McpProtocolTests import Client

app, server, destination, plugin, font = sys.argv[1:6]
root = Path(destination) / str(time.time_ns())
root.mkdir(parents=True)
os.environ["OPENDAW_AI_PIPE_SUFFIX"] = "track-fx-stdio-" + uuid.uuid4().hex
startup = subprocess.STARTUPINFO()
startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
startup.wShowWindow = 0
client = None
transcript = []
host = subprocess.Popen(
    [app, "--track-fx-test", "serve", str(root), plugin, font],
    startupinfo=startup, stdout=(root/"host.stdout.log").open("wb"),
    stderr=(root/"host.stderr.log").open("wb"))
try:
    deadline = time.monotonic()+120
    while not (root/"ready.txt").exists():
        assert host.poll() is None, "QA app exited before readiness"
        assert time.monotonic() < deadline, "QA app initialization deadline"
        time.sleep(.02)
    client = Client(server)
    client.initialize()
    listing = client.call("tools/list")["result"]
    catalog = list(listing["tools"])
    while "nextCursor" in listing:
        listing = client.call("tools/list", {"cursor": listing["nextCursor"]})["result"]
        catalog += listing["tools"]
    assert len(catalog) == 419
    actual = {t["name"]: t["inputSchema"] for t in catalog}
    frozen = json.loads((Path(__file__).parent/"fixtures/mcp-pre-track-fx-schemas.json").read_text(encoding="utf8"))
    assert len(frozen) == 144 and all(actual[t["name"]] == t["inputSchema"] for t in frozen)
    def call(name, args=None, success=True):
        result = client.call("tools/call", {"name":name,"arguments":args or {}})["result"]
        value = result.get("structuredContent") or json.loads(result["content"][0]["text"])
        transcript.append({"tool":name,"arguments":args or {},"result":value})
        if success: assert value.get("ok"), value
        return value
    serial = 0
    def write(name, args=None):
        global serial
        serial += 1
        info = call("get_application_info")["data"]
        state = call("get_project_info")
        supplied = dict(args or {}, request_id="stdio-fx-"+str(serial),
                        expected_revision=state["revision"], bridge_epoch=info["bridge_epoch"])
        return call(name, supplied)
    track = (root/"ready.txt").read_text().strip()
    fx = call("list_track_fx", {"track_id":track})["data"]
    assert len(fx["items"]) == 2 and fx["chain_latency_samples"] == 64, fx
    first, second = [s["slot_id"] for s in fx["items"]]
    plugins = call("list_available_fx_plugins", {"search":"QA","limit":1})["data"]["items"]
    assert len(plugins) == 1 and plugins[0]["available"] and plugins[0]["type"] == "VST3 audio effect"
    identity = plugins[0]["plugin_class_id"]
    added = write("add_track_fx", {"track_id":track,"plugin_class_id":identity})["data"]["id"]
    deadline = time.monotonic()+45
    while not call("get_track_fx", {"track_id":track,"slot_id":added})["data"]["loaded"]:
        assert time.monotonic() < deadline
        time.sleep(.02)
    parameters = call("get_track_fx_parameters", {"track_id":track,"slot_id":added,"limit":1})["data"]
    assert len(parameters["items"]) == 1 and parameters["next_offset"] == 1
    target = parameters["items"][0]["target_id"]
    assert parameters["items"][0]["plugin_class_id"] == identity
    all_targets = []
    offset = 0
    while True:
        page = call("list_automation_targets", {"track_id":track,"target_type":"vst3","offset":offset})["data"]
        all_targets.extend(page["items"])
        if page["next_offset"] is None: break
        offset = page["next_offset"]
    addresses = [t["target_id"] for t in all_targets]
    assert target in addresses and len(addresses) == len(set(addresses))
    for shape in range(6):
        write("add_automation_point", {"target_id":target,"tick":shape*240,"value":.1+shape*.1,"curve_type":shape})
    points = call("list_automation_points", {"target_id":target})["data"]["items"]
    assert [p["curve_type"] for p in points] == list(range(6))
    write("move_track_fx", {"track_id":track,"slot_id":added,"index":0})
    assert call("list_track_fx", {"track_id":track})["data"]["items"][0]["slot_id"] == added
    assert call("list_automation_points", {"target_id":target})["data"]["items"] == points
    write("set_track_fx_bypass", {"track_id":track,"slot_id":added,"bypass":True})
    assert call("get_track_fx", {"track_id":track,"slot_id":added})["data"]["bypass"]
    write("undo")
    assert not call("get_track_fx", {"track_id":track,"slot_id":added})["data"]["bypass"]
    replaced = write("replace_track_fx", {"track_id":track,"slot_id":added,"plugin_class_id":identity})["data"]["id"]
    assert replaced != added
    assert not call("list_automation_points", {"target_id":target}, False)["ok"]
    write("undo")
    assert call("list_automation_points", {"target_id":target})["data"]["items"] == points
    saved = call("get_track_fx_state", {"track_id":track,"slot_id":added,"limit":8})["data"]
    assert saved["size_bytes"] > 17 and len(saved["bytes"]) == 16 and saved["next_offset"] == 8
    write("remove_track_fx", {"track_id":track,"slot_id":added})
    assert len(call("list_track_fx", {"track_id":track})["data"]["items"]) == 2
    write("undo")
    assert len(call("list_track_fx", {"track_id":track})["data"]["items"]) == 3
    assert call("list_automation_points", {"target_id":target})["data"]["items"] == points
    assert call("get_application_info")["data"]["active_tool_count"] == 415
    (root/"stop.txt").write_text("stop")
    assert host.wait(timeout=15) == 0
    client.close()
    client = None
    stderr = (root/"host.stderr.log").read_text(errors="replace")
    assert "JUCE Assertion failure" not in stderr and "Leaked objects detected:" not in stderr
    print("PASS actual stdio native track FX, 144 preserved schemas, add/replace/remove/order/bypass/Undo, distinct shaped automation, bounded parameter/state pages")
finally:
    (root/"transcript.json").write_text(json.dumps(transcript,indent=2,ensure_ascii=False),encoding="utf8")
    (root/"stop.txt").write_text("stop")
    if client is not None and client.process.poll() is None:
        client.process.terminate()
        client.process.wait(timeout=10)
    if host.poll() is None:
        host.terminate()
        host.wait(timeout=10)

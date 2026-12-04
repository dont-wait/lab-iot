#!/usr/bin/env python3
"""Tai su dung mau Rule Chain Lab 10 va Telegram Lab 9, khong can thu vien ngoai."""
import copy
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]


def build():
    old = json.loads((ROOT / "lab10/thtl/bai4/rule_chain_lab10_bai4_export.json").read_text(encoding="utf-8"))
    telegram = json.loads((ROOT / "lab9/btvn/bai2/Smart_Environment_Alert_telegram.json").read_text(encoding="utf-8"))
    nodes = []

    def add(template, name, x, y, configuration=None):
        node = copy.deepcopy(template)
        node["name"] = name
        node["debugMode"] = True
        node["additionalInfo"] = {"layoutX": x, "layoutY": y}
        if configuration is not None:
            node["configuration"] = configuration
        nodes.append(node)

    def js(script):
        return {"scriptLang": "JS", "jsScript": script}

    old_nodes = old["metadata"]["nodes"]
    add(old_nodes[0], "Message Type Switch", 100, 200)  # 0
    add(old_nodes[5], "Validate and sanitize", 400, 200,
        js((HERE / "validate_telemetry.js").read_text(encoding="utf-8")))  # 1
    add(old_nodes[1], "Save sanitized telemetry", 700, 40)  # 2
    add(old_nodes[2], "SENSOR_ERROR?", 700, 260,
        js("return msg.sensor_status === 'SENSOR_ERROR';"))  # 3
    alarm_config = copy.deepcopy(old_nodes[6]["configuration"])
    alarm_config.update(alarmType="SENSOR_ERROR", severity="MAJOR",
                        alarmDetailsBuildJs="return {sensor_error: msg.sensor_error, safe_state: 'Both LEDs OFF', fan_reported: msg.fan, led_reported: msg.led};")
    add(old_nodes[6], "Create SENSOR_ERROR", 1000, 160, alarm_config)  # 4
    clear = next(n for n in old_nodes if n["type"].endswith("TbClearAlarmNode"))
    add(clear, "Clear SENSOR_ERROR", 1000, 400, {
        "scriptLang": "JS", "alarmType": "SENSOR_ERROR",
        "alarmDetailsBuildJs": "return {sensor_status: 'OK', reason: 'All three sensors valid again'};"})  # 5
    log = old_nodes[-1]
    add(log, "Notify once - Created", 1320, 160,
        js("return 'NEW SENSOR_ERROR: device=' + metadata.deviceName + ', sensors=' + metadata.sensorError;"))  # 6
    add(log, "Log recovered - Cleared", 1320, 400,
        js("return 'SENSOR RECOVERED: device=' + metadata.deviceName;"))  # 7
    add(log, "Log processing failure", 1000, 650,
        js("return 'Lab11 sensor chain failed: device=' + metadata.deviceName + ', msgType=' + msgType;"))  # 8
    add(old_nodes[5], "OPTIONAL - Build Telegram", 1320, -80, js(
        "// Connect Create SENSOR_ERROR --Created--> this node after setting secrets.\n"
        "return {msg: {chat_id: '<CHAT_ID>', text: 'SENSOR_ERROR\\nThiet bi: ' + "
        "(metadata.deviceName || 'Unknown') + '\\nCam bien: ' + metadata.sensorError + "
        "'\\nTrang thai an toan: tat hai LED'}, metadata: metadata, msgType: msgType};"))  # 9
    send = next(n for n in telegram["metadata"]["nodes"] if n["name"] == "Send Telegram")
    add(send, "OPTIONAL - Send Telegram", 1660, -80)  # 10
    nodes[10]["configuration"]["readTimeoutMs"] = 10000

    edges = []

    def link(source, target, relation):
        edges.append({"fromIndex": source, "toIndex": target, "type": relation})

    link(0, 1, "Post telemetry")
    link(1, 2, "Success")
    link(1, 3, "Success")
    link(3, 4, "True")
    link(3, 5, "False")
    link(4, 6, "Created")  # Updated kết thúc tại đây: không gửi lại thông báo.
    link(5, 7, "Cleared")
    link(9, 10, "Success")  # Telegram chưa có cạnh đầu vào cho tới khi cấu hình.
    for index in (1, 2, 3, 4, 5, 9, 10):
        link(index, 8, "Failure")

    result = {
        "ruleChain": {"name": "Sensor_Validation_Lab11_Bai4", "type": "CORE",
                      "firstRuleNodeId": None, "root": False, "debugMode": True,
                      "configuration": None,
                      "additionalInfo": {"description": "Validate DHT22 and normalized light; one SENSOR_ERROR alarm per episode; clear on recovery."}},
        "metadata": {"firstNodeIndex": 0, "nodes": nodes, "connections": edges,
                     "ruleChainConnections": None},
    }
    destination = HERE / "rule_chain_lab11_bai4_export.json"
    destination.write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"Generated {destination.name}: {len(nodes)} nodes")


if __name__ == "__main__":
    build()

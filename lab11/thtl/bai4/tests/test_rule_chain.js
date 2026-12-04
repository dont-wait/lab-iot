// Thực thi script lấy trực tiếp từ file import; không cần ThingsBoard hay npm.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {spawnSync} = require('node:child_process');
const here = path.resolve(__dirname, '..');
const chain = JSON.parse(fs.readFileSync(path.join(here, 'rule_chain_lab11_bai4_export.json'), 'utf8'));
const {nodes, connections} = chain.metadata;
const find = name => nodes.find(n => n.name === name);
const evaluate = (node, msg, metadata = {}, msgType = 'POST_TELEMETRY_REQUEST') =>
    new Function('msg', 'metadata', 'msgType', node.configuration.jsScript)(msg, metadata, msgType);
const validator = find('Validate and sanitize');
assert.equal(validator.configuration.jsScript, fs.readFileSync(path.join(here, 'validate_telemetry.js'), 'utf8'));
const good = () => ({temperature: 38, humidity: 60, light: 200, fan: true, led: true});
let result = evaluate(validator, good());
assert.equal(result.msg.sensor_status, 'OK');
for (const [key, min, max] of [['temperature', -40, 80], ['humidity', 0, 100], ['light', 0, 1000]]) {
    for (const value of [min, max]) {
        assert.equal(evaluate(validator, {...good(), [key]: value}).msg.sensor_status, 'OK');
    }
    for (const value of [NaN, Infinity, -Infinity, null, undefined, true, false, '', '38', 'NaN', {}, [], min - 0.1, max + 0.1]) {
        const input = {...good(), [key]: value, sensor_status: 'OK'};
        result = evaluate(validator, input);
        assert.equal(result.msg.sensor_status, 'SENSOR_ERROR');
        assert.equal(result.msg[key + '_valid'], false);
        assert.equal(Object.hasOwn(result.msg, key), false);
        assert.equal(result.metadata.sensorError, key);
        assert.equal(evaluate(find('SENSOR_ERROR?'), result.msg), true);
    }
    result = evaluate(validator, {...good(), [key + '_valid']: false});
    assert.equal(result.msg.sensor_status, 'SENSOR_ERROR');
    assert.equal(Object.hasOwn(result.msg, key), false);
}
assert.equal(evaluate(validator, {...good(), sensor_status: 'SENSOR_ERROR'}).msg.sensor_status, 'SENSOR_ERROR');
assert.equal(evaluate(validator, {}).msg.sensor_status, 'SENSOR_ERROR');
assert.equal(evaluate(find('SENSOR_ERROR?'), evaluate(validator, good()).msg), false);

// Các cạnh thông báo phải xuất phát từ Created; Updated và False không gửi.
for (const edge of connections) {
    assert(nodes[edge.fromIndex] && nodes[edge.toIndex]);
}
const createIndex = nodes.findIndex(n => n.name === 'Create SENSOR_ERROR');
assert.deepEqual(connections.filter(e => e.fromIndex === createIndex && e.type !== 'Failure').map(e => e.type), ['Created']);
const notifyIndex = nodes.findIndex(n => n.name === 'Notify once - Created');
assert.deepEqual(connections.filter(e => e.toIndex === notifyIndex).map(e => e.type), ['Created']);
assert.equal(find('Create SENSOR_ERROR').configuration.alarmType, 'SENSOR_ERROR');
assert.equal(find('Clear SENSOR_ERROR').configuration.alarmType, 'SENSOR_ERROR');
for (const n of nodes) {
    for (const key of ['jsScript', 'alarmDetailsBuildJs']) {
        if (n.configuration[key]) new Function('msg', 'metadata', 'msgType', n.configuration[key]);
    }
}

// Cả payload đã lọc và payload thô của Python đều qua đúng script import.
let frames = 0;
for (const raw of [false, true]) {
    const run = spawnSync('python', [path.join(here, 'send_telemetry.py'), '--dry-run', ...(raw ? ['--raw'] : [])], {encoding: 'utf8'});
    assert.equal(run.status, 0, run.stderr);
    const payloads = run.stdout.split(/\r?\n/).filter(line => line.startsWith('    {')).map(line => JSON.parse(line));
    assert.equal(payloads.length, 14);
    const observed = [];
    payloads.forEach((payload, index) => {
        result = evaluate(validator, payload);
        const expectedError = ![0, 3, 6, 12, 13].includes(index);
        assert.equal(result.msg.sensor_status, expectedError ? 'SENSOR_ERROR' : 'OK');
        if (expectedError) {
            assert.equal(result.msg.fan, false);
            assert.equal(result.msg.led, false);
        }
        observed.push(result.msg.sensor_status);
        frames++;
    });
    // Số đợt lỗi theo chuỗi; mô phỏng chuyển trạng thái, không thay kiểm thử server.
    const episodes = observed.filter((s, i) => s === 'SENSOR_ERROR' && observed[i - 1] !== s).length;
    assert.equal(episodes, 3);
}
console.log(`PASS: embedded JS validation, graph notification routes, ${frames} Python payloads`);

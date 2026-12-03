const net = require('node:net');
const http = require('node:http');
const path = require('node:path');
const load = name => require(path.resolve('build/mqtt/node_modules', name));
const broker = load('aedes')();
const [host, port, username] = process.argv.slice(2);
const password = process.env.ENV_LAB_MQTT_PASSWORD;
if (!host || !port || !username || !password) throw new Error('Missing broker configuration');
broker.authenticate = (_client, user, secret, done) => {
    done(null, user === username && secret?.toString() === password);
};
broker.on('publish', (packet, client) => {
    if (!client || !/^env\/[^/]+\/sample$/.test(packet.topic)) return;
    const request = http.request({
        hostname: host, port: 8080, path: '/samples', method: 'POST',
        headers: {'Content-Type': 'application/json', 'Content-Length': packet.payload.length}
    }, response => {
        if (response.statusCode !== 204) console.error('Sample bridge HTTP', response.statusCode);
        response.resume();
    });
    request.on('error', error => console.error('Sample bridge', error.message));
    request.end(packet.payload);
});
net.createServer(broker.handle).listen(Number(port), host, () => console.log('MQTT ready'));

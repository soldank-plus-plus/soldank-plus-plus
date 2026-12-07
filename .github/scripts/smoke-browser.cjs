const { createReadStream } = require('node:fs');
const { stat } = require('node:fs/promises');
const { createServer } = require('node:http');
const { join } = require('node:path');
const { chromium } = require('playwright');

const output = process.argv[2];
const contentTypes = new Map([
    ['/client.html', 'text/html'],
    ['/client.js', 'text/javascript'],
    ['/client.wasm', 'application/wasm'],
    ['/client.data', 'application/octet-stream'],
]);

async function main() {
    const server = createServer(async (request, response) => {
        const contentType = contentTypes.get(request.url);
        if (!contentType) {
            response.writeHead(404).end();
            return;
        }
        const file = join(output, request.url);
        let size;
        try {
            ({ size } = await stat(file));
        } catch {
            response.writeHead(404).end();
            return;
        }
        response.writeHead(200, {
            'Content-Type': contentType,
            'Content-Length': size,
        });
        createReadStream(file).on('error', error => response.destroy(error)).pipe(response);
    });

    let browser;
    try {
        await new Promise((resolve, reject) => {
            server.once('error', reject).listen(0, '127.0.0.1', resolve);
        });
        browser = await chromium.launch({
            args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader'],
        });
        const page = await browser.newPage();
        page.on('console', message => console.log(message.text()));
        await Promise.race([
            new Promise((resolve, reject) => {
                page.once('pageerror', reject);
            }),
            Promise.all([
                page.waitForEvent('console', {
                    predicate: message => /FPS: [1-9][0-9]*\b/.test(message.text()),
                    timeout: 60000,
                }),
                page.goto('http://127.0.0.1:' + server.address().port + '/client.html', {
                    waitUntil: 'domcontentloaded',
                }),
            ]),
        ]);
        console.log('The WASM client reached its main loop in Chromium');
    } finally {
        try {
            await browser?.close();
        } finally {
            server.close();
        }
    }
}

main().catch(error => {
    console.error(error);
    process.exitCode = 1;
});

import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { createInterface } from 'node:readline';
import { fileURLToPath } from 'node:url';

const entry = fileURLToPath(new URL('../start.mjs', import.meta.url));

for (const mode of ['demo', 'route', 'facility', 'economy', 'design']) {
    const processHandle = spawn(process.execPath, [entry, mode], { stdio: ['ignore', 'pipe', 'inherit'] });
    const lines = createInterface({ input: processHandle.stdout });
    const closed = once(processHandle, 'close');
    try {
        const [url] = await Promise.race([
            once(lines, 'line', { signal: AbortSignal.timeout(10000) }),
            closed.then(([code]) => { throw new Error(`Freight RD stopped during startup: ${code}`); }),
        ]);
        assert.match(url, /^http:\/\/127\.0\.0\.1:\d+$/);
        const get = path => fetch(url + path, { signal: AbortSignal.timeout(10000) });
        const page = await get('/');
        assert.equal(page.status, 200);
        assert.match(await page.text(), /SYNTHETIC/);
        assert.equal((await (await get('/init')).json()).kind, mode);
        assert.equal((await get('/assets/IBMPlexSans_400Regular.ttf')).headers.get('content-type'), 'font/ttf');
        assert.equal((await get('/assets/unlisted.ttf')).status, 404);
        if (mode === 'demo') {
            const response = await fetch(url + '/run', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: '{}',
                signal: AbortSignal.timeout(120000),
            });
            const value = await response.json();
            assert.equal(response.status, 200, value.error);
            assert.equal(value.plan.stops.length, 8);
            assert.equal(value.plan.seconds, 1620);
            assert.equal(value.plan.netCents, 84485);
            assert.equal(value.projected.posted, false);
        }
    } finally {
        lines.close();
        processHandle.kill();
        await closed;
    }
}
console.log('Five entry points and demo HTTP replay verified.');

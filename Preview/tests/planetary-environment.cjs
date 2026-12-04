const assert = require('node:assert/strict');
const {execFileSync} = require('node:child_process');
const fs = require('node:fs/promises');
const os = require('node:os');
const path = require('node:path');
const {pathToFileURL} = require('node:url');
const {chromium} = require(process.env.PLAYWRIGHT_PACKAGE || 'playwright');

async function main() {
    const atlas = path.resolve(__dirname, '../STAR-PROJECT_SystemAtlas_Orbital.html');
    const solver = path.resolve(process.argv[2] || path.join(__dirname, '../../Tools/PlanetarySolver'));
    const temp = await fs.mkdtemp(path.join(os.tmpdir(), 'atlas-environment-'));
    const browser = await chromium.launch({executablePath:process.env.CHROMIUM_EXECUTABLE || undefined});
    try {
        const fixture = path.join(solver, 'test/fixtures/rotation-environment-request.json');
        const sample = execFileSync(process.execPath, [path.join(solver, 'cli.mjs'), fixture], {encoding:'utf8'});
        const valid = path.join(temp, 'meridian.json');
        const invalid = path.join(temp, 'invalid.json');
        await fs.writeFile(valid, sample);
        await fs.writeFile(invalid, JSON.stringify({...JSON.parse(sample),schemaVersion:'99'}));
        const page = await browser.newPage({viewport:{width:1440,height:900}});
        const pageErrors=[];
        page.on('pageerror',error=>pageErrors.push(error.message));
        await page.goto(pathToFileURL(atlas).href);
        await page.locator('[data-w="DATA"]').click();
        await page.locator('#environment-file').setInputFiles(valid);
        const panel = page.locator('#environment-panel');
        await panel.getByText('900 W/m²', {exact:true}).waitFor();
        let content = await panel.innerText();
        for(const value of ['12:00','用户输入','26,100 s','model-zero','−90'])
            assert.ok(content.replaceAll('-','−').includes(value.replaceAll('-','−')),value);
        await page.locator('#environment-file').setInputFiles(invalid);
        await page.getByText('需要行星环境 JSON v0.2',{exact:true}).waitFor();
        assert.match(await panel.innerText(), /900 W\/m²/);

        await page.locator('#environment-file').setInputFiles(path.join(solver, 'validation/four-planet-demo.json'));
        await page.getByText('已载入 4 颗行星的环境采样',{exact:true}).waitFor();
        assert.match(await panel.innerText(),/实验演示/);
        await page.locator('#tree [data-id="2"]').click();
        await page.locator('#environment-sample').selectOption('11');
        content=await panel.innerText();
        assert.match(content,/34,200 s/);
        assert.match(content,/00:00/);
        assert.match(content,/0 W\/m²/);
        assert.match(content,/夜/);
        assert.deepEqual(pageErrors,[]);
        console.log('Atlas consumed CLI and four-planet JSON, preserved a valid import after rejection, and displayed Ferrum night at 34200 s.');
    } finally {
        await browser.close();
        await fs.rm(temp,{recursive:true,force:true});
    }
}

main().catch(error=>{console.error(error);process.exitCode=1;});

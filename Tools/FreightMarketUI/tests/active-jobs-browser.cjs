const assert = require('node:assert/strict');
const fs = require('node:fs/promises');
const path = require('node:path');
const {chromium} = require(process.env.PLAYWRIGHT_MODULE || 'playwright');

async function run() {
    const base=process.env.MARKET_URL || 'http://127.0.0.1:8000/Tools/FreightMarketUI/';
    const browser=await chromium.launch({executablePath:process.env.CHROMIUM_BIN,args:['--disable-dev-shm-usage']});
    const page=await browser.newPage({viewport:{width:1440,height:900}});
    const errors=[];
    page.on('pageerror',error=>errors.push(error.message));
    try {
        await page.goto(base);
        await page.locator('a[href^="active-jobs.html"]').click();
        await page.getByText('Read-only example').waitFor();
        await page.getByRole('button',{name:'Kestrel Replenishment'}).waitFor();
        assert.equal(await page.locator('#jobs-plan tbody tr').count(),4);
        if(process.argv[2])await page.screenshot({path:process.argv[2]});
        await page.getByRole('button',{name:'Kestrel Replenishment'}).click();
        await page.getByRole('heading',{name:'Travel to pickup'}).waitFor();
        await page.locator('[data-filter]').selectOption('AwaitingPickup');
        assert.equal(await page.locator('#jobs-registry tbody tr').count(),1);
        const fixture=JSON.parse(await fs.readFile(path.join(__dirname,'../fixtures/example-active-jobs.json'),'utf8'));
        const importSnapshot=async input=>page.locator('#jobs-file').setInputFiles({
            name:'active-jobs.json',mimeType:'application/json',buffer:Buffer.from(JSON.stringify(input))});
        await importSnapshot({...fixture,source:'snapshot',currentFacility:'NATIVE-FORMAT'});
        await page.getByText('Read-only game snapshot').waitFor();
        await page.locator('[data-lang]').click();
        await page.getByText('游戏快照 · 只读').waitFor();
        await page.getByText('NATIVE-FORMAT').waitFor();
        await importSnapshot({schemaVersion:2,jobs:[]});
        await page.getByText('文件不是有效的第 1 版任务快照。').waitFor();
        assert.equal(errors.length,0,errors.join('\n'));
        console.log('Active Jobs snapshot browser checks passed.');
    } finally { await browser.close(); }
}
run().catch(error=>{console.error(error);process.exitCode=1;});

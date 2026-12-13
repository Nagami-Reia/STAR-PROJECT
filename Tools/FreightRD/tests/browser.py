from playwright.sync_api import sync_playwright
from pathlib import Path
import os,subprocess,tempfile
kind=os.getenv('STAR_RD_MODULE','demo')
server=subprocess.Popen(['node','start.mjs',kind],stdout=subprocess.PIPE,text=True)
try:
 url=server.stdout.readline().strip()
 with sync_playwright() as api:
  b=api.chromium.launch(executable_path=os.getenv('CHROME'))
  p=b.new_page(viewport={'width':1360,'height':860})
  p.set_default_timeout(20000)
  errors=[]
  p.on('pageerror',lambda e:errors.append(str(e)))
  p.goto(url)
  def click(x):p.locator('#'+x).click()
  def choose(x,v):p.select_option('#'+x,v)
  def done():p.wait_for_selector('#run:enabled')
  def contains(x,v):assert v in p.inner_text('#'+x),p.inner_text('#'+x)[:140]
  if kind=='design':
   for lang in ['en','zh']:
    p.wait_for_selector('#operate')
    for w in (390,768,1440):
     p.set_viewport_size({'width':w,'height':800})
     for i in range(5):
      click('tab'+str(i));p.focus('#operate');p.keyboard.press('Enter')
      assert p.locator('dialog').is_visible()
      p.keyboard.press('Escape')
      assert p.evaluate("document.activeElement.id==='operate'")
      assert p.evaluate('document.documentElement.scrollWidth<=innerWidth')
     for state in ['loading','empty','stale','denied','error','ready']:
      choose('state',state)
      if state!='ready':assert p.locator('.notice').is_visible()
      if lang=='en' and w==1440:
       Path('evidence').mkdir(exist_ok=True)
       p.screenshot(path='evidence/'+state+'.png')
    click('language')
   p.keyboard.press('Tab');p.fill('#filter','MEC02');assert p.locator('tbody tr:visible').count()==1
  else:
   done()
   if kind=='route':
    contains('view','Exact');choose('method','Rolling');contains('plan','ROLLING')
    choose('leg','insert');click('run');done();contains('view','Δ')
    p.fill('#kg','1');click('run');done();contains('view','No feasible')
   if kind=='facility':
    contains('view','Scheduled');choose('mode','outage');click('run');done();contains('view','Unsupported')
   if kind=='economy':
    contains('view','Career');choose('days','365');choose('shock','on');click('run');done();contains('view','365')
   if kind=='demo':
    contains('view','MEC02');choose('outage','on');click('run');done();contains('status','NoService')
   click('reset');done()
   with p.expect_download() as out:click('export')
   with p.expect_response('**/run') as result:p.set_input_files('#file',out.value.path())
   assert result.value.ok
   done()
   p.wait_for_selector('#view table')
   if kind=='economy' and os.getenv('PLAN'):p.set_input_files('#file',os.environ['PLAN']);p.wait_for_selector('#view .notice');contains('view','Imported plan')
   for w in [390,768,1440]:
    p.set_viewport_size({'width':w,'height':800})
    assert p.evaluate('document.documentElement.scrollWidth<=innerWidth'),(w,p.evaluate('document.documentElement.scrollWidth'))
   Path('evidence').mkdir(exist_ok=True)
   p.screenshot(path='evidence/'+kind+'.png',full_page=True)
  assert not errors,errors
  print(kind,b.version,'OK')
  b.close()
finally:
 server.terminate();server.wait()

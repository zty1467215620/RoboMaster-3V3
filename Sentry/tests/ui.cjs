const {chromium}=require('playwright')
const {spawn}=require('node:child_process')
const assert=require('node:assert/strict')
;(async()=>{
 const server=spawn('python',['-B','jetson/bridge.py','--demo','--port','18765'])
 let browser
 try{
 await new Promise((resolve,reject)=>{server.stdout.once('data',resolve);server.once('exit',()=>reject(Error('server failed')))})
 browser=await chromium.launch({channel:process.env.BROWSER_CHANNEL||'msedge',headless:true})
 const page=await browser.newPage({viewport:{width:1250,height:900}})
 const errors=[]
 page.on('pageerror',e=>errors.push(e.message))
 await page.goto('http://127.0.0.1:18765/')
 await page.waitForSelector('tbody tr:nth-child(10)',{timeout:6000})
 assert.match(await page.innerText('#mode'),/模拟/)
 await page.selectOption('#bus','1')
 assert.equal(await page.locator('tbody tr').count(),5)
 await page.selectOption('#bus','')
 const download=page.waitForEvent('download')
 await page.click('#export')
 assert.equal(JSON.parse(require('node:fs').readFileSync(await (await download).path())).frame.nodes.length,10)
 await page.locator('tbody .warn').first().waitFor({timeout:15000})
 await page.screenshot({path:'build/dashboard.png',fullPage:true})
 await page.setViewportSize({width:390,height:844})
 assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth))
 await page.route('**/api/status',async route=>{
   const resp=await route.fetch()
   const data=await resp.json()
   data.mapping['2:321']='Test'
   await route.fulfill({json:data})
 })
 await page.getByText('未收到',{exact:true}).waitFor({timeout:3000})
 await page.unrouteAll({behavior:'wait'})
 server.kill()
 await page.getByText('已断流',{exact:true}).waitFor({timeout:5000})
 assert.deepEqual(errors,[])
 console.log('PASS: demo, filter, JSON export, stale, mobile, offline')
 }finally{server.kill(); if(browser)await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1})

"""Browser checks for the installer. No hardware writes."""
import sys, os, hashlib
from playwright.sync_api import sync_playwright

url = sys.argv[1] if len(sys.argv)>1 else 'http://127.0.0.1:8937/'
with sync_playwright() as pw:
    browser=pw.chromium.launch(channel=os.getenv('BROWSER_CHANNEL'))
    p=browser.new_page()
    p.set_default_timeout(7000)
    p.on("pageerror",lambda err:print(str(err)))
    p.goto(url)
    p.wait_for_selector('#connect:enabled')
    data=p.request.get(url+'dashboard.bin').body()
    assert hashlib.sha256(data).hexdigest()==p.evaluate("async()=> (await import('./release.js')).sha256")
    p.evaluate("""async digest=>{
      const {Transport,ESPLoader}=await import('./vendor.js');
      window.writes=[];
      window.chip='ESP32';
      window.layout=digest;
      Object.defineProperty(navigator,'serial',{value:{requestPort:async()=>({getInfo:()=>({})})}});
      Transport.prototype.disconnect=async()=>{};
      Object.assign(ESPLoader.prototype,{
        main:async function(){this.chip={CHIP_NAME:window.chip}},
        detectFlashSize:async()=>'4MB', flashMd5sum:async()=>window.layout,
        after:async()=>{}, writeFlash:async options=>{
          const part=options.fileArray[0];
          window.writes.push([part.address,options.eraseAll,options.calculateMD5Hash(part.data)]);
          options.reportProgress(0,100,100)
        }
      })
    }""", hashlib.md5(data[0x8000:0x9000]).hexdigest())
    p.on('dialog',lambda d:d.accept())
    def check(expected):
        p.click('#connect')
        p.locator('#status').filter(has_text=expected).wait_for()
    check("Update verified")
    p.evaluate("window.layout='mismatch'")
    check("Different partition")
    p.check('[value=full]')
    assert p.is_disabled('#connect')
    p.check('#ack')
    check('Scan the QR')
    assert p.is_disabled('#connect')
    p.evaluate("window.chip='ESP32-S3'")
    p.check('#ack')
    check('requires a classic')
    assert p.evaluate('window.writes')==[[n,False,hashlib.md5(data[n:]).hexdigest()] for n in (65536,0)]
    for width in (360,1280):
        p.set_viewport_size({'width':width,'height':820})
        assert p.evaluate("document.body.scrollWidth<=innerWidth")
    browser.close()
print("Installer tests passed")

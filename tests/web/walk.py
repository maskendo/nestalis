# A walk through Nestalis in a headless Chrome (Playwright): steps given on the command line.
#   python3 walk.py http://localhost:8000/Nestalis.html out/prefix "wait 10" "click 264 120" "shot job" ...
#   Steps: click X Y, dbl X Y, key K, type TEXT, cdptype TEXT (real key presses), wait S, shot NAME,
#   upload X Y FILE (clicks X Y and gives FILE to the browser's picker), drop X Y FILE (drags FILE
#   onto the page there), reload (a new tab), eval JS (its value goes to the log), seed FILE.
#   Environment: VW, VH (window), LOCALE, NO_SW=1 (no service worker), FSA_STUB=1 (the file
#   windows of Chrome give files of the private storage: opfsList (dir) lists them), INIT_JS
#   (JavaScript run before the page's own).
#   Downloads and the page's messages go to <prefix>.log.
# seq.py URL out_prefix "click x y | key K | wait s | shot name" ...
import asyncio, sys, os
from playwright.async_api import async_playwright
FLAGS = ["--no-sandbox", "--disable-background-networking", "--disable-component-update", "--disable-sync", "--no-default-browser-check",
         "--no-first-run", "--disable-default-apps", "--disable-client-side-phishing-detection",
         "--disable-features=OptimizationHints,Translate,MediaRouter,AutofillServerCommunication"]
URL, PRE = sys.argv[1], sys.argv[2]
log = open(PRE + ".log", "w", buffering=1)
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path="/usr/bin/google-chrome", args=FLAGS)
        ctx = await b.new_context(service_workers="block" if os.environ.get("NO_SW") else "allow", viewport={"width": int(os.environ.get("VW", 1280)), "height": int(os.environ.get("VH", 800))}, locale=os_locale, accept_downloads=True)
        if os.environ.get("FSA_STUB"):
            # The browser's own file windows cannot be clicked in a headless Chrome: they give files of
            # the origin's private storage instead (what Nestalis writes there can be read back).
            await ctx.add_init_script("""
                (() => {
                  const root = () => navigator.storage.getDirectory ();
                  window.showSaveFilePicker = async (o) => (await root ()).getFileHandle ((o && o.suggestedName) || 'saved', { create: true });
                  window.showOpenFilePicker = async () => [await (await root ()).getFileHandle (localStorage.getItem ('seed'))];
                  window.showDirectoryPicker = async () => (await root ()).getDirectoryHandle ('machine', { create: true });
                  window.opfsList = async (dir) => { let d = await root (); if (dir) d = await d.getDirectoryHandle (dir);
                    const out = []; for await (const [n, h] of d.entries ()) out.push (n + (h.kind == 'file' ? ':' + (await h.getFile ()).size : '/')); return out.join (' '); };
                })();""")
        if os.environ.get("INIT_JS"):  # JavaScript run before the page's own (to fake a browser)
            await ctx.add_init_script(os.environ["INIT_JS"])
        page = await ctx.new_page()
        page.on("console", lambda m: log.write("console " + m.type + ": " + m.text[:400] + "\n") if "GPU stall" not in m.text else None)
        page.on("pageerror", lambda e: log.write("pageerror: " + str(e)[:400] + "\n"))
        page.on("download", lambda d: log.write("download: " + d.suggested_filename + "\n"))
        await page.goto(URL)
        import time
        t0 = time.monotonic()
        for step in sys.argv[3:]:
            w = step.split()
            try:
                if w[0] == "click": await asyncio.wait_for(page.mouse.click(int(w[1]), int(w[2])), 10)
                elif w[0] == "dbl": await asyncio.wait_for(page.mouse.dblclick(int(w[1]), int(w[2])), 10)
                elif w[0] == "key": await asyncio.wait_for(page.keyboard.press(w[1]), 10)
                elif w[0] == "type": await asyncio.wait_for(page.keyboard.type(" ".join(w[1:])), 20)
                elif w[0] == "wait": await asyncio.sleep(float(w[1]))
                elif w[0] == "cdptype":
                    cdp = await ctx.new_cdp_session(page)
                    for ch in " ".join(w[1:]):
                        await cdp.send("Input.dispatchKeyEvent", {"type": "keyDown", "key": ch, "text": ch, "unmodifiedText": ch})
                        await cdp.send("Input.dispatchKeyEvent", {"type": "keyUp", "key": ch})
                        await asyncio.sleep(0.05)
                elif w[0] == "drop":
                    import base64
                    data = base64.b64encode(open(w[3], "rb").read()).decode()
                    await page.evaluate("""([x, y, name, b64]) => {
                        const bytes = Uint8Array.from(atob(b64), c => c.charCodeAt(0));
                        const dt = new DataTransfer();
                        dt.items.add(new File([bytes], name));
                        const target = document.elementFromPoint(x, y) || document.body;
                        for (const type of ['dragenter', 'dragover', 'drop'])
                            target.dispatchEvent(new DragEvent(type, {bubbles: true, cancelable: true, clientX: x, clientY: y, dataTransfer: dt}));
                    }""", [int(w[1]), int(w[2]), os.path.basename(w[3]), data])
                elif w[0] == "reload":
                    old = page
                    page = await ctx.new_page()
                    page.on("console", lambda m: log.write("console " + m.type + ": " + m.text[:400] + "\n") if "GPU stall" not in m.text else None)
                    page.on("download", lambda d: log.write("download: " + d.suggested_filename + "\n"))
                    await old.close(run_before_unload=False)
                    await page.goto(URL)
                elif w[0] == "seed":   # FILE: what the stubbed "open" window gives next (FSA_STUB)
                    import base64
                    data = base64.b64encode(open(w[1], "rb").read()).decode()
                    await page.evaluate("""async ([name, b64]) => { const bytes = Uint8Array.from (atob (b64), c => c.charCodeAt (0));
                        const h = await (await navigator.storage.getDirectory ()).getFileHandle (name, { create: true });
                        const wr = await h.createWritable (); await wr.write (bytes); await wr.close (); localStorage.setItem ('seed', name); }""",
                        [os.path.basename(w[1]), data])
                elif w[0] == "eval": log.write("eval: " + str(await page.evaluate(" ".join(w[1:]))) + "\n")
                elif w[0] == "shot": await asyncio.wait_for(page.screenshot(path=PRE + "_" + w[1] + ".png"), 15)
                elif w[0] == "upload":
                    async with page.expect_file_chooser(timeout=10000) as fc:
                        await page.mouse.click(int(w[1]), int(w[2]))
                    await (await fc.value).set_files(w[3])
                log.write("step ok: %s (at %.1f s)\n" % (step, time.monotonic() - t0))
            except Exception as e:
                log.write("step FAILED: " + step + " (" + type(e).__name__ + ")\n")
                if w[0] in ("shot", "click"):
                    break
        await b.close()
import os
os_locale = os.environ.get("LOCALE", "en-US")
asyncio.run(main())

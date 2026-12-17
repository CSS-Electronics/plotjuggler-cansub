"""Checks a package of web/build.py before it is uploaded: serves it on 127.0.0.1 with the cross-origin isolation
headers of web/htaccess, opens it in headless Chromium (Playwright) and reports whether the app came up.

  python web/check.py [--work C:/tmp/pjw-cansub] [--url <hosted URL instead>] [--shot out.png]
  python web/check.py --host 97622d1f-eth.local [--channel 1] [--replay-ip 192.168.111.21]
  python web/check.py --url https://canlogger.csselectronics.com/tools/plotjuggler-test/?preset=cansub --host <same>

With --host, a preset served beside the package (/presets/, not part of it) starts the CANsub stream on load, and the
WebSocket frames from the CANsub are counted. --replay-ip replays a trace on CAN2 of that CANsub (the CAN1-CAN2 loop)
once the stream is open: CAN1 must be open first, or the replay gets no ACK and stalls. --ignore-certificate-errors
stands in for the CANsub root that a user installs.
"""
import argparse, asyncio, functools, json, subprocess, sys, threading
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

REPLAY = r"C:\Users\marti\Documents\web\website-v2\misc\article-scripts\python-can-replay\replay.py"
LAYOUT = """<?xml version='1.0' encoding='UTF-8'?>
<root binding="source" format="PlotJuggler" pj4_version="5">
  <tabbed_widget id="" name="main" parent="main_window">
    <Tab containers="1" id="t1" tab_name="CANsub">
      <Container>
        <DockSplitter count="1" orientation="-" sizes="1.0">
          <DockArea id="a1" name="CAN">
            <plot id="p1" line_width="1.0" mode="TimeSeries" style="Lines" title="" tracker_enabled="true"/>
          </DockArea>
        </DockSplitter>
      </Container>
    </Tab>
    <currentTabIndex index="0"/>
  </tabbed_widget>
  <data_processors/>
  <previouslyLoaded_StreamingSources>
    <streamInfo id="cansub-ch{channel}" source_name="CANsub">
      <plugin ID="CANsub CAN interface" manifest_id="cansub-stream"><![CDATA[{config}]]></plugin>
      <dataset display_offset_ns="0" timeline_order="0"/>
    </streamInfo>
  </previouslyLoaded_StreamingSources>
  <left_panel_state sources_tab="stream" streaming_buffer="20" streaming_source="CANsub CAN interface"/>
</root>
"""


def test_presets(host, channel=1):
    """A preset that streams `host` on load (?preset=cansub): for checks only, never in a live deployment."""
    config = json.dumps({"host": host, "channel": channel, "protocol": "raw", "raw_frames": True})
    return {"index.json": json.dumps({"presets": [{"id": "cansub", "title": "CANsub check",
                                                    "layout": "cansub/layout.pj4.xml"}]}),
            "cansub/layout.pj4.xml": LAYOUT.format(channel=channel, config=config)}


def serve(root, presets, port):
    class Handler(SimpleHTTPRequestHandler):
        extensions_map = {**SimpleHTTPRequestHandler.extensions_map, ".wasm": "application/wasm",
                          ".js": "text/javascript", ".mjs": "text/javascript"}

        def end_headers(self):
            self.send_header("Cross-Origin-Opener-Policy", "same-origin")
            self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
            self.send_header("Cross-Origin-Resource-Policy", "same-origin")
            self.send_header("Cache-Control", "no-cache")
            super().end_headers()

        def do_GET(self):
            path = self.path.split("?")[0]
            if path.startswith("/presets/") and path[len("/presets/"):] in presets:
                body = presets[path[len("/presets/"):]].encode()
                self.send_response(200)
                self.send_header("Content-Type", "application/json" if path.endswith(".json") else "application/xml")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
                return
            super().do_GET()

        def log_message(self, *args):
            pass

    httpd = ThreadingHTTPServer(("127.0.0.1", port), functools.partial(Handler, directory=str(root)))
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    return httpd


async def check(url, a):
    from playwright.async_api import async_playwright
    async with async_playwright() as p:
        b = await p.chromium.launch(headless=True, args=["--ignore-certificate-errors", "--enable-unsafe-swiftshader"])
        ctx = await b.new_context(ignore_https_errors=True, viewport={"width": 1600, "height": 900})
        origin = "/".join(url.split("/")[:3])
        if not origin.startswith("http://127.0.0.1"):   # a hosted page asks for Local Network Access (a user clicks)
            try:
                await ctx.grant_permissions(["local-network-access"], origin=origin)
            except Exception as e:
                print("grant_permissions:", str(e)[:120])
                cdp = await b.new_browser_cdp_session()
                for name in ("local-network-access", "local-network"):
                    try:
                        await cdp.send("Browser.setPermission", {"permission": {"name": name}, "setting": "granted",
                                                                 "origin": origin})
                    except Exception:
                        pass
        page = await ctx.new_page()
        log, ws = [], {"sockets": [], "frames": 0}

        def on_ws(sock):
            ws["sockets"].append(sock.url)
            sock.on("framereceived", lambda _: ws.__setitem__("frames", ws["frames"] + 1))
        page.on("websocket", on_ws)
        page.on("console", lambda m: log.append("console: " + m.text))
        page.on("pageerror", lambda e: log.append(f"pageerror: {e}"))
        page.on("requestfailed", lambda r: log.append(f"FAILED {r.url} {r.failure}"))
        await page.goto(url)
        if a.host:
            for _ in range(90):
                if ws["sockets"]:
                    break
                await asyncio.sleep(1)
            print("sockets:", ws["sockets"], flush=True)
            await asyncio.sleep(3)
            if a.replay_ip:
                rp = subprocess.run([sys.executable, REPLAY, "j1939-truck", "--device", a.replay_ip, "--channel", "2",
                                     "--bitrate", "500000", "--once", "--duration", "15"], capture_output=True, text=True)
                print("replay:", (rp.stdout.strip().splitlines() or [rp.stderr.strip()])[-1], flush=True)
            await asyncio.sleep(5)
        else:
            await asyncio.sleep(a.wait)
        isolated = await page.evaluate("crossOriginIsolated")
        title = await page.title()
        await page.screenshot(path=a.shot)
        print("title:", title, "| crossOriginIsolated:", isolated, "| ws frames:", ws["frames"])
        print("\n".join(log[-20:]))
        print("screenshot:", a.shot)
        await b.close()
        return isolated and (not a.host or ws["frames"] > 0)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--work", default="C:/tmp/pjw-cansub")
    ap.add_argument("--url", help="check a hosted build instead (a staging upload with deploy.py --test-preset)")
    ap.add_argument("--host", help="CANsub host name: stream from it via a preset")
    ap.add_argument("--channel", type=int, default=1)
    ap.add_argument("--replay-ip", help="replay a trace on CAN2 of this CANsub once the stream is open")
    ap.add_argument("--port", type=int, default=6931)
    ap.add_argument("--wait", type=float, default=40, help="seconds to let the app load (without --host)")
    ap.add_argument("--shot", default="C:/tmp/pjw-cansub/check.png")
    a = ap.parse_args()
    url = a.url
    if not url:
        presets = test_presets(a.host, a.channel) if a.host else {}
        serve(Path(a.work) / "deploy", presets, a.port)
        url = f"http://127.0.0.1:{a.port}/" + ("?preset=cansub" if a.host else "")
    print("checking", url, flush=True)
    sys.exit(0 if asyncio.run(check(url, a)) else 1)


if __name__ == "__main__":
    main()

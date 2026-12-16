#!/usr/bin/env python3
"""Serves a browser export on this PC with the headers a voice game needs (Python 3.8+, standard library only).

  python3 tools/serve_web.py export/web/<name>            # http://localhost:8000
  python3 tools/serve_web.py export/web/<name> --port 9000

A game with voice chat runs its sound on an AudioWorklet, which needs SharedArrayBuffer, which needs a cross-origin isolated
page: every response carries Cross-Origin-Opener-Policy: same-origin and Cross-Origin-Embedder-Policy: require-corp. A real host
must send the same two headers (the export's `_headers` file does it on Netlify and Cloudflare Pages). WebGPU needs https or
http://localhost, so this serves localhost by default.
"""
import argparse
import functools
import http.server


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, ".wasm": "application/wasm", ".js": "text/javascript"}

    def end_headers(self):
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cache-Control", "no-cache")
        super().end_headers()


def main():
    parser = argparse.ArgumentParser(description="Serve a MealKit browser export with COOP/COEP headers")
    parser.add_argument("folder", help="the export folder (export/web/<name>)")
    parser.add_argument("--port", type=int, default=8000)
    parser.add_argument("--bind", default="127.0.0.1")
    args = parser.parse_args()
    server = http.server.ThreadingHTTPServer((args.bind, args.port), functools.partial(Handler, directory=args.folder))
    print("http://%s:%d/ (Ctrl+C to stop)" % (args.bind, args.port), flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()

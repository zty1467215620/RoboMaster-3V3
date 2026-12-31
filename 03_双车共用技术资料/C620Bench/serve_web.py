"""Start or reopen the local motor console."""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.request import urlopen
import webbrowser

ADDRESS = ("127.0.0.1", 8765)
URL = "http://127.0.0.1:8765/"
WEB = Path(__file__).parent / "web"


def main():
    handler = partial(SimpleHTTPRequestHandler, directory=WEB)
    try:
        server = ThreadingHTTPServer(ADDRESS, handler)
    except OSError:
        # Reopen only if this port already serves this console.
        with urlopen(URL, timeout=2) as response:
            if "<title>RoboMaster 电机操作台</title>" not in response.read(2048).decode("utf-8", errors="ignore"):
                raise RuntimeError("端口 8765 已被其他程序占用")
        webbrowser.open(URL)
        return
    with server:
        print(URL, flush=True)
        webbrowser.open(URL)
        server.serve_forever()


if __name__ == "__main__":
    main()

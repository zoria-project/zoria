"""The sources' answers, from this computer: SCRIM_NET=http://127.0.0.1:PORT sends every question here as /HOST/PATH?QUERY.
Nothing in the tests goes out to the net. The shapes are those the real ones answered with on 2026-12-23."""
import json
import struct
import threading
import zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit


def png(w, h, colour):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    row = b"\0" + bytes(colour) * w
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(row * h, 1)) + chunk(b"IEND", b"")


PICTURE, THUMB, TINY = png(1920, 1080, (40, 70, 120)), png(320, 180, (120, 70, 40)), png(200, 100, (1, 2, 3))


def paper(n, **more):
    return {"id": f"w{n}", "url": f"https://wallhaven.cc/w/w{n}", "purity": "sfw", "dimension_x": 1920, "dimension_y": 1080,
            "path": f"https://w.wallhaven.cc/full/w{n}.png", "thumbs": {"large": f"https://th.wallhaven.cc/lg/w{n}.png"}, **more}


def answer(host, path, q):
    if host == "wallhaven.cc":
        page = int(q["page"][0])
        return {"data": [] if page > 2 else [paper(page * 100 + i) for i in range(12)] + [paper(999, purity="nsfw"), paper(998, path="javascript:alert(1)")]}
    if host == "commons.wikimedia.org":
        if q["gsrsearch"][0].startswith("busy"):
            return {"error": {"code": "cirrussearch-too-busy-error"}}
        def file(i, title, lic, w=4000, h=2250):
            meta = {"Artist": {"value": '<a href="//x">Ada &amp; Bob</a>'}, **({"LicenseShortName": {"value": lic}} if lic else {})}
            return {"pageid": i, "index": i, "title": f"File:{title}.jpg", "imageinfo": [{"width": w, "height": h, "mime": "image/jpeg", "url": f"https://upload.wikimedia.org/{i}.png",
                    "thumburl": f"https://upload.wikimedia.org/thumb/500px-{i}.png", "descriptionurl": f"https://commons.wikimedia.org/wiki/{i}", "extmetadata": meta}]}
        return {"query": {"pages": [file(2, "Second ridge", "CC BY 4.0"), file(1, "First ridge", "CC BY-SA 4.0"), file(3, "No licence", ""), file(4, "Upright", "CC0", 2000, 4000), file(5, "Huge", "CC0", 12000, 6000)]}}
    if host == "images-api.nasa.gov":
        return {"collection": {"items": [{"data": [{"title": "A nebula", "nasa_id": "PIA 1", "center": "JPL"}], "links": [
            {"href": "http://images-assets.nasa.gov/1~thumb.jpg", "rel": "preview", "width": 640, "height": 360}, {"href": "http://images-assets.nasa.gov/1~orig.jpg", "rel": "canonical", "width": 3000, "height": 1700}]}]}}
    if host == "collectionapi.metmuseum.org":
        if path.endswith("/search"):
            return {"objectIDs": [7, 8]}
        n = int(path.rsplit("/", 1)[1])
        return {"objectID": n, "isPublicDomain": n == 7, "primaryImage": f"https://images.metmuseum.org/{n}.png", "primaryImageSmall": f"https://images.metmuseum.org/s{n}.png", "title": f"Painting {n}",
                "artistDisplayName": "A Painter", "objectDate": "1870", "objectURL": f"https://www.metmuseum.org/art/{n}"}
    if host == "api.wellcomecollection.org":
        def image(i, lic):
            return {"id": f"i{i}", "aspectRatio": 1.5, "source": {"id": f"s{i}", "title": f"Alembic {i}"}, "locations": [{"url": f"https://iiif.wellcomecollection.org/image/{i}/info.json", "license": {"id": lic, "label": lic}, "credit": "Wellcome"}]}
        return {"results": [image(1, "pdm"), image(2, "cc-by-nc")]}
    return None


class Standin:
    def __init__(self):
        self.asked = asked = []

        class H(BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def do_GET(self):
                u = urlsplit(self.path)
                _, host, path = u.path.split("/", 2)
                asked.append((host, "/" + path, u.query, dict(self.headers)))
                body, code, kind = None, 200, "application/json"
                if path == "broken":
                    code, body = 500, b"no"
                elif path.startswith("words"):
                    body, kind = b"<html>not a picture</html>", "text/html"
                elif path == "tiny.png":
                    body, kind = TINY, "image/png"
                elif path == "endless.png":
                    self.send_response(200), self.send_header("Content-Length", str(500 << 20)), self.end_headers()
                    return
                else:
                    a = answer(host, "/" + path, parse_qs(u.query))
                    if a is not None:
                        body = json.dumps(a).encode()
                    else:
                        kind, body = "image/png", THUMB if host == "th.wallhaven.cc" or "thumb" in path or "/500," in path or path.startswith("s") else PICTURE
                self.send_response(code), self.send_header("Content-Type", kind), self.send_header("Content-Length", str(len(body))), self.end_headers()
                try:
                    self.wfile.write(body)
                except (BrokenPipeError, ConnectionResetError):
                    pass

        self.server = ThreadingHTTPServer(("127.0.0.1", 0), H)
        self.url = f"http://127.0.0.1:{self.server.server_port}"
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def close(self):
        self.server.shutdown(), self.server.server_close()

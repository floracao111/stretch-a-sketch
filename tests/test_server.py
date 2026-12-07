import http.client
import json
import os
import sys
import tempfile
import threading
import time
import unittest

HERE = os.path.dirname(__file__)
sys.path.insert(0, os.path.join(HERE, "..", "src"))

from server import make_server  # noqa: E402
from sketch import CANVAS_H, CANVAS_W, clean_colors, clean_points, describe_pens, ink_cells, points_to_png  # noqa: E402
from pixelgrid import GRID_H, GRID_W, SCHEMES  # noqa: E402

with open(os.path.join(HERE, "fixtures", "banana-reply.json")) as f:
    BANANA = json.load(f)

LINE = [[0.1 + i * 0.008, 0.5 + (i % 5) * 0.004] for i in range(100)]


CALLS = []


def fake_artist(path, **kwargs):
    assert os.path.exists(path)
    CALLS.append(kwargs)
    return {"subject": "fake banana", "rows": BANANA["rows"], "attempts": 1, "scheme": "classic"}


def broken_artist(path, **kwargs):
    raise RuntimeError("the model fell over")


class SketchTests(unittest.TestCase):
    def test_png_signature_and_size(self):
        png = points_to_png([(0.1, 0.1), (0.9, 0.9)])
        self.assertEqual(png[:8], b"\x89PNG\r\n\x1a\n")
        self.assertEqual(int.from_bytes(png[16:20], "big"), CANVAS_W)
        self.assertEqual(int.from_bytes(png[20:24], "big"), CANVAS_H)

    def test_clamps_out_of_range_points(self):
        self.assertEqual(clean_points([[-1, 2], [0.5, 0.5]]), [(0.0, 1.0), (0.5, 0.5)])

    def test_rejects_bad_points(self):
        for bad in ("nope", [], [[0.1, 0.1]], [[0.1]], [["a", "b"], [1, 1]], [[float("nan"), 0], [1, 1]], [[True, 0], [1, 1]]):
            with self.assertRaises(ValueError, msg=repr(bad)):
                clean_points(bad)

    def test_too_many_points(self):
        with self.assertRaises(ValueError):
            clean_points([[0.5, 0.5]] * 5001)


class PenColourTests(unittest.TestCase):
    def test_no_colours_means_plain_black(self):
        self.assertIsNone(clean_colors(None, 10))
        self.assertIsNone(clean_colors([], 10))
        self.assertIsNone(describe_pens([(0, 0), (1, 1)], None))

    def test_colours_are_checked(self):
        self.assertEqual(clean_colors([[0, "2B2B2B"], [3, "E8303F"]], 5), [(0, (43, 43, 43)), (3, (232, 48, 63))])
        self.assertEqual(clean_colors([[2, "e8303f"]], 5)[0], (0, (43, 43, 43)))      # black until the first change
        for bad in ([[0, "red"]], [[9, "E8303F"]], [[2, "E8303F"], [1, "1F7BFF"]], [[True, "E8303F"]], "E8303F", [[0]]):
            with self.assertRaises(ValueError):
                clean_colors(bad, 5)

    def test_the_artist_hears_which_part_is_which_colour(self):
        points = [(0.1, 0.1), (0.3, 0.1), (0.3, 0.9), (0.9, 0.9)]
        text = describe_pens(points, [(0, (43, 43, 43)), (2, (232, 48, 63))])
        self.assertIn("red", text)
        self.assertIn("black", text)
        self.assertIsNone(describe_pens(points, [(0, (43, 43, 43))]))

    def test_the_sketch_is_drawn_in_its_colours(self):
        import zlib
        png = points_to_png([(0.0, 0.5), (1.0, 0.5)], colors=[(0, (232, 48, 63))])
        self.assertIn(bytes((232, 48, 63)), zlib.decompress(png[png.index(b"IDAT") + 4:]))


class InkTests(unittest.TestCase):
    def test_a_straight_line_covers_a_row_of_cells(self):
        cells = ink_cells([(0.0, 0.5), (1.0, 0.5)])
        self.assertEqual({y for _, y in cells}, {GRID_H // 2})
        self.assertEqual({x for x, _ in cells}, set(range(GRID_W)))

    def test_points_on_the_edge_stay_inside_the_grid(self):
        cells = ink_cells([(1.0, 1.0), (0.0, 0.0)])
        self.assertTrue(all(0 <= x < GRID_W and 0 <= y < GRID_H for x, y in cells))

    def test_a_diagonal_has_no_gaps(self):
        cells = sorted(ink_cells([(0.0, 0.0), (1.0, 1.0)]))
        for (x0, y0), (x1, y1) in zip(cells, cells[1:]):
            self.assertLessEqual(max(abs(x1 - x0), abs(y1 - y0)), 1)


class ServerTests(unittest.TestCase):
    def start(self, artist=fake_artist, token=None):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        httpd = make_server("127.0.0.1", 0, artist, self.tmp.name, token)
        threading.Thread(target=httpd.serve_forever, daemon=True).start()
        self.addCleanup(httpd.shutdown)
        self.port = httpd.server_address[1]

    def call(self, method, path, body=None, headers=None):
        conn = http.client.HTTPConnection("127.0.0.1", self.port, timeout=10)
        data = json.dumps(body) if body is not None else None
        conn.request(method, path, body=data, headers=headers or {})
        res = conn.getresponse()
        result = (res.status, res.read())
        conn.close()
        return result

    def wait_for(self, job_id, headers=None):
        for _ in range(100):
            status, raw = self.call("GET", f"/api/jobs/{job_id}", headers=headers)
            job = json.loads(raw)
            if job["status"] in ("done", "error"):
                return job
            time.sleep(0.05)
        self.fail("job never finished")

    def test_draw_then_fetch_the_art(self):
        self.start()
        status, raw = self.call("POST", "/api/draw", {"points": LINE})
        self.assertEqual(status, 202)
        job = self.wait_for(json.loads(raw)["id"])
        self.assertEqual((job["status"], job["subject"]), ("done", "fake banana"))
        status, png = self.call("GET", f"/api/jobs/{job['id']}/art.png")
        self.assertEqual((status, png[:8]), (200, b"\x89PNG\r\n\x1a\n"))
        status, png = self.call("GET", f"/api/jobs/{job['id']}/sketch.png")
        self.assertEqual(status, 200)

    def test_coloured_pens_reach_the_artist(self):
        self.start()
        CALLS.clear()
        status, raw = self.call("POST", "/api/draw", {"points": LINE, "colors": [[0, "2B2B2B"], [50, "1F7BFF"]]})
        self.assertEqual(status, 202)
        self.wait_for(json.loads(raw)["id"])
        self.assertIn("blue", CALLS[-1]["pens"])
        status, _ = self.call("POST", "/api/draw", {"points": LINE, "colors": [[500, "1F7BFF"]]})
        self.assertEqual(status, 400)

    def test_a_plain_drawing_sends_the_artist_no_pens(self):
        self.start()
        CALLS.clear()
        _, raw = self.call("POST", "/api/draw", {"points": LINE})
        self.wait_for(json.loads(raw)["id"])
        self.assertNotIn("pens", CALLS[-1])

    def test_a_retry_with_the_same_request_id_gets_the_same_job(self):
        self.start()
        CALLS.clear()
        headers = {"X-Request-Id": "handheld-1700000000-42"}
        _, first = self.call("POST", "/api/draw", {"points": LINE}, headers=headers)
        status, again = self.call("POST", "/api/draw", {"points": LINE}, headers=headers)
        self.assertEqual(status, 202)
        self.assertEqual(json.loads(first)["id"], json.loads(again)["id"])
        self.wait_for(json.loads(first)["id"])
        self.assertEqual(len(CALLS), 1)
        _, other = self.call("POST", "/api/draw", {"points": LINE}, headers={"X-Request-Id": "handheld-1700000001-42"})
        self.assertNotEqual(json.loads(first)["id"], json.loads(other)["id"])

    def test_a_gzipped_upload_is_accepted_and_a_bad_one_is_refused(self):
        import gzip
        self.start()
        packed = gzip.compress(json.dumps({"points": LINE}).encode())
        conn = http.client.HTTPConnection("127.0.0.1", self.port, timeout=10)
        conn.request("POST", "/api/draw", body=packed, headers={"Content-Encoding": "gzip"})
        res = conn.getresponse(); res.read()
        self.assertEqual(res.status, 202)
        conn.request("POST", "/api/draw", body=b"this is not gzip", headers={"Content-Encoding": "gzip"})
        res = conn.getresponse(); res.read()
        self.assertEqual(res.status, 400)
        bomb = gzip.compress(b" " * 2_000_000)
        conn.request("POST", "/api/draw", body=bomb, headers={"Content-Encoding": "gzip"})
        res = conn.getresponse(); res.read()
        self.assertEqual(res.status, 413)
        conn.close()

    def test_the_art_can_be_fetched_gzipped(self):
        import gzip
        self.start()
        _, raw = self.call("POST", "/api/draw", {"points": LINE})
        job = self.wait_for(json.loads(raw)["id"])
        _, plain = self.call("GET", f"/api/jobs/{job['id']}/grid.txt")
        status, packed = self.call("GET", f"/api/jobs/{job['id']}/grid.txt.gz")
        self.assertEqual(status, 200)
        self.assertEqual(gzip.decompress(packed), plain)
        self.assertLess(len(packed), len(plain) // 3)

    def test_wait_holds_a_status_request_until_the_job_is_done(self):
        self.start()
        _, raw = self.call("POST", "/api/draw", {"points": LINE})
        started = time.time()
        status, body = self.call("GET", f"/api/jobs/{json.loads(raw)['id']}?wait=10")
        self.assertEqual(json.loads(body)["status"], "done")
        self.assertLess(time.time() - started, 5)
        status, body = self.call("GET", f"/api/jobs/{json.loads(raw)['id']}?wait=abc")
        self.assertEqual(status, 200)

    def test_the_handheld_gets_the_art_as_plain_text(self):
        self.start()
        _, raw = self.call("POST", "/api/draw", {"points": LINE})
        job = self.wait_for(json.loads(raw)["id"])
        status, text = self.call("GET", f"/api/jobs/{job['id']}/grid.txt")
        self.assertEqual(status, 200)
        lines = text.decode().splitlines()
        rows = [l[2:] for l in lines if l.startswith("R ")]
        self.assertEqual(rows, BANANA["rows"])
        self.assertIn("T FAKE BANANA", lines)
        self.assertEqual(job["title"], "FAKE BANANA")
        palette = {l.split()[1]: l.split()[2] for l in lines if l.startswith("P ")}
        self.assertTrue(set("".join(rows)) <= set(palette))
        self.assertTrue(all(len(v) == 6 for v in palette.values()))

    def test_the_artist_is_given_the_sketch_cells_and_a_scheme(self):
        self.start()
        CALLS.clear()
        _, raw = self.call("POST", "/api/draw", {"points": LINE, "scheme": "gothic"})
        job = self.wait_for(json.loads(raw)["id"])
        self.assertEqual(job["scheme"], "gothic")
        self.assertEqual(CALLS[-1]["scheme"], "gothic")
        self.assertEqual(CALLS[-1]["ink"], ink_cells(clean_points(LINE)))

    def test_random_scheme_becomes_a_real_scheme(self):
        self.start()
        _, raw = self.call("POST", "/api/draw", {"points": LINE})
        self.assertIn(self.wait_for(json.loads(raw)["id"])["scheme"], SCHEMES)

    def test_unknown_scheme_is_a_400(self):
        self.start()
        self.assertEqual(self.call("POST", "/api/draw", {"points": LINE, "scheme": "rainbow"})[0], 400)

    def test_schemes_are_listed(self):
        self.start()
        status, raw = self.call("GET", "/api/schemes")
        self.assertEqual(status, 200)
        self.assertEqual(set(json.loads(raw)["schemes"]), set(SCHEMES))

    def test_bad_points_are_a_400(self):
        self.start()
        self.assertEqual(self.call("POST", "/api/draw", {"points": "nope"})[0], 400)
        self.assertEqual(self.call("POST", "/api/draw", {"nothing": 1})[0], 400)

    def test_artist_failure_becomes_an_error_job(self):
        self.start(artist=broken_artist)
        _, raw = self.call("POST", "/api/draw", {"points": LINE})
        job = self.wait_for(json.loads(raw)["id"])
        self.assertEqual(job["status"], "error")
        self.assertIn("fell over", job["error"])

    def test_unknown_job_and_path_traversal(self):
        self.start()
        self.assertEqual(self.call("GET", "/api/jobs/abcdef012345")[0], 404)
        self.assertEqual(self.call("GET", "/api/jobs/../../etc/passwd")[0], 404)

    def test_token_is_required_when_set(self):
        self.start(token="secret")
        self.assertEqual(self.call("POST", "/api/draw", {"points": LINE})[0], 401)
        self.assertEqual(self.call("POST", "/api/draw", {"points": LINE}, {"X-Token": "wrong"})[0], 401)
        self.assertEqual(self.call("POST", "/api/draw", {"points": LINE}, {"X-Token": "secret"})[0], 202)

    def test_page_is_served_without_a_token(self):
        self.start(token="secret")
        status, page = self.call("GET", "/")
        self.assertEqual(status, 200)
        self.assertIn(b"Stretch a Sketch", page)


if __name__ == "__main__":
    unittest.main()

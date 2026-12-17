import tempfile
import unittest
from pathlib import Path
from check import verify, verify_build

LOG = """[direct] request
[direct] load
[direct] setup 3 301 303 -1 -1 1 0 20
[direct] clock -1 0 0 1 -1 -1
[direct] clock -1 0 0 2 -1 -1
[direct] clock -1 0 0 3 -1 -1
[direct] bell 32.08 0 0 301 303
"""

class Boot(unittest.TestCase):
    def test_direct(self):
        verify(LOG, 301, 303)
        with self.assertRaises(ValueError):
            verify("input_script: 2 events from test\n" + LOG, 301, 303)
        for a,b in [('301 303','303 301'),('301 303 -1','301 303 0'),
                    ('0 0 301 303','1 0 301 303'),('0 0 301 303','0 1 301 303'),
                    ('0 0 301 303','301 303'),('3 -1 -1\n[direct] bell','1 -1 -1\n[direct] bell'),
                    ('load','reject no profile'),('bell','missing')]:
            with self.subTest(a=a,b=b), self.assertRaises(ValueError):
                verify(LOG.replace(a,b),301,303)

    def test_ufc_caf_and_pad(self):
        log = LOG.replace("301 303", "301 1200").replace("-1 -1", "-1 0").replace("1 0 20", "0 0 7")
        verify(log, 301, 1200, rules="ufc", pad="blue")
        with self.assertRaises(ValueError):
            verify(log, 301, 1200, rules="ufc", pad="red")
        with self.assertRaises(ValueError):
            verify(log.replace("2 -1 0", "2 0 -1"), 301, 1200, rules="ufc", pad="blue")

    def test_title_swap_keeps_owner(self):
        swap = "[titles] champion 301 moved to the red corner (challenger 303 blue)\n"
        log = LOG.replace("[direct] setup", swap + "[direct] setup").replace("-1 -1", "0 -1")
        verify(log, 303, 301, pad="blue")
        for bad in (log.replace(swap, ""), log + swap, log.replace(swap, "") + swap,
                    log.replace("champion 301", "champion 302")):
            with self.assertRaises(ValueError):
                verify(bad, 303, 301, pad="blue")

    def test_practice(self):
        log = LOG.replace("3 301 303 -1 -1 1 0 20", "17 301 1200 -1 -1 1 0 30").replace("301 303", "301 1200")
        verify(log, 301, 1200, mode="practice")
        for bad in (log.replace("17 301", "3 301"), log.replace(" 0 30", " 0 20")):
            with self.assertRaises(ValueError):
                verify(bad, 301, 1200, mode="practice")
        with self.assertRaises(ValueError):
            verify(log, 301, 1200)
        with self.assertRaises(ValueError):
            verify(LOG, 301, 303, mode="career")
        swap = "[titles] champion 301 moved to the red corner (challenger 1200 blue)\n"
        with self.assertRaises(ValueError):
            verify(log.replace("[direct] setup", swap + "[direct] setup"), 1200, 301, mode="practice")

    def test_mixed_build(self):
        with tempfile.TemporaryDirectory() as d:
            (Path(d)/'ufc3.exe').write_bytes(b'wrong')
            with self.assertRaises(ValueError):
                verify_build(Path(d), {'ufc3.exe':'0'*64})
